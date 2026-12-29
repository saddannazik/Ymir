// Visionmir: teste de controles.
//
// Pede para apertar cada botão do controle, um por vez, anota o que o controle manda (botões, eixos e direcionais
// "crus", do jeito que o Windows entrega) e grava tudo em controle-relatorio.txt, na pasta do programa. O relatório
// também vai para a área de transferência, para colar direto no chat.

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include <vector>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <conio.h>
    #include <windows.h>
#endif

namespace {

// Keyboard in the console: Enter skips a button, Esc ends the test
enum class Key { None, Enter, Escape };

Key ReadKey() {
#ifdef _WIN32
    while (_kbhit()) {
        const int c = _getch();
        if (c == 13) {
            return Key::Enter;
        }
        if (c == 27) {
            return Key::Escape;
        }
        if (c == 0 || c == 224) {
            (void)_getch(); // arrows and function keys come as two codes
        }
    }
#endif
    return Key::None;
}

struct Snapshot {
    std::vector<bool> buttons;
    std::vector<Sint16> axes;
    std::vector<Uint8> hats;
};

Snapshot Read(SDL_Joystick *joy) {
    SDL_UpdateJoysticks();
    Snapshot s;
    const int nb = std::max(0, SDL_GetNumJoystickButtons(joy));
    const int na = std::max(0, SDL_GetNumJoystickAxes(joy));
    const int nh = std::max(0, SDL_GetNumJoystickHats(joy));
    for (int i = 0; i < nb; i++) {
        s.buttons.push_back(SDL_GetJoystickButton(joy, i));
    }
    for (int i = 0; i < na; i++) {
        s.axes.push_back(SDL_GetJoystickAxis(joy, i));
    }
    for (int i = 0; i < nh; i++) {
        s.hats.push_back(SDL_GetJoystickHat(joy, i));
    }
    return s;
}

std::string HatName(Uint8 value) {
    std::string out;
    if (value & SDL_HAT_UP) {
        out += "cima ";
    }
    if (value & SDL_HAT_DOWN) {
        out += "baixo ";
    }
    if (value & SDL_HAT_LEFT) {
        out += "esquerda ";
    }
    if (value & SDL_HAT_RIGHT) {
        out += "direita ";
    }
    if (!out.empty()) {
        out.pop_back();
    }
    return out;
}

constexpr int kAxisThreshold = 16000; // about half of the way

// What is different from the resting state: "b9", "a4+", "a1-", "h0 cima"
std::set<std::string> Active(const Snapshot &now, const Snapshot &rest) {
    std::set<std::string> out;
    for (size_t i = 0; i < now.buttons.size() && i < rest.buttons.size(); i++) {
        if (now.buttons[i] && !rest.buttons[i]) {
            out.insert("b" + std::to_string(i));
        }
    }
    for (size_t i = 0; i < now.axes.size() && i < rest.axes.size(); i++) {
        const int diff = (int)now.axes[i] - (int)rest.axes[i];
        if (diff > kAxisThreshold) {
            out.insert("a" + std::to_string(i) + "+");
        } else if (diff < -kAxisThreshold) {
            out.insert("a" + std::to_string(i) + "-");
        }
    }
    for (size_t i = 0; i < now.hats.size() && i < rest.hats.size(); i++) {
        if (now.hats[i] != rest.hats[i] && now.hats[i] != SDL_HAT_CENTERED) {
            out.insert("h" + std::to_string(i) + " " + HatName(now.hats[i]));
        }
    }
    return out;
}

std::string Join(const std::set<std::string> &items) {
    std::string out;
    for (const auto &item : items) {
        if (!out.empty()) {
            out += " + ";
        }
        out += item;
    }
    return out;
}

void Line(std::string &report, const std::string &text) {
    report += text;
    report += "\n";
}

} // namespace

