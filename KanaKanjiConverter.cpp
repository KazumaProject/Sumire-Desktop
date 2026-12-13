#include "AndroidDateCandidates.h"
#include "AndroidNumeralCandidates.h"
#include "AndroidNumberReading.h"
#include "KanaKanjiConverter.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <filesystem>
#include <cstdlib>
#include <future>
#include <set>
#include <map>
#include <exception>
#include <fstream>
#include <cmath>
#include <utility>
#include <vector>

#include "BuiltInSystemLexicon.h"
#include "ILexicon.h"
#include "LexiconRegistry.h"
#include "MozcSystemLexicon.h"
#include "PersonNameLexicon.h"
#include "SumireSettingsStore.h"
#include "ZenzClient.h"
#include "AndroidEngine.h"
#include "AndroidUtility.h"
#include "AndroidLearning.h"
#include "AndroidAi.h"
#include "AndroidNgWords.h"
#include "AndroidExtras.h"
#include "AndroidDakutenRescue.h"
#include "AndroidLayer2Merge.h"
#include "AndroidLayer2.h"
#include "AndroidJointPool.h"
#include "AndroidSavedOrder.h"
#include "AndroidTailPrediction.h"

namespace
{
void AppendUnique(std::vector<std::wstring>* candidates, const std::wstring& candidate)
{
    if (candidate.empty())
    {
        return;
    }

    for (const std::wstring& existing : *candidates)
    {
        if (existing == candidate)
        {
            return;
        }
    }

    candidates->push_back(candidate);
}

struct PathStep
{
    size_t start = 0;
    LexiconEntry entry;
    struct Hypothesis
    {
        int totalCost = 0;
        int prevEnd = -1;
        int prevIndex = -1;
        int prevRank = -1;
    };
    std::vector<Hypothesis> hypotheses;
};

struct TerminalHypothesis
{
    int totalCost = 0;
    int nodeIndex = -1;
    int rank = -1;
};

constexpr size_t kMaxConversionCandidates = 4;

LexiconEntry MakeUnknownEntry(const std::wstring& reading, size_t start)
{
    LexiconEntry entry;
    entry.reading = reading.substr(start, 1);
    entry.surface = entry.reading;
    entry.wordCost = 10000;
    entry.dictionaryKind = DictionaryKind::System;
    return entry;
}

std::vector<std::wstring> BuildAlternatives(
    const LexiconRegistry& lexicons,
    const std::wstring& reading,
    const std::wstring& bestSurface)
{
    std::vector<std::wstring> alternatives;
    std::vector<LexiconEntry> entries;
    lexicons.LookupExact(reading, &entries);

    AppendUnique(&alternatives, bestSurface);

    for (const LexiconEntry& entry : entries)
    {
        AppendUnique(&alternatives, entry.surface);
    }

    AppendUnique(&alternatives, reading);
    return alternatives;
}

bool ShouldCancel(const std::function<bool()>& shouldCancel)
{
    return static_cast<bool>(shouldCancel) && shouldCancel();
}

bool LoadConnectionMatrix(
    const std::filesystem::path& path,
    std::vector<std::int16_t>* values,
    int* dimension)
{
    if (values == nullptr || dimension == nullptr)
    {
        return false;
    }

    values->clear();
    *dimension = 0;

    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        return false;
    }

    input.seekg(0, std::ios::end);
    const std::streamoff byteCount = input.tellg();
    input.seekg(0, std::ios::beg);
    if (byteCount <= 0 || byteCount > 128LL * 1024 * 1024 || (byteCount % 2) != 0)
    {
        return false;
    }

    const size_t shortCount = static_cast<size_t>(byteCount / 2);
    const int dim = static_cast<int>(std::sqrt(static_cast<double>(shortCount)) + 0.5);
    if (dim <= 0 || static_cast<size_t>(dim) * static_cast<size_t>(dim) != shortCount)
    {
        return false;
    }

    values->resize(shortCount);
    for (size_t index = 0; index < shortCount; ++index)
    {
        unsigned char bytes[2] = {};
        input.read(reinterpret_cast<char*>(bytes), 2);
        if (!input)
        {
            values->clear();
            *dimension = 0;
            return false;
        }

        const std::uint16_t raw = static_cast<std::uint16_t>((static_cast<std::uint16_t>(bytes[0]) << 8) | bytes[1]);
        (*values)[index] = static_cast<std::int16_t>(raw);
    }

    *dimension = dim;
    return true;
}

int GetConnectionCost(
    const std::vector<std::int16_t>& matrix,
    int dimension,
    int leftId,
    int rightId)
{
    if (dimension <= 0 || matrix.empty())
    {
        return 0;
    }

    if (leftId < 0 || rightId < 0 || leftId >= dimension || rightId >= dimension)
    {
        return 0;
    }

    const size_t offset=static_cast<size_t>(leftId)*static_cast<size_t>(dimension)+static_cast<size_t>(rightId);
    return offset<matrix.size()?matrix[offset]:0;
}

bool IsRawReadingCandidate(const LexiconEntry& entry)
{
    return entry.surface == entry.reading && entry.reading.size() > 1;
}

