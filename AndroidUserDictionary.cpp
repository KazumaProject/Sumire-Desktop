#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "AndroidUserDictionary.h"
#include "desktop-ai/llama.cpp/vendor/nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <climits>
#include <map>
#include <set>
#include <string_view>
#include <vector>

namespace AndroidUserDictionary
{
namespace
{
namespace fs = std::filesystem;
using Json = nlohmann::json;
constexpr size_t MaxBytes = 64 * 1024 * 1024;
constexpr size_t MaxWords = 200000;
constexpr int ContextIds[] = {1851, 578, 2194, 12, 29, 433, 2589, 2591, 2594, 2642, 2657, 1};
constexpr char Header[] = "# SUMIRE_ANDROID_COST_V1";
using Key = std::pair<std::string, std::string>;

struct Word
{
    Key key;
    int pos;
    int score;
    size_t offset = 0;
    size_t length = 0;
    int id = 0;
};

struct Dictionary
{
    std::vector<Word> rows;
    std::map<Key, size_t> index;

    void Add(Word word, Error error)
    {
        if (rows.size() >= MaxWords) throw Error::Limit;
        if (!index.emplace(word.key, rows.size()).second) throw error;
        rows.push_back(std::move(word));
    }
};

std::string Read(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (!input || size < 0) throw Error::File;
    if (size > static_cast<std::streamoff>(MaxBytes)) throw Error::Limit;
    std::string bytes(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(bytes.data(), bytes.size()) || input.peek() != EOF) throw Error::File;
    return bytes;
}

bool ValidText(std::string_view text, int limit, bool multiline = false)
{
    if (text.empty() || text.size() > static_cast<size_t>(limit) * 3 ||
        text.find_first_of("\0\t\r\n", 0, multiline ? 1 : 4) != std::string_view::npos) return false;
    const int units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                          static_cast<int>(text.size()), nullptr, 0);
    return units > 0 && units <= limit;
}

int Integer(const Json& field, int low, int high)
{
    if (!field.is_number_integer() ||
        (field.is_number_unsigned() && field.get<Json::number_unsigned_t>() > static_cast<unsigned>(high)) ||
        field < low || field > high) throw Error::InvalidBackup;
    return field.get<int>();
}

Dictionary ParseBackup(const std::string& data, bool templates = false)
{
    if (data.find('\0') != std::string::npos) throw Error::InvalidBackup;
    Dictionary result;
    std::set<std::string> fields;
    using Event = Json::parse_event_t;
    auto parse = [&](int depth, Event event, Json& value) {
        if (event == Event::array_start && depth == 0) return true;
        if (event == Event::array_end && depth == 0) return true;
        if (event == Event::object_start && depth == 1)
        {
            fields.clear();
            return true;
        }
        if (event == Event::key && depth == 2)
        {
            const auto& key = value.get_ref<const std::string&>();
            if (key != "word" && key != "reading" && key != "posScore" && key != "posIndex" && key != "id")
                throw Error::InvalidBackup;
            if (!fields.insert(key).second) throw Error::InvalidBackup;
            return true;
        }
        if (event == Event::value && depth == 2) return true;
        if (event != Event::object_end || depth != 1) throw Error::InvalidBackup;

        const auto& reading = value.at("reading").get_ref<const std::string&>();
        const auto& word = value.at("word").get_ref<const std::string&>();
        if (!ValidText(reading, 128) || !ValidText(word, templates ? 32767 : 256, templates) ||
            reading.compare(0, 3, "\xef\xbb\xbf") == 0) throw Error::InvalidBackup;
        Word row{{reading, word}, Integer(value.at("posIndex"), 0, templates ? INT_MAX : 11),
                 Integer(value.at("posScore"), templates ? INT_MIN : -32768, templates ? INT_MAX : 32767)};
        if (templates && value.contains("id")) row.id = Integer(value.at("id"), 0, INT_MAX);
        result.Add(std::move(row), Error::InvalidBackup);
        return false;
    };
    try
    {
        const auto root = Json::parse(data, parse);
        if (!root.is_array()) throw Error::InvalidBackup;
    }
    catch (const Json::exception&) { throw Error::InvalidBackup; }
    if (!templates && result.rows.empty()) throw Error::Empty;
    return result;
}

int Number(std::string_view text)
{
    int number = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, number);
    if (parsed.ec != std::errc() || parsed.ptr != end) throw Error::InvalidDictionary;
    return number;
}

