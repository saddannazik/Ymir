#pragma once

// Visionmir: cheats in the Saturn Action Replay format ("1AAAAAAA VVVV"), saved per game in Save/Cheats/.
//
// Supported code types:
//   1AAAAAAA VVVV  writes the 16-bit value VVVV to address AAAAAAA every frame
//   3AAAAAAA 00VV  writes the 8-bit value VV to address AAAAAAA every frame
//   DAAAAAAA VVVV  runs the next code only if the 16-bit value at AAAAAAA equals VVVV
//   F... / B...    "master codes" for the real cartridge; accepted and ignored

#include <ymir/core/types.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace app::cheats {

struct Op {
    enum class Type : uint8 { Write16, Write8, IfEqual16 };
    Type type;
    uint32 address;
    uint16 value;
};

struct Cheat {
    std::string name;
    bool enabled = true;
    std::string codes; // One code per line
};

struct GameCheats {
    bool enabled = true; // "Ativar cheats neste jogo"
    std::vector<Cheat> list;
};

/// @brief Parses one line. Returns false if it is not a valid code. `ignored` is set for empty lines and master codes.
bool ParseLine(std::string_view line, Op &op, bool &ignored);

/// @brief Returns the number (1-based) of the first invalid line, or 0 if all lines are valid.
int FindInvalidLine(const std::string &codes);

/// @brief Counts the valid codes (not counting empty lines and master codes).
int CountCodes(const std::string &codes);

/// @brief Builds the list of operations of the enabled cheats (empty if cheats are disabled for the game).
std::vector<Op> Compile(const GameCheats &cheats);

/// @brief Applies the operations to the main bus (called by the emulator thread after every frame).
/// Uses Peek/Poke, which don't cause side effects.
template <typename TBus>
void Apply(TBus &bus, const std::vector<Op> &ops) {
    for (size_t i = 0; i < ops.size(); ++i) {
        const Op &op = ops[i];
        switch (op.type) {
        case Op::Type::Write16: bus.template Poke<uint16>(op.address, op.value); break;
        case Op::Type::Write8: bus.template Poke<uint8>(op.address, static_cast<uint8>(op.value)); break;
        case Op::Type::IfEqual16:
            if (bus.template Peek<uint16>(op.address) != op.value) {
                ++i; // Skips the next code
            }
            break;
        }
    }
}

GameCheats Load(const std::filesystem::path &file);
bool Save(const std::filesystem::path &file, const GameCheats &cheats);

} // namespace app::cheats
