#include "user_profiles.hpp"

#include <app/i18n.hpp>
#include <app/profile_archive.hpp>

#include <app/events/emu_event_factory.hpp>
#include <app/services/save_state_service.hpp>
#include <app/settings.hpp>
#include <app/shared_context.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <fstream>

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

    constexpr const char *kLockFileName = ".visionmir-em-uso.txt";

    fs::path LocationsFile(SharedContext &ctx) {
        return ctx.profile.GetPath(ProfilePath::PersistentState) / "profile-locations.txt";
    }

    fs::path InternalFolder(SharedContext &ctx, const std::string &name) {
        return ctx.profile.GetPath(ProfilePath::Root) / "Save" / "Profiles" / ToPath(name);
    }

    void SaveLocations(SharedContext &ctx) {
        const fs::path file = LocationsFile(ctx);
        std::error_code ec{};
        fs::create_directories(file.parent_path(), ec);
        std::ofstream out{file, std::ios::trunc};
        out << "# Visionmir: perfis fora da pasta do Visionmir (nome|pasta)\n";
        for (const auto &[name, folder] : ctx.profile.GetExternalFolders()) {
            out << name << "|" << ToUTF8(folder) << "\n";
        }
    }

    std::string ThisPC() {
        for (const char *var : {"COMPUTERNAME", "HOSTNAME"}) {
            if (const char *value = std::getenv(var); value != nullptr && *value != '\0') {
                return value;
            }
        }
        return "PC";
    }

    std::string Now() {
        const std::time_t t = std::time(nullptr);
        std::tm tm{};
    #ifdef _WIN32
        localtime_s(&tm, &t);
    #else
        localtime_r(&t, &tm);
    #endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%d/%m %H:%M", &tm);
        return buf;
    }

    void WriteLock(SharedContext &ctx, const std::string &name) {
        if (name.empty() || ctx.profile.GetExternalFolder(name).empty()) {
            return; // only profiles outside the Visionmir folder can be used on another PC
        }
        std::ofstream out{ctx.profile.GetUserProfileFolder(name) / kLockFileName, std::ios::trunc};
        out << ThisPC() << "\n" << Now() << "\n";
    }

    void RemoveLock(SharedContext &ctx, const std::string &name) {
        if (name.empty()) {
            return;
        }
        const fs::path file = ctx.profile.GetUserProfileFolder(name) / kLockFileName;
        std::ifstream in{file};
        std::string pc;
        std::getline(in, pc);
        in.close();
        if (pc == ThisPC()) { // never removes another PC's mark
            std::error_code ec{};
            fs::remove(file, ec);
        }
    }

    // Copies a folder (with everything in it) and then removes the original. Works between drives.
    bool MoveFolder(const fs::path &from, const fs::path &to, std::string &error) {
        std::error_code ec{};
        if (fs::exists(to, ec) && !fs::is_empty(to, ec)) {
            error = TR("Já existe uma pasta com o nome do perfil no destino.");
            return false;
        }
        fs::create_directories(to, ec);
        ec.clear();
        fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) {
            error = TR("Não foi possível copiar os arquivos do perfil: ") + ec.message();
            std::error_code ec2{};
            fs::remove_all(to, ec2);
            return false;
        }
        fs::remove_all(from, ec); // the copy is done: a failure here only leaves the old files behind
        return true;
    }

} // namespace

void LoadLocations(SharedContext &ctx) {
    std::ifstream in{LocationsFile(ctx)};
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t bar = line.find('|');
        if (bar == std::string::npos || bar == 0 || bar + 1 >= line.size()) {
            continue;
        }
        ctx.profile.SetExternalFolder(line.substr(0, bar), ToPath(line.substr(bar + 1)));
    }
}

bool IsExternal(SharedContext &ctx, const std::string &name) {
    return !name.empty() && !ctx.profile.GetExternalFolder(name).empty();
}

void FolderStats(SharedContext &ctx, const std::string &name, uintmax_t &bytes, int &saveStates) {
    bytes = 0;
    saveStates = 0;
    std::error_code ec{};
    const fs::path folder = ctx.profile.GetUserProfileFolder(name);
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (it->is_regular_file(ec)) {
            bytes += it->file_size(ec);
            const std::string parent = ToUTF8(it->path().parent_path().parent_path().filename());
            if (parent == "States") {
                ++saveStates;
            }
        }
    }
}

bool Move(SharedContext &ctx, const std::string &name, const fs::path &destParent, std::string &error) {
    if (name.empty()) {
        return false;
    }
    const fs::path from = ctx.profile.GetUserProfileFolder(name);
    const fs::path to = destParent / ToPath(name);
    std::error_code ec{};
    if (fs::weakly_canonical(from, ec) == fs::weakly_canonical(to, ec)) {
        return true;
    }
    const bool inUse = ctx.profile.GetUserProfile() == name;
    if (inUse) {
        Use(ctx, ""); // release the files before moving them
    }
    if (!MoveFolder(from, to, error)) {
        if (inUse) {
            Use(ctx, name);
        }
        return false;
    }
    ctx.profile.SetExternalFolder(name, to);
    SaveLocations(ctx);
    if (inUse) {
        Use(ctx, name);
    }
    return true;
}

