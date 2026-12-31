#include <app/ui/theme.hpp>

#include <app/i18n.hpp>
#include "peripheral_config_window.hpp"

#include <app/events/gui_event_factory.hpp>
#include <app/imgui_data.hpp>
#include <app/settings.hpp>
#include <app/ui/fonts/IconsMaterialSymbols.h>

#include <ymir/hw/smpc/smpc.hpp>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_joystick.h>

#include <algorithm>
#include <cmath>

using namespace ymir;

namespace app::ui {

namespace {

    using PadBinds = Settings::Input::Port::ControlPad::Binds;
    using AnalogBinds = Settings::Input::Port::AnalogPad::Binds;
    constexpr std::array<input::InputBind AnalogBinds::*, 18> kAnalogBinds{
        &AnalogBinds::a,     &AnalogBinds::b,          &AnalogBinds::c,       &AnalogBinds::x,
        &AnalogBinds::y,     &AnalogBinds::z,          &AnalogBinds::l,       &AnalogBinds::r,
        &AnalogBinds::start, &AnalogBinds::up,         &AnalogBinds::down,    &AnalogBinds::left,
        &AnalogBinds::right, &AnalogBinds::dpad,       &AnalogBinds::analogStick, &AnalogBinds::analogL,
        &AnalogBinds::analogR, &AnalogBinds::switchMode,
    };
    constexpr std::array<input::InputBind PadBinds::*, 14> kPadBinds{
        &PadBinds::a,  &PadBinds::b,     &PadBinds::c,  &PadBinds::x,    &PadBinds::y,
        &PadBinds::z,  &PadBinds::l,     &PadBinds::r,  &PadBinds::start, &PadBinds::up,
        &PadBinds::down, &PadBinds::left, &PadBinds::right, &PadBinds::dpad,
    };

    // Visionmir: the window's colors follow the Modo: navy (Padrão), the library's light colors with pink (Saturn
    // Branco), graphite with silver (Saturn Preto), lead gray with blue (Saturn Cinza)
    ImVec4 Hex(uint32 rgb) {
        return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, 1.0f);
    }
    struct WindowColors {
        ImVec4 panel, field, fieldHover, border, button, ok, okHover, label, okText;
    };
    const WindowColors &Colors() {
        static const WindowColors kNavy{{0.082f, 0.106f, 0.180f, 1.0f}, {0.055f, 0.071f, 0.125f, 1.0f},
                                        {0.110f, 0.145f, 0.247f, 1.0f}, {0.204f, 0.243f, 0.384f, 1.0f},
                                        {0.102f, 0.133f, 0.220f, 1.0f}, {0.184f, 0.373f, 0.816f, 1.0f},
                                        {0.239f, 0.482f, 1.0f, 1.0f},   {0.79f, 0.82f, 0.90f, 1.0f},
                                        {1.0f, 1.0f, 1.0f, 1.0f}};
        static const WindowColors kWhite{Hex(0xD4D3CC), Hex(0xFFFFFF), Hex(0xF6D3E0), Hex(0x8A8880), Hex(0xDAD8D0),
                                         Hex(0xD6336C), Hex(0xE04E82), Hex(0x2B2B2E), Hex(0xFFFFFF)};
        static const WindowColors kBlack{Hex(0x161619), Hex(0x0D0D0F), Hex(0x26262B), Hex(0x3A3A42), Hex(0x26262B),
                                         Hex(0x9A9AA6), Hex(0xB4B4BE), Hex(0xE6E6EA), Hex(0x111114)};
        static const WindowColors kGray{Hex(0x46484E), Hex(0x2B2D31), Hex(0x3B3D42), Hex(0x6A6D75), Hex(0x5A5D64),
                                        Hex(0x2F7DE1), Hex(0x4A93F0), Hex(0xF0F1F3), Hex(0xFFFFFF)};
        switch (app::ui::theme::CurrentMode()) {
        case app::ui::theme::SaturnWhite: return kWhite;
        case app::ui::theme::SaturnBlack: return kBlack;
        case app::ui::theme::SaturnGray: return kGray;
        default: return kNavy;
        }
    }
    #define kColPanel (Colors().panel)
    #define kColField (Colors().field)
    #define kColFieldHover (Colors().fieldHover)
    #define kColBorder (Colors().border)
    #define kColButton (Colors().button)
    #define kColOk (Colors().ok)
    #define kColOkHover (Colors().okHover)
    #define kColLabel (Colors().label)
    constexpr ImU32 kColConnected = IM_COL32(0x3F, 0xCF, 0x8E, 255);
    constexpr ImU32 kColDisconnected = IM_COL32(0x7C, 0x86, 0xA3, 255);

    constexpr float kDeadzoneSteps[] = {0.0f, 0.05f, 0.10f, 0.15f, 0.20f, 0.25f, 0.30f, 0.35f, 0.40f, 0.50f};

