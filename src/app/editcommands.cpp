// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editcommands.h"

#include <QtAssert>

#include <algorithm>
#include <utility>

AddDeviceCommand::AddDeviceCommand(Project &project, PlacedDevice device)
    : m_project(project)
    , m_device(std::move(device))
{
}

QString AddDeviceCommand::deviceId() const
{
    return m_device.id;
}

void AddDeviceCommand::undo()
{
    [[maybe_unused]] const bool removed = m_project.removeDevice(m_device.id);
    Q_ASSERT(removed);
}

void AddDeviceCommand::redo()
{
    m_device.id = m_project.addDevice(m_device);
    Q_ASSERT(!m_device.id.isEmpty());
}

RemoveDeviceCommand::RemoveDeviceCommand(Project &project, const QString &id)
    : m_project(project)
{
    const PlacedDevice *device = project.device(id);
    Q_ASSERT(device);
    m_device = *device;
}

void RemoveDeviceCommand::undo()
{
    [[maybe_unused]] const QString id = m_project.addDevice(m_device, m_index);
    Q_ASSERT(id == m_device.id);
    for (qsizetype i = 0; i < m_wires.size(); ++i) {
        [[maybe_unused]] const QString wireId = m_project.addWire(m_wires[i], m_wireIndices[i]);
        Q_ASSERT(wireId == m_wires[i].id);
    }
}

void RemoveDeviceCommand::redo()
{
    m_index = std::ranges::find(m_project.devices(), m_device.id, &PlacedDevice::id)
            - m_project.devices().begin();
    m_wires.clear();
    m_wireIndices.clear();
    for (qsizetype i = 0; i < m_project.wires().size(); ++i) {
        const Wire &wire = m_project.wires()[i];
        if (wire.from.startsWith(m_device.id + u':') || wire.to.startsWith(m_device.id + u':')) {
            m_wires.append(wire);
            m_wireIndices.append(i);
        }
    }
    [[maybe_unused]] const bool removed = m_project.removeDevice(m_device.id);
    Q_ASSERT(removed);
}

UpdateDeviceCommand::UpdateDeviceCommand(Project &project, PlacedDevice after)
    : m_project(project)
    , m_after(std::move(after))
{
    const PlacedDevice *device = project.device(m_after.id);
    Q_ASSERT(device);
    m_before = *device;
}

void UpdateDeviceCommand::undo()
{
    [[maybe_unused]] const bool updated = m_project.updateDevice(m_before);
    Q_ASSERT(updated);
}

void UpdateDeviceCommand::redo()
{
    [[maybe_unused]] const bool updated = m_project.updateDevice(m_after);
    Q_ASSERT(updated);
}

AddBusbarCommand::AddBusbarCommand(Project &project, Busbar busbar)
    : m_project(project)
    , m_busbar(std::move(busbar))
{
}

QString AddBusbarCommand::busbarId() const
{
    return m_busbar.id;
}

void AddBusbarCommand::undo()
{
    [[maybe_unused]] const bool removed = m_project.removeBusbar(m_busbar.id);
    Q_ASSERT(removed);
}

void AddBusbarCommand::redo()
{
    m_busbar.id = m_project.addBusbar(m_busbar);
    Q_ASSERT(!m_busbar.id.isEmpty());
}

RemoveBusbarCommand::RemoveBusbarCommand(Project &project, const QString &id)
    : m_project(project)
{
    const Busbar *busbar = project.busbar(id);
    Q_ASSERT(busbar);
    m_busbar = *busbar;
}

void RemoveBusbarCommand::undo()
{
    [[maybe_unused]] const QString id = m_project.addBusbar(m_busbar, m_index);
    Q_ASSERT(id == m_busbar.id);
}

void RemoveBusbarCommand::redo()
{
    m_index = std::ranges::find(m_project.busbars(), m_busbar.id, &Busbar::id)
            - m_project.busbars().begin();
    [[maybe_unused]] const bool removed = m_project.removeBusbar(m_busbar.id);
    Q_ASSERT(removed);
}

