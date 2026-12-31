#include "game_config.hpp"

#include <fstream>
#include <string>
#include <system_error>

namespace app {

namespace {

    struct Field {
        const char *key;
        int GameConfig::*member;
    };

    // port1/port2 are handled apart (array)
    constexpr Field kFields[] = {
        {"multitap", &GameConfig::multitap},
        {"cartucho", &GameConfig::cartridge},
        {"regiao", &GameConfig::region},
        {"filtro", &GameConfig::imageFilter},
        {"scanlines", &GameConfig::scanlines},
        {"scanlines_forca", &GameConfig::scanlinesIntensity},
        {"brilho", &GameConfig::brightness},
        {"contraste", &GameConfig::contrast},
        {"cache_sh2", &GameConfig::sh2Cache},
        {"velocidade_cd", &GameConfig::cdSpeed},
    };

} // namespace

bool GameConfig::Any() const {
    if (portType[0] >= 0 || portType[1] >= 0) {
        return true;
    }
    for (const auto &f : kFields) {
        if (this->*f.member >= 0) {
            return true;
        }
    }
    return false;
}

bool GameConfig::NeedsReset() const {
    return cartridge >= 0 || region >= 0 || sh2Cache >= 0;
}

GameConfig LoadGameConfig(const std::filesystem::path &file) {
    GameConfig config{};
    std::ifstream in{file};
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, eq);
        int value = -1;
        try {
            value = std::stoi(line.substr(eq + 1));
        } catch (...) {
            continue;
        }
        if (key == "jogador1") {
            config.portType[0] = value;
        } else if (key == "jogador2") {
            config.portType[1] = value;
        } else {
            for (const auto &f : kFields) {
                if (key == f.key) {
                    config.*f.member = value;
                }
            }
        }
    }
    return config;
}

bool SaveGameConfig(const std::filesystem::path &file, const GameConfig &config) {
    std::error_code ec{};
    if (!config.Any()) {
        // Nothing different from the general settings: no file
        std::filesystem::remove(file, ec);
        return true;
    }
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out{file, std::ios::trunc};
    if (!out) {
        return false;
    }
    out << "# Visionmir - configuração do jogo (o que não está aqui usa as Configurações)\n";
    if (config.portType[0] >= 0) {
        out << "jogador1=" << config.portType[0] << "\n";
    }
    if (config.portType[1] >= 0) {
        out << "jogador2=" << config.portType[1] << "\n";
    }
    for (const auto &f : kFields) {
        if (config.*f.member >= 0) {
            out << f.key << "=" << config.*f.member << "\n";
        }
    }
    return static_cast<bool>(out);
}

} // namespace app
