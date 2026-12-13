#include "JisKana.h"
#include <cassert>
#include <string>

int main()
{
    using namespace JisKana;
    std::wstring keys;
    for (unsigned scan = 1; scan < 128; ++scan)
        if (auto ch = FromScanCode(scan, false)) keys += ch;
    assert(keys == L"ぬふあうえおやゆよわほへたていすかんなにらせ゛゜ちとしはきくまのりれけむつさそひこみもねるめろー");
    assert(FromScanCode(0x14, false) == L'か');
    assert(FromScanCode(0x33, false) == L'ね');
    assert(FromScanCode(0x30, false) == L'こ');
    assert(FromScanCode(0x2c, true) == L'っ');
    assert(FromScanCode(0x08, true) == L'ゃ');
    assert(FromScanCode(0x0b, true) == L'を');
    assert(FromScanCode(0x33, true) == L'、');
    assert(FromScanCode(0x34, true) == L'。');
    assert(FromScanCode(0x39, false) == 0);
    assert(FromScanCode(0x1c, false) == 0);
    assert(Combine(L'し', L'゛') == L'じ');
    assert(Combine(L'は', L'゜') == L'ぱ');
    assert(Combine(L'ば', L'゜') == L'ぱ');
    assert(Combine(L'ぱ', L'゛') == L'ば');
    assert(Combine(L'う', L'゛') == L'ゔ');
    assert(!Combine(L'あ', L'゜'));
    assert(!Combine(L'a', L'゛'));
}