    bool IsLeftStickOf(const input::InputElement &element, uint32 id) {
        return element.type == input::InputElement::Type::GamepadAxis2D && element.gamepadAxis2D.id == id &&
               element.gamepadAxis2D.axis == input::GamepadAxis2D::LeftStick;
    }

    peripheral::PeripheralType CurrentType(SharedContext &ctx, Settings &settings, uint32 portIndex) {
        // Players on the multitap: what the settings say (the multitap connector follows them)
        if (portIndex >= kDirectPlayers || (portIndex == 1 && settings.input.multitap.Get() != 0)) {
            return settings.input.ports[portIndex].type.Get();
        }
        std::unique_lock lock{ctx.locks.peripherals};
        auto &smpc = ctx.saturn.GetSMPC();
        auto &port = portIndex == 0 ? smpc.GetPeripheralPort1() : smpc.GetPeripheralPort2();
        return port.GetPeripheral().GetType();
    }

    // Where a player is plugged: "porta 1", "porta 2" or "multitap, entrada A".."F"
    std::string PlugName(Settings &settings, uint32 portIndex) {
        if (portIndex == 0) {
            return "Porta 1 do Saturn";
        }
        if (settings.input.multitap.Get() == 0) {
            return "Porta 2 do Saturn";
        }
        return fmt::format("Multitap na porta 2, entrada {}", static_cast<char>('A' + portIndex - 1));
    }

} // namespace

PeripheralConfigWindow::PeripheralConfigWindow(SharedContext &context)
    : WindowBase(context)
    , m_controlPadView(context)
    , m_analogPadView(context)
    , m_arcadeRacerView(context)
    , m_missionStickView(context)
    , m_virtuaGunView(context)
    , m_shuttleMouseView(context) {

    m_windowConfig.name = "Controles###periph_config_window";
    m_windowConfig.flags = ImGuiWindowFlags_NoCollapse;
    m_windowConfig.fixedCentered = true; // Visionmir: fixed in the center
}

void PeripheralConfigWindow::Open(uint32 portIndex, uint32 slotIndex) {
    m_portIndex = std::min(portIndex, kMaxPlayers - 1);
    m_slotIndex = slotIndex;
    m_selectTab = true;
    if (!WindowBase::Open) {
        TakeSnapshot();
    }
    WindowBase::Open = true;
}

void PeripheralConfigWindow::TakeSnapshot() {
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    m_snapshot.multitap = settings.input.multitap.Get();
    for (uint32 port = 0; port < kMaxPlayers; port++) {
        auto &binds = settings.input.ports[port].controlPad.binds;
        for (size_t i = 0; i < kPadBinds.size(); i++) {
            m_snapshot.controlPad[port][i] = (binds.*kPadBinds[i]).elements;
        }
        auto &analogBinds = settings.input.ports[port].analogPad.binds;
        for (size_t i = 0; i < kAnalogBinds.size(); i++) {
            m_snapshot.analogPad[port][i] = (analogBinds.*kAnalogBinds[i]).elements;
        }
        m_snapshot.type[port] = settings.input.ports[port].type;
        m_snapshot.device[port] = settings.input.ports[port].device;
        m_snapshot.color[port] = settings.input.ports[port].color;
        m_snapshot.proEnabled[port] = settings.input.ports[port].pro.enabled;
        m_snapshot.proMirror[port] = settings.input.ports[port].pro.mirror;
        m_snapshot.stickShortcuts[port] = settings.input.ports[port].pro.stickShortcuts;
    }
    m_snapshot.home = settings.input.ports[0].home.elements;
    m_snapshot.select = settings.input.ports[0].select.elements;
    m_snapshot.homeFunction = settings.input.ports[0].homeFunction;
    m_snapshot.selectFunction = settings.input.ports[0].selectFunction;
    m_snapshot.deadzone = settings.input.gamepad.lsDeadzone;
    m_snapshot.valid = true;
}

void PeripheralConfigWindow::RestoreSnapshot() {
    if (!m_snapshot.valid) {
        return;
    }
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    m_context.inputContext.CancelCapture();
    for (uint32 port = 0; port < kMaxPlayers; port++) {
        auto &binds = settings.input.ports[port].controlPad.binds;
        for (size_t i = 0; i < kPadBinds.size(); i++) {
            (binds.*kPadBinds[i]).elements = m_snapshot.controlPad[port][i];
        }
        auto &analogBinds = settings.input.ports[port].analogPad.binds;
        for (size_t i = 0; i < kAnalogBinds.size(); i++) {
            (analogBinds.*kAnalogBinds[i]).elements = m_snapshot.analogPad[port][i];
        }
        settings.input.ports[port].device = m_snapshot.device[port];
        settings.input.ports[port].color = m_snapshot.color[port];
        settings.input.ports[port].pro.enabled = m_snapshot.proEnabled[port];
        settings.input.ports[port].pro.mirror = m_snapshot.proMirror[port];
        settings.input.ports[port].pro.stickShortcuts = m_snapshot.stickShortcuts[port];
        if (settings.input.ports[port].type != m_snapshot.type[port]) {
            std::unique_lock lock{m_context.locks.peripherals};
            settings.input.ports[port].type = m_snapshot.type[port];
        }
    }
    settings.input.ports[0].home.elements = m_snapshot.home;
    settings.input.ports[0].select.elements = m_snapshot.select;
    settings.input.ports[0].homeFunction = m_snapshot.homeFunction;
    settings.input.ports[0].selectFunction = m_snapshot.selectFunction;
    settings.input.gamepad.lsDeadzone = m_snapshot.deadzone;
    if (settings.input.multitap.Get() != m_snapshot.multitap) {
        settings.input.multitap = m_snapshot.multitap;
    }
    settings.MakeDirty();
    m_context.EnqueueEvent(events::gui::RebindInputs());
}

