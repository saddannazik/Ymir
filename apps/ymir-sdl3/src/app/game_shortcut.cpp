#include "game_shortcut.hpp"

#include <app/i18n.hpp>

#ifdef _WIN32

    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>

    #include <objbase.h>
    #include <shellapi.h>
    #include <shlobj.h>
    #include <shobjidl.h>

    #include <ymir/util/process.hpp>

    #include <cstring>

namespace fs = std::filesystem;

namespace app {

// Visionmir: shortcut on the desktop that opens the emulator with the game ("-d <game>")
bool CreateGameShortcut(const fs::path &gamePath, const std::string &title, std::string &error,
                        const fs::path &iconPath) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(init);

    PWSTR desktop = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &desktop))) {
        error = TR("Área de Trabalho não encontrada");
        if (uninit) {
            CoUninitialize();
        }
        return false;
    }
    fs::path desktopPath{desktop};
    CoTaskMemFree(desktop);

    // File name from the game title, without the characters Windows doesn't accept
    std::string safe;
    for (char c : title) {
        safe += std::strchr("\\/:*?\"<>|", c) != nullptr ? ' ' : c;
    }
    if (safe.empty()) {
        safe = "Jogo";
    }
    const fs::path linkPath = desktopPath / fs::path{std::u8string{safe.begin(), safe.end()}}.concat(".lnk");

    const fs::path exe = util::GetCurrentProcessExecutablePath();
    const std::wstring args = L"-d \"" + gamePath.wstring() + L"\"";

    bool ok = false;
    IShellLinkW *link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   reinterpret_cast<void **>(&link)))) {
        link->SetPath(exe.wstring().c_str());
        link->SetArguments(args.c_str());
        link->SetWorkingDirectory(exe.parent_path().wstring().c_str());
        if (!iconPath.empty()) {
            link->SetIconLocation(iconPath.wstring().c_str(), 0); // Visionmir: the game's cover
        } else {
            link->SetIconLocation(exe.wstring().c_str(), 0);
        }
        link->SetDescription(L"Visionmir");
        IPersistFile *file = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file)))) {
            ok = SUCCEEDED(file->Save(linkPath.wstring().c_str(), TRUE));
            file->Release();
        }
        link->Release();
    }
    if (!ok) {
        error = TR("o Windows recusou criar o arquivo");
    }
    if (uninit) {
        CoUninitialize();
    }
    return ok;
}

bool OpenFolderInExplorer(const fs::path &folder) {
    const std::wstring path = folder.lexically_normal().make_preferred().wstring();
    const HINSTANCE result = ShellExecuteW(nullptr, L"explore", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) > 32) {
        return true;
    }
    const HINSTANCE result2 = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result2) > 32;
}

} // namespace app

#endif
