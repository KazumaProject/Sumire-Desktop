#pragma once
#include <filesystem>
#include <memory>
#include <vector>
#include <string>
#include "AndroidTypoVerifier.h"
// Explicitly requested supplementary candidates; does not change ordinary live-conversion ranking.
class AndroidExtras {
public:
    explicit AndroidExtras(const std::filesystem::path& dictionaryRoot);
    ~AndroidExtras();
    std::vector<std::wstring> Auxiliary(const std::wstring& input) const;
    std::vector<std::wstring> English(const std::wstring& input) const;
    std::vector<std::wstring> ZeroQuery(const std::wstring& context) const;
    std::vector<android_typo::Reading> CorrectionDetails(const std::wstring& input) const;
    std::vector<std::wstring> CorrectReadings(const std::wstring& input) const;
private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};
