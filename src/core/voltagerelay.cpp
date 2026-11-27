// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/voltagerelay.h"

namespace {
constexpr double Epsilon = 1e-9; // a delay with this much left has ended
}

VoltageRelay::VoltageRelay(const VoltageRelaySpec &spec)
    : m_spec(spec)
{
}

void VoltageRelay::setSpec(const VoltageRelaySpec &spec)
{
    m_spec = spec;
}

RelayChange VoltageRelay::see(double volts)
{
    m_voltage = volts;
    if (volts < m_spec.noPower) {
        if (m_state == RelayState::NoPower)
            return RelayChange::None;
        m_state = RelayState::NoPower;
        stopDelay();
        return RelayChange::LostPower;
    }

    const bool above = volts > m_spec.upper;
    const bool below = volts < m_spec.lower;
    switch (m_state) {
    case RelayState::NoPower:
    case RelayState::Waiting:
        if (above || below) {
            m_state = RelayState::CutOff;
            stopDelay();
            return above ? RelayChange::CutOffAbove : RelayChange::CutOffBelow;
        }
        if (m_state == RelayState::NoPower) {
            m_state = RelayState::Waiting;
            startDelay(m_spec.powerUpDelay);
        }
        break;
    case RelayState::Closed:
        if (above) {
            m_state = RelayState::CutOff;
            stopDelay();
            return RelayChange::CutOffAbove;
        }
        if (below) {
            if (!delayRuns())
                startDelay(m_spec.lowDelay);
        } else {
            stopDelay();
        }
        break;
    case RelayState::CutOff:
        if (volts >= m_spec.lowerRecover && volts <= m_spec.upperRecover) {
            if (!delayRuns())
                startDelay(m_spec.reconnectDelay);
        } else {
            stopDelay();
        }
        break;
    }
    return RelayChange::None;
}

RelayChange VoltageRelay::advance(double seconds)
{
    if (!delayRuns())
        return RelayChange::None;
    m_left -= seconds;
    if (m_left > Epsilon)
        return RelayChange::None;
    stopDelay();
    switch (m_state) {
    case RelayState::Waiting:
        m_state = RelayState::Closed;
        return RelayChange::Closed;
    case RelayState::Closed:
        m_state = RelayState::CutOff;
        return RelayChange::CutOffBelow;
    case RelayState::CutOff:
        m_state = RelayState::Closed;
        return RelayChange::Reclosed;
    case RelayState::NoPower:
        break;
    }
    return RelayChange::None;
}

double VoltageRelay::timeLeft() const
{
    return m_left;
}

RelayState VoltageRelay::state() const
{
    return m_state;
}

double VoltageRelay::voltage() const
{
    return m_voltage;
}

void VoltageRelay::startDelay(double seconds)
{
    m_left = seconds;
}

void VoltageRelay::stopDelay()
{
    m_left = Infinity;
}

bool VoltageRelay::delayRuns() const
{
    return m_left != Infinity;
}
