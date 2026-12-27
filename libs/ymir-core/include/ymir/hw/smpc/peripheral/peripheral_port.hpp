#pragma once

#include "peripheral_base.hpp"
#include "peripheral_impl_analog_pad.hpp"
#include "peripheral_impl_arcade_racer.hpp"
#include "peripheral_impl_control_pad.hpp"
#include "peripheral_impl_mission_stick.hpp"
#include "peripheral_impl_null.hpp"
#include "peripheral_impl_shuttle_mouse.hpp"
#include "peripheral_impl_virtua_gun.hpp"

#include <ymir/core/types.hpp>

#include <array>
#include <memory>
#include <span>
#include <utility>

// -----------------------------------------------------------------------------
// Forward declarations

namespace ymir::smpc {

class SMPC;

} // namespace ymir::smpc

// -----------------------------------------------------------------------------

namespace ymir::peripheral {

class PeripheralPort {
public:
    PeripheralPort() {
        DisconnectPeripherals();
    }

    void SetPeripheralReportCallback(CBPeripheralReport callback) {
        m_cbPeripheralReport = callback;
        m_peripheral->m_cbPeripheralReport = callback;
    }

    ControlPad *ConnectControlPad() {
        return ConnectPeripheral<ControlPad>(m_cbPeripheralReport);
    }

    AnalogPad *ConnectAnalogPad() {
        return ConnectPeripheral<AnalogPad>(m_cbPeripheralReport);
    }

    ArcadeRacerPeripheral *ConnectArcadeRacer() {
        return ConnectPeripheral<ArcadeRacerPeripheral>(m_cbPeripheralReport);
    }

    MissionStick *ConnectMissionStick() {
        return ConnectPeripheral<MissionStick>(m_cbPeripheralReport);
    }

    VirtuaGun *ConnectVirtuaGun() {
        return ConnectPeripheral<VirtuaGun>(m_cbPeripheralReport);
    }

    ShuttleMouse *ConnectShuttleMouse() {
        return ConnectPeripheral<ShuttleMouse>(m_cbPeripheralReport);
    }

    void DisconnectPeripherals() {
        ConnectPeripheral<NullPeripheral>();
    }

    // -------------------------------------------------------------------------
    // Multitap (Sega 6Player): six connectors on this port. While it is enabled, the peripheral connected directly to
    // the port is ignored and the SMPC reports the six connectors instead.

    static constexpr uint32 kMultitapSlots = 6;

    void SetMultitap(bool enabled) {
        m_multitap = enabled;
    }
    bool IsMultitap() const {
        return m_multitap;
    }

    // Sets the report callback of a multitap connector; takes effect on the next peripheral connected to it
    void SetSlotReportCallback(uint32 slot, CBPeripheralReport callback) {
        if (slot < kMultitapSlots) {
            m_slotCallbacks[slot] = callback;
            if (m_slots[slot]) {
                m_slots[slot]->m_cbPeripheralReport = callback;
            }
        }
    }

    ControlPad *ConnectControlPad(uint32 slot) {
        return ConnectSlot<ControlPad>(slot);
    }

    AnalogPad *ConnectAnalogPad(uint32 slot) {
        return ConnectSlot<AnalogPad>(slot);
    }

    void DisconnectSlot(uint32 slot) {
        if (slot < kMultitapSlots) {
            m_slots[slot].reset();
        }
    }

    // The peripheral on a multitap connector, or nullptr if nothing is connected there
    BasePeripheral *GetSlotPeripheral(uint32 slot) {
        return slot < kMultitapSlots ? m_slots[slot].get() : nullptr;
    }

    BasePeripheral &GetPeripheral() {
        return *m_peripheral;
    }
    const BasePeripheral &GetPeripheral() const {
        return *m_peripheral;
    }

private:
    std::unique_ptr<BasePeripheral> m_peripheral;

    CBPeripheralReport m_cbPeripheralReport;

    bool m_multitap = false;
    std::array<std::unique_ptr<BasePeripheral>, kMultitapSlots> m_slots;
    std::array<CBPeripheralReport, kMultitapSlots> m_slotCallbacks;
    NullPeripheral m_nullPeripheral;

