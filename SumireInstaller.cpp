#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <urlmon.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

#include "SumireInstallUtil.h"
#include "PayloadFooter.h"

namespace
{
constexpr wchar_t kWindowClassName[] = L"SumireInstallerWizard";
constexpr UINT WM_SUMIRE_START_INSTALL = WM_APP + 0x210;

constexpr wchar_t kDefaultZenzModelRepo[] = L"https://huggingface.co/Miwa-Keita/zenz-v3.2-xsmall-gguf";
constexpr wchar_t kDefaultZenzModelRelativePath[] = L"models\\zenz-v3.2-xsmall-gguf\\ggml-model-Q5_K_M.gguf";
constexpr wchar_t kSettingsShortcutFileName[] = L"Sumire Settings.lnk";
constexpr wchar_t kUninstallShortcutFileName[] = L"Uninstall Sumire IME.lnk";
constexpr char kEmbeddedPayloadMagic[] = "SUMIRE_PAYLOAD1";
constexpr std::uint32_t kEmbeddedPayloadVersion = 1;
constexpr std::size_t kCopyBufferSize = 64 * 1024;

enum class WizardPage
{
    Welcome,
    Options,
    Progress,
    Finish,
};

enum ControlId
{
    IdTitle = 101,
    IdBody = 102,
    IdInstallPathLabel = 103,
    IdInstallPathEdit = 104,
    IdBrowse = 105,
    IdStartMenuShortcutCheck = 106,
    IdDownloadModelCheck = 107,
    IdLaunchSettingsCheck = 108,
    IdBack = 109,
    IdNext = 110,
    IdCancel = 111,
    IdStatus = 112,
    IdDesktopSettingsShortcutCheck = 113,
    IdLanguage = 114,
};

struct SetupText
{
    const wchar_t* ja = L"";
    const wchar_t* en = L"";

    const wchar_t* Get(bool english) const { return english ? en : ja; }
};

struct WizardState
{
    bool english = false;
    SetupText error;
    HFONT font = nullptr;
    WizardPage page = WizardPage::Welcome;
    bool installSucceeded = false;
    bool createStartMenuShortcuts = true;
    bool createDesktopSettingsShortcut = true;
    bool allowModelDownloadDuringInstall = true;
    bool downloadModelDuringInstall = true;
    bool launchSettingsAfterFinish = false;
    bool installStarted = false;
    std::wstring installDirectory;
    std::wstring installedSettingsPath;