int main(int, char **) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    // Same input layer as the emulator, so the report shows what the emulator sees
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS)) {
        std::printf("Não foi possível iniciar o SDL: %s\n", SDL_GetError());
        std::printf("Aperte Enter para sair.\n");
        std::getchar();
        return 1;
    }
    const bool haveVideo = SDL_InitSubSystem(SDL_INIT_VIDEO); // only for the clipboard

    std::printf("==============================================\n");
    std::printf("  Visionmir - teste de controles\n");
    std::printf("==============================================\n\n");
    std::printf("Conecte o controle e aperte qualquer botão nele.\n");
    std::printf("(Esc no teclado para sair)\n\n");

    // Opens every controller and waits for a button on one of them
    std::map<SDL_JoystickID, SDL_Joystick *> opened;
    SDL_Joystick *joy = nullptr;
    std::map<SDL_JoystickID, Snapshot> rests;
    while (joy == nullptr) {
        SDL_Event evt;
        while (SDL_PollEvent(&evt)) {
            if (evt.type == SDL_EVENT_JOYSTICK_ADDED && !opened.contains(evt.jdevice.which)) {
                if (SDL_Joystick *j = SDL_OpenJoystick(evt.jdevice.which)) {
                    opened[evt.jdevice.which] = j;
                    const char *name = SDL_GetJoystickName(j);
                    std::printf("  Encontrado: %s\n", name != nullptr ? name : "(sem nome)");
                    SDL_Delay(100);
                    rests[evt.jdevice.which] = Read(j);
                }
            }
        }
        for (auto &[id, j] : opened) {
            const Snapshot now = Read(j);
            if (!Active(now, rests[id]).empty()) {
                joy = j;
                break;
            }
        }
        if (ReadKey() == Key::Escape) {
            SDL_Quit();
            return 0;
        }
        SDL_Delay(10);
    }

    const SDL_JoystickID joyID = SDL_GetJoystickID(joy);
    const char *joyName = SDL_GetJoystickName(joy);
    std::printf("\nControle escolhido: %s\n", joyName != nullptr ? joyName : "(sem nome)");
    std::printf("Solte todos os botões...\n");

    // Resting state: wait until nothing has been pressed for a second
    Snapshot rest = rests[joyID];
    {
        Uint64 quietSince = SDL_GetTicks();
        Snapshot last = Read(joy);
        while (SDL_GetTicks() - quietSince < 1000) {
            SDL_Delay(20);
            const Snapshot now = Read(joy);
            if (!Active(now, rest).empty() || !Active(rest, now).empty()) {
                // still moving: buttons/hats must be released; axes settle
                bool anyButton = std::any_of(now.buttons.begin(), now.buttons.end(), [](bool b) { return b; });
                bool anyHat = std::any_of(now.hats.begin(), now.hats.end(), [](Uint8 h) { return h != 0; });
                if (anyButton || anyHat) {
                    quietSince = SDL_GetTicks();
                }
            }
            last = now;
        }
        rest = last;
    }

    struct Step {
        const char *label;
        std::string result; // "" = skipped
        bool skipped = false;
    };
    std::vector<Step> steps = {
        {"A"},
        {"B"},
        {"C"},
        {"X"},
        {"Y"},
        {"Z"},
        {"L (ombro esquerdo / L1)"},
        {"R (ombro direito / R1)"},
        {"ZL (gatilho esquerdo / L2)"},
        {"ZR (gatilho direito / R2)"},
        {"Start"},
        {"Select / Back"},
        {"Home / Guide"},
        {"Analógico esquerdo APERTADO (clique)"},
        {"Analógico direito APERTADO (clique)"},
        {"Direcional CIMA"},
        {"Direcional BAIXO"},
        {"Direcional ESQUERDA"},
        {"Direcional DIREITA"},
        {"Analógico esquerdo para a DIREITA"},
        {"Analógico esquerdo para BAIXO"},
        {"Analógico direito para a DIREITA"},
        {"Analógico direito para BAIXO"},
    };

    std::printf("\nAgora aperte e SOLTE cada botão pedido.\n");
    std::printf("Enter no teclado = o controle não tem esse botão (pular). Esc = terminar.\n\n");

    bool stop = false;
    for (size_t i = 0; i < steps.size() && !stop; i++) {
        auto &step = steps[i];
        std::printf("[%2zu/%zu] Aperte: %-40s ", i + 1, steps.size(), step.label);
        std::fflush(stdout);

        std::set<std::string> seen;
        Uint64 idleSince = 0;
        while (true) {
            const Key key = ReadKey();
            if (key == Key::Escape) {
                stop = true;
                step.skipped = true;
                std::printf("(terminado)\n");
                break;
            }
            if (key == Key::Enter && seen.empty()) {
                step.skipped = true;
                std::printf("(pulado)\n");
                break;
            }
            SDL_Event evt;
            while (SDL_PollEvent(&evt)) {
                // just keep the event queue moving
            }
            const Snapshot now = Read(joy);
            const auto active = Active(now, rest);
            if (!active.empty()) {
                seen.insert(active.begin(), active.end());
                idleSince = 0;
            } else if (!seen.empty()) {
                if (idleSince == 0) {
                    idleSince = SDL_GetTicks();
                } else if (SDL_GetTicks() - idleSince > 150) {
                    step.result = Join(seen);
                    std::printf("-> %s\n", step.result.c_str());
                    break;
                }
            }
            SDL_Delay(5);
        }
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Report
    std::string report;
    char guid[64]{};
    SDL_GUIDToString(SDL_GetJoystickGUID(joy), guid, sizeof(guid));
    const std::time_t now = std::time(nullptr);
    char when[64]{};
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", std::localtime(&now));

    Line(report, "=== Visionmir - relatório do controle ===");
    Line(report, std::string("Data: ") + when);
    Line(report, std::string("Nome: ") + (joyName != nullptr ? joyName : "(sem nome)"));
    Line(report, std::string("GUID: ") + guid);
    {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Vendor/Product: %04X/%04X  Versão: %04X", SDL_GetJoystickVendor(joy),
                      SDL_GetJoystickProduct(joy), SDL_GetJoystickProductVersion(joy));
        Line(report, buf);
        std::snprintf(buf, sizeof(buf), "Botões: %d  Eixos: %d  Direcionais (hats): %d",
                      SDL_GetNumJoystickButtons(joy), SDL_GetNumJoystickAxes(joy), SDL_GetNumJoystickHats(joy));
        Line(report, buf);
    }
    {
        std::string axes = "Eixos soltos:";
        for (size_t i = 0; i < rest.axes.size(); i++) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), " a%zu=%+.2f", i, rest.axes[i] / 32767.0);
            axes += buf;
        }
        Line(report, axes);
    }
    if (SDL_IsGamepad(joyID)) {
        char *mapping = SDL_GetGamepadMappingForID(joyID);
        Line(report, std::string("Mapeamento do SDL: ") + (mapping != nullptr ? mapping : "(nenhum)"));
        SDL_free(mapping);
    } else {
        Line(report, "Mapeamento do SDL: nenhum (o SDL não conhece este controle)");
    }
    Line(report, "");
    Line(report, "--- Botões ---");
    for (const auto &step : steps) {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "%-40s %s", step.label,
                      step.skipped ? "(pulado)" : (step.result.empty() ? "(não testado)" : step.result.c_str()));
        Line(report, buf);
    }

    // Buttons that send exactly the same thing can't be told apart by any program
    std::map<std::string, std::vector<std::string>> byInput;
    for (const auto &step : steps) {
        if (!step.result.empty()) {
            byInput[step.result].push_back(step.label);
        }
    }
    bool header = false;
    for (const auto &[input, labels] : byInput) {
        if (labels.size() < 2) {
            continue;
        }
        if (!header) {
            Line(report, "");
            Line(report, "--- ATENÇÃO: botões que mandam o mesmo sinal ---");
            header = true;
        }
        std::string names;
        for (const auto &label : labels) {
            if (!names.empty()) {
                names += " | ";
            }
            names += label;
        }
        Line(report, input + ": " + names);
    }

    std::printf("\n%s\n", report.c_str());

    // File next to the program
    std::string path = "controle-relatorio.txt";
    if (const char *base = SDL_GetBasePath()) {
        path = std::string(base) + "controle-relatorio.txt";
    }
    if (FILE *f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(report.data(), 1, report.size(), f);
        std::fclose(f);
        std::printf("Relatório salvo em: %s\n", path.c_str());
    } else {
        std::printf("Não foi possível salvar o relatório em %s\n", path.c_str());
    }
    if (haveVideo && SDL_SetClipboardText(report.c_str())) {
        std::printf("Relatório copiado. É só colar (Ctrl+V) no chat.\n");
    }

    std::printf("\nAperte Enter para sair.\n");
    while (ReadKey() == Key::None) {
        SDL_Delay(20);
    }

    for (auto &[id, j] : opened) {
        SDL_CloseJoystick(j);
    }
    SDL_Quit();
    return 0;
}
