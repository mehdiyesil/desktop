// Diagnostic tool: finds out how Windows accepts a Cloud Files item property definition.
// Registers temporary NCTEST sync roots, prints their registry keys and removes them again.
#include <windows.h>
#include <unknwn.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Provider.h>
#include <winrt/Windows.Storage.Streams.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace winrt;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Provider;

static const std::string baseKey = "HKLM\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\SyncRootManager\\";

static void report(const wchar_t *label, hresult_error const &e)
{
    std::wcout << label << L" FAILED 0x" << std::hex << static_cast<uint32_t>(e.code()) << std::dec << L" " << e.message().c_str() << L"\n";
}

static void addDefinition(StorageProviderSyncRootInfo const &info)
{
    StorageProviderItemPropertyDefinition definition;
    definition.Id(2);
    definition.DisplayNameResource(L"Nextcloud tags");
    info.StorageProviderItemPropertyDefinitions().Append(definition);
}

static bool tryRegister(const wchar_t *label, StorageProviderSyncRootInfo const &info)
{
    try {
        StorageProviderSyncRootManager::Register(info);
        std::wcout << label << L": Register OK\n";
        return true;
    } catch (hresult_error const &e) {
        report(label, e);
        return false;
    }
}

static void dumpRegistry(hstring const &id)
{
    const auto command = "reg query \"" + baseKey + to_string(id) + "\" /s";
    std::system(command.c_str());
}

static void scratchRoot(const wchar_t *label, std::wstring const &id, StorageProviderSyncRootInfo const &real)
{
    std::wcout << L"\n===== " << label << L" : " << id << L" =====\n";
    const auto dir = std::filesystem::temp_directory_path() / (L"nctest-" + std::to_wstring(GetTickCount64()));
    std::filesystem::create_directories(dir);
    try {
        StorageProviderSyncRootInfo info;
        info.Id(id);
        info.Path(StorageFolder::GetFolderFromPathAsync(dir.wstring()).get());
        info.DisplayNameResource(L"NCTEST");
        info.IconResource(real.IconResource());
        info.Version(L"1");
        info.HydrationPolicy(real.HydrationPolicy());
        info.HydrationPolicyModifier(real.HydrationPolicyModifier());
        info.PopulationPolicy(real.PopulationPolicy());
        info.InSyncPolicy(real.InSyncPolicy());
        info.HardlinkPolicy(real.HardlinkPolicy());
        info.ProtectionMode(real.ProtectionMode());
        info.AllowPinning(true);
        std::vector<uint8_t> context{1, 2, 3, 4};
        info.Context(Windows::Security::Cryptography::CryptographicBuffer::CreateFromByteArray(context));
        addDefinition(info);
        if (tryRegister(label, info)) {
            dumpRegistry(info.Id());
            const auto back = StorageProviderSyncRootManager::GetSyncRootInformationForId(info.Id());
            std::wcout << L"Definitions read back: " << back.StorageProviderItemPropertyDefinitions().Size() << L"\n";
        }
    } catch (hresult_error const &e) {
        report(label, e);
    }
    try {
        StorageProviderSyncRootManager::Unregister(id);
    } catch (hresult_error const &) {
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

int main()
{
    init_apartment();
    try {
        StorageProviderSyncRootInfo real{nullptr};
        for (auto const &root : StorageProviderSyncRootManager::GetCurrentSyncRoots()) {
            if (std::wstring(root.Id()).rfind(L"Nextcloud!", 0) == 0) {
                real = root;
                break;
            }
        }
        if (!real) {
            std::wcout << L"No Nextcloud sync root found.\n";
            return 1;
        }
        const std::wstring realId{real.Id()};
        std::wcout << L"Real sync root: " << realId << L"\n";
        const auto first = realId.find(L'!');
        const auto second = realId.find(L'!', first + 1);
        const auto sid = realId.substr(first + 1, second - first - 1);

        scratchRoot(L"T1 three-part id", L"NCTEST!" + sid + L"!acct", real);
        scratchRoot(L"T2 four-part id", L"NCTEST!" + sid + L"!acct!1", real);

        std::wcout << L"\n===== T3 real root, unchanged =====\n";
        tryRegister(L"T3", StorageProviderSyncRootManager::GetSyncRootInformationForId(real.Id()));
    } catch (hresult_error const &e) {
        report(L"main", e);
        return 2;
    }
    std::wcout << L"\nDone.\n";
    return 0;
}