bool IsParticleReading(const std::wstring& reading)
{
    return reading == L"\u306f" ||
        reading == L"\u304c" ||
        reading == L"\u3092" ||
        reading == L"\u306b" ||
        reading == L"\u3067" ||
        reading == L"\u3068" ||
        reading == L"\u3078" ||
        reading == L"\u3082" ||
        reading == L"\u3084" ||
        reading == L"\u306e" ||
        reading == L"\u304b";
}

bool StartsWithParticleReading(const std::wstring& reading)
{
    if (reading.size() <= 1)
    {
        return false;
    }

    const std::wstring head(1, reading[0]);
    return IsParticleReading(head);
}

bool IsKatakanaFallbackCandidate(const LexiconEntry& entry)
{
    if (entry.reading.empty() || entry.surface.size() != entry.reading.size())
    {
        return false;
    }

    for (size_t index = 0; index < entry.reading.size(); ++index)
    {
        const wchar_t hira = entry.reading[index];
        const wchar_t kata = entry.surface[index];
        if ((hira >= 0x3041 && hira <= 0x3096) || (hira >= 0x309D && hira <= 0x309F))
        {
            if (kata != static_cast<wchar_t>(hira + 0x60))
            {
                return false;
            }
        }
        else if (kata != hira)
        {
            return false;
        }
    }

    return true;
}

int GetAdjustedWordCost(const LexiconEntry& entry)
{
    int cost = std::clamp(entry.wordCost, -32768, 32767);
    if (IsRawReadingCandidate(entry))
    {
        cost += 2500;
    }

    if (IsKatakanaFallbackCandidate(entry))
    {
        cost += 1500;
    }

    if (IsParticleReading(entry.reading) && entry.surface != entry.reading)
    {
        cost += 2500;
    }

    if (entry.dictionaryKind == DictionaryKind::PersonName && StartsWithParticleReading(entry.reading))
    {
        cost += 4500;
    }

    return cost;
}

std::wstring ReadEnvVar(const wchar_t* name)
{
    size_t required = 0;
    _wgetenv_s(&required, nullptr, 0, name);
    if (required == 0)
    {
        return L"";
    }

    std::wstring value(required, L'\0');
    _wgetenv_s(&required, &value[0], value.size(), name);
    if (!value.empty() && value.back() == L'\0')
    {
        value.pop_back();
    }

    return value;
}

std::filesystem::path GetModuleDirectory()
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&GetModuleDirectory),
        &module))
    {
        return std::filesystem::current_path();
    }

    std::wstring path(MAX_PATH, L'\0');
    DWORD length = 0;
    for (;;)
    {
        length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0)
        {
            return std::filesystem::current_path();
        }

        if (length < path.size() - 1)
        {
            path.resize(length);
            break;
        }

        path.resize(path.size() * 2);
    }

    return std::filesystem::path(path).parent_path();
}

std::filesystem::path NormalizePath(const std::filesystem::path& path)
{
    std::error_code ec;
    const std::filesystem::path normalized = std::filesystem::weakly_canonical(path, ec);
    if (ec)
    {
        return path.lexically_normal();
    }

    return normalized;
}

void AppendDirectoryVariants(std::vector<std::filesystem::path>* out, const std::filesystem::path& base)
{
    if (base.empty())
    {
        return;
    }

    std::filesystem::path current = base;
    for (int depth = 0; depth < 5; ++depth)
    {
        out->push_back(current / L"dictionaries" / L"mozc");
        out->push_back(current / L"mozc");
        out->push_back(current / L"mozc_fetch");

        if (!current.has_parent_path())
        {
            break;
        }

        const std::filesystem::path parent = current.parent_path();
        if (parent == current)
        {
            break;
        }

        current = parent;
    }
}

std::vector<std::filesystem::path> GetMozcDictionaryDirectories()
{
    std::vector<std::filesystem::path> candidates;

    const std::wstring envDir = ReadEnvVar(L"SUMIRE_MOZC_DICT_DIR");
    if (!envDir.empty())
    {
        candidates.push_back(std::filesystem::path(envDir));
    }

    AppendDirectoryVariants(&candidates, GetModuleDirectory());
    AppendDirectoryVariants(&candidates, std::filesystem::current_path());

    std::vector<std::filesystem::path> unique;
    std::set<std::filesystem::path> seen;
    for (const std::filesystem::path& candidate : candidates)
    {
        if (candidate.empty())
        {
            continue;
        }

        if (seen.insert(NormalizePath(candidate)).second)
        {
            unique.push_back(candidate);
        }
    }

    return unique;
}

std::vector<std::filesystem::path> GetUserDictionaryFiles()
{
    std::vector<std::filesystem::path> candidates;

    const SumireSettingsStore::Settings settings = SumireSettingsStore::Load();
    for (const auto& profile : settings.userDictionaryProfiles)
    {
        if (!profile.enabled || profile.builtPath.empty())
        {
            continue;
        }

        candidates.push_back(std::filesystem::path(profile.builtPath));
    }

    const auto localImport = ReadEnvVar(L"LOCALAPPDATA");
    if (!localImport.empty()) {
        candidates.push_back(std::filesystem::path(localImport) / L"SumireIME" / L"android-user-dictionary.tsv");
        candidates.push_back(std::filesystem::path(localImport) / L"SumireIME" / L"android-system-user-dictionary.tsv");
    }

    std::wstring envFile = ReadEnvVar(L"SUMIRE_USER_DICTIONARY_PATH");
    if (envFile.empty())
    {
        envFile = ReadEnvVar(L"SUMIRE_PERSON_NAMES_PATH");
    }
    if (!envFile.empty())
    {
        candidates.push_back(std::filesystem::path(envFile));
    }

    std::vector<std::filesystem::path> unique;
    std::set<std::filesystem::path> seen;
    for (const std::filesystem::path& candidate : candidates)
    {
        if (candidate.empty())
        {
            continue;
        }

        std::error_code existsError;
        if (!std::filesystem::exists(candidate, existsError) || existsError)
        {
            continue;
        }

        if (seen.insert(NormalizePath(candidate)).second)
        {
            unique.push_back(candidate);
        }
    }

    return unique;
}

