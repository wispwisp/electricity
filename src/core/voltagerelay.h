// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/catalog.h"

#include <cstdint>
#include <limits>

enum class RelayState : std::uint8_t { NoPower, Waiting, Closed, CutOff };
enum class RelayChange : std::uint8_t {
    None,
    CutOffAbove,
    CutOffBelow,
    Closed,
    Reclosed,
    LostPower
};

// One voltage relay (ADR 0032): what it does with the voltage across its input and with time.
// Knows nothing of the network. Starts with no power.
class VoltageRelay
{
public:
    explicit VoltageRelay(const VoltageRelaySpec &spec = {});
    // from the next see(); a running delay keeps its time left
    void setSpec(const VoltageRelaySpec &spec);
    RelayChange see(double volts);         // the input voltage now; acts at once where due
    RelayChange advance(double seconds);   // runs the running delay; seconds <= timeLeft()
    [[nodiscard]] double timeLeft() const; // s until the running delay ends; infinity if none
    [[nodiscard]] RelayState state() const;
    [[nodiscard]] double voltage() const; // the last seen

private:
    static constexpr double Infinity = std::numeric_limits<double>::infinity();

    void startDelay(double seconds);
    void stopDelay();
    [[nodiscard]] bool delayRuns() const;

    VoltageRelaySpec m_spec;
    RelayState m_state = RelayState::NoPower;
    double m_voltage = 0;
    double m_left = Infinity;
};