    HWND title = nullptr;
    HWND body = nullptr;
    HWND installPathLabel = nullptr;
    HWND installPathEdit = nullptr;
    HWND browseButton = nullptr;
    HWND startMenuShortcutCheck = nullptr;
    HWND desktopSettingsShortcutCheck = nullptr;
    HWND downloadModelCheck = nullptr;
    HWND launchSettingsCheck = nullptr;
    HWND backButton = nullptr;
    HWND nextButton = nullptr;
    HWND cancelButton = nullptr;
    HWND status = nullptr;
};

struct InstallerOptions
{
    bool silent = false;
    bool preserveDesktopShortcut = false;
    bool allowModelDownloadDuringInstall = true;
    bool createStartMenuShortcuts = true;
    bool createDesktopSettingsShortcut = true;
    std::filesystem::path installDirectory;
};

struct InstallOptions
{
    bool english = true;
    bool preserveDesktopShortcut = false;
    std::filesystem::path installDirectory;
    bool createStartMenuShortcuts = true;
    bool createDesktopSettingsShortcut = true;
    bool downloadModelDuringInstall = true;
};

struct InstallResult
{
    bool success = false;
    SetupText error;
    std::filesystem::path installedSettingsPath;
};

struct EmbeddedPayloadEntry
{
    std::filesystem::path relativePath;
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
};

HMENU ControlMenu(int id)
{
    return reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
}

void SetWizardState(HWND hwnd, WizardState* state)
{
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
}

WizardState* GetWizardState(HWND hwnd)
{
    return reinterpret_cast<WizardState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
}

void SetChecked(HWND hwnd, bool checked)
{
    SendMessageW(hwnd, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
}

bool IsChecked(HWND hwnd)
{
    return SendMessageW(hwnd, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

bool IsSwitch(const std::wstring& argument, std::initializer_list<const wchar_t*> names)
{
    for (const wchar_t* name : names)
    {
        if (CompareStringOrdinal(argument.c_str(), -1, name, -1, TRUE) == CSTR_EQUAL)
        {
            return true;
        }
    }

    return false;
}

InstallerOptions ParseInstallerOptions()
{
    InstallerOptions options;
    bool storeMode = false;

    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (arguments == nullptr)
    {
        return options;
    }

    for (int index = 1; index < argumentCount; ++index)
    {
        const std::wstring argument = arguments[index] != nullptr ? arguments[index] : L"";
        if (IsSwitch(argument, {L"/store", L"-store", L"--store",
                               L"/no-model-download", L"-no-model-download", L"--no-model-download",
                               L"/offline", L"-offline", L"--offline"}))
        {
            options.allowModelDownloadDuringInstall = false;
            if (IsSwitch(argument, {L"/store", L"-store", L"--store"}))
            {
                storeMode = true;
            }
        }
        else if (IsSwitch(argument, {L"/quiet", L"-quiet", L"--quiet",
                                    L"/silent", L"-silent", L"--silent",
                                    L"/verysilent", L"-verysilent", L"--verysilent",
                                    L"/S", L"-S"}))
        {
            options.silent = true;
        }
        else if (IsSwitch(argument, {L"/no-shortcuts", L"-no-shortcuts", L"--no-shortcuts"}))
        {
            options.createStartMenuShortcuts = false;
            options.createDesktopSettingsShortcut = false;
        }
        else if (IsSwitch(argument, {L"/no-desktop-shortcut", L"-no-desktop-shortcut", L"--no-desktop-shortcut"}))
        {
            options.createDesktopSettingsShortcut = false;
        }
        else
        {
            constexpr const wchar_t* installDirPrefixes[] = {
                L"/install-dir=",
                L"-install-dir=",
                L"--install-dir=",
                L"/dir=",
                L"-dir=",
                L"--dir="};
            for (const wchar_t* prefix : installDirPrefixes)
            {
                const std::wstring prefixText(prefix);
                if (argument.size() > prefixText.size() &&
                    CompareStringOrdinal(
                        argument.c_str(),
                        static_cast<int>(prefixText.size()),
                        prefixText.c_str(),
                        static_cast<int>(prefixText.size()),
                        TRUE) == CSTR_EQUAL)
                {
                    options.installDirectory = argument.substr(prefixText.size());
                    break;
                }
            }
        }
    }

    LocalFree(arguments);

    if (storeMode || options.silent)
    {
        options.preserveDesktopShortcut = options.silent && options.createDesktopSettingsShortcut;
        options.createDesktopSettingsShortcut = false;
    }

    return options;
}

bool ReadExact(std::ifstream& input, void* buffer, std::size_t size)
{
    return static_cast<bool>(
        input.read(reinterpret_cast<char*>(buffer), static_cast<std::streamsize>(size)));
}

bool Utf8ToWide(const std::string& value, std::wstring* result)
{
    if (result == nullptr)
    {
        return false;
    }

    if (value.empty())
    {
        result->clear();
        return true;
    }

    const int required = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        nullptr,
        0);
    if (required <= 0)
    {
        return false;
    }

    result->assign(static_cast<std::size_t>(required), L'\0');
    const int converted = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        &(*result)[0],
        required);
    return converted == required;
}

bool IsSafeRelativePayloadPath(const std::filesystem::path& path)
{
    // Windows drive-relative, rooted and ADS paths are not safe payload names.
    if (path.empty() || path.has_root_path()) return false;
    for (const auto& part : path)
    {
        const auto name = part.wstring();
        if (name.empty() || name == L"." || name == L".." ||
            name.back() == L'.' || name.back() == L' ' ||
            name.find_first_of(L"<>:\"|?*") != std::wstring::npos ||
            std::any_of(name.begin(), name.end(), [](wchar_t c){ return c < 32; })) return false;
    }
    return true;
}

bool LoadEmbeddedPayloadManifest(
    const std::filesystem::path& installerPath,
    std::vector<EmbeddedPayloadEntry>* entries,
    bool* payloadFound,
    SetupText* error)
{
    if (entries == nullptr || payloadFound == nullptr)
    {
        return false;
    }

    entries->clear();
    *payloadFound = false;

    std::ifstream input(installerPath, std::ios::binary);
    if (!input)
    {
        if (error != nullptr)
        {
            *error = {L"インストーラーを開けませんでした。", L"Failed to open the installer executable."};
        }
        return false;
    }

    input.seekg(0, std::ios::end);
    const std::streamoff fileSizeOffset = input.tellg();
    if (fileSizeOffset < 0)
    {
        if (error != nullptr)
        {
            *error = {L"インストーラーのファイルサイズを取得できませんでした。", L"Failed to determine the installer size."};
        }
        return false;
    }

    const auto payloadEnd = sumire_payload::findEnd(input, static_cast<std::uint64_t>(fileSizeOffset));
    if (!payloadEnd) return true;
    const std::uint64_t fileSize = *payloadEnd;
    input.clear();
    const std::size_t magicSize = sizeof(kEmbeddedPayloadMagic) - 1;
    const std::uint64_t footerSize = sizeof(std::uint64_t) + magicSize;
    if (fileSize < footerSize)
    {
        return true;
    }

    input.seekg(static_cast<std::streamoff>(fileSize - footerSize), std::ios::beg);
    std::uint64_t tableSize = 0;
    std::vector<char> magic(magicSize, '\0');
    if (!ReadExact(input, &tableSize, sizeof(tableSize)) || !ReadExact(input, magic.data(), magic.size()))
    {
        if (error != nullptr)
        {
            *error = {L"内蔵のインストールデータを読み込めませんでした。", L"Failed to read the embedded installer payload."};
        }
        return false;
    }

    if (std::memcmp(magic.data(), kEmbeddedPayloadMagic, magicSize) != 0)
    {
        return true;
    }

    *payloadFound = true;
    if (tableSize < 8 || tableSize > 64ull * 1024 * 1024 || tableSize > fileSize - footerSize)
    {
        if (error != nullptr)
        {
            *error = {L"インストールデータが破損しています。", L"The embedded installer payload is corrupted."};
        }
        return false;
    }

    const std::uint64_t tableStart = fileSize - footerSize - tableSize;
    input.seekg(static_cast<std::streamoff>(tableStart), std::ios::beg);

    std::uint32_t version = 0;
    std::uint32_t entryCount = 0;
    if (!ReadExact(input, &version, sizeof(version)) || !ReadExact(input, &entryCount, sizeof(entryCount)))
    {
        if (error != nullptr)
        {
            *error = {L"インストールデータを解析できませんでした。", L"Failed to parse the embedded installer payload."};
        }
        return false;
    }

    if (version != kEmbeddedPayloadVersion)
    {
        if (error != nullptr)
        {
            *error = {L"このバージョンのインストールデータには対応していません。", L"The embedded installer payload version is not supported."};
        }
        return false;
    }

    if (entryCount > 100000 || entryCount > (tableSize - 8) / 21) {
        if (error) *error = {L"インストールデータのファイル数が不正です。", L"Invalid embedded payload entry count."};
        return false;
    }
    entries->reserve(entryCount);
    for (std::uint32_t index = 0; index < entryCount; ++index)
    {
        const auto entryStart = input.tellg();
        if (entryStart < 0 || static_cast<uint64_t>(entryStart) > fileSize-footerSize || fileSize-footerSize-static_cast<uint64_t>(entryStart) < 21) return false;
        std::uint32_t pathSize = 0;
        if (!ReadExact(input, &pathSize, sizeof(pathSize)) || pathSize == 0 || pathSize > 32768 || pathSize > fileSize-footerSize-static_cast<uint64_t>(entryStart)-20)
        {
            if (error != nullptr)
            {
                *error = {L"インストールデータに不正なファイルパスがあります。", L"The embedded installer payload contains an invalid file path."};
            }
            return false;
        }

        std::string relativePathUtf8(pathSize, '\0');
        EmbeddedPayloadEntry entry;
        if (!ReadExact(input, &relativePathUtf8[0], relativePathUtf8.size()) ||
            !ReadExact(input, &entry.offset, sizeof(entry.offset)) ||
            !ReadExact(input, &entry.size, sizeof(entry.size)))
        {
            if (error != nullptr)
            {
                *error = {L"インストール対象のファイル一覧を読み込めませんでした。", L"Failed to read the embedded installer payload entries."};
            }
            return false;
        }

        std::wstring relativePathWide;
        if (!Utf8ToWide(relativePathUtf8, &relativePathWide))
        {
            if (error != nullptr)
            {
                *error = {L"インストールデータのファイルパスに不正な UTF-8 文字列があります。", L"The embedded installer payload contains an invalid UTF-8 file path."};
            }
            return false;
        }

        entry.relativePath = std::filesystem::path(relativePathWide);
        if (!IsSafeRelativePayloadPath(entry.relativePath) ||
            entry.offset > tableStart ||
            entry.size > tableStart ||
            entry.offset > tableStart - entry.size)
        {
            if (error != nullptr)
            {
                *error = {L"インストールデータ内のファイルの位置またはサイズが不正です。", L"The embedded installer payload contains an invalid file range."};
            }
            return false;
        }

        entries->push_back(std::move(entry));
    }

    return input.tellg() == static_cast<std::streamoff>(fileSize - footerSize);
}

bool CopyEmbeddedPayload(
    const std::filesystem::path& installerPath,
    const std::filesystem::path& installDirectory,
    SetupText* error,
    bool* payloadFound)
{
    std::vector<EmbeddedPayloadEntry> entries;
    if (!LoadEmbeddedPayloadManifest(installerPath, &entries, payloadFound, error))
    {
        return false;
    }

    if (payloadFound == nullptr || !*payloadFound)
    {
        return false;
    }

    if (!SumireInstallUtil::EnsureDirectory(installDirectory))
    {
        if (error != nullptr)
        {
            *error = {L"インストール先のフォルダーを作成できませんでした。", L"Failed to create the install directory."};
        }
        return false;
    }

    std::ifstream input(installerPath, std::ios::binary);
    if (!input)
    {
        if (error != nullptr)
        {
            *error = {L"インストーラーを再度開けませんでした。", L"Failed to reopen the installer executable."};
        }
        return false;
    }

    std::vector<char> buffer(kCopyBufferSize, '\0');
    for (const EmbeddedPayloadEntry& entry : entries)
    {
        const std::filesystem::path targetPath = installDirectory / entry.relativePath;
        if (!SumireInstallUtil::EnsureDirectory(targetPath.parent_path()))
        {
            if (error != nullptr)
            {
                *error = {L"インストール先にサブフォルダーを作成できませんでした。", L"Failed to create an embedded payload subdirectory."};
            }
            return false;
        }

        struct StagedFile
        {
            std::filesystem::path path;
            ~StagedFile()
            {
                if (!path.empty())
                {
                    DeleteFileW(path.c_str());
                    RemoveDirectoryW(path.parent_path().c_str());
                }
            }
        } staged;
        std::ofstream output(targetPath, std::ios::binary | std::ios::trunc);
        if (!output && GetFileAttributesW(targetPath.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            GUID guid{};
            wchar_t uniqueName[40]{};
            if (SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid, uniqueName, ARRAYSIZE(uniqueName)))
            {
                const auto directory = targetPath.parent_path() / uniqueName;
                if (CreateDirectoryW(directory.c_str(), nullptr))
                {
                    staged.path = directory / targetPath.filename();
                    output.open(staged.path, std::ios::binary | std::ios::trunc);
                }
            }
        }
        if (!output)
        {
            if (error != nullptr)
            {
                *error = {L"インストール先にファイルを作成できませんでした。", L"Failed to create a file from the embedded payload."};
            }
            return false;
        }

        input.seekg(static_cast<std::streamoff>(entry.offset), std::ios::beg);
        std::uint64_t remaining = entry.size;
        while (remaining > 0)
        {
            const std::size_t chunkSize = remaining > buffer.size()
                ? buffer.size()
                : static_cast<std::size_t>(remaining);
            if (!ReadExact(input, buffer.data(), chunkSize))
            {
                if (error != nullptr)
                {
                    *error = {L"インストールデータの展開中にエラーが発生しました。", L"Failed while extracting the embedded payload."};
                }
                return false;
            }

            output.write(buffer.data(), static_cast<std::streamsize>(chunkSize));
            if (!output)
            {
                if (error != nullptr)
                {
                    *error = {L"展開したファイルを書き込めませんでした。", L"Failed while writing an extracted payload file."};
                }
                return false;
            }

            remaining -= chunkSize;
        }
        output.close();
        if (!output || (!staged.path.empty() &&
            !SumireInstallUtil::CopyFileIntoDirectory(staged.path, targetPath.parent_path())))
        {
            if (error != nullptr)
                *error = {L"インストール先のファイルを更新できませんでした。", L"Failed to update an installed file."};
            return false;
        }
    }

    return true;
}

std::filesystem::path FindExistingPathUpTree(
    const std::filesystem::path& baseDirectory,
    const std::initializer_list<std::filesystem::path>& relativePaths)
{
    std::filesystem::path current = baseDirectory;
    for (int depth = 0; depth < 6; ++depth)
    {
        for (const std::filesystem::path& relativePath : relativePaths)
        {
            const std::filesystem::path candidate = current / relativePath;
            if (std::filesystem::exists(candidate))
            {
                return candidate;
            }
        }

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

    return std::filesystem::path();
}

std::filesystem::path FindFirstExistingFile(
    const std::filesystem::path& directory,
    const std::initializer_list<const wchar_t*>& fileNames)
{
    for (const wchar_t* fileName : fileNames)
    {
        const std::filesystem::path path = directory / fileName;
        if (std::filesystem::exists(path))
        {
            return path;
        }
    }

    return std::filesystem::path();
}

bool CopyPayloadFromDirectory(
    const std::filesystem::path& sourceDirectory,
    const std::filesystem::path& installDirectory,
    SetupText* error)
{
    const std::filesystem::path dllPath = FindFirstExistingFile(sourceDirectory, {L"Sumite-Desktop.dll", L"TextService.dll"});
    const std::filesystem::path settingsPath = FindFirstExistingFile(sourceDirectory, {L"SumireSettings.exe"});
    const std::filesystem::path uninstallerPath = FindFirstExistingFile(sourceDirectory, {L"SumireUninstaller.exe"});
    const std::filesystem::path zenzServicePath = FindFirstExistingFile(sourceDirectory, {L"SumireZenzService.exe"});
    const std::filesystem::path aiPath = FindFirstExistingFile(sourceDirectory,{L"SumireDesktopAi.exe"});
    const std::filesystem::path romajiMapPath = FindExistingPathUpTree(
        sourceDirectory,
        {std::filesystem::path(L"romaji-hiragana.tsv"),
         std::filesystem::path(L"dictionaries") / L"romaji-hiragana.tsv"});
    const std::filesystem::path dictionariesPath = FindExistingPathUpTree(
        sourceDirectory,
        {std::filesystem::path(L"dictionaries")});
    const std::filesystem::path keymapsPath = FindExistingPathUpTree(
        sourceDirectory,
        {std::filesystem::path(L"keymaps")});
    const std::filesystem::path modelsPath = FindExistingPathUpTree(
        sourceDirectory,
        {std::filesystem::path(L"models")});

    if (dllPath.empty() || settingsPath.empty() || uninstallerPath.empty())
    {
        if (error != nullptr)
        {
            *error = {L"インストーラーと同じフォルダーに必要なファイルがありません。", L"Required installer payload files were not found next to the installer."};
        }
        return false;
    }

    if (!SumireInstallUtil::EnsureDirectory(installDirectory))
    {
        if (error != nullptr)
        {
            *error = {L"インストール先のフォルダーを作成できませんでした。", L"Failed to create the install directory."};
        }
        return false;
    }

    if (!SumireInstallUtil::CopyFileIntoDirectory(dllPath, installDirectory) ||
        !SumireInstallUtil::CopyFileIntoDirectory(settingsPath, installDirectory) ||
        !SumireInstallUtil::CopyFileIntoDirectory(uninstallerPath, installDirectory))
    {
        if (error != nullptr)
        {
            *error = {L"Sumire IME の本体ファイルをコピーできませんでした。", L"Failed to copy the main install files."};
        }
        return false;
    }

    if (!zenzServicePath.empty() &&
        !SumireInstallUtil::CopyFileIntoDirectory(zenzServicePath, installDirectory))
    {
        if (error != nullptr)
        {
            *error = {L"SumireZenzService.exe をコピーできませんでした。", L"Failed to copy SumireZenzService.exe."};
        }
        return false;
    }

    if (!aiPath.empty() && !SumireInstallUtil::CopyFileIntoDirectory(aiPath,installDirectory)) {
        if(error) *error = {L"SumireDesktopAi.exe をコピーできませんでした。", L"Failed to copy SumireDesktopAi.exe."};
        return false;
    }
    if (!romajiMapPath.empty() &&
        std::filesystem::exists(romajiMapPath) &&
        !SumireInstallUtil::CopyFileIntoDirectory(romajiMapPath, installDirectory))
    {
        if (error != nullptr)
        {
            *error = {L"romaji-hiragana.tsv をコピーできませんでした。", L"Failed to copy romaji-hiragana.tsv."};
        }
        return false;
    }

    if (!dictionariesPath.empty() &&
        std::filesystem::exists(dictionariesPath) &&
        !SumireInstallUtil::CopyDirectoryRecursive(dictionariesPath, installDirectory / L"dictionaries"))
    {
        if (error != nullptr)
        {
            *error = {L"辞書フォルダーをコピーできませんでした。", L"Failed to copy the dictionaries directory."};
        }
        return false;
    }

    if (!keymapsPath.empty() &&
        std::filesystem::exists(keymapsPath) &&
        !SumireInstallUtil::CopyDirectoryRecursive(keymapsPath, installDirectory / L"keymaps"))
    {
        if (error != nullptr)
        {
            *error = {L"キーマップのフォルダーをコピーできませんでした。", L"Failed to copy the keymaps directory."};
        }
        return false;
    }

    if (!modelsPath.empty() &&
        std::filesystem::exists(modelsPath) &&
        !SumireInstallUtil::CopyDirectoryRecursive(modelsPath, installDirectory / L"models"))
    {
        if (error != nullptr)
        {
            *error = {L"モデルのフォルダーをコピーできませんでした。", L"Failed to copy the models directory."};
        }
        return false;
    }

    return true;
}

std::wstring BuildDefaultZenzModelDownloadUrl()
{
    return std::wstring(kDefaultZenzModelRepo) + L"/resolve/main/ggml-model-Q5_K_M.gguf?download=true";
}

bool DownloadDefaultZenzModel(const std::filesystem::path& installDirectory, SetupText* error)
{
    const std::filesystem::path modelPath = installDirectory / kDefaultZenzModelRelativePath;
    std::error_code ec;
    if (std::filesystem::exists(modelPath, ec) && !ec)
    {
        return true;
    }

    if (!SumireInstallUtil::EnsureDirectory(modelPath.parent_path()))
    {
        if (error != nullptr)
        {
            *error = {L"モデルの保存先フォルダーを作成できませんでした。", L"Failed to create the model directory."};
        }
        return false;
    }

    const std::filesystem::path temporaryPath = modelPath.wstring() + L".download";
    std::filesystem::remove(temporaryPath, ec);
    ec.clear();

    const std::wstring downloadUrl = BuildDefaultZenzModelDownloadUrl();
    const HRESULT hr = URLDownloadToFileW(nullptr, downloadUrl.c_str(), temporaryPath.c_str(), 0, nullptr);
    if (FAILED(hr))
    {
        std::filesystem::remove(temporaryPath, ec);
        if (error != nullptr)
        {
            *error = {L"既定の zenz モデルをダウンロードできませんでした。", L"Failed to download the default zenz model."};
        }
        return false;
    }

    if (!MoveFileExW(temporaryPath.c_str(), modelPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        std::filesystem::remove(temporaryPath, ec);
        if (error != nullptr)
        {
            *error = {L"ダウンロードした zenz モデルを保存できませんでした。", L"Failed to place the downloaded zenz model."};
        }
        return false;
    }

    return true;
}

std::wstring BrowseForFolder(HWND owner, const std::wstring& currentPath)
{
    BROWSEINFOW browseInfo = {};
    browseInfo.hwndOwner = owner;
    browseInfo.lpszTitle = GetWizardState(owner)->english
        ? L"Choose the Sumire IME install folder."
        : L"Sumire IME のインストール先を選択してください。";
    browseInfo.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE itemIdList = SHBrowseForFolderW(&browseInfo);
    if (itemIdList == nullptr)
    {
        return currentPath;
    }

    wchar_t path[MAX_PATH] = {};
    if (!SHGetPathFromIDListW(itemIdList, path))
    {
        CoTaskMemFree(itemIdList);
        return currentPath;
    }

    CoTaskMemFree(itemIdList);
    return path;
}

void SetVisible(HWND hwnd, bool visible)
{
    ShowWindow(hwnd, visible ? SW_SHOWNA : SW_HIDE);
}

void UpdateWizardPage(HWND hwnd)
{
    WizardState* state = GetWizardState(hwnd);
    if (state == nullptr)
    {
        return;
    }

    const auto text = [state](const wchar_t* ja, const wchar_t* en) {
        return state->english ? en : ja;
    };
    const bool showOptions = state->page == WizardPage::Options;
    const bool installing = state->page == WizardPage::Progress;
    const bool finished = state->page == WizardPage::Finish;
    const HWND language = GetDlgItem(hwnd, IdLanguage);

    SetWindowTextW(hwnd, text(L"Sumire IME セットアップ", L"Sumire IME Setup"));
    SetWindowTextW(language, text(L"English", L"日本語"));
    SetWindowTextW(state->backButton, text(L"戻る", L"< Back"));
    SetWindowTextW(state->cancelButton, text(L"キャンセル", L"Cancel"));
    SetWindowTextW(state->installPathLabel, text(L"インストール先", L"Install folder"));
    SetWindowTextW(state->browseButton, text(L"参照…", L"Browse..."));
    SetWindowTextW(state->startMenuShortcutCheck, text(
        L"スタートメニューにショートカットを作成する", L"Create Start Menu shortcuts"));
    SetWindowTextW(state->desktopSettingsShortcutCheck, text(
        L"デスクトップに「Sumire 設定」のショートカットを作成する",
        L"Create a desktop shortcut for Sumire Settings"));
    SetWindowTextW(state->downloadModelCheck, text(
        L"インストール時に既定の zenz モデルをダウンロードする",
        L"Download the default zenz model during install"));
    SetWindowTextW(state->launchSettingsCheck, text(
        L"セットアップ終了後に「Sumire 設定」を開く", L"Open Sumire Settings after setup closes"));

    SetVisible(language, !installing);
    SetVisible(state->installPathLabel, showOptions);
    SetVisible(state->installPathEdit, showOptions);
    SetVisible(state->browseButton, showOptions);
    SetVisible(state->startMenuShortcutCheck, showOptions);
    SetVisible(state->desktopSettingsShortcutCheck, showOptions);
    SetVisible(state->downloadModelCheck, showOptions && state->allowModelDownloadDuringInstall);
    SetVisible(state->launchSettingsCheck, finished && state->installSucceeded);
    SetVisible(state->cancelButton, !installing && !finished);
    SetVisible(state->status, installing || (finished && !state->installSucceeded));
    EnableWindow(state->backButton, showOptions);
    EnableWindow(state->nextButton, !installing);

    switch (state->page)
    {
    case WizardPage::Welcome:
        SetWindowTextW(state->title, text(L"Sumire IME セットアップへようこそ",
                                          L"Welcome to the Sumire IME Setup Wizard"));
        SetWindowTextW(state->body, text(
            L"このパソコンに Sumire IME をインストールします。\r\n\r\n"
            L"「次へ」を押して、インストール先とショートカットを設定してください。",
            L"This wizard installs Sumire IME.\r\n\r\n"
            L"Choose Next to configure the install directory and shortcut options."));
        SetWindowTextW(state->nextButton, text(L"次へ", L"Next >"));
        break;

    case WizardPage::Options:
        SetWindowTextW(state->title, text(L"インストールの設定", L"Install options"));
        SetWindowTextW(state->body, state->allowModelDownloadDuringInstall
            ? text(L"インストール先と、作成するショートカットを選んでください。\r\n"
                   L"既定の zenz モデルも一緒にダウンロードできます。",
                   L"Choose where to install Sumire IME and whether to create shortcuts.\r\n"
                   L"You can also download the default zenz model during installation.")
            : text(L"インストール先と、作成するショートカットを選んでください。\r\n"
                   L"このモードでは既定の zenz モデルをダウンロードしません。",
                   L"Choose where to install Sumire IME and whether to create shortcuts.\r\n"
                   L"This installer will not download the default zenz model during installation."));
        SetWindowTextW(state->nextButton, text(L"インストール", L"Install"));
        break;

    case WizardPage::Progress:
        SetWindowTextW(state->title, text(L"インストール中", L"Installing"));
        SetWindowTextW(state->body, text(
            L"Sumire IME をインストールしています。完了するまでお待ちください。",
            L"Installing Sumire IME. Please wait until setup finishes."));
        SetWindowTextW(state->nextButton, text(L"次へ", L"Next >"));
        break;

    case WizardPage::Finish:
        if (state->installSucceeded)
        {
            SetWindowTextW(state->title, text(L"インストールが完了しました", L"Setup complete"));
            SetWindowTextW(state->body, text(
                L"Sumire IME をインストールしました。\r\n"
                L"IME が表示されない場合は、Windows からサインアウトして再度サインインしてください。",
                L"Sumire IME was installed successfully.\r\n"
                L"If needed, sign out and back in so Windows reloads the IME."));
        }
        else
        {
            SetWindowTextW(state->title, text(L"インストールに失敗しました", L"Setup failed"));
            SetWindowTextW(state->body, text(
                L"下のエラー内容を確認してから、もう一度お試しください。",
                L"Setup could not finish.\r\nReview the error below and try again."));
            SetWindowTextW(state->status, state->error.Get(state->english));
        }
        SetWindowTextW(state->nextButton, text(L"完了", L"Finish"));
        break;
    }
}

void SetInstallStatus(HWND statusWindow, const wchar_t* text)
{
    if (statusWindow != nullptr)
    {
        SetWindowTextW(statusWindow, text);
        UpdateWindow(statusWindow);
    }
}

void AppendInstallLog(const std::wstring& message)
{
    const std::filesystem::path logDirectory = SumireInstallUtil::GetDefaultInstallDirectory();
    std::error_code ec;
    std::filesystem::create_directories(logDirectory, ec);
    if (ec)
    {
        return;
    }

    std::wofstream log(logDirectory / L"install.log", std::ios::app);
    if (!log)
    {
        return;
    }

    std::time_t now = std::time(nullptr);
    std::tm localTime = {};
    localtime_s(&localTime, &now);

    wchar_t timestamp[32] = {};
    wcsftime(timestamp, ARRAYSIZE(timestamp), L"%Y-%m-%d %H:%M:%S", &localTime);
    log << L"[" << timestamp << L"] " << message << L"\n";
}

InstallResult ExecuteInstall(const InstallOptions& options, HWND statusWindow)
{
    InstallResult result;

    SetInstallStatus(statusWindow, options.english ? L"Starting setup..." : L"セットアップを開始しています…");

    const std::filesystem::path installerPath = SumireInstallUtil::GetExecutablePath();
    const std::filesystem::path sourceDirectory = SumireInstallUtil::GetExecutableDirectory();
    const std::filesystem::path installDirectory = options.installDirectory.empty()
        ? SumireInstallUtil::GetDefaultInstallDirectory()
        : options.installDirectory;

    const std::filesystem::path existingInstalledDll = FindFirstExistingFile(
        installDirectory,
        {L"Sumite-Desktop.dll", L"TextService.dll"});
    if (!existingInstalledDll.empty())
    {
        SumireInstallUtil::DeactivateTextServiceProfile();
        SumireInstallUtil::UnregisterTextServiceDll(existingInstalledDll);
    }

    SumireInstallUtil::StopProcessesByName(L"SumireZenzService.exe");
    SumireInstallUtil::StopProcessesByName(L"SumireDesktopAi.exe");

    bool hasEmbeddedPayload = false;
    bool success = CopyEmbeddedPayload(installerPath, installDirectory, &result.error, &hasEmbeddedPayload);
    if (!hasEmbeddedPayload)
    {
        success = CopyPayloadFromDirectory(sourceDirectory, installDirectory, &result.error);
    }

    if (success && options.downloadModelDuringInstall)
    {
        SetInstallStatus(statusWindow, options.english ? L"Downloading the default zenz model..."
                                                       : L"既定の zenz モデルをダウンロードしています…");
        success = DownloadDefaultZenzModel(installDirectory, &result.error);
    }

    const std::filesystem::path installedDll = FindFirstExistingFile(
        installDirectory,
        {L"Sumite-Desktop.dll", L"TextService.dll"});
    const std::filesystem::path installedSettings = installDirectory / L"SumireSettings.exe";
    const std::filesystem::path installedUninstaller = installDirectory / L"SumireUninstaller.exe";

    if (success && (installedDll.empty() || !SumireInstallUtil::RegisterTextServiceDll(installedDll)))
    {
        success = false;
        result.error = {L"IME の DLL を登録できませんでした。", L"Failed to register the IME DLL."};
    }

    if (success && !SumireInstallUtil::ActivateTextServiceProfile())
    {
        success = false;
        result.error = {L"IME のプロファイルを有効にできませんでした。", L"Failed to activate the IME profile."};
    }

    if (success && !SumireInstallUtil::WriteInstallMetadata(installDirectory, installedUninstaller))
    {
        success = false;
        result.error = {L"インストール情報を保存できませんでした。", L"Failed to write install metadata."};
    }

    if (success)
    {
        const std::filesystem::path startMenuSettingsShortcut =
            SumireInstallUtil::GetStartMenuShortcutPath(kSettingsShortcutFileName);
        const std::filesystem::path startMenuUninstallShortcut =
            SumireInstallUtil::GetStartMenuShortcutPath(kUninstallShortcutFileName);
        const std::filesystem::path desktopSettingsShortcut =
            SumireInstallUtil::GetDesktopShortcutPath(kSettingsShortcutFileName);

        if (options.createStartMenuShortcuts)
        {
            SumireInstallUtil::CreateShortcut(
                startMenuSettingsShortcut,
                installedSettings,
                options.english ? L"Open Sumire IME settings." : L"Sumire IME の設定を開きます。",
                installedSettings);
            SumireInstallUtil::CreateShortcut(
                startMenuUninstallShortcut,
                installedUninstaller,
                options.english ? L"Uninstall Sumire IME." : L"Sumire IME をアンインストールします。",
                installedUninstaller);
        }
        else
        {
            SumireInstallUtil::RemoveShortcut(startMenuSettingsShortcut);
            SumireInstallUtil::RemoveShortcut(startMenuUninstallShortcut);
        }

        if (options.createDesktopSettingsShortcut)
        {
            SumireInstallUtil::CreateShortcut(
                desktopSettingsShortcut,
                installedSettings,
                options.english ? L"Open Sumire IME settings." : L"Sumire IME の設定を開きます。",
                installedSettings);
        }
        else if (!options.preserveDesktopShortcut)
        {
            SumireInstallUtil::RemoveShortcut(desktopSettingsShortcut);
        }
    }

    if (!success && result.error.en[0] == L'\0')
    {
        result.error = {L"IME の DLL が使用中の可能性があります。Windows からサインアウトし、サインインし直してから再試行してください。", L"Install failed. The IME DLL may still be in use. Sign out of Windows and try again."};
    }

    result.success = success;
    result.installedSettingsPath = installedSettings;
    return result;
}

void RunInstall(HWND hwnd)
{
    WizardState* state = GetWizardState(hwnd);
    if (state == nullptr || state->installStarted)
    {
        return;
    }

    state->installStarted = true;

    wchar_t installPath[MAX_PATH] = {};
    GetWindowTextW(state->installPathEdit, installPath, ARRAYSIZE(installPath));
    state->installDirectory = installPath;
    state->createStartMenuShortcuts = IsChecked(state->startMenuShortcutCheck);
    state->createDesktopSettingsShortcut = IsChecked(state->desktopSettingsShortcutCheck);
    state->downloadModelDuringInstall =
        state->allowModelDownloadDuringInstall && IsChecked(state->downloadModelCheck);

    InstallOptions options;
    options.english = state->english;
    options.installDirectory = std::filesystem::path(state->installDirectory);
    options.createStartMenuShortcuts = state->createStartMenuShortcuts;
    options.createDesktopSettingsShortcut = state->createDesktopSettingsShortcut;
    options.downloadModelDuringInstall = state->downloadModelDuringInstall;

    const InstallResult result = ExecuteInstall(options, state->status);
    state->installedSettingsPath = result.installedSettingsPath.wstring();
    state->installSucceeded = result.success;
    state->installStarted = false;
    state->page = WizardPage::Finish;

    state->error = result.error;
    SetChecked(state->launchSettingsCheck, false);
    UpdateWizardPage(hwnd);
}

int RunSilentInstall(const InstallerOptions& parsedOptions)
{
    InstallOptions options;
    options.installDirectory = parsedOptions.installDirectory;
    options.createStartMenuShortcuts = parsedOptions.createStartMenuShortcuts;
    options.createDesktopSettingsShortcut = parsedOptions.createDesktopSettingsShortcut;
    options.preserveDesktopShortcut = parsedOptions.preserveDesktopShortcut;
    options.downloadModelDuringInstall = parsedOptions.allowModelDownloadDuringInstall;

    const InstallResult result = ExecuteInstall(options, nullptr);
    if (!result.success)
    {
        OutputDebugStringW((std::wstring(L"Sumire installer failed: ") + result.error.en + L"\r\n").c_str());
        AppendInstallLog(std::wstring(L"Silent install failed: ") + result.error.en);
        return 1;
    }

    AppendInstallLog(L"Silent install completed successfully.");
    return 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        {
            auto* state = new WizardState();
            const auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
            const auto* options = createStruct != nullptr
                ? static_cast<const InstallerOptions*>(createStruct->lpCreateParams)
                : nullptr;
            if (options != nullptr)
            {
                state->allowModelDownloadDuringInstall = options->allowModelDownloadDuringInstall;
                state->downloadModelDuringInstall = options->allowModelDownloadDuringInstall;
                state->createStartMenuShortcuts = options->createStartMenuShortcuts;
                state->createDesktopSettingsShortcut = options->createDesktopSettingsShortcut;
                if (!options->installDirectory.empty())
                {
                    state->installDirectory = options->installDirectory.wstring();
                }
            }
            if (state->installDirectory.empty())
            {
                state->installDirectory = SumireInstallUtil::GetDefaultInstallDirectory().wstring();
            }
            SetWizardState(hwnd, state);

            state->title = CreateWindowW(
                L"STATIC",
                L"",
                WS_CHILD | WS_VISIBLE,
                16,
                12,
                480,
                24,
                hwnd,
                ControlMenu(IdTitle),
                nullptr,
                nullptr);


            state->body = CreateWindowW(
                L"STATIC",
                L"",
                WS_CHILD | WS_VISIBLE,
                16,
                46,
                480,
                72,
                hwnd,
                ControlMenu(IdBody),
                nullptr,
                nullptr);

            state->installPathLabel = CreateWindowW(
                L"STATIC",
                L"",
                WS_CHILD,
                16,
                128,
                480,
                20,
                hwnd,
                ControlMenu(IdInstallPathLabel),
                nullptr,
                nullptr);

            state->installPathEdit = CreateWindowW(
                L"EDIT",
                state->installDirectory.c_str(),
                WS_CHILD | WS_BORDER | ES_AUTOHSCROLL,
                16,
                152,
                380,
                24,
                hwnd,
                ControlMenu(IdInstallPathEdit),
                nullptr,
                nullptr);

            state->browseButton = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | BS_PUSHBUTTON,
                406,
                152,
                90,
                24,
                hwnd,
                ControlMenu(IdBrowse),
                nullptr,
                nullptr);

            state->startMenuShortcutCheck = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | BS_AUTOCHECKBOX,
                16,
                188,
                480,
                24,
                hwnd,
                ControlMenu(IdStartMenuShortcutCheck),
                nullptr,
                nullptr);
            SetChecked(state->startMenuShortcutCheck, state->createStartMenuShortcuts);

            state->desktopSettingsShortcutCheck = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | BS_AUTOCHECKBOX,
                16,
                216,
                480,
                24,
                hwnd,
                ControlMenu(IdDesktopSettingsShortcutCheck),
                nullptr,
                nullptr);
            SetChecked(state->desktopSettingsShortcutCheck, state->createDesktopSettingsShortcut);

            state->downloadModelCheck = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | BS_AUTOCHECKBOX,
                16,
                244,
                480,
                24,
                hwnd,
                ControlMenu(IdDownloadModelCheck),
                nullptr,
                nullptr);
            SetChecked(state->downloadModelCheck, state->downloadModelDuringInstall);

            state->status = CreateWindowW(
                L"STATIC",
                L"",
                WS_CHILD | WS_VISIBLE,
                16,
                146,
                480,
                110,
                hwnd,
                ControlMenu(IdStatus),
                nullptr,
                nullptr);

            state->launchSettingsCheck = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | BS_AUTOCHECKBOX,
                16,
                146,
                480,
                24,
                hwnd,
                ControlMenu(IdLaunchSettingsCheck),
                nullptr,
                nullptr);