std::shared_ptr<UserDictionaryLexicon> LoadUserDictionaryAsync(const std::filesystem::path& path)
{
    try
    {
        std::shared_ptr<UserDictionaryLexicon> lexicon = std::make_shared<UserDictionaryLexicon>(path);
        return lexicon->IsLoaded() ? lexicon : std::shared_ptr<UserDictionaryLexicon>();
    }
    catch (...)
    {
        return std::shared_ptr<UserDictionaryLexicon>();
    }
}

std::shared_ptr<ZenzClient> BuildZenzClient(const SumireSettingsStore::Settings& settings)
{
    ZenzClient::Config config;
    config.enabled = settings.zenzEnabled;
    config.modelPreset = settings.zenzModelPreset;
    config.modelPath = settings.zenzModelPath;
    config.modelRepo = settings.zenzModelRepo;
    return std::make_shared<ZenzClient>(std::move(config));
}

ConversionCandidate BuildSyntheticZenzCandidate(
    const std::wstring& reading,
    const std::wstring& surface,
    const ConversionResult& baseResult)
{
    ConversionCandidate candidate;
    candidate.reading = reading;
    candidate.surface = surface;
    candidate.totalCost = baseResult.candidates.empty() ? 0 : baseResult.candidates.front().totalCost - 1;

    BunsetsuConversion bunsetsu;
    bunsetsu.start = 0;
    bunsetsu.length = static_cast<int>(reading.size());
    bunsetsu.reading = reading;
    bunsetsu.surface = surface;
    AppendUnique(&bunsetsu.alternatives, surface);
    if (!baseResult.candidates.empty())
    {
        AppendUnique(&bunsetsu.alternatives, baseResult.candidates.front().surface);
    }
    AppendUnique(&bunsetsu.alternatives, reading);
    candidate.bunsetsu.push_back(std::move(bunsetsu));
    return candidate;
}

ConversionResult BuildZenzOnlyResult(
    const std::wstring& reading,
    const std::wstring& generated)
{
    ConversionResult result;
    if (generated.empty())
    {
        return result;
    }

    result.candidates.push_back(BuildSyntheticZenzCandidate(reading, generated, result));
    return result;
}

void FuseZenzCandidate(
    const std::wstring& reading,
    const std::wstring& generated,
    ConversionResult* result)
{
    if (result == nullptr || generated.empty())
    {
        return;
    }

    for (size_t index = 0; index < result->candidates.size(); ++index)
    {
        if (result->candidates[index].surface == generated)
        {
            if (index != 0)
            {
                ConversionCandidate candidate = std::move(result->candidates[index]);
                result->candidates.erase(result->candidates.begin() + index);
                result->candidates.insert(result->candidates.begin(), std::move(candidate));
            }
            return;
        }
    }

    result->candidates.insert(
        result->candidates.begin(),
        BuildSyntheticZenzCandidate(reading, generated, *result));
    if (result->candidates.size() > kMaxConversionCandidates)
    {
        result->candidates.resize(kMaxConversionCandidates);
    }
}

ConversionCandidate BuildConversionCandidateFromTerminal(
    const LexiconRegistry& lexicons,
    const std::wstring& reading,
    const std::vector<std::vector<PathStep>>& lattice,
    size_t end,
    int nodeIndex,
    int rank,
    int totalCost)
{
    ConversionCandidate candidate;
    candidate.reading = reading;
    candidate.totalCost = totalCost;

    std::vector<BunsetsuConversion> bunsetsuReversed;
    while (end > 0 && nodeIndex >= 0 && rank >= 0)
    {
        const PathStep& step = lattice[end][static_cast<size_t>(nodeIndex)];
        const PathStep::Hypothesis& hypothesis = step.hypotheses[static_cast<size_t>(rank)];

        BunsetsuConversion bunsetsu;
        bunsetsu.start = static_cast<int>(step.start);
        bunsetsu.length = static_cast<int>(end - step.start);
        bunsetsu.reading = step.entry.reading;
        bunsetsu.surface = step.entry.surface;
        bunsetsu.alternatives = BuildAlternatives(lexicons, bunsetsu.reading, bunsetsu.surface);
        bunsetsuReversed.push_back(std::move(bunsetsu));

        end = static_cast<size_t>(hypothesis.prevEnd >= 0 ? hypothesis.prevEnd : 0);
        nodeIndex = hypothesis.prevIndex;
        rank = hypothesis.prevRank;
    }

    for (std::vector<BunsetsuConversion>::reverse_iterator it = bunsetsuReversed.rbegin();
        it != bunsetsuReversed.rend();
        ++it)
    {
        candidate.surface += it->surface;
        candidate.bunsetsu.push_back(*it);
    }

    return candidate;
}

