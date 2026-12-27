#pragma once

// Visionmir: interface languages. The texts in the code are written in Portuguese (Brazil); TR() looks each one up in
// the translation table and gives it in the chosen language. Texts missing from the table stay in Portuguese.
//
// ImGui IDs are kept: in "Texto##id" or "Texto###id" only the part before "##" is translated.

#include <ymir/core/types.hpp>

#include <array>
#include <string_view>

namespace app::i18n {

enum class Language : int { Portuguese = 0, English = 1, Spanish = 2 };

inline constexpr int kNumLanguages = 3;

// Names shown in the language list, each in its own language
inline constexpr std::array<const char *, kNumLanguages> kLanguageNames = {"Português (Brasil)", "English", "Español"};

void SetLanguage(Language language);
Language GetLanguage();

// The text in the current language. The pointer stays valid until the language changes.
const char *Tr(const char *text);

} // namespace app::i18n

#define TR(text) ::app::i18n::Tr(text)
