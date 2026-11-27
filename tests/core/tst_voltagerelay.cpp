// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/voltagerelay.h"

#include <QtTest>

#include <limits>

namespace {

constexpr double Infinity = std::numeric_limits<double>::infinity();

VoltageRelaySpec spec()
{
    VoltageRelaySpec s;
    s.upper = 250;
    s.lower = 170;
    s.upperRecover = 245;
    s.lowerRecover = 173;
    s.lowDelay = 0.5;
    s.powerUpDelay = 5;
    s.reconnectDelay = 15;
    s.noPower = 50;
    return s;
}

VoltageRelay waiting()
{
    VoltageRelay relay(spec());
    relay.see(230);
    return relay;
}

VoltageRelay closed()
{
    VoltageRelay relay = waiting();
    relay.advance(5);
    return relay;
}

VoltageRelay cutOffAbove()
{
    VoltageRelay relay = closed();
    relay.see(251);
    return relay;
}

} // namespace

class TestVoltageRelay : public QObject
{
    Q_OBJECT

private slots:
    void startsWithNoPower()
    {
        VoltageRelay relay(spec());
        QCOMPARE(relay.state(), RelayState::NoPower);
        QCOMPARE(relay.timeLeft(), Infinity);
        QCOMPARE(relay.see(49.9), RelayChange::None);
    }

    void powerUpWaitsThenCloses()
    {
        VoltageRelay relay(spec());
        QCOMPARE(relay.see(230), RelayChange::None);
        QCOMPARE(relay.state(), RelayState::Waiting);
        QCOMPARE(relay.timeLeft(), 5.0);
        QCOMPARE(relay.advance(4.9), RelayChange::None);
        QCOMPARE(relay.state(), RelayState::Waiting);
        QCOMPARE(relay.advance(0.1), RelayChange::Closed);
        QCOMPARE(relay.state(), RelayState::Closed);
    }

    void overvoltageCutsOffAtOnce()
    {
        VoltageRelay relay = closed();
        QCOMPARE(relay.see(250), RelayChange::None);
        QCOMPARE(relay.state(), RelayState::Closed);
        QCOMPARE(relay.see(250.1), RelayChange::CutOffAbove);
        QCOMPARE(relay.state(), RelayState::CutOff);
    }

    void reconnectsAfterTheVoltageIsNormal()
    {
        VoltageRelay relay = cutOffAbove();
        QCOMPARE(relay.see(246), RelayChange::None);
        QCOMPARE(relay.timeLeft(), Infinity);
        relay.see(245);
        QCOMPARE(relay.timeLeft(), 15.0);
        QCOMPARE(relay.advance(10), RelayChange::None);
        QCOMPARE(relay.timeLeft(), 5.0);
        relay.see(246);
        QCOMPARE(relay.timeLeft(), Infinity);
        relay.see(240);
        QCOMPARE(relay.timeLeft(), 15.0);
        QCOMPARE(relay.advance(15), RelayChange::Reclosed);
        QCOMPARE(relay.state(), RelayState::Closed);
    }

    void lowVoltageWaitsHalfASecond()
    {
        VoltageRelay relay = closed();
        QCOMPARE(relay.see(169.9), RelayChange::None);
        QCOMPARE(relay.timeLeft(), 0.5);
        relay.see(171);
        QCOMPARE(relay.timeLeft(), Infinity);
        relay.see(169);
        QCOMPARE(relay.advance(0.5), RelayChange::CutOffBelow);
        QCOMPARE(relay.state(), RelayState::CutOff);
        relay.see(172.9);
        QCOMPARE(relay.timeLeft(), Infinity);
        relay.see(173);
        QCOMPARE(relay.timeLeft(), 15.0);
    }

    void waitingCutsOffOnEitherLimit()
    {
        VoltageRelay high = waiting();
        QCOMPARE(high.see(260), RelayChange::CutOffAbove);
        VoltageRelay low = waiting();
        QCOMPARE(low.see(160), RelayChange::CutOffBelow);
    }

    void powerArrivingOutsideTheLimitsCutsOff()
    {
        VoltageRelay high(spec());
        QCOMPARE(high.see(350), RelayChange::CutOffAbove);
        VoltageRelay low(spec());
        QCOMPARE(low.see(150), RelayChange::CutOffBelow);
    }

    void losingPowerFromAnyState_data()
    {
        QTest::addColumn<int>("state");
        QTest::newRow("waiting") << int(RelayState::Waiting);
        QTest::newRow("closed") << int(RelayState::Closed);
        QTest::newRow("cut off") << int(RelayState::CutOff);
    }

    void losingPowerFromAnyState()
    {
        QFETCH(int, state);
        VoltageRelay relay = state == int(RelayState::Waiting) ? waiting()
                : state == int(RelayState::Closed)             ? closed()
                                                               : cutOffAbove();
        QCOMPARE(relay.state(), RelayState(state));
        QCOMPARE(relay.see(40), RelayChange::LostPower);
        QCOMPARE(relay.state(), RelayState::NoPower);
        QCOMPARE(relay.timeLeft(), Infinity);
    }

    void runningDelayIsNotRestarted()
    {
        VoltageRelay relay = waiting();
        relay.advance(2);
        relay.see(231);
        QCOMPARE(relay.timeLeft(), 3.0);
    }

    void setSpecKeepsRunningDelay()
    {
        VoltageRelay relay = waiting();
        relay.advance(2);
        VoltageRelaySpec changed = spec();
        changed.powerUpDelay = 50;
        relay.setSpec(changed);
        QCOMPARE(relay.timeLeft(), 3.0);

        changed.upper = 220;
        relay.setSpec(changed);
        QCOMPARE(relay.see(230), RelayChange::CutOffAbove);
    }
};

QTEST_APPLESS_MAIN(TestVoltageRelay)
#include "tst_voltagerelay.moc"
