#pragma once
#include <string>
#include <vector>
// A portable default-settings adapter. Unsupported constructs return no result.
std::vector<std::wstring> AndroidNativeUtilityCandidates(const std::wstring& text);
