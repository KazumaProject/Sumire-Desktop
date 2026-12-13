#pragma once

#include <cstdint>
#include <string>

struct LearningSegment {
    std::wstring reading, surface;
    int cost=4500, left=-1, right=-1;
    bool selected=false;
};
#include <vector>

enum class DictionaryKind
{
    System = 0,
    User = 1,
    PersonName = 2,
    PlaceName = 3,
    Classified = 4,
    Auxiliary = 5,
    Learned = 6,
};

struct LexiconEntry
{
    std::wstring reading;
    std::wstring surface;
    int wordCost = 0;
    int leftId = 0;
    int rightId = 0;
    std::uint16_t posId = 0;
    DictionaryKind dictionaryKind = DictionaryKind::System;
    std::uint32_t sourceEntryId = 0;
};

struct BunsetsuConversion
{
    int start = 0;
    int length = 0;
    std::wstring reading;
    std::wstring surface;
    std::vector<std::wstring> alternatives;
};

struct ExactConversionSegment { int start=0,end=0; std::wstring surface; };

struct ConversionCandidate
{
    std::wstring surface;
    std::wstring reading;
    int totalCost = 0;
    std::vector<BunsetsuConversion> bunsetsu;
    // Native path metadata; reading stays the original composition.
    std::wstring resolvedReading;
    int correctionMask = 0;
    bool tailIncomplete = false;
    int sourceMask = 0;
    bool systemNgramMatched = false;
    int leftId = -1;
    int rightId = -1;
    // A verified Layer-B path, distinct from LOUDS correction flags.
    bool neuralVerified = false;
    bool neuralSecondary = false;
    int neuralEdits = 1;
    float neuralConfidence = 0.0f;
    bool standaloneUnigram = false;
    std::vector<ExactConversionSegment> exactSegments;
    std::vector<ConversionCandidate> alternatePaths;
};

struct ConversionResult
{
    std::vector<ConversionCandidate> candidates;
    std::vector<int> bestBoundaries;
};