ConversionCandidate BuildConversionCandidateFromTerminal(
    const LexiconRegistry& lexicons,
    const std::wstring& reading,
    const std::vector<std::vector<PathStep>>& lattice,
    size_t end,
    int nodeIndex,
    int rank,
    int totalCost,
    const std::function<bool()>& shouldCancel)
{
    if (ShouldCancel(shouldCancel))
    {
        return ConversionCandidate();
    }

    ConversionCandidate candidate = BuildConversionCandidateFromTerminal(
        lexicons,
        reading,
        lattice,
        end,
        nodeIndex,
        rank,
        totalCost);
    if (ShouldCancel(shouldCancel))
    {
        return ConversionCandidate();
    }

    return candidate;
}

std::wstring BuildCandidateSignature(const ConversionCandidate& candidate)
{
    std::wstring signature;
    for (const BunsetsuConversion& bunsetsu : candidate.bunsetsu)
    {
        signature += std::to_wstring(bunsetsu.start);
        signature += L":";
        signature += std::to_wstring(bunsetsu.length);
        signature += L":";
        signature += bunsetsu.surface;
        signature += L"\x1F";
    }
    return signature;
}
}

namespace { std::vector<AndroidNgRule> GetDesktopNgRules(); }

KanaKanjiConverter::KanaKanjiConverter()
    : _lexicons(std::make_shared<LexiconRegistry>())
{
    const SumireSettingsStore::Settings settings = SumireSettingsStore::Load();
    _zenzClient = BuildZenzClient(settings);

    for (const std::filesystem::path& directory : GetMozcDictionaryDirectories())
    {
        std::shared_ptr<MozcSystemLexicon> mozcLexicon;
        try { mozcLexicon = std::make_shared<MozcSystemLexicon>(directory); }
        catch (const std::exception&) { continue; } // Damaged system dictionary: try the next directory / built-in lexicon.
        if (mozcLexicon->IsLoaded())
        {
            AddLexicon(mozcLexicon);
            LoadConnectionMatrix(directory / L"connection_single_column.bin", &_connectionMatrix, &_connectionDimension);
            _androidRuntime = directory.parent_path() / L"android-runtime";
            _extras = std::make_shared<AndroidExtras>(directory.parent_path());
            auto androidEngine = std::make_shared<AndroidEngine>();
            const auto importedRulesRoot = ReadEnvVar(L"LOCALAPPDATA");
            const auto importedRules = importedRulesRoot.empty() ? std::filesystem::path{} : std::filesystem::path(importedRulesRoot) / L"SumireIME" / L"android-ngram-rules.tsv";
            if (androidEngine->Load(directory, _connectionMatrix, _connectionDimension, importedRules)) _androidEngine = std::move(androidEngine);
            // Android categories are opt-in, as in the upstream Android settings.
            // Read only IDs found in the bundled tree, never arbitrary paths from the config.
            const auto root = directory.parent_path() / L"android-categories";
            const auto local = ReadEnvVar(L"LOCALAPPDATA");
            if (!local.empty())
            {
                std::ifstream enabled(std::filesystem::path(local) / L"SumireIME" / L"enabled-categories.txt");
                std::string id;
                std::set<std::string> loadedIds;
                while (std::getline(enabled, id))
                {
                    if (!id.empty() && id.back() == '\r') id.pop_back();
                    if (id.empty() || id[0] == '#') continue;
                    if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_/") != std::string::npos) continue;
                    const auto category = root / std::filesystem::path(id);
                    // Reject rooted paths; only known dictionary directories are accepted.
                    if (id.front() == '/' || id.back() == '/' || id.find("//") != std::string::npos ||
                        !loadedIds.insert(id).second || !std::filesystem::exists(category / L"yomi_termid.louds")) continue;
                    try
                    {
                        auto lexicon = std::make_shared<MozcSystemLexicon>(category, DictionaryKind::Classified);
                        if (lexicon->IsLoaded()) AddLexicon(lexicon);
                    }
                    catch (const std::exception&) { /* Keep the core IME usable if an optional category is damaged. */ }
                }
            }
            break;
        }
    }

    std::vector<std::future<std::shared_ptr<UserDictionaryLexicon>>> userDictionaryFutures;
    for (const std::filesystem::path& path : GetUserDictionaryFiles())
    {
        userDictionaryFutures.push_back(std::async(std::launch::async, [path]()
        {
            return LoadUserDictionaryAsync(path);
        }));
    }

    for (std::future<std::shared_ptr<UserDictionaryLexicon>>& future : userDictionaryFutures)
    {
        std::shared_ptr<UserDictionaryLexicon> userLexicon = future.get();
        if (userLexicon)
        {
            AddLexicon(userLexicon);
        }
    }

    AddLexicon(std::make_shared<BuiltInSystemLexicon>());
    const auto local = ReadEnvVar(L"LOCALAPPDATA");
    if(!local.empty()) { _learning=std::make_shared<AndroidLearning>(std::filesystem::path(local)/L"SumireIME"); AddLexicon(_learning); }
}