void PeripheralConfigWindow::PrepareWindow() {
    const YmirImGuiData *imguiData = GetYmirImGuiData();
    const float scale = imguiData->displayScale;
    auto *vp = ImGui::GetMainViewport();
    // Never bigger than the area below the menu bar (it scrolls instead), and centered again whenever the main window
    // changes size, so ImGui doesn't push it up or down
    const float margin = 8.0f * scale;
    const ImVec2 maxSize(std::min(1600 * scale, vp->WorkSize.x - margin * 2), std::min(1100 * scale, vp->WorkSize.y - margin * 2));
    const ImVec2 minSize(std::min(920 * scale, maxSize.x), std::min(700 * scale, maxSize.y));
    ImGui::SetNextWindowSizeConstraints(minSize, maxSize);
    ImGui::SetNextWindowSize(ImVec2(960 * scale, 760 * scale), ImGuiCond_FirstUseEver);
    static ImVec2 lastViewportSize{0, 0};
    const bool viewportChanged = vp->WorkSize.x != lastViewportSize.x || vp->WorkSize.y != lastViewportSize.y;
    lastViewportSize = vp->WorkSize;
    ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f),
                            viewportChanged ? ImGuiCond_Always : ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
}

void PeripheralConfigWindow::DrawContents() {
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();

    // Flat look: dark fields with a thin border
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, fontSize * 0.2f);
    ImGui::PushStyleColor(ImGuiCol_Border, kColBorder);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, kColField);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, kColFieldHover);
    ImGui::PushStyleColor(ImGuiCol_Button, kColField);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColFieldHover);

    // Footer height: the hint and the OK/Cancelar buttons
    const float footerHeight = ImGui::GetFrameHeight() + style.ItemSpacing.y * 2.0f + fontSize * 0.5f;

    if (ImGui::BeginTabBar("##controles_tabs")) {
        // 2 players, or 7 with the multitap on port 2
        auto &settings = m_context.serviceLocator.GetRequired<Settings>();
        const uint32 players = settings.ActivePlayers();
        if (m_portIndex >= players) {
            m_portIndex = 0;
            m_selectTab = true;
        }
        for (uint32 port = 0; port < players; port++) {
            ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
            if (m_selectTab && port == m_portIndex) {
                flags |= ImGuiTabItemFlags_SetSelected;
            }
            // With the multitap the tabs get narrower, and the connector letter shows after the name
            const std::string label =
                players > kDirectPlayers
                    ? (port == 0 ? fmt::format(" Jogador 1 ###jogador1")
                                 : fmt::format(" Jogador {} ({}) ###jogador{}", port + 1,
                                               static_cast<char>('A' + port - 1), port + 1))
                    : fmt::format("   Jogador {}   ###jogador{}", port + 1, port + 1);
            const bool open = ImGui::BeginTabItem(label.c_str(), nullptr, flags);
            ImGui::SetItemTooltip("%s", PlugName(settings, port).c_str());
            if (open) {
                if (!m_selectTab) {
                    m_portIndex = port;
                }
                ImGui::PushStyleColor(ImGuiCol_ChildBg, kColPanel);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize * 1.1f, fontSize * 0.9f));
                if (ImGui::BeginChild("##player", ImVec2(0, -footerHeight),
                                      ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding)) {
                    DrawPlayer(port);
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::EndTabItem();
            }
        }

        ImGui::EndTabBar();
    }
    m_selectTab = false;

    // ---- Footer: hint on the left, OK and Cancelar on the right ----------------------------------------------------
    ImGui::Dummy(ImVec2(0, fontSize * 0.25f));
    const float buttonWidth = fontSize * 6.5f;
    const float footerY = ImGui::GetCursorPosY();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled(TR("Clique num campo e aperte o botão ou a tecla. Botão direito do mouse limpa o campo."));

    const float right = ImGui::GetWindowContentRegionMax().x;
    ImGui::SetCursorPos(ImVec2(right - buttonWidth * 2.0f - style.ItemSpacing.x, footerY));
    ImGui::PushStyleColor(ImGuiCol_Button, kColOk);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kColOkHover);
    ImGui::PushStyleColor(ImGuiCol_Border, kColOk);
    ImGui::PushStyleColor(ImGuiCol_Text, Colors().okText);
    const bool okClicked = ImGui::Button("OK", ImVec2(buttonWidth, 0));
    ImGui::PopStyleColor();
    if (okClicked) {
        m_snapshot.valid = false;
        WindowBase::Open = false;
    }
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, kColButton);
    if (ImGui::Button("Cancelar", ImVec2(buttonWidth, 0))) {
        RestoreSnapshot();
        m_snapshot.valid = false;
        WindowBase::Open = false;
    }
    ImGui::PopStyleColor();
    ImGui::SetItemTooltip(TR("Desfaz o que foi mudado desde que a janela foi aberta."));

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
}

