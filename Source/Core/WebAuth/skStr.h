#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <Windows.h>








template <std::size_t N, std::uint32_t Seed = 0xC0FFEE01u>
class XorStrA
{
public:
    consteval XorStrA(const char (&str)[N])
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            unsigned char c = static_cast<unsigned char>(str[i]);
            c ^= Key1(i);
            c = static_cast<unsigned char>((c + Key2(i)) & 0xFFu);
            c ^= Key3(i);
            c = static_cast<unsigned char>(c + Key4(i));
            c ^= Key5(i);
            data_[i] = static_cast<char>(c);
        }
    }

    std::string decrypt() const
    {
        std::string out;
        if (N <= 1)
            return out;
        out.resize(N - 1);
        for (std::size_t i = 0; i + 1 < N; ++i)
        {
            unsigned char c = static_cast<unsigned char>(data_[i]);
            c ^= Key5(i);
            c = static_cast<unsigned char>(c - Key4(i));
            c ^= Key3(i);
            c = static_cast<unsigned char>((c - Key2(i)) & 0xFFu);
            c ^= Key1(i);
            out[i] = static_cast<char>(c);
        }
        return out;
    }

private:
    static constexpr unsigned char Key1(std::size_t i)
    {
        return static_cast<unsigned char>((Seed * 17u + 0xA5u + i * 13u + N * 7u) & 0xFFu);
    }
    static constexpr unsigned char Key2(std::size_t i)
    {
        return static_cast<unsigned char>((0x3Du ^ (i * 7u) ^ (N & 0xFFu) ^ (Seed >> 8)) & 0xFFu);
    }
    static constexpr unsigned char Key3(std::size_t i)
    {
        return static_cast<unsigned char>((0xC6u + i * 0x1Fu + N * 3u + (Seed & 0xFFu)) & 0xFFu);
    }
    static constexpr unsigned char Key4(std::size_t i)
    {
        return static_cast<unsigned char>((0x59u + i * 11u + ((Seed >> 16) & 0xFFu)) & 0xFFu);
    }
    static constexpr unsigned char Key5(std::size_t i)
    {
        return static_cast<unsigned char>((0xE1u ^ (i * 29u) ^ ((Seed >> 24) & 0xFFu)) & 0xFFu);
    }

    std::array<char, N> data_{};
};

template <std::size_t N, std::uint32_t Seed = 0xC0FFEE01u>
class XorStrW
{
public:
    consteval XorStrW(const wchar_t (&str)[N])
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            auto c = static_cast<std::uint16_t>(str[i]);
            c = static_cast<std::uint16_t>(c ^ Key1(i));
            c = static_cast<std::uint16_t>(c + Key2(i));
            c = static_cast<std::uint16_t>(c ^ Key3(i));
            data_[i] = static_cast<wchar_t>(c);
        }
    }

    std::wstring decrypt() const
    {
        std::wstring out;
        if (N <= 1)
            return out;
        out.resize(N - 1);
        for (std::size_t i = 0; i + 1 < N; ++i)
        {
            auto c = static_cast<std::uint16_t>(data_[i]);
            c = static_cast<std::uint16_t>(c ^ Key3(i));
            c = static_cast<std::uint16_t>(c - Key2(i));
            c = static_cast<std::uint16_t>(c ^ Key1(i));
            out[i] = static_cast<wchar_t>(c);
        }
        return out;
    }

private:
    static constexpr std::uint16_t Key1(std::size_t i)
    {
        return static_cast<std::uint16_t>((Seed * 17u + 0xA55Au + i * 13u + N * 7u) & 0xFFFFu);
    }
    static constexpr std::uint16_t Key2(std::size_t i)
    {
        return static_cast<std::uint16_t>((0x3D7Bu ^ (i * 7u) ^ (N & 0xFFu) ^ (Seed >> 8)) & 0xFFFFu);
    }
    static constexpr std::uint16_t Key3(std::size_t i)
    {
        return static_cast<std::uint16_t>((0xC6E1u + i * 0x1Fu + N * 3u + (Seed & 0xFFu)) & 0xFFFFu);
    }

    std::array<wchar_t, N> data_{};
};

consteval std::uint32_t XsBuildSeed()
{
    std::uint32_t h = 2166136261u;
    for (const char* p = __DATE__; *p; ++p) { h ^= static_cast<std::uint32_t>(*p); h *= 16777619u; }
    h ^= 0x9E3779B9u; h *= 16777619u;
    for (const char* p = __TIME__; *p; ++p) { h ^= static_cast<std::uint32_t>(*p); h *= 16777619u; }
    return h ? h : 0xC0FFEE01u;
}


// Compile-time XOR — safe in CRT / static init. (VL freeze in static ctors crashes packed builds.)
#define XS(str) ([]() -> std::string { \
    constexpr std::uint32_t _xs_seed = (XsBuildSeed() ^ (static_cast<std::uint32_t>(sizeof(str)) * 0x9E3779B9u)); \
    constexpr XorStrA<sizeof(str), _xs_seed> _enc(str); \
    return _enc.decrypt(); \
}())

#define XSW(str) ([]() -> std::wstring { \
    constexpr std::uint32_t _xs_seed = (XsBuildSeed() ^ (static_cast<std::uint32_t>(sizeof(str)) * 0x9E3779B9u)); \
    constexpr XorStrW<sizeof(L##str) / sizeof(wchar_t), _xs_seed> _enc(L##str); \
    return _enc.decrypt(); \
}())

#define XSWL(str) ([]() -> std::wstring { \
    constexpr std::uint32_t _xs_seed = (XsBuildSeed() ^ (static_cast<std::uint32_t>(sizeof(str)) * 0x9E3779B9u)); \
    constexpr XorStrW<sizeof(str) / sizeof(wchar_t), _xs_seed> _enc(str); \
    return _enc.decrypt(); \
}())

#define XS_XOR(str)  XS(str)
#define XSW_XOR(str) XSW(str)

inline void WipeString(std::string& s)
{
    if (!s.empty())
    {
        SecureZeroMemory(s.data(), s.size());
        s.clear();
        s.shrink_to_fit();
    }
}

inline void WipeString(std::wstring& s)
{
    if (!s.empty())
    {
        SecureZeroMemory(s.data(), s.size() * sizeof(wchar_t));
        s.clear();
        s.shrink_to_fit();
    }
}

inline void WipeBytes(void* p, std::size_t n)
{
    if (p && n)
        SecureZeroMemory(p, n);
}
