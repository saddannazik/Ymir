#pragma once

// Visionmir: "Exportar perfil" / "Importar perfil": a profile's folder in a plain .zip file (Windows can open it).

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace app::profile_archive {

// Writes the folder to a .zip, everything under "<rootName>/". Without includeStates, the States folder is left out.
bool Export(const std::filesystem::path &folder, const std::string &rootName, const std::filesystem::path &zipPath,
            bool includeStates, std::string &error);

struct Info {
    std::string rootName;           // name of the folder inside the .zip (the profile's name)
    uintmax_t bytes = 0;            // size of the files
    int saveStates = 0;             // files in States/
    std::vector<unsigned char> photo; // avatar.png/.jpg, if there is one
};

// Reads what a .zip made by Export (or zipped by hand) holds
bool Read(const std::filesystem::path &zipPath, Info &info, std::string &error);

// Extracts the files under the root folder of the .zip into destFolder
bool Extract(const std::filesystem::path &zipPath, const std::filesystem::path &destFolder, std::string &error);

} // namespace app::profile_archive