            state->backButton = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                180,
                336,
                92,
                28,
                hwnd,
                ControlMenu(IdBack),
                nullptr,
                nullptr);

            state->nextButton = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                282,
                336,
                108,
                28,
                hwnd,
                ControlMenu(IdNext),
                nullptr,
                nullptr);

            state->cancelButton = CreateWindowW(
                L"BUTTON",
                L"",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                400,
                336,
                96,
                28,
                hwnd,
                ControlMenu(IdCancel),
                nullptr,
                nullptr);

            CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                16, 336, 110, 28, hwnd, ControlMenu(IdLanguage), nullptr, nullptr);
            state->font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
            if (state->font)
            {
                for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
                    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), FALSE);
            }
            UpdateWizardPage(hwnd);
        }
        return 0;

    case WM_COMMAND:
        {
            WizardState* state = GetWizardState(hwnd);
            if (state == nullptr)
            {
                return 0;
            }

            switch (LOWORD(wParam))
            {
            case IdLanguage:
                if (state->page != WizardPage::Progress)
                {
                    state->english = !state->english;
                    UpdateWizardPage(hwnd);
                }
                return 0;

            case IdBrowse:
                {
                    wchar_t currentPath[MAX_PATH] = {};
                    GetWindowTextW(state->installPathEdit, currentPath, ARRAYSIZE(currentPath));
                    const std::wstring selected = BrowseForFolder(hwnd, currentPath);
                    SetWindowTextW(state->installPathEdit, selected.c_str());
                }
                return 0;

            case IdBack:
                if (state->page == WizardPage::Options)
                {
                    state->page = WizardPage::Welcome;
                    UpdateWizardPage(hwnd);
                }
                return 0;

            case IdNext:
                switch (state->page)
                {
                case WizardPage::Welcome:
                    state->page = WizardPage::Options;
                    UpdateWizardPage(hwnd);
                    return 0;

                case WizardPage::Options:
                    state->page = WizardPage::Progress;
                    UpdateWizardPage(hwnd);
                    PostMessageW(hwnd, WM_SUMIRE_START_INSTALL, 0, 0);
                    return 0;

                case WizardPage::Finish:
                    state->launchSettingsAfterFinish = IsChecked(state->launchSettingsCheck);
                    if (state->installSucceeded &&
                        state->launchSettingsAfterFinish &&
                        !state->installedSettingsPath.empty())
                    {
                        ShellExecuteW(
                            hwnd,
                            L"open",
                            state->installedSettingsPath.c_str(),
                            nullptr,
                            nullptr,
                            SW_SHOWNORMAL);
                    }

                    DestroyWindow(hwnd);
                    return 0;

                default:
                    return 0;
                }

            case IdCancel:
                DestroyWindow(hwnd);
                return 0;

            default:
                return 0;
            }
        }

    case WM_SUMIRE_START_INSTALL:
        RunInstall(hwnd);
        return 0;

    case WM_DESTROY:
        if (auto* state = GetWizardState(hwnd))
        {
            if (state->font) DeleteObject(state->font);
            delete state;
        }
        SetWizardState(hwnd, nullptr);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int commandShow)
{
    const InstallerOptions options = ParseInstallerOptions();
    if (options.silent)
    {
        return RunSilentInstall(options);
    }

    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    windowClass.lpszClassName = kWindowClassName;
    if (!RegisterClassW(&windowClass))
    {
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        0,
        kWindowClassName,
        L"Sumire IME セットアップ",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        530,
        420,
        nullptr,
        nullptr,
        instance,
        const_cast<InstallerOptions*>(&options));
    if (hwnd == nullptr)
    {
        return 1;
    }

    ShowWindow(hwnd, commandShow);
    UpdateWindow(hwnd);

    MSG message = {};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    return static_cast<int>(message.wParam);
}
