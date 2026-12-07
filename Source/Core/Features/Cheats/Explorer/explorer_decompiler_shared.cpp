#include "explorer_decompiler_shared.hpp"
#include "charm_compat.hpp"
#include <unluau/unluau.hpp>
#include "Core/WebAuth/skStr.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

extern memify mem;

// Charm spelling aliases — imtheo lists ByteCode as 0; prefer Charm probe offsets.
namespace Offsets {
    namespace LocalScript {
        inline constexpr uintptr_t Bytecode = 0x190;
    }
    namespace ModuleScript {
        inline constexpr uintptr_t Bytecode = 0x138;
    }
}

namespace hacks::explorer::decompiler
{
    namespace
    {
        std::mutex g_decompile_cache_mutex;
        std::unordered_map<std::string, decompile_result> g_decompile_cache;

        std::string trim_copy(std::string value)
        {
            const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
                return std::isspace(ch) != 0;
            });
            if (first == value.end())
                return {};

            const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
                return std::isspace(ch) != 0;
            }).base();

            return std::string(first, last);
        }

        std::string lowercase_copy(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
                return static_cast<char>(std::tolower(ch));
            });
            return value;
        }

        bool is_identifier_term_char(char ch)
        {
            const unsigned char value = static_cast<unsigned char>(ch);
            return std::isalnum(value) != 0 || ch == '_';
        }

        bool is_simple_identifier_term(std::string_view value)
        {
            return !value.empty() &&
                std::all_of(value.begin(), value.end(), [](char ch) {
                    return is_identifier_term_char(ch);
                });
        }

        bool contains_lowered_term(const std::string& lowered_value,
                                   const std::string& lowered_needle,
                                   bool strict_identifier_boundaries)
        {
            if (lowered_needle.empty())
                return true;

            if (!strict_identifier_boundaries || !is_simple_identifier_term(lowered_needle))
                return lowered_value.find(lowered_needle) != std::string::npos;

            size_t position = lowered_value.find(lowered_needle);
            while (position != std::string::npos) {
                const bool left_ok = position == 0 || !is_identifier_term_char(lowered_value[position - 1]);
                const size_t end = position + lowered_needle.size();
                const bool right_ok = end >= lowered_value.size() || !is_identifier_term_char(lowered_value[end]);
                if (left_ok && right_ok)
                    return true;
                position = lowered_value.find(lowered_needle, position + 1);
            }

            return false;
        }

        std::vector<source_line_hit> find_source_line_hits(const std::string& source,
                                                           const std::vector<std::string>& terms,
                                                           size_t max_hits,
                                                           bool strict_identifier_boundaries = false)
        {
            std::vector<source_line_hit> hits;
            if (source.empty() || terms.empty() || max_hits == 0)
                return hits;

            std::vector<std::string> normalized_terms;
            normalized_terms.reserve(terms.size());
            for (const auto& term : terms) {
                const std::string trimmed = trim_copy(term);
                if (!trimmed.empty())
                    normalized_terms.push_back(lowercase_copy(trimmed));
            }

            if (normalized_terms.empty())
                return hits;

            std::istringstream stream(source);
            std::string line;
            int line_number = 0;
            while (std::getline(stream, line) && hits.size() < max_hits) {
                ++line_number;
                const std::string lowered_line = lowercase_copy(line);

                bool matches = false;
                for (const auto& normalized_term : normalized_terms) {
                    if (contains_lowered_term(lowered_line, normalized_term, strict_identifier_boundaries)) {
                        matches = true;
                        break;
                    }
                }

                if (!matches)
                    continue;

                source_line_hit hit{};
                hit.line = line_number;
                hit.text = trim_copy(line);
                if (hit.text.size() > 240)
                    hit.text = hit.text.substr(0, 237) + "...";
                hits.push_back(std::move(hit));
            }

            return hits;
        }

        std::vector<source_line_hit> find_source_line_hits_all_terms(const std::string& source,
                                                                     const std::vector<std::string>& terms,
                                                                     size_t max_hits,
                                                                     bool strict_identifier_boundaries = false)
        {
            std::vector<source_line_hit> hits;
            if (source.empty() || terms.empty() || max_hits == 0)
                return hits;

            std::vector<std::string> normalized_terms;
            normalized_terms.reserve(terms.size());
            for (const auto& term : terms) {
                const std::string trimmed = trim_copy(term);
                if (!trimmed.empty())
                    normalized_terms.push_back(lowercase_copy(trimmed));
            }

            if (normalized_terms.empty())
                return hits;

            std::istringstream stream(source);
            std::string line;
            int line_number = 0;
            while (std::getline(stream, line) && hits.size() < max_hits) {
                ++line_number;
                const std::string lowered_line = lowercase_copy(line);

                bool matches = true;
                for (const auto& normalized_term : normalized_terms) {
                    if (!contains_lowered_term(lowered_line, normalized_term, strict_identifier_boundaries)) {
                        matches = false;
                        break;
                    }
                }

                if (!matches)
                    continue;

                source_line_hit hit{};
                hit.line = line_number;
                hit.text = trim_copy(line);
                if (hit.text.size() > 240)
                    hit.text = hit.text.substr(0, 237) + "...";
                hits.push_back(std::move(hit));
            }

            return hits;
        }

        std::vector<analysis_reference> build_reference_hits(const std::string& source,
                                                             const std::vector<std::string>& values,
                                                             bool strict_identifier_boundaries = false,
                                                             size_t max_hits_per_value = 6)
        {
            std::vector<analysis_reference> references;
            references.reserve(values.size());

            for (const auto& value : values) {
                analysis_reference reference{};
                reference.value = value;
                reference.hits = find_source_line_hits(source, { value }, max_hits_per_value, strict_identifier_boundaries);
                references.push_back(std::move(reference));
            }

            return references;
        }

        std::vector<analysis_reference> build_require_reference_hits(const std::string& source,
                                                                     const std::vector<std::string>& values,
                                                                     size_t max_hits_per_value = 6)
        {
            std::vector<analysis_reference> references;
            references.reserve(values.size());

            for (const auto& value : values) {
                analysis_reference reference{};
                reference.value = value;
                reference.hits = find_source_line_hits(source, { value }, max_hits_per_value, false);
                if (reference.hits.empty())
                    reference.hits = find_source_line_hits_all_terms(source, { XS("require").c_str(), value }, max_hits_per_value, false);
                references.push_back(std::move(reference));
            }

            return references;
        }

        std::vector<analysis_reference> build_service_reference_hits(const std::string& source,
                                                                     const std::vector<std::string>& values,
                                                                     size_t max_hits_per_value = 6)
        {
            std::vector<analysis_reference> references;
            references.reserve(values.size());

            for (const auto& value : values) {
                analysis_reference reference{};
                reference.value = value;
                reference.hits = find_source_line_hits(source, {
                    XS("GetService(\"").c_str() + value + XS("\")").c_str(),
                    XS("GetService('").c_str() + value + "')",
                    value
                }, max_hits_per_value, false);
                references.push_back(std::move(reference));
            }

            return references;
        }

        std::vector<analysis_reference> build_raw_string_reference_hits(const std::string& source,
                                                                        const std::vector<std::string>& values,
                                                                        size_t max_hits_per_value = 3)
        {
            std::vector<analysis_reference> references;
            references.reserve(values.size());

            for (const auto& value : values) {
                analysis_reference reference{};
                reference.value = value;
                reference.hits = find_source_line_hits(source, { value }, max_hits_per_value, false);
                reference.bytecode_only = reference.hits.empty();
                references.push_back(std::move(reference));
            }

            return references;
        }

        bool is_lua_keyword(std::string_view value)
        {
            static constexpr std::array<std::string_view, 21> keywords = {
                "and", "break", "do", "else", "elseif", "end", "false", "for", "function",
                "if", "in", "local", "nil", "not", "or", "repeat", "return", "then",
                "true", "until", "while"
            };

            return std::find(keywords.begin(), keywords.end(), value) != keywords.end();
        }

        size_t skip_inline_space(const std::string& text, size_t cursor);
        bool try_read_identifier(const std::string& text, size_t& cursor, std::string& out);

        std::vector<analysis_reference> extract_call_reference_hits(const std::string& source,
                                                                    size_t max_unique_calls = 96,
                                                                    size_t max_hits_per_value = 10)
        {
            std::vector<analysis_reference> references;
            if (source.empty() || max_unique_calls == 0 || max_hits_per_value == 0)
                return references;

            struct aggregated_hits {
                std::vector<source_line_hit> hits;
            };

            std::unordered_map<std::string, aggregated_hits> hit_map;
            std::vector<std::string> ordered_names;
            ordered_names.reserve(max_unique_calls);

            auto append_hit = [&](const std::string& call_name, int line_number, const std::string& line_text) {
                if (call_name.empty())
                    return;
                if (hit_map.find(call_name) == hit_map.end()) {
                    if (ordered_names.size() >= max_unique_calls)
                        return;
                    ordered_names.push_back(call_name);
                    hit_map.emplace(call_name, aggregated_hits{});
                }

                auto& hits = hit_map[call_name].hits;
                if (!hits.empty() && hits.back().line == line_number)
                    return;
                if (hits.size() >= max_hits_per_value)
                    return;

                source_line_hit hit{};
                hit.line = line_number;
                hit.text = trim_copy(line_text);
                if (hit.text.size() > 240)
                    hit.text = hit.text.substr(0, 237) + "...";
                hits.push_back(std::move(hit));
            };

            std::istringstream stream(source);
            std::string line;
            int line_number = 0;
            while (std::getline(stream, line)) {
                ++line_number;
                bool in_single_quote = false;
                bool in_double_quote = false;
                bool escaped = false;

                for (size_t cursor = 0; cursor < line.size();) {
                    const char ch = line[cursor];

                    if (escaped) {
                        escaped = false;
                        ++cursor;
                        continue;
                    }

                    if ((in_single_quote || in_double_quote) && ch == '\\') {
                        escaped = true;
                        ++cursor;
                        continue;
                    }

                    if (!in_double_quote && ch == '\'') {
                        in_single_quote = !in_single_quote;
                        ++cursor;
                        continue;
                    }

                    if (!in_single_quote && ch == '"') {
                        in_double_quote = !in_double_quote;
                        ++cursor;
                        continue;
                    }

                    if (in_single_quote || in_double_quote) {
                        ++cursor;
                        continue;
                    }

                    if (ch == '-' && cursor + 1 < line.size() && line[cursor + 1] == '-')
                        break;

                    if ((std::isalpha(static_cast<unsigned char>(ch)) == 0) && ch != '_') {
                        ++cursor;
                        continue;
                    }

                    const size_t token_start = cursor;
                    std::string segment;
                    if (!try_read_identifier(line, cursor, segment))
                        continue;

                    if (segment == XS("function").c_str()) {
                        while (cursor < line.size()) {
                            if ((std::isalpha(static_cast<unsigned char>(line[cursor])) != 0) || line[cursor] == '_')
                                break;
                            if (line[cursor] == '-' && cursor + 1 < line.size() && line[cursor + 1] == '-')
                                break;
                            ++cursor;
                        }
                        continue;
                    }

                    std::string call_name = segment;
                    while (cursor < line.size()) {
                        const size_t separator = skip_inline_space(line, cursor);
                        if (separator >= line.size() || (line[separator] != '.' && line[separator] != ':'))
                            break;

                        size_t next_cursor = skip_inline_space(line, separator + 1);
                        std::string next_segment;
                        if (!try_read_identifier(line, next_cursor, next_segment))
                            break;

                        call_name.push_back(line[separator]);
                        call_name += next_segment;
                        cursor = next_cursor;
                    }

                    const size_t call_cursor = skip_inline_space(line, cursor);
                    if (call_cursor >= line.size() || line[call_cursor] != '(') {
                        cursor = (std::max)(cursor, token_start + 1);
                        continue;
                    }

                    const std::string_view terminal_segment = [&]() -> std::string_view {
                        const size_t split = call_name.find_last_of(".:");
                        if (split == std::string::npos)
                            return call_name;
                        return std::string_view(call_name).substr(split + 1);
                    }();

                    if (is_lua_keyword(terminal_segment)) {
                        cursor = call_cursor + 1;
                        continue;
                    }

                    append_hit(call_name, line_number, line);
                    cursor = call_cursor + 1;
                }
            }

            references.reserve(ordered_names.size());
            for (const auto& name : ordered_names) {
                auto found = hit_map.find(name);
                if (found == hit_map.end() || found->second.hits.empty())
                    continue;

                analysis_reference reference{};
                reference.value = name;
                reference.hits = std::move(found->second.hits);
                references.push_back(std::move(reference));
            }

            return references;
        }

        void push_unique_string(std::vector<std::string>& out,
                                std::string value,
                                size_t max_count,
                                size_t max_length)
        {
            value = trim_copy(std::move(value));
            if (value.empty() || out.size() >= max_count)
                return;

            if (value.size() > max_length) {
                value = value.substr(0, max_length - 3);
                value += "...";
            }

            if (std::find(out.begin(), out.end(), value) == out.end())
                out.push_back(std::move(value));
        }

        int score_ascii_candidate(std::string_view value)
        {
            int alpha = 0;
            int upper = 0;
            int lower = 0;
            int digits = 0;
            int spaces = 0;
            int separators = 0;
            int punctuation = 0;

            for (const unsigned char ch : value) {
                if (std::isalpha(ch) != 0) {
                    ++alpha;
                    if (std::isupper(ch) != 0)
                        ++upper;
                    if (std::islower(ch) != 0)
                        ++lower;
                    continue;
                }

                if (std::isdigit(ch) != 0) {
                    ++digits;
                    continue;
                }

                if (std::isspace(ch) != 0) {
                    ++spaces;
                    continue;
                }

                if (ch == '/' || ch == '\\' || ch == '.' || ch == ':' || ch == '_' || ch == '-') {
                    ++separators;
                    continue;
                }

                ++punctuation;
            }

            if (alpha < 2)
                return -100;

            int score = alpha * 3;
            score += static_cast<int>((std::min)(value.size(), static_cast<size_t>(96)) / 2);
            score += separators * 5;
            score += spaces * 2;

            if (upper > 0 && lower > 0)
                score += 10;
            if (digits > 0 && digits <= alpha)
                score += 4;

            score -= punctuation * 6;
            if (digits > alpha * 2)
                score -= 12;
            if (punctuation > alpha && separators == 0)
                score -= 18;

            return score;
        }

        bool looks_semantic_segment(std::string_view value)
        {
            int alpha = 0;
            int digits = 0;
            int punctuation = 0;

            for (const unsigned char ch : value) {
                if (std::isalpha(ch) != 0) {
                    ++alpha;
                    continue;
                }
                if (std::isdigit(ch) != 0) {
                    ++digits;
                    continue;
                }
                if (std::isspace(ch) != 0 || ch == '_' || ch == '-')
                    continue;
                ++punctuation;
            }

            if (value.size() < 3 || value.size() > 96)
                return false;
            if (alpha < 2)
                return false;
            if (punctuation > 0)
                return false;
            if (digits > alpha * 2)
                return false;

            return true;
        }

        bool is_identifier_char(char ch)
        {
            return std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_';
        }

        size_t skip_inline_space(const std::string& text, size_t cursor)
        {
            while (cursor < text.size() && std::isspace(static_cast<unsigned char>(text[cursor])) != 0)
                ++cursor;
            return cursor;
        }

        bool try_read_identifier(const std::string& text, size_t& cursor, std::string& out)
        {
            if (cursor >= text.size())
                return false;

            const unsigned char first = static_cast<unsigned char>(text[cursor]);
            if ((std::isalpha(first) == 0) && text[cursor] != '_')
                return false;

            const size_t start = cursor++;
            while (cursor < text.size() && is_identifier_char(text[cursor]))
                ++cursor;

            out.assign(text.begin() + static_cast<std::ptrdiff_t>(start),
                       text.begin() + static_cast<std::ptrdiff_t>(cursor));
            return true;
        }

        bool try_read_quoted_string(const std::string& text, size_t& cursor, std::string& out)
        {
            cursor = skip_inline_space(text, cursor);
            if (cursor >= text.size() || (text[cursor] != '\'' && text[cursor] != '"'))
                return false;

            const char quote = text[cursor++];
            out.clear();
            bool escaped = false;

            for (; cursor < text.size(); ++cursor) {
                const char ch = text[cursor];
                if (escaped) {
                    out.push_back(ch);
                    escaped = false;
                    continue;
                }

                if (ch == '\\') {
                    escaped = true;
                    continue;
                }

                if (ch == quote) {
                    ++cursor;
                    return true;
                }

                if (ch == '\r' || ch == '\n')
                    return false;

                out.push_back(ch);
            }

            return false;
        }

        void skip_balanced_call(const std::string& text, size_t& cursor)
        {
            cursor = skip_inline_space(text, cursor);
            if (cursor >= text.size() || text[cursor] != '(')
                return;

            int depth = 0;
            char quote = 0;
            bool escaped = false;

            for (; cursor < text.size(); ++cursor) {
                const char ch = text[cursor];
                if (quote != 0) {
                    if (escaped) {
                        escaped = false;
                        continue;
                    }
                    if (ch == '\\') {
                        escaped = true;
                        continue;
                    }
                    if (ch == quote)
                        quote = 0;
                    continue;
                }

                if (ch == '\'' || ch == '"') {
                    quote = ch;
                    continue;
                }

                if (ch == '(') {
                    ++depth;
                    continue;
                }

                if (ch == ')') {
                    --depth;
                    if (depth == 0) {
                        ++cursor;
                        return;
                    }
                }
            }
        }

        void push_semantic_aliases(const std::vector<std::string>& segments,
                                   std::vector<std::string>& out,
                                   size_t max_count = 48)
        {
            if (segments.empty())
                return;

            auto join_segments = [&](size_t start, const char* separator) {
                std::string joined;
                for (size_t index = start; index < segments.size(); ++index) {
                    if (!joined.empty())
                        joined += separator;
                    joined += segments[index];
                }
                return joined;
            };

            push_unique_string(out, join_segments(0, "."), max_count, 200);
            push_unique_string(out, segments.back(), max_count, 200);

            if (segments.front() == XS("game").c_str()) {
                push_unique_string(out, join_segments(0, "/"), max_count, 200);
                if (segments.size() > 1)
                    push_unique_string(out, join_segments(1, "."), max_count, 200);
            }

            const size_t suffix_limit = (std::min)(segments.size(), static_cast<size_t>(4));
            for (size_t count = 2; count <= suffix_limit; ++count) {
                push_unique_string(out, join_segments(segments.size() - count, "."), max_count, 200);
            }
        }

        std::vector<std::string> extract_semantic_refs(const std::vector<std::string>& expressions,
                                                       size_t max_count = 48)
        {
            std::vector<std::string> out;

            for (const auto& expression : expressions) {
                std::vector<std::string> segments;
                size_t cursor = 0;

                while (cursor < expression.size() && out.size() < max_count) {
                    cursor = skip_inline_space(expression, cursor);
                    if (cursor >= expression.size())
                        break;

                    if (expression[cursor] == '[') {
                        size_t string_cursor = cursor + 1;
                        std::string index_name;
                        if (try_read_quoted_string(expression, string_cursor, index_name)) {
                            string_cursor = skip_inline_space(expression, string_cursor);
                            if (string_cursor < expression.size() && expression[string_cursor] == ']') {
                                push_unique_string(segments, index_name, 12, 96);
                                cursor = string_cursor + 1;
                                continue;
                            }
                        }
                    }

                    std::string identifier;
                    if (!try_read_identifier(expression, cursor, identifier)) {
                        ++cursor;
                        continue;
                    }

                    push_unique_string(segments, identifier, 12, 96);

                    size_t lookahead = skip_inline_space(expression, cursor);
                    if (lookahead >= expression.size() || expression[lookahead] != ':')
                        continue;

                    size_t method_cursor = skip_inline_space(expression, lookahead + 1);
                    std::string method_name;
                    if (!try_read_identifier(expression, method_cursor, method_name))
                        continue;

                    if (method_name != XS("GetService").c_str() &&
                        method_name != XS("FindFirstChild").c_str() &&
                        method_name != XS("WaitForChild").c_str()) {
                        continue;
                    }

                    size_t args_cursor = skip_inline_space(expression, method_cursor);
                    if (args_cursor >= expression.size() || expression[args_cursor] != '(')
                        continue;

                    size_t string_cursor = args_cursor + 1;
                    std::string arg_name;
                    if (try_read_quoted_string(expression, string_cursor, arg_name))
                        push_unique_string(segments, arg_name, 12, 96);

                    skip_balanced_call(expression, args_cursor);
                    cursor = args_cursor;
                }

                push_semantic_aliases(segments, out, max_count);
            }

            return out;
        }

        std::vector<std::string> extract_semantic_string_refs(const std::vector<std::string>& values,
                                                              size_t max_count = 48)
        {
            std::vector<std::string> out;

            for (const auto& value : values) {
                if (out.size() >= max_count)
                    break;

                const std::string trimmed = trim_copy(value);
                if (trimmed.empty())
                    continue;

                std::vector<std::string> segments;
                std::string current;
                bool pathish = false;

                auto flush_current = [&]() {
                    const std::string segment = trim_copy(current);
                    current.clear();
                    if (!looks_semantic_segment(segment))
                        return;
                    push_unique_string(segments, segment, 12, 96);
                };

                for (char ch : trimmed) {
                    if (ch == '/' || ch == '\\' || ch == '.' || ch == ':') {
                        pathish = true;
                        flush_current();
                        continue;
                    }

                    if (std::isalnum(static_cast<unsigned char>(ch)) != 0 || ch == '_' || ch == '-' || ch == ' ') {
                        current.push_back(ch);
                        continue;
                    }

                    if (!current.empty())
                        flush_current();
                }

                if (!current.empty())
                    flush_current();

                if (segments.empty())
                    continue;

                if (pathish || segments.size() > 1) {
                    push_semantic_aliases(segments, out, max_count);
                    continue;
                }

                push_unique_string(out, segments.front(), max_count, 200);
            }

            return out;
        }

        void merge_unique_strings(std::vector<std::string>& out,
                                  const std::vector<std::string>& extra,
                                  size_t max_count,
                                  size_t max_length)
        {
            for (const auto& value : extra) {
                if (out.size() >= max_count)
                    break;
                push_unique_string(out, value, max_count, max_length);
            }
        }

        std::string build_decompile_cache_key(uintptr_t instance_self, const std::string& output_dir)
        {
            return std::to_string(instance_self) + "|" + output_dir;
        }

        bool is_cached_result_usable(const decompile_result& result)
        {
            if (result.success && result.source_text.empty() && !result.lua_path.empty()) {
                std::error_code ec;
                if (!std::filesystem::exists(result.lua_path, ec))
                    return false;
            }

            if (result.raw_saved && result.analysis.raw_strings.empty() && !result.raw_path.empty()) {
                std::error_code ec;
                if (!std::filesystem::exists(result.raw_path, ec))
                    return false;
            }

            return true;
        }

        std::string sanitize_filename(std::string name)
        {
            for (char& c : name) {
                if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
                    c == '"' || c == '<' || c == '>' || c == '|') {
                    c = '_';
                }
            }
            return name;
        }

        
        std::vector<std::string> extract_ascii_strings(const std::vector<uint8_t>& bytes,
                                                       size_t min_length = 4,
                                                       size_t max_count = 48)
        {
            struct scored_ascii_string {
                int score = 0;
                std::string value;
            };

            std::vector<scored_ascii_string> ranked;
            std::string current;

            auto flush_current = [&]() {
                const std::string candidate = trim_copy(current);
                if (candidate.size() >= min_length) {
                    const int score = score_ascii_candidate(candidate);
                    if (score >= 10)
                        ranked.push_back({ score, candidate });
                }
                current.clear();
            };

            for (uint8_t byte : bytes) {
                const unsigned char ch = static_cast<unsigned char>(byte);
                if (std::isprint(ch) && ch != '\\') {
                    current.push_back(static_cast<char>(ch));
                }
                else if (std::isspace(ch) && !current.empty()) {
                    current.push_back(' ');
                }
                else {
                    flush_current();
                }
            }

            flush_current();

            std::sort(ranked.begin(), ranked.end(), [](const scored_ascii_string& lhs, const scored_ascii_string& rhs) {
                if (lhs.score != rhs.score)
                    return lhs.score > rhs.score;
                if (lhs.value.size() != rhs.value.size())
                    return lhs.value.size() > rhs.value.size();
                return lhs.value < rhs.value;
            });

            std::vector<std::string> out;
            for (const auto& candidate : ranked) {
                if (out.size() >= max_count)
                    break;
                push_unique_string(out, candidate.value, max_count, 160);
            }

            return out;
        }

        std::vector<std::string> extract_quoted_strings(const std::string& source,
                                                        size_t max_count = 48)
        {
            std::vector<std::string> out;

            for (size_t index = 0; index < source.size() && out.size() < max_count; ++index) {
                const char quote = source[index];
                if (quote != '\'' && quote != '"')
                    continue;

                std::string captured;
                bool escaped = false;
                for (++index; index < source.size(); ++index) {
                    const char ch = source[index];
                    if (escaped) {
                        captured.push_back(ch);
                        escaped = false;
                        continue;
                    }

                    if (ch == '\\') {
                        escaped = true;
                        continue;
                    }

                    if (ch == quote)
                        break;

                    if (ch == '\r' || ch == '\n') {
                        captured.clear();
                        break;
                    }

                    captured.push_back(ch);
                }

                if (captured.size() >= 3)
                    push_unique_string(out, captured, max_count, 160);
            }

            return out;
        }

        std::vector<std::string> extract_require_calls(const std::string& source,
                                                       size_t max_count = 32)
        {
            std::vector<std::string> out;

            for (size_t pos = 0; pos < source.size() && out.size() < max_count;) {
                pos = source.find(XS("require").c_str(), pos);
                if (pos == std::string::npos)
                    break;

                if ((pos > 0 && is_identifier_char(source[pos - 1])) ||
                    (pos + 7 < source.size() && is_identifier_char(source[pos + 7]))) {
                    pos += 7;
                    continue;
                }

                size_t cursor = pos + 7;
                while (cursor < source.size() && std::isspace(static_cast<unsigned char>(source[cursor])) != 0)
                    ++cursor;
                if (cursor >= source.size() || source[cursor] != '(') {
                    pos += 7;
                    continue;
                }

                ++cursor;
                int depth = 1;
                std::string expr;
                char quote = 0;
                bool escaped = false;

                for (; cursor < source.size(); ++cursor) {
                    const char ch = source[cursor];
                    if (quote != 0) {
                        expr.push_back(ch);
                        if (escaped) {
                            escaped = false;
                            continue;
                        }
                        if (ch == '\\') {
                            escaped = true;
                            continue;
                        }
                        if (ch == quote)
                            quote = 0;
                        continue;
                    }

                    if (ch == '\'' || ch == '"') {
                        quote = ch;
                        expr.push_back(ch);
                        continue;
                    }

                    if (ch == '(') {
                        ++depth;
                        expr.push_back(ch);
                        continue;
                    }

                    if (ch == ')') {
                        --depth;
                        if (depth == 0)
                            break;
                        expr.push_back(ch);
                        continue;
                    }

                    expr.push_back(ch);
                }

                if (depth == 0)
                    push_unique_string(out, expr, max_count, 200);

                pos = cursor;
            }

            return out;
        }

        std::vector<std::string> extract_service_refs(const std::string& source,
                                                      size_t max_count = 24)
        {
            std::vector<std::string> out;

            for (size_t pos = 0; pos < source.size() && out.size() < max_count;) {
                pos = source.find(XS("GetService").c_str(), pos);
                if (pos == std::string::npos)
                    break;

                size_t cursor = pos + 10;
                while (cursor < source.size() && std::isspace(static_cast<unsigned char>(source[cursor])) != 0)
                    ++cursor;
                if (cursor >= source.size() || source[cursor] != '(') {
                    pos += 10;
                    continue;
                }

                ++cursor;
                while (cursor < source.size() && std::isspace(static_cast<unsigned char>(source[cursor])) != 0)
                    ++cursor;
                if (cursor >= source.size() || (source[cursor] != '\'' && source[cursor] != '"')) {
                    pos += 10;
                    continue;
                }

                const char quote = source[cursor++];
                std::string service_name;
                bool escaped = false;
                for (; cursor < source.size(); ++cursor) {
                    const char ch = source[cursor];
                    if (escaped) {
                        service_name.push_back(ch);
                        escaped = false;
                        continue;
                    }
                    if (ch == '\\') {
                        escaped = true;
                        continue;
                    }
                    if (ch == quote)
                        break;
                    service_name.push_back(ch);
                }

                push_unique_string(out, service_name, max_count, 96);
                pos = cursor;
            }

            return out;
        }

        script_source_analysis build_source_analysis(const std::string& source,
                                                    const std::vector<uint8_t>& raw_bytes)
        {
            script_source_analysis analysis{};
            analysis.has_decompiled_source = !source.empty();
            analysis.source_length = source.size();
            analysis.source_line_count = source.empty()
                ? 0
                : (1 + static_cast<size_t>(std::count(source.begin(), source.end(), '\n')));
            analysis.require_calls = extract_require_calls(source);
            analysis.semantic_refs = extract_semantic_refs(analysis.require_calls);
            analysis.service_refs = extract_service_refs(source);
            analysis.string_literals = extract_quoted_strings(source);
            analysis.raw_strings = extract_ascii_strings(raw_bytes);
            merge_unique_strings(analysis.semantic_refs, extract_semantic_string_refs(analysis.string_literals), 48, 200);
            merge_unique_strings(analysis.semantic_refs, extract_semantic_string_refs(analysis.raw_strings), 48, 200);
            merge_unique_strings(analysis.semantic_refs, analysis.service_refs, 48, 200);
            analysis.call_ref_hits = extract_call_reference_hits(source);
            analysis.require_call_hits = build_require_reference_hits(source, analysis.require_calls);
            analysis.semantic_ref_hits = build_reference_hits(source, analysis.semantic_refs, true);
            analysis.service_ref_hits = build_service_reference_hits(source, analysis.service_refs);
            analysis.string_literal_hits = build_reference_hits(source, analysis.string_literals, false);
            analysis.raw_string_hits = build_raw_string_reference_hits(source, analysis.raw_strings);
            return analysis;
        }

        bool probe_script_bytecode_candidate(uintptr_t instance_self,
                                             uintptr_t embedded_offset,
                                             script_bytecode_candidate& out)
        {
            const uintptr_t embedded_ptr = mem.Read<uintptr_t>(instance_self + embedded_offset);
            if (!mem.is_valid_address(embedded_ptr))
                return false;

            const uintptr_t data_ptr = mem.Read<uintptr_t>(embedded_ptr + Offsets::ByteCode::Pointer);
            const uint32_t data_sz = mem.Read<uint32_t>(embedded_ptr + Offsets::ByteCode::Size);

            if (!mem.is_valid_address(data_ptr))
                return false;

            if (data_sz < 4 || data_sz > 64u * 1024u * 1024u)
                return false;

            std::array<uint8_t, 16> probe{};
            const size_t probe_size = (std::min)(probe.size(), static_cast<size_t>(data_sz));
            if (!mem.ReadRaw(data_ptr, probe.data(), probe_size))
                return false;

            int printable = 0;
            for (size_t i = 0; i < probe_size; ++i) {
                if (std::isprint(probe[i]) || std::isspace(probe[i]))
                    ++printable;
            }

            int score = 0;
            const uint8_t version = probe[0];
            if (version == 0 || (version >= 3 && version <= 9))
                score += 60;
            if (probe_size >= 2 && version >= 4 && probe[1] <= 3)
                score += 20;
            if (printable <= static_cast<int>(probe_size / 2))
                score += 8;
            if (data_sz >= 64 && data_sz <= 2u * 1024u * 1024u)
                score += 6;
            if (embedded_offset >= 0x120 && embedded_offset <= 0x220)
                score += 4;

            out.embedded_offset = embedded_offset;
            out.embedded_ptr = embedded_ptr;
            out.data_ptr = data_ptr;
            out.size = data_sz;
            out.score = score;
            return true;
        }

        bool is_script_class(const std::string& class_name)
        {
            return class_name == XS("LocalScript").c_str() || class_name == XS("ModuleScript").c_str() || class_name == XS("Script").c_str();
        }

        void collect_scripts_recursive(rbx::rinstance instance,
                                       const std::string& parent_path,
                                       std::vector<script_record>& out,
                                       size_t max_count)
        {
            if (!instance.self || out.size() >= max_count)
                return;

            const std::string name = instance.GetName();
            const std::string class_name = instance.GetClass();
            const std::string path = parent_path.empty() ? name : (parent_path + "/" + name);

            if (is_script_class(class_name))
                out.push_back({ instance, name, class_name, path });

            if (out.size() >= max_count)
                return;

            auto children = instance.GetChildren();
            for (auto& child : children) {
                if (out.size() >= max_count)
                    break;
                collect_scripts_recursive(child, path, out, max_count);
            }
        }
    }

    std::string default_output_directory()
    {
        char appdata[MAX_PATH]{};
        GetEnvironmentVariableA(XS("APPDATA").c_str(), appdata, MAX_PATH);
        const std::string dir = std::string(appdata) + XS("\\Module_scripts").c_str();
        CreateDirectoryA(dir.c_str(), nullptr);
        CreateDirectoryA((dir + XS("\\tools").c_str()).c_str(), nullptr);
        return dir;
    }

    std::vector<script_record> enumerate_scripts(rbx::rinstance root, size_t max_count)
    {
        std::vector<script_record> out;
        collect_scripts_recursive(root, XS("game").c_str(), out, max_count);
        return out;
    }

    std::vector<script_bytecode_candidate> inspect_script_bytecode(rbx::rinstance instance, const std::string& class_name)
    {
        std::vector<script_bytecode_candidate> out;
        std::unordered_set<uintptr_t> tested_offsets;

        auto try_offset = [&](uintptr_t offset) {
            if (!tested_offsets.insert(offset).second)
                return;

            script_bytecode_candidate candidate{};
            if (!probe_script_bytecode_candidate(instance.self, offset, candidate))
                return;

            for (const auto& existing : out) {
                if (existing.data_ptr == candidate.data_ptr && existing.size == candidate.size)
                    return;
            }

            if (class_name == XS("ModuleScript").c_str() && offset == 0x150)
                candidate.score += 30;
            if ((class_name == XS("LocalScript").c_str() || class_name == XS("Script").c_str()) && offset == 0x1a8)
                candidate.score += 30;

            out.push_back(candidate);
        };

        std::vector<uintptr_t> preferred_offsets;
        if (class_name == XS("ModuleScript").c_str()) {
            preferred_offsets.push_back(Offsets::ModuleScript::Bytecode);
        } else if (class_name == XS("LocalScript").c_str() || class_name == XS("Script").c_str()) {
            preferred_offsets.push_back(Offsets::LocalScript::Bytecode);
        }

        for (const uintptr_t preferred : preferred_offsets) {
            for (intptr_t delta = -0x20; delta <= 0x20; delta += static_cast<intptr_t>(sizeof(uintptr_t))) {
                const intptr_t signed_candidate = static_cast<intptr_t>(preferred) + delta;
                if (signed_candidate >= 0x40)
                    try_offset(static_cast<uintptr_t>(signed_candidate));
            }
        }

        std::vector<std::pair<uintptr_t, uintptr_t>> ranges = {
            { 0x40,  0x240 },
            { 0x240, 0x500 },
            { 0x500, 0x800 },
        };

        for (const auto& [start, end] : ranges) {
            for (uintptr_t offset = start; offset < end; offset += sizeof(uintptr_t))
                try_offset(offset);
        }

        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) {
            if (a.score != b.score)
                return a.score > b.score;
            if (a.size != b.size)
                return a.size < b.size;
            return a.embedded_offset < b.embedded_offset;
        });

        if (out.size() > 16)
            out.resize(16);

        return out;
    }

    bool try_native_decompile(const std::vector<uint8_t>& bytecode,
                              std::string& source_text_out)
    {
        std::vector<uint8_t> bytes = bytecode;

        bool was_roblox_encoded = false;
        std::vector<uint8_t> decoded;
        std::string decode_error;
        if (unluau_native::try_decode_roblox_bytecode(bytes, decoded, decode_error)) {
            bytes = std::move(decoded);
            was_roblox_encoded = true;
        } else if (!decode_error.empty()) {
            return false;
        }

        unluau_native::DecompilerOptions options{};
        options.version = XS("1.0.9-alpha").c_str();
        options.inline_table_definitions = true;
        options.encoding = unluau_native::OpCodeEncoding::None;
        if (was_roblox_encoded)
            options.encoding = unluau_native::OpCodeEncoding::Client;

        try {
            const unluau_native::Decompiler decompiler(std::move(bytes), options);
            std::ostringstream stream;
            decompiler.decompile(stream);
            source_text_out = stream.str();
            return !source_text_out.empty();
        } catch (...) {
            return false;
        }
    }

    bool try_native_disassemble(const std::vector<uint8_t>& bytecode,
                                std::string& disassembly_text_out)
    {
        std::string error;
        return unluau_native::disassemble_bytecode_bytes(
            bytecode,
            unluau_native::OpCodeEncoding::None,
            disassembly_text_out,
            error);
    }

    decompile_result decompile_script(rbx::rinstance instance,
                                      const std::string& name,
                                      const std::string& class_name,
                                      const std::string& output_dir)
    {
        constexpr size_t kCachedSourceTextInlineLimit = 256u * 1024u;
        constexpr size_t kCachedDisassemblyTextInlineLimit = 512u * 1024u;
        decompile_result result{};

        if (!instance.self) {
            result.hard_failure = true;
            result.message = XS("Invalid instance").c_str();
            return result;
        }

        const std::string dir = output_dir.empty() ? default_output_directory() : output_dir;
        const std::string cache_key = build_decompile_cache_key(instance.self, dir);

        {
            std::lock_guard<std::mutex> lock(g_decompile_cache_mutex);
            const auto found = g_decompile_cache.find(cache_key);
            if (found != g_decompile_cache.end()) {
                if (is_cached_result_usable(found->second)) {
                    decompile_result cached = found->second;
                    if (cached.success && cached.source_text.empty() && !cached.lua_path.empty()) {
                        std::ifstream ifs(cached.lua_path, std::ios::binary);
                        if (ifs) {
                            std::ostringstream stream;
                            stream << ifs.rdbuf();
                            cached.source_text = stream.str();
                        }
                    }
                    if (cached.disassembly_text.empty() && cached.raw_saved && !cached.raw_path.empty()) {
                        std::vector<std::uint8_t> raw_bytes;
                        std::string raw_error;
                        if (unluau_native::read_file_bytes(cached.raw_path, raw_bytes, raw_error))
                            try_native_disassemble(raw_bytes, cached.disassembly_text);
                    }
                    return cached;
                }

                g_decompile_cache.erase(found);
            }
        }

        std::filesystem::create_directories(dir);

        auto finalize = [&](decompile_result value) {
            std::lock_guard<std::mutex> lock(g_decompile_cache_mutex);
            decompile_result cached_value = value;
            if (cached_value.source_text.size() > kCachedSourceTextInlineLimit)
                cached_value.source_text.clear();
            if (cached_value.disassembly_text.size() > kCachedDisassemblyTextInlineLimit)
                cached_value.disassembly_text.clear();
            g_decompile_cache[cache_key] = std::move(cached_value);
            return value;
        };

        result.candidates = inspect_script_bytecode(instance, class_name);
        if (result.candidates.empty()) {
            result.message = XS("Bytecode blob not found").c_str();
            return finalize(std::move(result));
        }

        result.bytecode_found = true;

        char addr_hex[20]{};
        std::snprintf(addr_hex, sizeof(addr_hex), XS("%llX").c_str(), (unsigned long long)instance.self);
        const std::string stem = sanitize_filename(class_name + "_" + name + "_" + addr_hex);

        result.raw_path = dir + "\\" + stem + XS(".luaubc").c_str();
        result.lua_path = dir + "\\" + stem + XS(".lua").c_str();

        for (const auto& candidate : result.candidates) {
            std::vector<uint8_t> buf(candidate.size);
            if (!mem.ReadRaw(candidate.data_ptr, buf.data(), candidate.size))
                continue;

            if (result.disassembly_text.empty()) {
                std::string native_disassembly;
                if (try_native_disassemble(buf, native_disassembly))
                    result.disassembly_text = std::move(native_disassembly);
            }

            // Native in-process decompile (instant, no external process)
            std::string native_source;
            if (try_native_decompile(buf, native_source)) {
                result.source_text = std::move(native_source);
                result.success = true;
                result.hard_failure = false;
                result.decompiler_used = XS("charm decompiler").c_str();
                result.analysis = build_source_analysis(result.source_text, buf);
                result.message = XS("Decompiled -> ").c_str() + name;

                // Save files for cache
                {
                    std::ofstream ofs(result.raw_path, std::ios::binary | std::ios::trunc);
                    if (ofs)
                        ofs.write(reinterpret_cast<const char*>(buf.data()), buf.size());
                }
                result.raw_saved = true;
                {
                    std::ofstream ofs(result.lua_path, std::ios::binary | std::ios::trunc);
                    if (ofs)
                        ofs.write(result.source_text.data(), static_cast<std::streamsize>(result.source_text.size()));
                }
                return finalize(std::move(result));
            }

            // Save raw bytecode for inspection on failure
            if (!result.raw_saved) {
                std::ofstream ofs(result.raw_path, std::ios::binary | std::ios::trunc);
                if (ofs) {
                    ofs.write(reinterpret_cast<const char*>(buf.data()), buf.size());
                    result.raw_saved = true;
                }
            }
        }

        // All candidates failed native decompile
        result.hard_failure = true;
        result.analysis = build_source_analysis({}, {});
        result.message = result.disassembly_text.empty()
            ? XS("Native decompile failed").c_str()
            : XS("Native decompile failed, disassembly available").c_str();
        return finalize(std::move(result));
    }
}