UpdateBusbarCommand::UpdateBusbarCommand(Project &project, Busbar after)
    : m_project(project)
    , m_after(std::move(after))
{
    const Busbar *busbar = project.busbar(m_after.id);
    Q_ASSERT(busbar);
    m_before = *busbar;
}

void UpdateBusbarCommand::undo()
{
    [[maybe_unused]] const bool updated = m_project.updateBusbar(m_before);
    Q_ASSERT(updated);
}

void UpdateBusbarCommand::redo()
{
    [[maybe_unused]] const bool updated = m_project.updateBusbar(m_after);
    Q_ASSERT(updated);
}

AddWireCommand::AddWireCommand(Project &project, Wire wire)
    : m_project(project)
    , m_wire(std::move(wire))
{
}

QString AddWireCommand::wireId() const
{
    return m_wire.id;
}

void AddWireCommand::undo()
{
    [[maybe_unused]] const bool removed = m_project.removeWire(m_wire.id);
    Q_ASSERT(removed);
}

void AddWireCommand::redo()
{
    m_wire.id = m_project.addWire(m_wire);
    Q_ASSERT(!m_wire.id.isEmpty());
}

RemoveWireCommand::RemoveWireCommand(Project &project, const QString &id)
    : m_project(project)
{
    const Wire *wire = project.wire(id);
    Q_ASSERT(wire);
    m_wire = *wire;
}

void RemoveWireCommand::undo()
{
    [[maybe_unused]] const QString id = m_project.addWire(m_wire, m_index);
    Q_ASSERT(id == m_wire.id);
}

void RemoveWireCommand::redo()
{
    m_index = std::ranges::find(m_project.wires(), m_wire.id, &Wire::id)
            - m_project.wires().begin();
    [[maybe_unused]] const bool removed = m_project.removeWire(m_wire.id);
    Q_ASSERT(removed);
}

UpdateWireCommand::UpdateWireCommand(Project &project, Wire after)
    : m_project(project)
    , m_after(std::move(after))
{
    const Wire *wire = project.wire(m_after.id);
    Q_ASSERT(wire);
    m_before = *wire;
}

void UpdateWireCommand::undo()
{
    [[maybe_unused]] const bool updated = m_project.updateWire(m_before);
    Q_ASSERT(updated);
}

void UpdateWireCommand::redo()
{
    [[maybe_unused]] const bool updated = m_project.updateWire(m_after);
    Q_ASSERT(updated);
}

SetEnclosureCommand::SetEnclosureCommand(Project &project, QString enclosureId)
    : m_project(project)
    , m_before(project.enclosure().id)
    , m_after(std::move(enclosureId))
    , m_movedLoads(project.loadsBelowEnclosure())
    , m_points(project.handPoints())
{
}

void SetEnclosureCommand::undo()
{
    [[maybe_unused]] const bool set = m_project.setEnclosure(m_before, m_movedLoads, m_points);
    Q_ASSERT(set);
}

void SetEnclosureCommand::redo()
{
    [[maybe_unused]] const bool set = m_project.setEnclosure(m_after, m_movedLoads);
    Q_ASSERT(set);
}

SetSupplyCommand::SetSupplyCommand(Project &project, SupplySettings after)
    : m_project(project)
    , m_before(project.supplySettings())
    , m_after(std::move(after))
{
}

void SetSupplyCommand::undo()
{
    [[maybe_unused]] const bool set = m_project.setSupplySettings(m_before);
    Q_ASSERT(set);
}

void SetSupplyCommand::redo()
{
    [[maybe_unused]] const bool set = m_project.setSupplySettings(m_after);
    Q_ASSERT(set);
}

AddLoadCommand::AddLoadCommand(Project &project, PlacedLoad load)
    : m_project(project)
    , m_load(std::move(load))
{
}

QString AddLoadCommand::loadId() const
{
    return m_load.id;
}

