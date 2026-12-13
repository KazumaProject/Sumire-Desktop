#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace AndroidUserDictionary
{
enum class Error { InvalidBackup, InvalidDictionary, Limit, Empty, Busy, Changed, File, Destination };
enum class Action { Cancel, KeepExisting, UpdateExisting };

struct Summary
{
    size_t added = 0;
    size_t identical = 0;
    size_t conflicts = 0;
};

struct Result
{
    size_t added = 0;
    size_t updated = 0;
    std::filesystem::path backup;
};

std::filesystem::path RuntimePath();
Result Import(const std::filesystem::path& source, const std::function<Action(const Summary&)>& confirm);
size_t Export(const std::filesystem::path& destination);

struct Template
{
    std::wstring reading, word;
    int pos = 0, score = 4000, id = 0;
};
struct TemplateStore
{
    std::vector<Template> rows;
    std::string original;
};
TemplateStore LoadTemplates();
void SaveTemplates(TemplateStore& store);
Result ImportTemplates(const std::filesystem::path& source, const std::function<Action(const Summary&)>& confirm);
size_t ExportTemplates(const std::filesystem::path& destination);
std::vector<Template> MatchTemplates(const std::wstring& reading);
enum class Collection { Symbols, Clipboard, Prompts };
struct HistoryItem {
    long long id=0, stamp=0;
    std::wstring type, title, body;
    bool pinned=false, enabled=true;
    int order=0;
    std::string source, png;
};
struct History {
    Collection kind=Collection::Symbols;
    std::string original;
    std::vector<HistoryItem> rows;
};
History LoadHistory(Collection kind);
void SaveHistory(History& store);
void AddHistory(History& store,HistoryItem item);
std::vector<Template> SymbolHistory(const std::wstring& reading);
bool RememberSymbol(const std::wstring& reading,const std::wstring& surface);
}