void KanaKanjiConverter::AddLexicon(const std::shared_ptr<ILexicon>& lexicon)
{
    _lexicons->AddLexicon(lexicon);
}

ConversionResult KanaKanjiConverter::Convert(const std::wstring& reading) const
{
    return Convert(reading, std::function<bool()>(), ConvertOptions());
}

ConversionResult KanaKanjiConverter::Convert(const std::wstring& reading, const ConvertOptions& options) const
{
    return Convert(reading, std::function<bool()>(), options);
}

ConversionResult KanaKanjiConverter::Convert(
    const std::wstring& reading,
    const std::function<bool()>& shouldCancel) const
{
    return Convert(reading, shouldCancel, ConvertOptions());
}

ConversionResult KanaKanjiConverter::Convert(
    const std::wstring& reading,
    const std::function<bool()>& shouldCancel,
    const ConvertOptions& options) const
{
    ConversionResult result;
    if (reading.empty())
    {
        return result;
    }

    // The legacy lattice is quadratic in dense dictionaries. Preserve input as a raw
    // candidate rather than build an unbounded graph for unusually long compositions.
    if(reading.size()>512){if(options.zenzOnly||ShouldCancel(shouldCancel))return result;return BuildZenzOnlyResult(reading,reading);}
    const bool zenzEnabled = options.useZenz && _zenzClient != nullptr && _zenzClient->IsEnabled();

    if (options.zenzOnly)
    {
        if (!zenzEnabled)
        {
            return result;
        }

        const DWORD timeoutMs = static_cast<bool>(shouldCancel) ? 800u : 1200u;
        auto generated=BuildZenzOnlyResult(reading,_zenzClient->Generate(reading,options.leftContext,timeoutMs,shouldCancel,options.rightContext));
        FilterAndroidCandidates(GetDesktopNgRules(),reading,generated,false);
        return generated;
    }

    if (_androidEngine && reading.size() <= 128 && (std::all_of(reading.begin(), reading.end(), [](wchar_t c){ return c >= 0x3041 && c <= 0x30ff; }) || android_layer2::eligibleInput(reading)))
    {
        ConversionResult native;
        try { native = _androidEngine->Convert(reading, *_lexicons, shouldCancel); } catch (const std::exception&) {}
        if (ShouldCancel(shouldCancel)) return {};
        if (!native.candidates.empty() && !native.candidates.front().bunsetsu.empty())
        {
            if (_learning) { _learning->RerankContext(reading,options.leftContext,native.candidates,false); _learning->Promote(reading,options.leftContext,native); android_layer2::updateBoundaries(native); }
            auto& tail = native.candidates.front().bunsetsu.back();
            std::vector<LexiconEntry> predictions; _lexicons->LookupPrediction(tail.reading, &predictions);
            for (const auto& p : predictions) AppendUnique(&tail.alternatives, p.surface);
            if(zenzEnabled&&!ShouldCancel(shouldCancel)) FuseZenzCandidate(reading,_zenzClient->Generate(reading,options.leftContext,1200u,shouldCancel,options.rightContext),&native);
            android_numeral::append(native,reading);
            android_number::append(native,reading);
            FilterBlocked(reading,native);
            return native;
        }
    }
    const int kInf = std::numeric_limits<int>::max() / 8;
    const size_t length = reading.size();

    std::vector<LexiconEntry> entries;
    std::vector<std::vector<PathStep>> lattice(length + 1);

    for (size_t start = 0; start < length; ++start)
    {
        if (ShouldCancel(shouldCancel))
        {
            return ConversionResult();
        }

        entries.clear();
        _lexicons->LookupPrefix(reading, start, &entries);
        if (entries.empty())
        {
            entries.push_back(MakeUnknownEntry(reading, start));
        }

        for (const LexiconEntry& entry : entries)
        {
            const size_t entryLength = entry.reading.size();
            if (entryLength == 0 || entryLength > length - start || entry.surface.empty() || reading.compare(start,entryLength,entry.reading)!=0)
            {
                continue;
            }

            const size_t end = start + entryLength;
            PathStep node;
            node.start = start;
            node.entry = entry;
            auto& bucket=lattice[end];
            if(bucket.size()<256)bucket.push_back(std::move(node));
            else {auto worst=std::max_element(bucket.begin(),bucket.end(),[](const auto& a,const auto& b){return GetAdjustedWordCost(a.entry)<GetAdjustedWordCost(b.entry);});if(GetAdjustedWordCost(node.entry)<GetAdjustedWordCost(worst->entry))*worst=std::move(node);}
        }
    }

    for (size_t end = 1; end <= length; ++end)
    {
        if (ShouldCancel(shouldCancel))
        {
            return ConversionResult();
        }

        std::vector<PathStep>& nodes = lattice[end];
        for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex)
        {
            if (ShouldCancel(shouldCancel))
            {
                return ConversionResult();
            }

            PathStep& node = nodes[nodeIndex];
            const int wordCost = GetAdjustedWordCost(node.entry);
            std::vector<PathStep::Hypothesis> hypotheses;

            if (node.start == 0)
            {
                PathStep::Hypothesis hypothesis;
                hypothesis.totalCost = wordCost + GetConnectionCost(_connectionMatrix, _connectionDimension, 0, node.entry.leftId);
                hypotheses.push_back(hypothesis);
                node.hypotheses = std::move(hypotheses);
                continue;
            }

            const std::vector<PathStep>& previousNodes = lattice[node.start];
            for (size_t prevIndex = 0; prevIndex < previousNodes.size(); ++prevIndex)
            {
                const PathStep& previous = previousNodes[prevIndex];
                for (size_t prevRank = 0; prevRank < previous.hypotheses.size(); ++prevRank)
                {
                    const PathStep::Hypothesis& previousHypothesis = previous.hypotheses[prevRank];
                    if (previousHypothesis.totalCost >= kInf)
                    {
                        continue;
                    }

                    PathStep::Hypothesis hypothesis;
                    hypothesis.totalCost =
                        previousHypothesis.totalCost +
                        GetConnectionCost(_connectionMatrix, _connectionDimension, previous.entry.rightId, node.entry.leftId) +
                        wordCost;
                    hypothesis.prevEnd = static_cast<int>(node.start);
                    hypothesis.prevIndex = static_cast<int>(prevIndex);
                    hypothesis.prevRank = static_cast<int>(prevRank);
                    hypotheses.push_back(hypothesis);
                }
            }

            std::sort(
                hypotheses.begin(),
                hypotheses.end(),
                [](const PathStep::Hypothesis& lhs, const PathStep::Hypothesis& rhs)
                {
                    return lhs.totalCost < rhs.totalCost;
                });
            if (hypotheses.size() > kMaxConversionCandidates)
            {
                hypotheses.resize(kMaxConversionCandidates);
            }
            node.hypotheses = std::move(hypotheses);
        }
    }

    std::vector<TerminalHypothesis> terminals;
    for (size_t nodeIndex = 0; nodeIndex < lattice[length].size(); ++nodeIndex)
    {
        if (ShouldCancel(shouldCancel))
        {
            return ConversionResult();
        }

        const PathStep& node = lattice[length][nodeIndex];
        for (size_t rank = 0; rank < node.hypotheses.size(); ++rank)
        {
            const PathStep::Hypothesis& hypothesis = node.hypotheses[rank];
            if (hypothesis.totalCost >= kInf)
            {
                continue;
            }

            TerminalHypothesis terminal;
            terminal.totalCost =
                hypothesis.totalCost +
                GetConnectionCost(_connectionMatrix, _connectionDimension, node.entry.rightId, 0);
            terminal.nodeIndex = static_cast<int>(nodeIndex);
            terminal.rank = static_cast<int>(rank);
            terminals.push_back(terminal);
        }
    }

    if (terminals.empty())
    {
        return BuildZenzOnlyResult(reading,reading);
    }

    std::sort(
        terminals.begin(),
        terminals.end(),
        [](const TerminalHypothesis& lhs, const TerminalHypothesis& rhs)
        {
            return lhs.totalCost < rhs.totalCost;
        });

    std::vector<std::wstring> signatures;
    for (const TerminalHypothesis& terminal : terminals)
    {
        if (ShouldCancel(shouldCancel))
        {
            return ConversionResult();
        }

        ConversionCandidate candidate = BuildConversionCandidateFromTerminal(
            *_lexicons,
            reading,
            lattice,
            length,
            terminal.nodeIndex,
            terminal.rank,
            terminal.totalCost,
            shouldCancel);
        if (candidate.surface.empty() && candidate.bunsetsu.empty())
        {
            return ConversionResult();
        }
        const std::wstring signature = BuildCandidateSignature(candidate);
        bool duplicate = false;
        for (const std::wstring& existing : signatures)
        {
            if (existing == signature)
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
        {
            continue;
        }

        signatures.push_back(signature);
        result.candidates.push_back(std::move(candidate));
        if (result.candidates.size() >= kMaxConversionCandidates)
        {
            break;
        }
    }

    if (result.candidates.empty())
    {
        return result;
    }

    if (_learning) { _learning->RerankContext(reading,options.leftContext,result.candidates,false); _learning->Promote(reading,options.leftContext,result); }
    // Offer prefix completions only as selectable alternatives, never as the live top result.
    // Restrict to the final segment to avoid expanding already-converted text.
    if (!result.candidates[0].bunsetsu.empty() && !ShouldCancel(shouldCancel))
    {
        auto& last = result.candidates[0].bunsetsu.back();
        std::vector<LexiconEntry> predictions;
        _lexicons->LookupPrediction(last.reading, &predictions);
        for (const auto& prediction : predictions) AppendUnique(&last.alternatives, prediction.surface);
    }
    if(zenzEnabled&&!ShouldCancel(shouldCancel)) FuseZenzCandidate(reading,_zenzClient->Generate(reading,options.leftContext,1200u,shouldCancel,options.rightContext),&result);
    android_numeral::append(result,reading);
    android_number::append(result,reading);
    FilterBlocked(reading,result);
    if(result.candidates.empty()) return result;
    result.bestBoundaries.clear();
    const ConversionCandidate& bestCandidate = result.candidates[0];
    for (size_t index = 0; index < bestCandidate.bunsetsu.size(); ++index)
    {
        if (ShouldCancel(shouldCancel))
        {
            return ConversionResult();
        }

        const BunsetsuConversion& bunsetsu = bestCandidate.bunsetsu[index];
        const int boundary = bunsetsu.start + bunsetsu.length;
        if (index + 1 < bestCandidate.bunsetsu.size())
        {
            result.bestBoundaries.push_back(boundary);
        }
    }

    return result;
}

