#include "peripheral_widgets.hpp"

#include <app/i18n.hpp>

#include <app/events/gui_event_factory.hpp>

#include <app/settings.hpp>

#include <ymir/hw/smpc/smpc.hpp>

using namespace ymir;

namespace app::ui::widgets {

bool PeripheralSelector(SharedContext &ctx, uint32 portIndex, bool showConfigureButton) {
    std::unique_lock lock{ctx.locks.peripherals};

    const bool isPort1 = portIndex == 1;
    auto &smpc = ctx.saturn.GetSMPC();
    auto &port = isPort1 ? smpc.GetPeripheralPort1() : smpc.GetPeripheralPort2();
    auto &periph = port.GetPeripheral();
    auto &settings = ctx.serviceLocator.GetRequired<Settings>().input.ports[portIndex - 1];
    const bool isNone = periph.GetType() == peripheral::PeripheralType::None;

    bool changed = false;

    if (ImGui::BeginTable(fmt::format("periph_table_{}", portIndex).c_str(), showConfigureButton ? 3 : 2,
                          ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("##label", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("##input", ImGuiTableColumnFlags_WidthStretch);
        if (showConfigureButton) {
            ImGui::TableSetupColumn("##config", ImGuiTableColumnFlags_WidthFixed);
        }

        for (uint32 slotIndex = 0; slotIndex < 1; slotIndex++) {
            ImGui::TableNextRow();
            if (ImGui::TableNextColumn()) {
                ImGui::AlignTextToFramePadding();
                // TODO: multitap -- ImGui::Text("Slot %u:", slotIndex);
                ImGui::TextUnformatted(TR("Controle:"));
            }
            if (ImGui::TableNextColumn()) {
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo(fmt::format("##periph_{}_{}", portIndex, slotIndex).c_str(),
                                      periph.GetName().data())) {
                    for (auto type : peripheral::kTypes) {
                        if (ImGui::Selectable(peripheral::GetPeripheralName(type).data(), periph.GetType() == type)) {
                            settings.type = type;
                            changed = true;
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            if (showConfigureButton && ImGui::TableNextColumn()) {
                if (isNone) {
                    ImGui::BeginDisabled();
                }
                if (ImGui::Button(fmt::format(fmt::runtime(TR("Configurar##{}_{}")), portIndex, slotIndex).c_str())) {
                    ctx.EnqueueEvent(events::gui::OpenPeripheralBindsEditor(portIndex - 1, slotIndex));
                }
                if (isNone) {
                    ImGui::EndDisabled();
                }
            }
        }
        ImGui::EndTable();
    }

    return changed;
}

bool Port1PeripheralSelector(SharedContext &ctx) {
    return PeripheralSelector(ctx, 1);
}

bool Port2PeripheralSelector(SharedContext &ctx) {
    return PeripheralSelector(ctx, 2);
}

} // namespace app::ui::widgets