    template <typename T>
        requires std::derived_from<T, BasePeripheral>
    T *ConnectSlot(uint32 slot) {
        if (slot >= kMultitapSlots) {
            return nullptr;
        }
        T *peripheral = new T(m_slotCallbacks[slot]);
        m_slots[slot].reset(peripheral);
        return peripheral;
    }

    // A multitap connector holds a peripheral whose report fits the 6Player format
    bool IsSlotUsable(uint32 slot) const {
        const auto &p = m_slots[slot];
        return p && p->IsConnected() && p->GetType() != PeripheralType::VirtuaGun && p->GetReportLength() <= 15;
    }

    template <typename T, typename... Args>
        requires std::derived_from<T, BasePeripheral>
    T *ConnectPeripheral(Args &&...args) {
        T *peripheral = new T(std::forward<Args>(args)...);
        m_peripheral.reset(peripheral);
        return peripheral;
    }

    friend class smpc::SMPC;

    // Updates inputs and returns the report length
    uint32 UpdateInputs() const {
        if (m_multitap) {
            // [0] multitap header, then per connector: ID/size byte + data, or a single 0xFF if empty
            uint32 length = 1;
            for (uint32 i = 0; i < kMultitapSlots; ++i) {
                if (IsSlotUsable(i)) {
                    m_slots[i]->UpdateInputs();
                    length += 1 + m_slots[i]->GetReportLength();
                } else {
                    length += 1;
                }
            }
            return length;
        }
        if (m_peripheral->IsConnected()) {
            m_peripheral->UpdateInputs();
            if (m_peripheral->GetType() != PeripheralType::VirtuaGun) {
                return 2 + m_peripheral->GetReportLength();
            }
        }
        return 1;
    }

    void Read(std::span<uint8> out) const {
        if (m_multitap) {
            // [0] 0x16 -> 7-4 = 1=6Player multitap; 3-0 = 6 connectors
            // then for each connector:
            //   [0] 0xIN -> I=peripheral ID; N=data bytes, followed by the data
            //   or 0xFF  -> nothing connected
            size_t pos = 0;
            auto put = [&](uint8 value) {
                if (pos < out.size()) {
                    out[pos] = value;
                }
                ++pos;
            };
            put(0x16);
            for (uint32 i = 0; i < kMultitapSlots; ++i) {
                if (IsSlotUsable(i)) {
                    const auto &p = m_slots[i];
                    const uint8 len = p->GetReportLength();
                    put((p->GetTypeCode() << 4u) | len);
                    if (pos + len <= out.size()) {
                        p->Read(out.subspan(pos, len));
                    }
                    pos += len;
                } else {
                    put(0xFF);
                }
            }
            return;
        }
        if (m_peripheral->IsConnected()) {
            if (m_peripheral->GetType() == PeripheralType::VirtuaGun) {
                // [0] 0xA0 -> 7-4 = A=6Player connected; 3-0 = 0 connectors
                out[0] = 0xA0;
                return;
            }
            if (out.size() <= 15) {
                // TODO: support multi-tap
                // TODO: support report lengths longer than 15
                // [0] 0xF1 -> 7-4 = F=no multitap/device directly connected; 3-0 = 1 device
                // [1] 0xIN -> 7-4 = I=control pad ID; 3-0 = N data bytes
                // [2..N]   -> peripheral-specific report
                out[0] = 0xF1;
                out[1] = (m_peripheral->GetTypeCode() << 4u) | m_peripheral->GetReportLength();
                m_peripheral->Read(out.subspan(2));
                return;
            }
        }

        // Nothing connected, or report is too long

        // [0] 0xF0 -> 7-4 = F=no multitap/device directly connected; 3-0 = 0 devices
        out[0] = 0xF0;
    }

    uint8 WritePDR(uint8 ddr, uint8 value, bool exle) {
        // TODO: direct (PDR) access to the multitap; games read it through INTBACK
        if (m_multitap) {
            return m_nullPeripheral.WritePDR(ddr, value, exle);
        }
        return m_peripheral->WritePDR(ddr, value, exle);
    }

    bool GetExternalLatchCoordinates(uint16 &x, uint16 &y) const {
        if (m_multitap) {
            return false;
        }
        return m_peripheral->GetExternalLatchCoordinates(x, y);
    }
};

} // namespace ymir::peripheral