void KanaKanjiConverter::RememberCommit(const std::wstring& reading,const std::wstring& surface,bool explicitChoice,const std::wstring& leftContext,int baseCost,bool phrase,int pathLeft,int pathRight,const std::vector<LearningSegment>& segments)
{
    if (!_learning) return;
    int left=-1,right=-1;
    if(pathLeft>=0&&pathRight>=0&&pathLeft<_connectionDimension&&pathRight<_connectionDimension){left=pathLeft;right=pathRight;}
    // Only reuse a dictionary connection pair for an exact committed surface/reading.
    // If no native path metadata exists, only a single exact dictionary word can supply IDs.
    if(left<0&&!phrase&&_learning->Enabled()&&_lexicons&&_connectionDimension>0){std::vector<LexiconEntry> entries;_lexicons->LookupExact(reading,&entries);
        for(const auto& e:entries){if(e.dictionaryKind==DictionaryKind::Learned||e.surface!=surface||e.leftId<0||e.rightId<0||e.leftId>=_connectionDimension||e.rightId>=_connectionDimension)continue;left=e.leftId;right=e.rightId;break;}}
    _learning->Remember(reading,surface,explicitChoice,leftContext,baseCost,phrase,left,right,segments);
}

bool KanaKanjiConverter::TrackingCommit() const {return _learning&&_learning->TrackingCommit();}
void KanaKanjiConverter::ObserveEdit(const std::wstring& context){if(_learning)_learning->ObserveEdit(context);}
void KanaKanjiConverter::ResetLearningContext(){if(_learning)_learning->ResetContext();}

