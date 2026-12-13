#include "AndroidUserDictionary.h"
#include "AndroidLearning.h"
#include "KanaKanjiConverter.h"
#include "CompositionState.h"
#include "RomajiKanaConverter.h"
#include "SumireSettingsStore.h"
#include <fstream>
#include <iostream>

SumireSettingsStore::Settings SumireSettingsStore::Load()
{
    Settings settings;
    settings.zenzEnabled = settings.zenzServiceEnabled = false;
    return settings;
}

int wmain(int argc, wchar_t** argv)
{
    using namespace AndroidUserDictionary;
    namespace fs = std::filesystem;
    if (argc != 4) return 1;
    const fs::path root = argv[1];
    const std::wstring mode = argv[2];
    if (!root.is_absolute() || !fs::exists(root / "fixture") ||
        _wputenv_s(L"LOCALAPPDATA", root.c_str()) ||
        _wputenv_s(L"SUMIRE_MOZC_DICT_DIR", argv[3]) ||
        _wputenv_s(L"SUMIRE_USER_DICTIONARY_PATH", L"") ||
        _wputenv_s(L"SUMIRE_PERSON_NAMES_PATH", L"")) return 2;
    try
    {
        if (RuntimePath() != root / L"SumireIME/android-user-dictionary.tsv") return 3;
        const auto output = root / "user_dictionary_backup.txt";
        if(mode==L"history"){
            auto clip=LoadHistory(Collection::Clipboard);
            if(clip.rows.size()!=2 || clip.rows[0].body!=L"本文\n2行目" || clip.rows[1].png.empty())return 41;
            clip.rows[0].pinned=false;
            SaveHistory(clip);
            auto ai=LoadHistory(Collection::Prompts);
            if(ai.rows.size()!=1 || ai.rows[0].title!=L"要約")return 42;
            ai.rows[0].enabled=false;
            SaveHistory(ai);
            if(SymbolHistory(L"えもじ").size()!=1 || !RememberSymbol(L"えもじ",L"🌸") ||
               SymbolHistory(L"えもじ").front().word!=L"🌸")return 43;
            std::ofstream(root/L"SumireIME/learning.enabled")<<"high";
            AndroidLearning learning(root/L"SumireIME");
            learning.Remember(L"きょう",L"今日",true,L"");
            return 0;
        }
        if (mode == L"templates")
        {
            const auto stats = ImportTemplates(root / L"入力.txt", [](const Summary&) { return Action::UpdateExisting; });
            std::cout << stats.added << " " << stats.updated;
            ExportTemplates(root / L"user_template_backup.txt");
            return 0;
        }
        if (mode == L"match")
        {
            auto matches = MatchTemplates(L"れい");
            if (matches.size() != 8 || !MatchTemplates(L"れ").empty() ||
                matches[0].word != L"  例文\n🌸\t " || matches[1].word != L"例9" || matches[7].word != L"例3") return 5;
            CompositionState state;
            RomajiKanaConverter romaji;
            KanaKanjiConverter converter;
            state.Begin();
            for (auto c : std::wstring(L"rei")) state.InsertRawChar(c, InputMode::Hiragana, romaji);
            if (!state.StartConversion(converter, InputMode::Hiragana, romaji) ||
                state.GetPreedit() != matches.front().word) return 6;
            if (!state.BeginSegmentSelection()) return 13;
            const auto& candidates = state.GetCandidates();
            if (candidates.size() < 8) return 7;
            for (size_t i = 0; i < 8; ++i) if (candidates[i] != matches[i].word) return 8;
            auto store = LoadTemplates();
            auto stale = store;
            store.rows.clear();
            SaveTemplates(store);
            if (!MatchTemplates(L"れい").empty()) return 9;
            try { SaveTemplates(stale); return 11; }
            catch (Error e) { return e == Error::Changed ? 0 : 12; }
        }
        if (mode == L"export")
        {
            std::cout << Export(output);
            return 0;
        }
        if (mode == L"convert")
        {
            KanaKanjiConverter converter;
            KanaKanjiConverter::ConvertOptions options;
            options.useZenz = false;
            for (wchar_t suffix : std::wstring(L"あいうえおかきくけこさし"))
            {
                const auto result = converter.Convert(std::wstring(L"すみれけんしょう") + suffix, options);
                if (result.candidates.empty() || result.candidates[0].surface != std::wstring(L"菫試験") + suffix ||
                    !(result.candidates[0].sourceMask & 4)) return 4;
            }
            return 0;
        }
        const auto result = Import(root / L"入力.txt", [&](const Summary& summary) {
            std::cout << summary.added << " " << summary.identical << " " << summary.conflicts << " ";
            if (mode == L"changed") std::ofstream(RuntimePath(), std::ios::app) << "# modified\n";
            if (mode == L"update") return Action::UpdateExisting;
            if (mode == L"keep" || mode == L"changed") return Action::KeepExisting;
            return Action::Cancel;
        });
        std::cout << result.added << " " << result.updated;
        return 0;
    }
    catch (Error error)
    {
        std::cerr << "dictionary error " << static_cast<int>(error);
        return 10;
    }
}