Dictionary ParseDictionary(std::string_view text)
{
    Dictionary result;
    bool header = false;
    size_t start = text.substr(0, 3) == "\xef\xbb\xbf" ? 3 : 0;
    while (start < text.size())
    {
        const size_t offset = start;
        const size_t end = text.find('\n', start);
        auto line = text.substr(start, end - start);
        start = end == text.npos ? text.size() : end + 1;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) continue;
        if (!header)
        {
            if (line != Header) throw Error::InvalidDictionary;
            header = true;
            continue;
        }
        if (line.front() == '#' && line.find('\t') == line.npos) continue;
        const size_t length = line.size();
        std::array<std::string_view, 4> columns;
        for (auto& field : columns)
        {
            const auto tab = line.find('\t');
            if (tab == line.npos) throw Error::InvalidDictionary;
            field = line.substr(0, tab);
            line.remove_prefix(tab + 1);
        }
        const int left = Number(columns[1]);
        const int score = Number(columns[3]);
        const auto pos = std::find(std::begin(ContextIds), std::end(ContextIds), left);
        if (left != Number(columns[2]) || pos == std::end(ContextIds) || score < -32768 || score > 32767 ||
            !ValidText(columns[0], 128) || !ValidText(line, 256) ||
            columns[0].substr(0, 3) == "\xef\xbb\xbf") throw Error::InvalidDictionary;
        result.Add({{std::string(columns[0]), std::string(line)}, static_cast<int>(pos - ContextIds),
                    score, offset, length}, Error::InvalidDictionary);
    }
    if (!header) throw Error::InvalidDictionary;
    return result;
}

std::string ToLine(const Word& word)
{
    const auto id = std::to_string(ContextIds[word.pos]);
    return word.key.first + "\t" + id + "\t" + id + "\t" + std::to_string(word.score) + "\t" + word.key.second;
}