void PeripheralConfigWindow::DrawTopRow(uint32 portIndex) {
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    auto &inputContext = m_context.inputContext;
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const float availWidth = ImGui::GetContentRegionAvail().x;

    const float squareSize = fontSize * 0.8f;
    const float gap = fontSize * 1.2f;
    const float deviceWidth = std::floor(availWidth * 0.25f);
    const float multitapWidth = std::floor(availWidth * 0.19f);
    const float deadzoneWidth = std::floor(availWidth * 0.12f);
    const float typeWidth = availWidth - squareSize - deviceWidth - multitapWidth - deadzoneWidth - gap * 4.0f;

    // A combo with its name centered above it
    auto labeled = [&](const char *label, float width, auto &&fn) {
        ImGui::BeginGroup();
        const float x = ImGui::GetCursorPosX();
        ImGui::SetCursorPosX(x + std::max(0.0f, (width - ImGui::CalcTextSize(label).x) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, kColLabel);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::SetCursorPosX(x);
        ImGui::SetNextItemWidth(width);
        fn();
        ImGui::EndGroup();
    };

    const auto gamepads = inputContext.GetConnectedGamepads();
    int &device = settings.input.ports[portIndex].device;
    const bool connected = device < 0 || gamepads.contains(static_cast<uint32>(device));

    // The device's own name, as Windows gives it, without the "(Standard system devices)" part and with each word
    // capitalized: "6B Controller"
    auto cleanName = [](std::string_view raw) {
        if (raw.starts_with("(")) {
            const size_t close = raw.find(") ");
            if (close != std::string_view::npos) {
                raw.remove_prefix(close + 2);
            }
        }
        std::string name{raw};
        bool wordStart = true;
        for (char &ch : name) {
            if (wordStart && ch >= 'a' && ch <= 'z') {
                ch = static_cast<char>(ch - 'a' + 'A');
            }
            wordStart = ch == ' ';
        }
        return name;
    };
    auto deviceName = [&](int dev) {
        if (dev < 0) {
            return std::string{"Teclado"};
        }
        if (!gamepads.contains(static_cast<uint32>(dev))) {
            return fmt::format(fmt::runtime(TR("Controle {} (desconectado)")), dev + 1);
        }
        std::string name = fmt::format(fmt::runtime(TR("Controle {}")), dev + 1);
        int numPads = 0;
        if (SDL_JoystickID *pads = SDL_GetGamepads(&numPads)) {
            int sameName = 0;
            std::string found;
            for (int i = 0; i < numPads; i++) {
                const char *raw = SDL_GetJoystickNameForID(pads[i]);
                const std::string padName = cleanName(raw != nullptr ? raw : "");
                if (SDL_GetGamepadPlayerIndexForID(pads[i]) == dev) {
                    found = padName;
                    break;
                }
                if (!padName.empty() && padName == found) {
                    sameName++;
                }
            }
            if (!found.empty()) {
                // Two controllers with the same name: "6B Controller (2)"
                int before = 0;
                for (int i = 0; i < numPads; i++) {
                    if (SDL_GetGamepadPlayerIndexForID(pads[i]) == dev) {
                        break;
                    }
                    const char *raw = SDL_GetJoystickNameForID(pads[i]);
                    if (cleanName(raw != nullptr ? raw : "") == found) {
                        before++;
                    }
                }
                name = before > 0 ? fmt::format("{} ({})", found, before + 1) : found;
            }
            (void)sameName;
            SDL_free(pads);
        }
        return name;
    };
    auto setDevice = [&](int dev) {
        if (device != dev) {
            device = dev;
            settings.MakeDirty();
            m_context.EnqueueEvent(events::gui::RebindInputs());
        }
    };

    // Status square: green when the chosen device is connected
    {
        ImGui::BeginGroup();
        ImGui::Dummy(ImVec2(squareSize, ImGui::GetTextLineHeightWithSpacing()));
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float y = pos.y + (ImGui::GetFrameHeight() - squareSize) * 0.5f;
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x, y), ImVec2(pos.x + squareSize, y + squareSize),
                                                  connected ? kColConnected : kColDisconnected, 2.0f);
        ImGui::Dummy(ImVec2(squareSize, ImGui::GetFrameHeight()));
        ImGui::EndGroup();
        ImGui::SetItemTooltip(connected ? "Conectado" : TR("Controle desconectado"));
    }

    ImGui::SameLine(0.0f, gap);
    labeled("Dispositivo", deviceWidth, [&] {
        if (ImGui::BeginCombo("##device", deviceName(device).c_str())) {
            if (ImGui::Selectable("Teclado", device < 0)) {
                setDevice(-1);
            }
            for (uint32 id : gamepads) {
                if (ImGui::Selectable(deviceName(static_cast<int>(id)).c_str(), device == static_cast<int>(id))) {
                    setDevice(static_cast<int>(id));
                }
            }
            if (device >= 0 && !gamepads.contains(static_cast<uint32>(device))) {
                ImGui::Selectable(deviceName(device).c_str(), true);
            }

            // Everything SDL sees, to tell whether a controller is missing or just not recognized
            int numJoysticks = 0;
            if (SDL_JoystickID *joysticks = SDL_GetJoysticks(&numJoysticks)) {
                if (numJoysticks > 0) {
                    ImGui::Separator();
                    ImGui::TextDisabled("Controles que o Windows entregou:");
                    for (int i = 0; i < numJoysticks; i++) {
                        const char *name = SDL_GetJoystickNameForID(joysticks[i]);
                        const bool isGamepad = SDL_IsGamepad(joysticks[i]);
                        ImGui::TextDisabled("  %s%s", name != nullptr ? name : TR("(sem nome)"),
                                            isGamepad ? "" : TR(" - não reconhecido"));
                    }
                }
                SDL_free(joysticks);
            }
            if (numJoysticks == 0) {
                ImGui::Separator();
                ImGui::TextDisabled(TR("Nenhum controle detectado pelo Windows."));
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip(TR("Quem joga como este jogador: o teclado ou um controle.\n"
                              "Só as teclas ou os botões do dispositivo escolhido funcionam no jogo."));
    });

    ImGui::SameLine(0.0f, gap);
    labeled(TR("Controle"), typeWidth, [&] {
        // On the multitap only the Saturn Control Pad and the 3D Control Pad fit
        const bool onMultitap = portIndex >= 1 && settings.input.multitap.Get() != 0;
        const auto current = CurrentType(m_context, settings, portIndex);
        if (ImGui::BeginCombo("##periph_type", peripheral::GetPeripheralName(current).data())) {
            for (auto type : peripheral::kTypes) {
                if (onMultitap && type != peripheral::PeripheralType::None &&
                    type != peripheral::PeripheralType::ControlPad && type != peripheral::PeripheralType::AnalogPad) {
                    continue;
                }
                if (ImGui::Selectable(peripheral::GetPeripheralName(type).data(), current == type)) {
                    settings.input.ports[portIndex].type = type;
                    settings.MakeDirty();
                    m_context.EnqueueEvent(events::gui::RebindInputs());
                }
            }
            ImGui::EndCombo();
        }
    });

    ImGui::SameLine(0.0f, gap);
    labeled("Multitap", multitapWidth, [&] {
        // The same for the whole console: changing it on any tab changes it on all of them
        static constexpr const char *kMultitapNames[] = {"Desligado", "Porta 2 (até 7 jogadores)"};
        const int value = std::clamp(settings.input.multitap.Get(), 0, 1);
        if (ImGui::BeginCombo("##multitap", TR(kMultitapNames[value]))) {
            for (int n = 0; n < 2; ++n) {
                if (ImGui::Selectable(TR(kMultitapNames[n]), n == value) && n != value) {
                    m_context.inputContext.CancelCapture();
                    {
                        std::unique_lock lock{m_context.locks.peripherals};
                        settings.input.multitap = n;
                    }
                    settings.MakeDirty();
                }
            }
            ImGui::BeginDisabled();
            ImGui::Selectable(TR("Portas 1 e 2 (até 12) - depois"));
            ImGui::EndDisabled();
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip(TR("Multitap (6Player): liga até 6 controles na porta 2 do Saturn.\n"
                              "Vale para o console todo. Só funciona nos jogos que aceitam multitap."));
    });

    ImGui::SameLine(0.0f, gap);
    labeled("Zona morta", deadzoneWidth, [&] {
        const float current = settings.input.gamepad.lsDeadzone;
        const std::string preview = fmt::format("{:.0f}%", current * 100.0f);
        if (ImGui::BeginCombo("##deadzone", preview.c_str())) {
            for (float step : kDeadzoneSteps) {
                const std::string label = fmt::format("{:.0f}%", step * 100.0f);
                if (ImGui::Selectable(label.c_str(), std::abs(current - step) < 0.001f)) {
                    settings.input.gamepad.lsDeadzone = step;
                    settings.MakeDirty();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip(TR("Quanto o analógico precisa sair do centro para contar.\n"
                              "Aumente se o personagem anda sozinho."));
    });

    // Raw data of the chosen gamepad, to see what the controller really sends (like the test screen in BlastEm)
    if (device >= 0) {
        if (SDL_Gamepad *pad = SDL_GetGamepadFromPlayerIndex(device)) {
            if (SDL_Joystick *joy = SDL_GetGamepadJoystick(pad)) {
                std::string raw = TR("Teste (dados crus):  botões");
                bool anyButton = false;
                for (int i = 0; i < SDL_GetNumJoystickButtons(joy); i++) {
                    if (SDL_GetJoystickButton(joy, i)) {
                        raw += fmt::format(" b{}", i);
                        anyButton = true;
                    }
                }
                if (!anyButton) {
                    raw += " -";
                }
                raw += "   eixos";
                for (int i = 0; i < SDL_GetNumJoystickAxes(joy); i++) {
                    raw += fmt::format(" a{}={:+.2f}", i, SDL_GetJoystickAxis(joy, i) / 32767.0f);
                }
                raw += "   hats";
                for (int i = 0; i < SDL_GetNumJoystickHats(joy); i++) {
                    raw += fmt::format(" h{}={}", i, SDL_GetJoystickHat(joy, i));
                }
                if (SDL_GetNumJoystickHats(joy) == 0) {
                    raw += " -";
                }
                ImGui::TextDisabled("%s", raw.c_str());
                if (ImGui::IsItemHovered()) {
                    if (char *mapping = SDL_GetGamepadMapping(pad)) {
                        ImGui::SetTooltip("Mapeamento em uso:\n%s", mapping);
                        SDL_free(mapping);
                    }
                }
            }
        }
    }

    (void)style;
}

void PeripheralConfigWindow::DrawPlayer(uint32 portIndex) {
    auto &settings = m_context.serviceLocator.GetRequired<Settings>();
    auto &portSettings = settings.input.ports[portIndex];
    const float fontSize = ImGui::GetFontSize();
    const ImGuiStyle &style = ImGui::GetStyle();

    ImGui::PushID(static_cast<int>(portIndex));

    DrawTopRow(portIndex);
    ImGui::Dummy(ImVec2(0, fontSize * 0.6f));

    const auto type = CurrentType(m_context, settings, portIndex);
    const int device = portSettings.device;
    input::InputBind *home = portIndex == 0 ? &portSettings.home : nullptr;

    // ---- Color of the controller picture (just the look) ------------------------------------------------------------
    const bool proPage = type == peripheral::PeripheralType::ControlPad && portSettings.pro.enabled && device >= 0;
    const bool grayAvailable = type == peripheral::PeripheralType::ControlPad && !proPage;
    // Player 1 black, player 2 white; in the Saturn modes, the controller of the mode's color for everyone
    int defaultColor = portIndex == 1 ? 1 : 0;
    switch (app::ui::theme::CurrentMode()) {
    case app::ui::theme::SaturnWhite: defaultColor = 1; break;
    case app::ui::theme::SaturnBlack: defaultColor = 0; break;
    case app::ui::theme::SaturnGray: defaultColor = 2; break;
    default: break;
    }
    int color = portSettings.color < 0 ? defaultColor : portSettings.color;
    if (color == 2 && !grayAvailable) {
        color = defaultColor;
    }
    if (type == peripheral::PeripheralType::ControlPad || type == peripheral::PeripheralType::AnalogPad) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(TR("Cor do controle"));
        struct ColorChoice {
            const char *name;
            ImU32 swatch;
        };
        static constexpr ColorChoice kColors[] = {
            {"Preto", IM_COL32(0x1A, 0x1A, 0x1A, 255)},
            {"Branco", IM_COL32(0xE9, 0xE7, 0xE2, 255)},
            {"Cinza", IM_COL32(0xA8, 0xAA, 0xAE, 255)},
        };
        const float buttonWidth = fontSize * 6.0f;
        for (int n = 0; n < 3; ++n) {
            if (n == 2 && !grayAvailable) {
                continue; // the gray controller exists only as a Saturn Control Pad
            }
            ImGui::SameLine(0.0f, n == 0 ? fontSize * 0.75f : style.ItemSpacing.x);
            const bool selected = color == n;
            ImGui::PushStyleColor(ImGuiCol_Button, selected ? kColFieldHover : kColField);
            ImGui::PushStyleColor(ImGuiCol_Border, selected ? kColOkHover : kColBorder);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, selected ? 2.0f : 1.0f);
            const std::string label = fmt::format("      {}##cor{}", kColors[n].name, n);
            if (ImGui::Button(label.c_str(), ImVec2(buttonWidth, 0)) && !selected) {
                portSettings.color = n;
                settings.MakeDirty();
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
            // Color dot inside the button, left of the name
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const float textWidth = ImGui::CalcTextSize(label.c_str(), nullptr, true).x;
            const ImVec2 dot(min.x + (max.x - min.x - textWidth) * 0.5f + fontSize * 0.45f, (min.y + max.y) * 0.5f);
            ImGui::GetWindowDrawList()->AddCircleFilled(dot, fontSize * 0.33f, kColors[n].swatch);
            ImGui::GetWindowDrawList()->AddCircle(dot, fontSize * 0.33f, IM_COL32(0x7C, 0x86, 0xA3, 255));
        }
        ImGui::SameLine(0.0f, fontSize * 0.75f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(TR("só visual"));
        ImGui::Dummy(ImVec2(0, fontSize * 0.3f));
    }

    const bool isAnalogPad = type == peripheral::PeripheralType::AnalogPad;
    input::InputBind &dpadBind = isAnalogPad ? portSettings.analogPad.binds.dpad : portSettings.controlPad.binds.dpad;

    // Options of the player ("Usar analógico como direcional"). At the bottom of the tab (stackedWidth 0) or, for the
    // Saturn Control Pad, in the left column under the Modo Pro-Controller box (stackedWidth = the column width).
    auto drawOptions = [&](float stackedWidth) {
        // The analog stick works as the D-pad when the D-pad bind has the stick of the chosen gamepad. Only the Saturn
        // Control Pad has this option: the 3D Control Pad has its own analog stick.
        const uint32 padId = device >= 0 ? static_cast<uint32>(device) : portIndex;
        bool analogAsDPad = std::any_of(dpadBind.elements.begin(), dpadBind.elements.end(),
                                        [&](const input::InputElement &e) { return IsLeftStickOf(e, padId); });
        auto applyStickAsDPad = [&](bool on) {
            m_context.inputContext.CancelCapture();
            if (on) {
                auto it = std::find_if(dpadBind.elements.begin(), dpadBind.elements.end(),
                                       [](const input::InputElement &e) { return e.type == input::InputElement::Type::None; });
                if (it == dpadBind.elements.end()) {
                    it = dpadBind.elements.end() - 1;
                }
                *it = input::InputElement{padId, input::GamepadAxis2D::LeftStick};
            } else {
                for (auto &e : dpadBind.elements) {
                    if (IsLeftStickOf(e, padId)) {
                        e = {};
                    }
                }
            }
            settings.MakeDirty();
            m_context.EnqueueEvent(events::gui::RebindInputs());
        };

        auto &shortcuts = portSettings.pro.stickShortcuts;
        // The stick shortcuts no longer have a box in the window, so there is nothing to warn about
        const bool hasShortcuts = false;
        const bool clicked = !isAnalogPad && ImGui::Checkbox(TR("Usar analógico como direcional"), &analogAsDPad);
        if (!isAnalogPad) {
            ImGui::SetItemTooltip(TR("O analógico esquerdo do Controle %u também mexe o direcional."), padId + 1);
        }
        if (clicked && analogAsDPad && hasShortcuts && portSettings.pro.enabled) {
            // The stick has shortcuts: ask before erasing them
            ImGui::OpenPopup("##aviso_analogico");
        } else if (clicked) {
            applyStickAsDPad(analogAsDPad);
        }

        // Warning: using the stick as the D-pad erases its shortcuts, for good (Cancelar of this window keeps them
        // erased too)
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(fontSize * 30.0f, 0));
        if (ImGui::BeginPopupModal("##aviso_analogico", nullptr,
                                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
            static constexpr const char *kNames[] = {"Nenhum",        "Salvar estado", "Carregar estado",
                                                     "Voltar no tempo", "Avanço rápido", "Pausar",
                                                     "Captura de tela", "Trocar disco",  "Home"};
            static constexpr const char *kDirs[] = {"Cima", "Baixo", "Esquerda", "Direita"};
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
            ImGui::TextUnformatted(TR("Usar o analógico como direcional?"));
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::TextUnformatted(TR("Isso vai"));
            ImGui::SameLine(0, fontSize * 0.25f);
            ImGui::TextColored(ImVec4(0.95f, 0.71f, 0.27f, 1.0f), TR("apagar os atalhos"));
            ImGui::SameLine(0, fontSize * 0.25f);
            ImGui::TextUnformatted(TR("do analógico esquerdo:"));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, kColField);
            if (ImGui::BeginChild("##lista_atalhos", ImVec2(0, 0),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                                      ImGuiChildFlags_AlwaysUseWindowPadding)) {
                for (int d = 0; d < 4; ++d) {
                    if (shortcuts[d] > 0 && shortcuts[d] <= 8) {
                        ImGui::Text("%s: %s", TR(kDirs[d]), TR(kNames[shortcuts[d]]));
                    }
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::TextDisabled(TR("Eles não voltam, nem com o Cancelar da janela Controles."));
            ImGui::Spacing();

            const float bw = ImGui::CalcTextSize(TR("Apagar e usar como direcional")).x + style.FramePadding.x * 4.0f;
            const float cw = fontSize * 6.5f;
            ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw - cw - style.ItemSpacing.x);
            ImGui::PushStyleColor(ImGuiCol_Button, kColButton);
            if (ImGui::Button("Cancelar##aviso", ImVec2(cw, 0))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.25f, 0.05f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.33f, 0.09f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.76f, 0.25f, 0.05f, 1.0f));
            if (ImGui::Button(TR("Apagar e usar como direcional"), ImVec2(bw, 0))) {
                shortcuts = {0, 0, 0, 0};
                applyStickAsDPad(true);
                // Erased for good: the window's Cancelar must not bring them back nor undo this choice
                m_snapshot.stickShortcuts[portIndex] = shortcuts;
                m_snapshot.controlPad[portIndex][13] = dpadBind.elements; // kPadBinds[13] is the D-pad
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopStyleColor(3);
            ImGui::EndPopup();
        }

        (void)stackedWidth;
    };
    // Saturn Control Pad (normal or Pro): the option goes in the left column, under the Modo Pro-Controller box
    const bool optionsOnLeft = type == peripheral::PeripheralType::ControlPad;
    if (optionsOnLeft) {
        m_controlPadView.SetLeftExtra(drawOptions);
    }

    // Visionmir: Padrão and Limpar, centered in the column the page gives them (under Start/Home, or under the
    // Analógicos box on the Pro page)
    if (type == peripheral::PeripheralType::ControlPad || isAnalogPad) {
        m_controlPadView.SetButtonsExtra([&](float columnWidth) {
            const float buttonWidth = fontSize * 6.5f;
            const float total = buttonWidth * 2.0f + style.ItemSpacing.x;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, std::floor((columnWidth - total) * 0.5f)));
            ImGui::PushStyleColor(ImGuiCol_Button, kColButton);
            if (ImGui::Button(TR("Padrão"), ImVec2(buttonWidth, 0))) {
                if (isAnalogPad) {
                    m_controlPadView.RestoreDefaults(portSettings.analogPad.binds);
                } else {
                    m_controlPadView.RestoreDefaults(portSettings.controlPad.binds);
                }
            }
            ImGui::SetItemTooltip(TR("Volta as teclas e os botões de fábrica deste jogador."));
            ImGui::SameLine();
            if (ImGui::Button(TR("Limpar"), ImVec2(buttonWidth, 0))) {
                if (isAnalogPad) {
                    m_controlPadView.ClearAll(portSettings.analogPad.binds);
                } else {
                    m_controlPadView.ClearAll(portSettings.controlPad.binds);
                }
            }
            ImGui::SetItemTooltip(TR("Apaga todas as teclas e botões deste jogador."));
            ImGui::PopStyleColor();
        });
    }

    switch (type) {
        using enum peripheral::PeripheralType;
    case None: ImGui::TextDisabled(TR("Nenhum controle conectado nesta porta. Escolha um em \"Controle\".")); break;
    case ControlPad: {
        // "Usar analógico como direcional": the left stick is in the D-pad bind, so show its box on the page
        const uint32 stickPad = device >= 0 ? static_cast<uint32>(device) : portIndex;
        const auto &padDpad = portSettings.controlPad.binds.dpad.elements;
        const bool stickAsDPad = std::any_of(padDpad.begin(), padDpad.end(), [&](const input::InputElement &e) {
            return IsLeftStickOf(e, stickPad);
        });
        // With Pro Controller mode on, the page shows the modern controller and the trigger mirror lists
        ControlPadConfigView::ProUi proUi{portSettings.pro, device >= 0};
        proUi.select = portIndex == 0 ? &portSettings.select : nullptr;
        proUi.homeFunction = portIndex == 0 ? &portSettings.homeFunction : nullptr;
        proUi.selectFunction = portIndex == 0 ? &portSettings.selectFunction : nullptr;
        m_controlPadView.Display(ControlPadConfigView::PadBinds::From(portSettings.controlPad.binds),
                                 proPage ? ControlPadConfigView::PadKind::ProPad
                                         : ControlPadConfigView::PadKind::ControlPad,
                                 color, portIndex, device, &m_context.controlPadInputs[portIndex], home, &proUi,
                                 stickAsDPad);
        break;
    }
    case AnalogPad:
        m_controlPadView.Display(ControlPadConfigView::PadBinds::From(portSettings.analogPad.binds),
                                 ControlPadConfigView::PadKind::AnalogPad, color, portIndex, device,
                                 &m_context.analogPadInputs[portIndex], home);
        break;
    case ArcadeRacer: m_arcadeRacerView.Display(portSettings.arcadeRacer, portIndex); break;
    case MissionStick: m_missionStickView.Display(portSettings.missionStick, portIndex); break;
    case VirtuaGun: m_virtuaGunView.Display(portSettings.virtuaGun, portIndex); break;
    case ShuttleMouse: m_shuttleMouseView.Display(portSettings.shuttleMouse, portIndex); break;
    }

    if (type != peripheral::PeripheralType::ControlPad && !isAnalogPad) {
        ImGui::PopID();
        return;
    }

    // ---- Bottom of the tab: the options (when they aren't in the left column) ---------------------------------------
    if (!optionsOnLeft) {
        ImGui::Dummy(ImVec2(0, fontSize * 0.5f));
        ImGui::BeginGroup();
        drawOptions(0.0f);
        ImGui::EndGroup();
    }

    ImGui::PopID();
}

} // namespace app::ui