void KanaKanjiConverter::ClearSessionCache() const { if(_androidEngine)_androidEngine->ClearSessionCache(); }

void KanaKanjiConverter::MergeLayer2Candidates(const std::wstring& reading,ConversionResult& result,bool allowAi) const
{
    if(!_androidEngine||!_lexicons||!android_layer2::eligibleInput(reading))return;
    try {
        auto corrected=_androidEngine->Convert(reading,*_lexicons,{},true);
        FilterBlocked(reading,corrected);
        const auto baseline=_androidEngine->Convert(reading,*_lexicons,{});
        std::vector<LexiconEntry> exact;_lexicons->LookupExact(reading,&exact);
        const bool protectedExact=std::any_of(exact.begin(),exact.end(),[](const auto& e){return e.dictionaryKind==DictionaryKind::User||e.dictionaryKind==DictionaryKind::Learned;});
        android_layer2::merge(reading,result,baseline,corrected,protectedExact);
        // Retain real scores, reading and segmentation of verified neural candidates.
        bool neuralAlreadyTop=false;
        if(_extras){std::map<std::wstring,ConversionResult> cache;cache.emplace(reading,baseline);auto lookup=[&](const std::wstring& text){auto it=cache.find(text);if(it==cache.end())it=cache.emplace(text,_androidEngine->Convert(text,*_lexicons,{})).first;return it->second;};auto paths=android_typo::verifyPaths(reading,_extras->CorrectionDetails(reading),lookup,&baseline);
            neuralAlreadyTop=!paths.empty()&&!result.candidates.empty()&&paths.front().surface==result.candidates.front().surface;
            for(auto& path:paths){if(IsBlockedCandidate(reading,path.surface))continue;
                auto existing=std::find_if(result.candidates.begin(),result.candidates.end(),[&](const auto& c){return c.surface==path.surface;});
                if(existing==result.candidates.end())result.candidates.push_back(std::move(path));
                else existing->alternatePaths.push_back(std::move(path));
            }
            for(const auto& surface:android_typo::rescue(reading,baseline,lookup)){
                if(IsBlockedCandidate(reading,surface)||std::any_of(result.candidates.begin(),result.candidates.end(),[&](const auto& c){return c.surface==surface;}))continue;
                ConversionCandidate c;c.reading=reading;c.surface=surface;BunsetsuConversion b;b.length=static_cast<int>(reading.size());b.reading=reading;b.surface=surface;b.alternatives={surface,reading};c.bunsetsu.push_back(std::move(b));result.candidates.push_back(std::move(c));
            }
        }
        auto tails=_androidEngine->Convert(reading,*_lexicons,{},false,true);
        FilterBlocked(reading,tails);
        const auto local=ReadEnvVar(L"LOCALAPPDATA");
        const auto mode=local.empty()?android_tail::Aggressiveness::Conservative:android_tail::loadAggressiveness(std::filesystem::path(local)/L"SumireIME"/L"tail-prediction.mode");
        android_tail::merge(reading,result,tails,baseline,mode,protectedExact);
        std::error_code ec;const auto model=allowAi?ReadEnvVar(L"SUMIRE_RERANK_MODEL"):std::wstring{};
        if(model.empty()||!std::filesystem::is_regular_file(model,ec))android_joint::mergeVerifiedWithoutAi(result,protectedExact||neuralAlreadyTop);

    } catch(const std::exception&) { /* Preserve ordinary conversion. */ }
}