void AddLoadCommand::undo()
{
    [[maybe_unused]] const bool removed = m_project.removeLoad(m_load.id);
    Q_ASSERT(removed);
}

void AddLoadCommand::redo()
{
    m_load.id = m_project.addLoad(m_load);
    Q_ASSERT(!m_load.id.isEmpty());
}

RemoveLoadCommand::RemoveLoadCommand(Project &project, const QString &id)
    : m_project(project)
{
    const PlacedLoad *load = project.load(id);
    Q_ASSERT(load);
    m_load = *load;
}

void RemoveLoadCommand::undo()
{
    // The appliances hang unplugged where the socket was, so the socket does not fit until they
    // are lifted out. It goes back first, since an appliance can only be plugged into an existing
    // socket, then the appliances, each at its original index.
    for (const PlacedLoad &appliance : m_appliances)
        m_project.removeLoad(appliance.id);
    const qsizetype before = std::ranges::count_if(m_applianceIndices,
                                                   [this](qsizetype i) { return i < m_index; });
    [[maybe_unused]] const QString id = m_project.addLoad(m_load, m_index - before);
    Q_ASSERT(id == m_load.id);
    for (qsizetype i = 0; i < m_appliances.size(); ++i) {
        [[maybe_unused]] const QString applianceId
                = m_project.addLoad(m_appliances[i], m_applianceIndices[i]);
        Q_ASSERT(applianceId == m_appliances[i].id);
    }
    for (qsizetype i = 0; i < m_wires.size(); ++i) {
        [[maybe_unused]] const QString wireId = m_project.addWire(m_wires[i], m_wireIndices[i]);
        Q_ASSERT(wireId == m_wires[i].id);
    }
}

void RemoveLoadCommand::redo()
{
    m_index = std::ranges::find(m_project.loads(), m_load.id, &PlacedLoad::id)
            - m_project.loads().begin();
    m_appliances.clear();
    m_applianceIndices.clear();
    for (const PlacedLoad &load : m_project.loads()) { // loads() order, so indices ascend
        if (load.socket == m_load.id) {
            m_appliances.append(load);
            m_applianceIndices.append(&load - m_project.loads().constData());
        }
    }
    m_wires.clear();
    m_wireIndices.clear();
    for (qsizetype i = 0; i < m_project.wires().size(); ++i) {
        const Wire &wire = m_project.wires()[i];
        if (wire.from.startsWith(m_load.id + u':') || wire.to.startsWith(m_load.id + u':')) {
            m_wires.append(wire);
            m_wireIndices.append(i);
        }
    }
    [[maybe_unused]] const bool removed = m_project.removeLoad(m_load.id);
    Q_ASSERT(removed);
}

UpdateLoadCommand::UpdateLoadCommand(Project &project, PlacedLoad after)
    : m_project(project)
    , m_after(std::move(after))
{
    const PlacedLoad *load = project.load(m_after.id);
    Q_ASSERT(load);
    m_before = *load;
}

void UpdateLoadCommand::undo()
{
    [[maybe_unused]] const bool updated = m_project.updateLoad(m_before);
    Q_ASSERT(updated);
}

void UpdateLoadCommand::redo()
{
    [[maybe_unused]] const bool updated = m_project.updateLoad(m_after);
    Q_ASSERT(updated);
}

SetCableLengthCommand::SetCableLengthCommand(Project &project, const QString &wireId, double length)
    : m_project(project)
    , m_wireId(wireId)
    , m_length(length)
{
    const Wire *wire = project.wire(wireId);
    Q_ASSERT(wire);
    for (const QString &id : project.cableWires(wire->from, wire->to))
        m_before.append(*project.wire(id));
}

void SetCableLengthCommand::undo()
{
    for (const Wire &wire : m_before) {
        [[maybe_unused]] const bool updated = m_project.updateWire(wire);
        Q_ASSERT(updated);
    }
}

void SetCableLengthCommand::redo()
{
    [[maybe_unused]] const bool set = m_project.setCableLength(m_wireId, m_length);
    Q_ASSERT(set);
}