struct Handle
{
    HANDLE value;
    explicit Handle(HANDLE h) : value(h) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

std::wstring UniqueSuffix()
{
    FILETIME time;
    GetSystemTimeAsFileTime(&time);
    return std::to_wstring((static_cast<ULONGLONG>(time.dwHighDateTime) << 32) | time.dwLowDateTime)
        + L"-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetCurrentThreadId());
}

void Write(const fs::path& target, const std::string& data, bool replace)
{
    if (data.size() > MaxBytes) throw Error::Limit;
    const auto temp = target.parent_path() / (L".sumire-" + UniqueSuffix() + L".tmp");
    bool complete = false;
    {
        Handle file(CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (file.value == INVALID_HANDLE_VALUE) throw Error::File;
        DWORD written = 0;
        complete = WriteFile(file.value, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
            && written == data.size() && FlushFileBuffers(file.value);
    }
    if (!complete || !MoveFileExW(temp.c_str(), target.c_str(),
                                    MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
    {
        DeleteFileW(temp.c_str());
        throw Error::File;
    }
}
}

fs::path RuntimePath()
{
    std::wstring local(32768, L'\0');
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local.data(), static_cast<DWORD>(local.size()));
    if (!size || size >= local.size()) throw Error::File;
    local.resize(size);
    if (!fs::path(local).is_absolute()) throw Error::File;
    return fs::path(local) / L"SumireIME" / L"android-user-dictionary.tsv";
}

Result Import(const fs::path& source, const std::function<Action(const Summary&)>& confirm)
{
    const auto incoming = ParseBackup(Read(source));
    const auto path = RuntimePath();
    const bool exists = fs::exists(path);
    const std::string original = exists ? Read(path) : std::string(Header) + "\n";
    const auto current = ParseDictionary(original);
    Summary summary;
    for (const auto& word : incoming.rows)
    {
        const auto found = current.index.find(word.key);
        if (found == current.index.end()) ++summary.added;
        else
        {
            const auto& old = current.rows[found->second];
            if (old.pos == word.pos && old.score == word.score) ++summary.identical;
            else ++summary.conflicts;
        }
    }
    if (current.rows.size() + summary.added > MaxWords) throw Error::Limit;
    const auto choice = confirm(summary);
    if (choice == Action::Cancel) return {};
    Result result{summary.added, choice == Action::UpdateExisting ? summary.conflicts : 0, {}};
    if (!result.added && !result.updated) return {};

    std::string merged;
    size_t cursor = 0;
    if (result.updated)
    {
        for (const auto& old : current.rows)
        {
            const auto found = incoming.index.find(old.key);
            if (found == incoming.index.end()) continue;
            const auto& word = incoming.rows[found->second];
            if (old.pos == word.pos && old.score == word.score) continue;
            merged.append(original, cursor, old.offset - cursor);
            merged += ToLine(word);
            cursor = old.offset + old.length;
        }
    }
    merged.append(original, cursor);
    if (result.added && merged.back() != '\n') merged += '\n';
    for (const auto& word : incoming.rows)
        if (!current.index.count(word.key)) merged += ToLine(word) + "\n";
    if (merged.size() > MaxBytes) throw Error::Limit;

    fs::create_directories(path.parent_path());
    Handle lock(CreateFileW((path.parent_path() / L"learning-v2.lock").c_str(),
                            GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (lock.value == INVALID_HANDLE_VALUE) throw Error::Busy;
    if (fs::exists(path) != exists || (exists && Read(path) != original)) throw Error::Changed;
    if (exists)
    {
        result.backup = path.wstring() + L"." + UniqueSuffix() + L".bak";
        Write(result.backup, original, false);
    }
    Write(path, merged, exists);
    return result;
}

size_t Export(const fs::path& destination)
{
    const auto path = RuntimePath();
    if (!fs::exists(path)) throw Error::Empty;
    const auto ext = destination.extension().wstring();
    if ((_wcsicmp(ext.c_str(), L".txt") && _wcsicmp(ext.c_str(), L".json")) ||
        (fs::exists(destination) && fs::equivalent(path, destination))) throw Error::Destination;
    const auto current = ParseDictionary(Read(path));
    if (current.rows.empty()) throw Error::Empty;
    std::string data = "[";
    for (const auto& word : current.rows)
    {
        if (data.size() > 1) data += ',';
        data += Json{{"id", 0}, {"word", word.key.second}, {"reading", word.key.first},
                     {"posIndex", word.pos}, {"posScore", word.score}}.dump();
        if (data.size() > MaxBytes - 2) throw Error::Limit;
    }
    Write(destination, data + "]\n", true);
    return current.rows.size();
}

namespace
{
fs::path TemplatePath() { return RuntimePath().parent_path() / L"android-templates.json"; }

std::wstring Wide(const std::string& s)
{
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(size, 0);
    if (!size || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), out.data(), size))
        throw Error::InvalidBackup;
    return out;
}

std::string Utf8(const std::wstring& s)
{
    if (s.empty() || s.size() > 32767) throw Error::InvalidBackup;
    std::string out(s.size() * 3, 0);
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()),
                                         out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    if (!size) throw Error::InvalidBackup;
    out.resize(size);
    return out;
}

std::vector<Template> DecodeTemplates(const std::string& data)
{
    auto dict = ParseBackup(data, true);
    std::vector<Template> rows;
    for (const auto& w : dict.rows)
        rows.push_back({Wide(w.key.first), Wide(w.key.second), w.pos, w.score, w.id});
    std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return rows;
}

std::string EncodeTemplates(const std::vector<Template>& rows)
{
    if (rows.size() > MaxWords) throw Error::Limit;
    std::set<std::pair<std::wstring, std::wstring>> seen;
    std::string data = "[";
    int id = 0;
    for (const auto& row : rows)
    {
        const auto y = Utf8(row.reading), w = Utf8(row.word);
        if (!ValidText(y, 128) || !ValidText(w, 32767, true) || row.pos < 0 ||
            row.reading.front() == 0xfeff || !seen.emplace(row.reading, row.word).second) throw Error::InvalidBackup;
        if (id) data += ',';
        data += Json{{"id", ++id}, {"word", w}, {"reading", y}, {"posIndex", row.pos}, {"posScore", row.score}}.dump();
        if (data.size() > MaxBytes - 2) throw Error::Limit;
    }
    return data + "]\n";
}

fs::path CommitTemplates(TemplateStore& store)
{
    const auto path = TemplatePath();
    auto bytes = EncodeTemplates(store.rows);
    fs::create_directories(path.parent_path());
    Handle lock(CreateFileW((path.parent_path() / L"learning-v2.lock").c_str(), GENERIC_READ | GENERIC_WRITE,
                           0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (lock.value == INVALID_HANDLE_VALUE) throw Error::Busy;
    const bool exists = fs::exists(path);
    if (exists != !store.original.empty() || (exists && Read(path) != store.original)) throw Error::Changed;
    fs::path backup;
    if (exists)
    {
        backup = path.wstring() + L"." + UniqueSuffix() + L".bak";
        Write(backup, store.original, false);
    }
    Write(path, bytes, exists);
    store.original = std::move(bytes);
    return backup;
}
}

TemplateStore LoadTemplates()
{
    const auto path = TemplatePath();
    if (!fs::exists(path)) return {};
    auto data = Read(path);
    return {DecodeTemplates(data), std::move(data)};
}

void SaveTemplates(TemplateStore& store) { CommitTemplates(store); }

Result ImportTemplates(const fs::path& source, const std::function<Action(const Summary&)>& confirm)
{
    auto incoming = DecodeTemplates(Read(source));
    if (incoming.empty()) throw Error::Empty;
    auto store = LoadTemplates();
    std::map<std::pair<std::wstring, std::wstring>, size_t> index;
    for (size_t i = 0; i < store.rows.size(); ++i)
        index.emplace(std::make_pair(store.rows[i].reading, store.rows[i].word), i);
    std::vector<std::pair<size_t, size_t>> conflicts;
    Summary summary;
    for (size_t i = 0; i < incoming.size(); ++i)
    {
        const auto& t = incoming[i];
        const auto found = index.find({t.reading, t.word});
        if (found == index.end()) { store.rows.push_back(t); ++summary.added; }
        else
        {
            const auto& old = store.rows[found->second];
            if (old.pos == t.pos && old.score == t.score) ++summary.identical;
            else { ++summary.conflicts; conflicts.emplace_back(found->second, i); }
        }
    }
    if (store.rows.size() > MaxWords) throw Error::Limit;
    const auto action = confirm(summary);
    if (action == Action::Cancel) return {};
    Result result{summary.added, 0, {}};
    if (action == Action::UpdateExisting)
        for (auto [to, from] : conflicts) { store.rows[to] = incoming[from]; ++result.updated; }
    if (result.added || result.updated) result.backup = CommitTemplates(store);
    return result;
}

size_t ExportTemplates(const fs::path& destination)
{
    const auto store = LoadTemplates();
    if (store.rows.empty()) throw Error::Empty;
    const auto ext = destination.extension().wstring();
    if ((_wcsicmp(ext.c_str(), L".txt") && _wcsicmp(ext.c_str(), L".json")) ||
        (fs::exists(destination) && fs::equivalent(TemplatePath(), destination))) throw Error::Destination;
    Write(destination, EncodeTemplates(store.rows), true);
    return store.rows.size();
}

std::vector<Template> MatchTemplates(const std::wstring& reading)
{
    try
    {
        const auto path = TemplatePath();
        std::error_code ec;
        const auto stamp = fs::last_write_time(path, ec);
        if (ec || reading.empty()) return {};
        struct Cache
        {
            fs::path path;
            fs::file_time_type stamp;
            std::map<std::wstring, std::vector<Template>> byReading;
        };
        thread_local Cache cache;
        if (cache.path != path || cache.stamp != stamp)
        {
            Cache next{path, stamp, {}};
            auto rows = LoadTemplates().rows;
            for (auto it = rows.rbegin(); it != rows.rend(); ++it)
            {
                auto& matches = next.byReading[it->reading];
                if (matches.size() < 8) matches.push_back(std::move(*it));
            }
            cache = std::move(next);
        }
        const auto it = cache.byReading.find(reading);
        if (it == cache.byReading.end()) return {};
        auto matches = it->second;
        std::stable_sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) { return a.score < b.score; });
        return matches;
    }
    catch (Error) { return {}; }
    catch (const std::exception&) { return {}; }
}

namespace {
fs::path HistoryPath(Collection kind) {
    return RuntimePath().parent_path() / (kind==Collection::Symbols?L"android-symbols.json":
        kind==Collection::Clipboard?L"android-clipboard.json":L"android-prompts.json");
}
std::wstring SymbolMode(const std::wstring& reading){
    if(reading==L"きごう")return L"SYMBOL";
    if(reading==L"えもじ")return L"EMOJI";
    if(reading==L"かおもじ")return L"EMOTICON";
    return {};
}
long long Millis(){
    FILETIME ft{};GetSystemTimeAsFileTime(&ft);
    return ((static_cast<long long>(ft.dwHighDateTime)<<32)+ft.dwLowDateTime)/10000-11644473600000LL;
}
}

History LoadHistory(Collection kind){
    History store{kind};
    auto path=HistoryPath(kind);
    if(!fs::exists(path))return store;
    store.original=Read(path);
    auto data=Json::parse(store.original,[](int depth,Json::parse_event_t,Json&){
        if(depth>3)throw Error::InvalidBackup;
        return true;
    });
    if(!data.is_array()||data.size()>MaxWords)throw Error::InvalidBackup;
    for(const auto& row:data){
        HistoryItem item;
        item.source=row.dump();
        auto text=[&](const char* name){
            auto value=row.value(name,std::string{});
            if(value.find('\0')!=value.npos)throw Error::InvalidBackup;
            return value.empty()?std::wstring{}:Wide(value);
        };
        item.id=row.at("id").get<long long>();
        item.stamp=row.at(kind==Collection::Prompts?"updatedAt":"timestamp").get<long long>();
        if(kind==Collection::Symbols){
            item.type=text("mode");
            item.title=item.body=text("symbol");
        }else if(kind==Collection::Clipboard){
            item.type=text("itemType");
            item.title=text("preview");
            item.body=text("desktopText");
            item.png=row.value("desktopPng",std::string{});
            item.pinned=row.value("isPinned",false);
        }else{
            item.title=text("title");
            item.body=text("prompt");
            item.type=text("inputModality");
            if(item.type.empty())item.type=L"TEXT";
            item.enabled=row.value("isEnabled",true);
            item.order=row.value("sortOrder",0);
        }
        store.rows.push_back(std::move(item));
    }
    std::stable_sort(store.rows.begin(),store.rows.end(),[](const auto& a,const auto& b){
        if(a.pinned!=b.pinned)return a.pinned;
        if(a.order!=b.order)return a.order<b.order;
        return a.stamp!=b.stamp?a.stamp>b.stamp:a.id>b.id;
    });
    return store;
}

void AddHistory(History& store,HistoryItem item){
    for(const auto& other:store.rows){
        if(other.id==LLONG_MAX)throw Error::Limit;
        item.id=(std::max)(item.id,other.id);
    }
    ++item.id;
    item.stamp=Millis();
    if(store.kind==Collection::Prompts)item.order=static_cast<int>(store.rows.size());
    store.rows.insert(store.rows.begin(),std::move(item));
}

void SaveHistory(History& store){
    if(store.rows.size()>MaxWords)throw Error::Limit;
    const auto path=HistoryPath(store.kind);
    Json result=Json::array();
    for(const auto& item:store.rows){
        Json row=item.source.empty()?Json::object():Json::parse(item.source);
        row["id"]=item.id;
        if(store.kind==Collection::Symbols){
            row["mode"]=Utf8(item.type);
            row["symbol"]=Utf8(item.body);
            row["timestamp"]=item.stamp;
        }else if(store.kind==Collection::Clipboard){
            if(item.source.empty()){
                row["itemType"]="TEXT";
                row["desktopText"]=Utf8(item.body);
                row["preview"]=Utf8(item.title);
                row["contentPath"]="clipboard_"+std::to_string(item.stamp)+"_"+std::to_string(item.id)+".txt";
                row["timestamp"]=item.stamp;
            }
            row["isPinned"]=item.pinned;
        }else{
            if(item.source.empty())row={{"id",item.id},{"sortOrder",item.order},{"createdAt",item.stamp},
                {"inputModality","TEXT"},{"taskKind","CUSTOM"},{"outputMode","SINGLE_TEXT"},{"outputLanguage","AUTO"},
                {"candidateCount",1},{"isBuiltIn",false},{"builtInKey",nullptr},{"showInActionMenu",true}};
            row["title"]=Utf8(item.title);
            row["prompt"]=item.body.empty()?"":Utf8(item.body);
            row["isEnabled"]=item.enabled;
            row["updatedAt"]=item.stamp;
            if(!item.source.empty()&&row.dump()!=item.source)row["updatedAt"]=Millis();
        }
        result.push_back(std::move(row));
    }
    auto data=result.dump();
    fs::create_directories(path.parent_path());
    Handle lock(CreateFileW((path.parent_path()/L"learning-v2.lock").c_str(),GENERIC_READ|GENERIC_WRITE,
        0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr));
    if(lock.value==INVALID_HANDLE_VALUE)throw Error::Busy;
    const bool exists=fs::exists(path);
    if(exists!=!store.original.empty()||(exists&&Read(path)!=store.original))throw Error::Changed;
    Write(path,data,exists);
    store.original=std::move(data);
}
std::vector<Template> SymbolHistory(const std::wstring& reading){
    std::vector<Template> out;
    auto mode=SymbolMode(reading);
    if(mode.empty())return out;
    try{
        std::set<std::wstring> seen;
        for(const auto& item:LoadHistory(Collection::Symbols).rows){
            if(item.type==mode&&!item.body.empty()&&seen.insert(item.body).second)out.push_back({reading,item.body});
            if(out.size()==32)break;
        }
    }catch(...){}
    return out;
}
bool RememberSymbol(const std::wstring& reading,const std::wstring& surface){
    auto mode=SymbolMode(reading);
    if(mode.empty()||surface.empty()||surface.size()>256||reading==surface)return false;
    try{
        auto store=LoadHistory(Collection::Symbols);
        const bool known=std::any_of(store.rows.begin(),store.rows.end(),[&](const auto& row){return row.body==surface&&row.type==mode;});
        if(!known&&std::none_of(surface.begin(),surface.end(),[](wchar_t c){
            return (c>=0x2000&&c<=0x2bff)||(c>=0xd800&&c<=0xdbff)||(c>=0x3000&&c<=0x303f)||
                   (c>=0xff01&&c<=0xff0f)||(c>=0x21&&c<=0x2f);
        }))return false;
        HistoryItem item;item.body=item.title=surface;item.type=mode;
        AddHistory(store,item);
        SaveHistory(store);
        return true;
    }catch(...){return false;}
}
}
