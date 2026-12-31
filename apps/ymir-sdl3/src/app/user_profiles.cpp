#include "user_profiles.hpp"

#include <app/i18n.hpp>

#include <app/events/emu_event_factory.hpp>
#include <app/services/save_state_service.hpp>
#include <app/settings.hpp>
#include <app/shared_context.hpp>

#include <algorithm>
#include <array>

namespace fs = std::filesystem;

namespace app::user_profiles {

namespace {

    constexpr std::array<std::string_view, 3> kPhotoExtensions = {".png", ".jpg", ".jpeg"};

    fs::path ToPath(const std::string &text) {
        return fs::path{std::u8string{text.begin(), text.end()}};
    }

    std::string ToUTF8(const fs::path &path) {
        const auto u8 = path.u8string();
        return std::string{u8.begin(), u8.end()};
    }

    void RemoveOldPhotos(const fs::path &folder) {
        std::error_code ec{};
        for (auto ext : kPhotoExtensions) {
            fs::remove(folder / fs::path{"avatar"}.concat(ext), ec);
        }
    }

    bool CopyPhoto(const fs::path &folder, const fs::path &photo, std::string &error) {
        if (photo.empty()) {
            return true;
        }
        std::string ext = ToUTF8(photo.extension());
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (std::find(kPhotoExtensions.begin(), kPhotoExtensions.end(), ext) == kPhotoExtensions.end()) {
            error = TR("A foto precisa ser PNG ou JPG.");
            return false;
        }
        std::error_code ec{};
        RemoveOldPhotos(folder);
        fs::copy_file(photo, folder / fs::path{"avatar"}.concat(ext), fs::copy_options::overwrite_existing, ec);
        if (ec) {
            error = TR("Não foi possível copiar a foto: ") + ec.message();
            return false;
        }
        return true;
    }

