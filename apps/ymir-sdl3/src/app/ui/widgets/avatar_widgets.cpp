#include "avatar_widgets.hpp"

#include <app/services/graphics_service.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>
#include <app/user_profiles.hpp>

#include <stb_image.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <vector>

namespace app::ui::widgets {

namespace {

    constexpr int kAvatarSize = 160; // pixels of the texture

    // Colors for the circles without a photo, picked by the name
    constexpr ImU32 kColors[] = {IM_COL32(0x7C, 0x3A, 0xED, 255), IM_COL32(0x2F, 0x5F, 0xD0, 255),
                                 IM_COL32(0x0E, 0x9F, 0x6E, 255), IM_COL32(0xC2, 0x41, 0x0C, 255),
                                 IM_COL32(0xBE, 0x18, 0x5D, 255), IM_COL32(0x0E, 0x74, 0x90, 255)};

    std::string ToUTF8(const std::filesystem::path &path) {
        const auto u8 = path.u8string();
        return std::string{u8.begin(), u8.end()};
    }

    // First character of a UTF-8 text, in upper case for ASCII letters
    std::string Initial(const std::string &name) {
        if (name.empty()) {
            return {};
        }
        size_t len = 1;
        while (len < name.size() && (static_cast<unsigned char>(name[len]) & 0xC0) == 0x80) {
            ++len;
        }
        std::string first = name.substr(0, len);
        if (len == 1 && first[0] >= 'a' && first[0] <= 'z') {
            first[0] = static_cast<char>(first[0] - 'a' + 'A');
        }
        return first;
    }

} // namespace

AvatarCache::AvatarCache(SharedContext &context)
    : m_context(context) {}

AvatarCache::~AvatarCache() {
    Clear();
}

void AvatarCache::Clear() {
    if (auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>()) {
        for (auto &[_, entry] : m_entries) {
            if (entry.texture != gfx::kInvalidGUITextureHandle) {
                graphics->DestroyTexture(entry.texture);
            }
        }
    }
    m_entries.clear();
}

const AvatarCache::Entry *AvatarCache::Get(const std::filesystem::path &path) {
    if (path.empty()) {
        return nullptr;
    }
    const std::string key = ToUTF8(path);
    if (auto it = m_entries.find(key); it != m_entries.end()) {
        return it->second.failed ? nullptr : &it->second;
    }
    Entry &entry = m_entries[key];
    entry.failed = true;

    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    std::ifstream in{path, std::ios::binary};
    if (graphics == nullptr || !in) {
        return nullptr;
    }
    std::vector<char> fileData{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    int w = 0, h = 0, channels = 0;
    stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(fileData.data()),
                                            static_cast<int>(fileData.size()), &w, &h, &channels, 4);
    if (pixels == nullptr || w <= 0 || h <= 0) {
        if (pixels != nullptr) {
            stbi_image_free(pixels);
        }
        return nullptr;
    }

    // Center square of the photo, scaled to kAvatarSize with a box filter
    const int side = std::min(w, h);
    const int ox = (w - side) / 2;
    const int oy = (h - side) / 2;
    const int dst = std::min(kAvatarSize, side);
    auto data = std::make_shared<std::vector<uint8_t>>((size_t)dst * dst * 4);
    for (int y = 0; y < dst; ++y) {
        const int sy0 = oy + y * side / dst;
        const int sy1 = std::max(sy0 + 1, oy + (y + 1) * side / dst);
        for (int x = 0; x < dst; ++x) {
            const int sx0 = ox + x * side / dst;
            const int sx1 = std::max(sx0 + 1, ox + (x + 1) * side / dst);
            uint32_t sum[4] = {0, 0, 0, 0};
            for (int sy = sy0; sy < sy1; ++sy) {
                for (int sx = sx0; sx < sx1; ++sx) {
                    const stbi_uc *p = pixels + ((size_t)sy * w + sx) * 4;
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += p[c];
                    }
                }
            }
            const uint32_t count = (uint32_t)((sy1 - sy0) * (sx1 - sx0));
            uint8_t *out = data->data() + ((size_t)y * dst + x) * 4;
            for (int c = 0; c < 4; ++c) {
                out[c] = (uint8_t)(sum[c] / count);
            }
        }
    }
    stbi_image_free(pixels);

    auto result = graphics->CreateTexture(
        {
            .width = static_cast<uint32>(dst),
            .height = static_cast<uint32>(dst),
            .format = gfx::PixelFormat::R8G8B8A8_UNORM,
            .access = gfx::TextureAccess::Static,
            .filterMode = gfx::TextureFilterMode::Linear,
            .name = "[Visionmir] Profile photo",
        },
        [data, dst](gfx::GUITextureHandle, bool, void *out, size_t pitch) {
            auto *bytes = static_cast<uint8_t *>(out);
            for (int y = 0; y < dst; ++y) {
                std::memcpy(bytes + y * pitch, data->data() + (size_t)y * dst * 4, (size_t)dst * 4);
            }
        });
    if (!result) {
        return nullptr;
    }
    entry.texture = result.Value();
    entry.failed = false;
    return &entry;
}

