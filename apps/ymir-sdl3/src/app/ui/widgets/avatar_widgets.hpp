#pragma once

// Visionmir: round profile photos. Without a photo, the circle shows the name's first letter. The "Padrão" profile always
// shows the Visionmir icon.

#include <app/shared_context.hpp>
#include <app/services/gfx/gfx_types.hpp>

#include <imgui.h>

#include <filesystem>
#include <string>
#include <unordered_map>

namespace app::ui::widgets {

class AvatarCache {
public:
    explicit AvatarCache(SharedContext &context);
    ~AvatarCache();

    // Draws the avatar of a profile ("" = Padrão) as a circle at the cursor, as an item of the given diameter
    void Draw(const std::string &profileName, float diameter, bool highlight = false);

    // Draws the avatar of an image file (e.g. the photo picked for a new profile)
    void DrawFile(const std::filesystem::path &photo, const std::string &name, float diameter, bool highlight = false);

    // Visionmir: draws a profile's circle on any draw list (no layout item), faded by alpha (0 to 1)
    void DrawAt(ImDrawList *drawList, ImVec2 pos, const std::string &profileName, float diameter, float alpha = 1.0f);

    // Forgets the loaded photos (after a photo was changed)
    void Clear();

private:
    struct Entry {
        gfx::GUITextureHandle texture = gfx::kInvalidGUITextureHandle;
        bool failed = false;
    };

    SharedContext &m_context;
    std::unordered_map<std::string, Entry> m_entries;

    const Entry *Get(const std::filesystem::path &path);
    void DrawDefaultAt(ImDrawList *drawList, ImVec2 pos, float diameter, bool highlight, float alpha);
    void DrawCircle(const Entry *entry, const std::string &name, float diameter, bool highlight);
    void DrawCircleAt(ImDrawList *drawList, ImVec2 pos, const Entry *entry, const std::string &name, float diameter,
                      bool highlight, float alpha);
};

} // namespace app::ui::widgets