std::vector<std::wstring> KanaKanjiConverter::SupplementaryCandidates(const std::wstring& reading) const
{
    std::vector<std::wstring> result;
    if(reading==L"きょう"||reading==L"きのう"||reading==L"あした"||reading==L"いま"||reading==L"ことし"||reading==L"きょねん"||reading==L"らいねん"||(reading.size()>=3&&reading.size()<=6&&reading.substr(reading.size()-2)==L"ねん")){
        auto local=ReadEnvVar(L"LOCALAPPDATA");
        auto cfg=local.empty()?android_date::Config{}:android_date::loadConfig(std::filesystem::path(local)/L"SumireIME"/L"date-formats.tsv");
        result=android_date::provide(reading,std::time(nullptr),cfg.order,cfg.disabled);
    }
    for(const auto& f:android_number::readingForms(reading)) AppendUnique(&result,f.surface);
    if(!_extras) return result;
    for(const auto& candidate:_extras->Auxiliary(reading)) AppendUnique(&result,candidate);
    if (_androidEngine && reading.size()<3) {
        try {
            const auto corrections=android_typo::verifiedWithRescue(reading,_extras->CorrectionDetails(reading),[&](const std::wstring& text){return _androidEngine->Convert(text,*_lexicons,{});});
            for(const auto& surface:corrections) AppendUnique(&result,surface);
        } catch(const std::exception&) { /* Keep ordinary conversion available. */ }
    }
    return result;
}
std::vector<std::wstring> KanaKanjiConverter::EnglishCandidates(const std::wstring& reading) const { return _extras?_extras->English(reading):std::vector<std::wstring>(); }
std::vector<std::wstring> KanaKanjiConverter::ZeroQueryCandidates(const std::wstring& context) const { auto c=_learning?_learning->ZeroQuery(context):std::vector<std::wstring>();
    if(_extras)for(const auto& word:_extras->ZeroQuery(context))
        if(std::find(c.begin(),c.end(),word)==c.end())c.push_back(word);
    auto rules=GetDesktopNgRules();c.erase(std::remove_if(c.begin(),c.end(),[&](const auto& text){return IsAndroidNgWord(rules,L"",text);}),c.end());return c; }

std::vector<std::wstring> KanaKanjiConverter::UtilityCandidates(const std::wstring& reading) const
{
    if (_androidRuntime.empty()) return {};
    return AndroidUtilityCandidates(_androidRuntime / L"utility" / L"sumire-utility.jar", reading);
}

bool KanaKanjiConverter::IsZenzEnabled() const
{
    return _zenzClient != nullptr && _zenzClient->IsEnabled();
}

void KanaKanjiConverter::WarmUpZenzAsync() const
{
    if (_zenzClient != nullptr)
    {
        _zenzClient->WarmUpAsync();
    }
}

namespace { std::vector<AndroidNgRule> GetDesktopNgRules(){auto local=ReadEnvVar(L"LOCALAPPDATA");return local.empty()?std::vector<AndroidNgRule>{}:LoadAndroidNgRules(std::filesystem::path(local)/L"SumireIME"/L"ng-words.tsv");} }
bool KanaKanjiConverter::IsBlockedCandidate(const std::wstring& reading,const std::wstring& surface) const {return surface!=reading&&IsAndroidNgWord(GetDesktopNgRules(),reading,surface);}
void KanaKanjiConverter::FilterBlocked(const std::wstring& reading, ConversionResult& r) const {
    FilterAndroidCandidates(GetDesktopNgRules(),reading,r,!r.candidates.empty());
}
void KanaKanjiConverter::ApplySavedOrder(const std::wstring& reading,std::vector<ConversionCandidate>& candidates) const {const auto local=ReadEnvVar(L"LOCALAPPDATA");if(!local.empty())android_saved_order::apply(reading,candidates,android_saved_order::load(std::filesystem::path(local)/L"SumireIME"/L"candidate-order.tsv"));}
void KanaKanjiConverter::RerankExplicit(const std::wstring& reading,const std::wstring& context,std::vector<ConversionCandidate>& c,const std::wstring& rightContext) const {AndroidAiRerank(GetModuleDirectory()/L"SumireDesktopAi.exe",reading,context,c,rightContext,_learning?_learning->SelectedStrength():0);if(_learning)_learning->RerankContext(reading,context,c,true);ApplySavedOrder(reading,c);}
std::wstring KanaKanjiConverter::TranslateExplicit(const std::wstring& text) const {return AndroidAiTranslate(GetModuleDirectory()/L"SumireDesktopAi.exe",text);}
std::optional<AndroidGrammarCorrection> KanaKanjiConverter::GrammarRule(const std::wstring& text,bool starts) const {if(_androidRuntime.empty())return {};return AndroidGrammarSuggest(_androidRuntime/L"english"/L"verb-forms.tsv",text,starts);}
std::wstring KanaKanjiConverter::GrammarExplicit(const std::wstring& text) const {if(auto rule=GrammarRule(text,true)){auto r=text;r.replace(rule->start,rule->end-rule->start,rule->replacement);return r;}return AndroidAiGrammar(GetModuleDirectory()/L"SumireDesktopAi.exe",text);}

void KanaKanjiConverter::RejectLearned(const std::wstring& reading,const std::wstring& skipped,const std::wstring& context){if(_learning)_learning->Reject(reading,skipped,context);}
