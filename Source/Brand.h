#pragma once

#ifndef NORI_PRODUCT
#define NORI_PRODUCT 0
#endif

// Build-time brand. The loader downloads all three DLLs and injects the one that is chosen.
namespace brand
{
#if NORI_PRODUCT == 1
    inline constexpr const char* name = "GameSense";
    inline constexpr const char* title = "GAMESENSE";
    inline constexpr const char* folder = "GameSense";
    inline constexpr const wchar_t* folderW = L"GameSense";
    inline constexpr unsigned bar = 0xFF8EBB72u; // IM_COL32(114, 187, 142) green
#elif NORI_PRODUCT == 2
    inline constexpr const char* name = "Neverlose";
    inline constexpr const char* title = "NEVERLOSE";
    inline constexpr const char* folder = "Neverlose";
    inline constexpr const wchar_t* folderW = L"Neverlose";
    inline constexpr unsigned bar = 0xFFFF80A8u; // IM_COL32(168, 128, 255) purple
#else
    inline constexpr const char* name = "Nori";
    inline constexpr const char* title = "NORI";
    inline constexpr const char* folder = "Nori";
    inline constexpr const wchar_t* folderW = L"Nori";
    inline constexpr unsigned bar = 0xFFD6D6D6u; // grey(214)
#endif
}
