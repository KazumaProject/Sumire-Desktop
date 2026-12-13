#pragma once

#include <string_view>

namespace JisKana
{
inline wchar_t FromScanCode(unsigned scan, bool shift)
{
    if (shift)
    {
        switch (scan)
        {
        case 0x04: return L'ぁ';
        case 0x05: return L'ぅ';
        case 0x06: return L'ぇ';
        case 0x07: return L'ぉ';
        case 0x08: return L'ゃ';
        case 0x09: return L'ゅ';
        case 0x0a: return L'ょ';
        case 0x0b: return L'を';
        case 0x12: return L'ぃ';
        case 0x1b: return L'「';
        case 0x2b: return L'」';
        case 0x2c: return L'っ';
        case 0x33: return L'、';
        case 0x34: return L'。';
        case 0x35: return L'・';
        }
    }

    if (scan >= 0x02 && scan <= 0x0d) return L"ぬふあうえおやゆよわほへ"[scan - 0x02];
    if (scan >= 0x10 && scan <= 0x1b) return L"たていすかんなにらせ゛゜"[scan - 0x10];
    if (scan >= 0x1e && scan <= 0x28) return L"ちとしはきくまのりれけ"[scan - 0x1e];
    if (scan >= 0x2c && scan <= 0x35) return L"つさそひこみもねるめ"[scan - 0x2c];
    if (scan == 0x2b) return L'む';
    if (scan == 0x73) return L'ろ';
    if (scan == 0x7d) return L'ー';
    return 0;
}

inline wchar_t Combine(wchar_t previous, wchar_t mark)
{
    constexpr std::wstring_view clear = L"うかきくけこさしすせそたちつてとはひふへほぱぴぷぺぽ";
    constexpr std::wstring_view voiced = L"ゔがぎぐげござじずぜぞだぢづでどばびぶべぼばびぶべぼ";
    constexpr std::wstring_view h = L"はひふへほばびぶべぼ";
    constexpr std::wstring_view p = L"ぱぴぷぺぽぱぴぷぺぽ";
    if (mark == L'゛')
    {
        auto pos = clear.find(previous);
        if (pos != clear.npos) return voiced[pos];
    }
    if (mark == L'゜')
    {
        auto pos = h.find(previous);
        if (pos != h.npos) return p[pos];
    }
    return 0;
}
}
