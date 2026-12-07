#pragma once

#include "charm_compat.hpp"
#include <string>
#include <vector>

namespace hacks::explorer::decompiler
{
    struct script_record {
        rbx::rinstance instance;
        std::string name;
        std::string class_name;
        std::string path;
    };

    struct script_bytecode_candidate {
        uintptr_t embedded_offset = 0;
        uintptr_t embedded_ptr = 0;
        uintptr_t data_ptr = 0;
        uint32_t size = 0;
        int score = 0;
    };

    struct source_line_hit {
        int line = 0;
        std::string text;
    };

    struct analysis_reference {
        std::string value;
        std::vector<source_line_hit> hits;
        bool bytecode_only = false;
    };

    struct script_source_analysis {
        bool has_decompiled_source = false;
        size_t source_length = 0;
        size_t source_line_count = 0;
        std::vector<std::string> require_calls;
        std::vector<std::string> semantic_refs;
        std::vector<std::string> service_refs;
        std::vector<std::string> string_literals;
        std::vector<std::string> raw_strings;
        std::vector<analysis_reference> call_ref_hits;
        std::vector<analysis_reference> require_call_hits;
        std::vector<analysis_reference> semantic_ref_hits;
        std::vector<analysis_reference> service_ref_hits;
        std::vector<analysis_reference> string_literal_hits;
        std::vector<analysis_reference> raw_string_hits;
    };

    struct decompile_result {
        bool success = false;
        bool raw_saved = false;
        bool bytecode_found = false;
        bool hard_failure = false;
        std::string message;
        std::string raw_path;
        std::string lua_path;
        std::string source_text;
        std::string disassembly_text;
        std::string decompiler_used;
        std::vector<script_bytecode_candidate> candidates;
        script_source_analysis analysis;
    };

    std::string default_output_directory();
    std::vector<script_record> enumerate_scripts(rbx::rinstance root, size_t max_count = static_cast<size_t>(-1));
    std::vector<script_bytecode_candidate> inspect_script_bytecode(rbx::rinstance instance, const std::string& class_name);
    decompile_result decompile_script(rbx::rinstance instance,
                                      const std::string& name,
                                      const std::string& class_name,
                                      const std::string& output_dir = "");
}