bool MoveBack(SharedContext &ctx, const std::string &name, std::string &error) {
    if (!IsExternal(ctx, name)) {
        return true;
    }
    const bool inUse = ctx.profile.GetUserProfile() == name;
    if (inUse) {
        Use(ctx, "");
    }
    const fs::path from = ctx.profile.GetExternalFolder(name);
    std::error_code ec{};
    fs::remove(from / kLockFileName, ec);
    if (!MoveFolder(from, InternalFolder(ctx, name), error)) {
        if (inUse) {
            Use(ctx, name);
        }
        return false;
    }
    ctx.profile.SetExternalFolder(name, {});
    SaveLocations(ctx);
    if (inUse) {
        Use(ctx, name);
    }
    return true;
}

bool OpenFromFolder(SharedContext &ctx, const fs::path &folder, std::string &name, std::string &error) {
    std::error_code ec{};
    if (!fs::is_directory(folder, ec)) {
        error = TR("Pasta não encontrada.");
        return false;
    }
    fs::path clean = folder;
    while (!clean.empty() && !clean.has_filename()) {
        clean = clean.parent_path();
    }
    name = ToUTF8(clean.filename());
    const char *problem = nullptr;
    if (!CheckName(ctx, name, problem)) {
        error = problem != nullptr ? problem : TR("Nome de perfil inválido.");
        return false;
    }
    ctx.profile.SetExternalFolder(name, clean);
    SaveLocations(ctx);
    return true;
}

bool Export(SharedContext &ctx, const std::string &name, const fs::path &zipPath, bool includeStates,
            std::string &error) {
    if (name.empty()) {
        return false;
    }
    return profile_archive::Export(ctx.profile.GetUserProfileFolder(name), name, zipPath, includeStates, error);
}

bool Import(SharedContext &ctx, const fs::path &zipPath, const std::string &name, std::string &error) {
    const char *problem = nullptr;
    if (!CheckName(ctx, name, problem)) {
        error = problem != nullptr ? problem : TR("Nome de perfil inválido.");
        return false;
    }
    const fs::path folder = InternalFolder(ctx, name);
    std::error_code ec{};
    if (fs::exists(folder, ec)) {
        error = TR("Já existe um perfil com esse nome.");
        return false;
    }
    if (!profile_archive::Extract(zipPath, folder, error)) {
        fs::remove_all(folder, ec);
        return false;
    }
    return true;
}

bool OtherPCLock(SharedContext &ctx, const std::string &name, LockInfo &info) {
    if (!IsExternal(ctx, name)) {
        return false;
    }
    std::ifstream in{ctx.profile.GetUserProfileFolder(name) / kLockFileName};
    if (!in) {
        return false;
    }
    std::getline(in, info.pc);
    std::getline(in, info.since);
    for (auto *s : {&info.pc, &info.since}) {
        if (!s->empty() && s->back() == '\r') {
            s->pop_back();
        }
    }
    return !info.pc.empty() && info.pc != ThisPC();
}

void RequestUse(SharedContext &ctx, const std::string &name) {
    LockInfo info{};
    if (OtherPCLock(ctx, name, info)) {
        ctx.profileLockAsk = {.name = name, .pc = info.pc, .since = info.since};
        return;
    }
    Use(ctx, name);
}

void ReleaseLock(SharedContext &ctx) {
    RemoveLock(ctx, ctx.profile.GetUserProfile());
}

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
    // Visionmir: and the ones moved out of the Visionmir folder
    for (const auto &[name, folder] : ctx.profile.GetExternalFolders()) {
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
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
    const fs::path external = ctx.profile.GetExternalFolder(from);
    const fs::path newFolder =
        external.empty() ? ctx.profile.GetUserProfileFolder(to) : external.parent_path() / ToPath(to);
    fs::rename(ctx.profile.GetUserProfileFolder(from), newFolder, ec);
    if (!ec && !external.empty()) {
        ctx.profile.SetExternalFolder(from, {});
        ctx.profile.SetExternalFolder(to, newFolder);
        SaveLocations(ctx);
    }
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
    if (IsExternal(ctx, name)) {
        ctx.profile.SetExternalFolder(name, {});
        SaveLocations(ctx);
    }
    return true;
}

void Use(SharedContext &ctx, const std::string &name) {
    auto &settings = ctx.serviceLocator.GetRequired<Settings>();
    const bool changed = ctx.profile.GetUserProfile() != name;

    const fs::path oldInternal = ctx.profile.GetPath(ProfilePath::InternalBackups);
    const fs::path oldCartridge = ctx.profile.GetPath(ProfilePath::CartridgeBackups);
    RemoveLock(ctx, ctx.profile.GetUserProfile());
    ctx.profile.SetUserProfile(name);
    WriteLock(ctx, name);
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
    LoadLocations(ctx);
    auto &settings = ctx.serviceLocator.GetRequired<Settings>();
    const std::string wanted = settings.general.profile;
    if (wanted.empty()) {
        return;
    }
    std::error_code ec{};
    LockInfo lock{};
    if (OtherPCLock(ctx, wanted, lock)) {
        // Visionmir: open on another PC: start with Padrão and ask
        ctx.profile.SetUserProfile(wanted);
        Use(ctx, "");
        ctx.profileLockAsk = {.name = wanted, .pc = lock.pc, .since = lock.since};
        return;
    }
    if (fs::is_directory(ctx.profile.GetUserProfileFolder(wanted), ec)) {
        WriteLock(ctx, wanted);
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