    // Settings that hold absolute paths of save files follow the profile: a path inside the old profile's folder
    // moves to the same place in the new one
    void RemapPath(fs::path &path, const fs::path &oldDir, const fs::path &newDir) {
        if (path.empty()) {
            return;
        }
        std::error_code ec{};
        const fs::path rel = fs::relative(fs::weakly_canonical(path, ec), fs::weakly_canonical(oldDir, ec), ec);
        if (ec || rel.empty() || ToUTF8(rel).starts_with("..")) {
            return;
        }
        path = newDir / rel;
    }

} // namespace

std::vector<std::string> List(SharedContext &ctx) {
    std::vector<std::string> names;
    const fs::path root = ctx.profile.GetPath(ProfilePath::Root) / "Save" / "Profiles";
    std::error_code ec{};
    if (!fs::is_directory(root, ec)) {
        return names;
    }
    for (const auto &entry : fs::directory_iterator(root, ec)) {
        if (entry.is_directory(ec)) {
            names.push_back(ToUTF8(entry.path().filename()));
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

fs::path PhotoPath(SharedContext &ctx, const std::string &name) {
    if (name.empty()) {
        return {};
    }
    const fs::path folder = ctx.profile.GetUserProfileFolder(name);
    std::error_code ec{};
    for (auto ext : kPhotoExtensions) {
        const fs::path path = folder / fs::path{"avatar"}.concat(ext);
        if (fs::is_regular_file(path, ec)) {
            return path;
        }
    }
    return {};
}

size_t CountChars(std::string_view text) {
    size_t count = 0;
    for (unsigned char c : text) {
        if ((c & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}

bool CheckName(SharedContext &ctx, std::string_view name, const char *&error, std::string_view ignore) {
    std::string_view trimmed = name;
    while (!trimmed.empty() && trimmed.front() == ' ') {
        trimmed.remove_prefix(1);
    }
    while (!trimmed.empty() && trimmed.back() == ' ') {
        trimmed.remove_suffix(1);
    }
    if (trimmed.empty()) {
        error = "Digite um nome.";
        return false;
    }
    if (CountChars(trimmed) > kMaxNameLength) {
        error = TR("O nome pode ter até 12 caracteres.");
        return false;
    }
    if (trimmed.find_first_of("\\/:*?\"<>|") != std::string_view::npos || trimmed == "." || trimmed == ".." ||
        trimmed.back() == '.') {
        error = TR("O nome não pode ter \\ / : * ? \" < > |");
        return false;
    }
    if (trimmed == ignore) {
        return true;
    }
    for (const auto &existing : List(ctx)) {
        std::string a{existing}, b{trimmed};
        std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (a == b) {
            error = TR("Já existe um perfil com esse nome.");
            return false;
        }
    }
    return true;
}

bool Create(SharedContext &ctx, const std::string &name, const fs::path &photo, std::string &error) {
    const fs::path folder = ctx.profile.GetUserProfileFolder(name);
    std::error_code ec{};
    fs::create_directories(folder, ec);
    if (ec) {
        error = TR("Não foi possível criar a pasta do perfil: ") + ec.message();
        return false;
    }
    return CopyPhoto(folder, photo, error);
}

bool Rename(SharedContext &ctx, const std::string &from, const std::string &to, std::string &error) {
    if (from == to) {
        return true;
    }
    const bool inUse = ctx.profile.GetUserProfile() == from;
    if (inUse) {
        Use(ctx, ""); // release the files before moving the folder
    }
    std::error_code ec{};
    fs::rename(ctx.profile.GetUserProfileFolder(from), ctx.profile.GetUserProfileFolder(to), ec);
    if (ec) {
        error = TR("Não foi possível renomear o perfil: ") + ec.message();
        if (inUse) {
            Use(ctx, from);
        }
        return false;
    }
    if (inUse) {
        Use(ctx, to);
    }
    return true;
}

bool SetPhoto(SharedContext &ctx, const std::string &name, const fs::path &photo, std::string &error) {
    const fs::path folder = ctx.profile.GetUserProfileFolder(name);
    if (photo.empty()) {
        RemoveOldPhotos(folder);
        return true;
    }
    return CopyPhoto(folder, photo, error);
}

bool Remove(SharedContext &ctx, const std::string &name, std::string &error) {
    if (name.empty()) {
        return false;
    }
    if (ctx.profile.GetUserProfile() == name) {
        Use(ctx, "");
    }
    std::error_code ec{};
    fs::remove_all(ctx.profile.GetUserProfileFolder(name), ec);
    if (ec) {
        error = TR("Não foi possível apagar o perfil: ") + ec.message();
        return false;
    }
    return true;
}

void Use(SharedContext &ctx, const std::string &name) {
    auto &settings = ctx.serviceLocator.GetRequired<Settings>();
    const bool changed = ctx.profile.GetUserProfile() != name;

    const fs::path oldInternal = ctx.profile.GetPath(ProfilePath::InternalBackups);
    const fs::path oldCartridge = ctx.profile.GetPath(ProfilePath::CartridgeBackups);
    ctx.profile.SetUserProfile(name);
    std::error_code ec{};
    ctx.profile.CreateFolders(ec);
    const fs::path newInternal = ctx.profile.GetPath(ProfilePath::InternalBackups);
    const fs::path newCartridge = ctx.profile.GetPath(ProfilePath::CartridgeBackups);

    RemapPath(settings.system.internalBackupRAMImagePath, oldInternal, newInternal);
    RemapPath(settings.cartridge.backupRAM.imagePath, oldCartridge, newCartridge);
    settings.general.profile = name;
    settings.MakeDirty();

    if (!changed) {
        return;
    }
    // The game that is open used the old profile's saves: close it, then load the new profile's saves
    ctx.homeRequested = true;
    ctx.EnqueueEvent(events::emu::EjectDisc());
    ctx.EnqueueEvent(events::emu::LoadInternalBackupMemory());
    if (settings.cartridge.type == Settings::Cartridge::Type::BackupRAM) {
        ctx.EnqueueEvent(events::emu::InsertCartridgeFromSettings());
    }
    if (auto *saves = ctx.serviceLocator.Get<services::SaveStateService>()) {
        saves->LoadSaveStates();
    }
}

void ApplyFromSettings(SharedContext &ctx) {
    auto &settings = ctx.serviceLocator.GetRequired<Settings>();
    const std::string wanted = settings.general.profile;
    if (wanted.empty()) {
        return;
    }
    std::error_code ec{};
    if (fs::is_directory(ctx.profile.GetUserProfileFolder(wanted), ec)) {
        // The settings were saved with this profile in use, so their save paths already point to it
        ctx.profile.SetUserProfile(wanted);
        ctx.profile.CreateFolders(ec);
        return;
    }
    // The profile was removed outside the emulator: back to Padrão
    ctx.profile.SetUserProfile(wanted);
    Use(ctx, "");
}

} // namespace app::user_profiles