void AvatarCache::DrawCircle(const Entry *entry, const std::string &name, float diameter, bool highlight) {
    DrawCircleAt(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), entry, name, diameter, highlight, 1.0f);
    ImGui::Dummy(ImVec2(diameter, diameter));
}

// Visionmir: the "Padrão" profile always shows the Visionmir icon on a navy circle
void AvatarCache::DrawDefaultAt(ImDrawList *drawList, ImVec2 pos, float diameter, bool highlight, float alpha) {
    auto fade = [alpha](ImU32 color) {
        const ImU32 a = (ImU32)((float)((color >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f));
        return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    };
    const ImVec2 center(pos.x + diameter * 0.5f, pos.y + diameter * 0.5f);
    const float radius = diameter * 0.5f;
    drawList->AddCircleFilled(center, radius, fade(IM_COL32(0x12, 0x1A, 0x33, 255)), 48);
    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    const auto &logo = m_context.images.ymirLogo;
    if (graphics != nullptr && logo.texture != gfx::kInvalidGUITextureHandle) {
        const float inset = diameter * 0.1f;
        drawList->AddImage(graphics->GetImGuiTextureID(logo.texture), ImVec2(pos.x + inset, pos.y + inset),
                           ImVec2(pos.x + diameter - inset, pos.y + diameter - inset), ImVec2(0, 0), ImVec2(1, 1),
                           fade(IM_COL32_WHITE));
    } else {
        const std::string label{ICON_MS_PERSON};
        ImFont *font = ImGui::GetFont();
        const float size = diameter * 0.5f;
        const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, label.c_str());
        drawList->AddText(font, size, ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f),
                          fade(IM_COL32_WHITE), label.c_str());
    }
    if (highlight) {
        drawList->AddCircle(center, radius + 1.0f, fade(IM_COL32(0x3D, 0x7B, 0xFF, 255)), 48, 2.0f);
    }
}

void AvatarCache::DrawAt(ImDrawList *drawList, ImVec2 pos, const std::string &profileName, float diameter,
                         float alpha) {
    if (profileName.empty()) {
        DrawDefaultAt(drawList, pos, diameter, false, alpha);
        return;
    }
    DrawCircleAt(drawList, pos, Get(user_profiles::PhotoPath(m_context, profileName)), profileName, diameter, false,
                 alpha);
}

void AvatarCache::DrawCircleAt(ImDrawList *drawList, ImVec2 pos, const Entry *entry, const std::string &name,
                               float diameter, bool highlight, float alpha) {
    auto fade = [alpha](ImU32 color) {
        const ImU32 a = (ImU32)((float)((color >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f));
        return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    };
    const ImVec2 center(pos.x + diameter * 0.5f, pos.y + diameter * 0.5f);
    const float radius = diameter * 0.5f;

    auto *graphics = m_context.serviceLocator.Get<services::GraphicsService>();
    if (entry != nullptr && graphics != nullptr) {
        drawList->AddImageRounded(graphics->GetImGuiTextureID(entry->texture), pos,
                                  ImVec2(pos.x + diameter, pos.y + diameter), ImVec2(0, 0), ImVec2(1, 1),
                                  fade(IM_COL32_WHITE), radius);
    } else {
        size_t hash = 0;
        for (char c : name) {
            hash = hash * 31 + static_cast<unsigned char>(c);
        }
        const ImU32 color = name.empty() ? IM_COL32(0x3A, 0x45, 0x66, 255) : kColors[hash % std::size(kColors)];
        drawList->AddCircleFilled(center, radius, fade(color), 48);
        const std::string label = name.empty() ? std::string{ICON_MS_PERSON} : Initial(name);
        ImFont *font = ImGui::GetFont();
        const float size = diameter * 0.5f;
        const ImVec2 textSize = font->CalcTextSizeA(size, FLT_MAX, 0.0f, label.c_str());
        drawList->AddText(font, size, ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f),
                          fade(IM_COL32_WHITE), label.c_str());
    }
    if (highlight) {
        drawList->AddCircle(center, radius + 1.0f, fade(IM_COL32(0x3D, 0x7B, 0xFF, 255)), 48, 2.0f);
    }
}

void AvatarCache::Draw(const std::string &profileName, float diameter, bool highlight) {
    if (profileName.empty()) {
        DrawDefaultAt(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), diameter, highlight, 1.0f);
        ImGui::Dummy(ImVec2(diameter, diameter));
        return;
    }
    DrawCircle(Get(user_profiles::PhotoPath(m_context, profileName)), profileName, diameter, highlight);
}

void AvatarCache::DrawFile(const std::filesystem::path &photo, const std::string &name, float diameter,
                           bool highlight) {
    DrawCircle(Get(photo), name, diameter, highlight);
}

} // namespace app::ui::widgets
