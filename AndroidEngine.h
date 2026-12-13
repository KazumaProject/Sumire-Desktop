#pragma once
#include "ConversionTypes.h"
#include <filesystem>
#include <memory>
#include <functional>
class LexiconRegistry;
class AndroidEngine {
public:
    AndroidEngine();
    ~AndroidEngine();
    // Invalidate cached input without waiting for an in-flight conversion.
    void ClearSessionCache() const;
    bool Load(const std::filesystem::path&, const std::vector<int16_t>&, int, const std::filesystem::path& customNgram = {});
    ConversionResult Convert(const std::wstring&, const LexiconRegistry&, const std::function<bool()>&, bool layer2=false, bool tailPrediction=false, bool reuseSession=true) const;
private:
    struct Impl;
    std::shared_ptr<Impl> impl;
};
