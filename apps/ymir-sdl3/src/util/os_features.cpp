#include "os_features.hpp"

#if defined(_WIN32)
    #include <dwmapi.h>
    #include <fileapi.h>
#endif

#include <SDL3/SDL_video.h>

namespace util::os {

void ConfigureWindowDecorations(SDL_Window *window) {
#if defined(_WIN32)
    SDL_PropertiesID props = SDL_GetWindowProperties(window);
    auto hwnd =
        static_cast<HWND>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, INVALID_HANDLE_VALUE));
    DWM_WINDOW_CORNER_PREFERENCE cornerPref = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
#endif
}

void SetTitleBarColor(SDL_Window *window, bool useDefault, unsigned int captionRGB, unsigned int textRGB) {
#if defined(_WIN32)
    SDL_PropertiesID props = SDL_GetWindowProperties(window);
    auto hwnd =
        static_cast<HWND>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, INVALID_HANDLE_VALUE));
    if (hwnd == nullptr || hwnd == INVALID_HANDLE_VALUE) {
        return;
    }
    // DWMWA_CAPTION_COLOR (35) and DWMWA_TEXT_COLOR (36) exist from Windows 11 on; 0xFFFFFFFF = system default
    constexpr DWORD kCaptionColor = 35;
    constexpr DWORD kTextColor = 36;
    auto toColorRef = [](unsigned int rgb) -> COLORREF {
        return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    };
    COLORREF caption = useDefault ? 0xFFFFFFFF : toColorRef(captionRGB);
    COLORREF text = useDefault ? 0xFFFFFFFF : toColorRef(textRGB);
    DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, kTextColor, &text, sizeof(text));
#else
    (void)window;
    (void)useDefault;
    (void)captionRGB;
    (void)textRGB;
#endif
}

void SetTitleBarIcon(SDL_Window *window, bool transparent) {
#if defined(_WIN32)
    SDL_PropertiesID props = SDL_GetWindowProperties(window);
    auto hwnd =
        static_cast<HWND>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, INVALID_HANDLE_VALUE));
    if (hwnd == nullptr || hwnd == INVALID_HANDLE_VALUE) {
        return;
    }
    // Icons from the executable's resources (res/ymir.rc): IDI_ICON1 = main, IDI_ICON2 = transparent
    const int w = GetSystemMetrics(SM_CXSMICON);
    const int h = GetSystemMetrics(SM_CYSMICON);
    auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), transparent ? L"IDI_ICON2" : L"IDI_ICON1",
                                              IMAGE_ICON, w, h, LR_DEFAULTCOLOR | LR_SHARED));
    if (icon != nullptr) {
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    }
#else
    (void)window;
    (void)transparent;
#endif
}

void SetFileHidden(std::filesystem::path path, bool hidden) {
#if defined(_WIN32)
    DWORD attrs = GetFileAttributesW(path.wstring().c_str());
    const bool isHidden = attrs & FILE_ATTRIBUTE_HIDDEN;
    if (isHidden != hidden) {
        attrs ^= FILE_ATTRIBUTE_HIDDEN;
        SetFileAttributesW(path.wstring().c_str(), attrs);
    }
#endif
}

} // namespace util::os
