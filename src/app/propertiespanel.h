// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

#include <functional>

class ActionGate;
class EditorScene;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QSpinBox;
class QUndoStack;
class Project;
struct PlacedDevice;
struct PlacedLoad;
struct SupplySettings;
struct Wire;
struct UserAction;

// Shows and edits the selected device (rating, poles), load (power), wire (section, and the length
// of a cable to a load) or the enclosure (size); edits go through the undo stack, and one that
// doesn't fit is refused with a hint.
class PropertiesPanel : public QWidget
{
    Q_OBJECT
public:
    PropertiesPanel(Project &project, QUndoStack &undoStack, EditorScene &scene,
                    QWidget *parent = nullptr);
    // Sends a value still being typed in Power or Length to its object, as Enter would.
    void sendTypedValues();
    // Shows the engineering rows and the supply's box; off shows the basic panel.
    void setEngineeringDetails(bool shown);
    // Asked before every edit; nullptr lets everything through.
    void setActionGate(ActionGate *gate);

signals:
    void hint(const QString &text);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refresh();
    void retranslate();
    void editDevice(const std::function<void(PlacedDevice &)> &change);
    void changeTimeConstant(int seconds);
    void changeRelayUpper(int volts);
    void changeRelayLower(int volts);
    void changeReconnectDelay(int seconds);
    void changeSize(int index);
    void changeSection(int index);
    void changePower(int power);
    void changeLength(double length);
    void changeMaterial(int index);
    void changeAmpacity(int amperes);
    void changeWireTimeConstant(int seconds);
    void changePowerFactor(double powerFactor);
    void changeFaultResistance(double ohms);
    void changeSupplyVoltage(int volts);
    void changeLoopImpedance(double ohms);
    void changeUpstreamCurve(int index);
    void changeUpstreamRating(int index);
    // Shows the load's engineering rows; the fault resistance changes without a refresh() when a
    // fault is set, so it follows the simulation. A field being typed in keeps its text unless
    // forced.
    void refreshFault(bool force = false);
    // Pushes the supply settings, unless the gate refuses them; its hint then shows.
    void editSupply(const SupplySettings &after);
    // Pushes the wire with its section, material or rating changed, or refuses it with a hint.
    void editWire(const Wire &after);
    // Whether the gate lets the edit through; a refusal shows as a hint.
    bool allows(UserAction action);
    [[nodiscard]] QString terminalText(const QString &terminalId) const;
    // the caption with its number, "Lamp 1", or a plug-in appliance's name
    [[nodiscard]] QString loadName(const PlacedLoad &load) const;

    Project &m_project;
    QUndoStack &m_undoStack;
    EditorScene &m_scene;
    ActionGate *m_gate = nullptr;
    QLabel *m_hint;
    QWidget *m_deviceBox;
    QLabel *m_designation;
    QLabel *m_typeName;
    QFormLayout *m_deviceForm;
    QLabel *m_ratingCaption;
    QComboBox *m_rating;
    QLabel *m_polesCaption;
    QComboBox *m_poles;
    QLabel *m_polesValue;
    QLabel *m_curveCaption;
    QWidget *m_curveField;
    QLabel *m_curve;
    QComboBox *m_curveCombo;
    QLabel *m_residualCaption;
    QWidget *m_residualField;
    QLabel *m_residual;
    QComboBox *m_residualCombo;
    QLabel *m_rcdTypeCaption;
    QWidget *m_rcdTypeField;
    QLabel *m_rcdType;
    QComboBox *m_rcdTypeCombo;
    QWidget *m_deviceEngineering;
    QLabel *m_deviceEngineeringTitle;
    QFormLayout *m_engineeringForm;
    QLabel *m_timeConstantCaption;
    QSpinBox *m_timeConstant;
    QLabel *m_relayUpperCaption;
    QSpinBox *m_relayUpper;
    QLabel *m_relayLowerCaption;
    QSpinBox *m_relayLower;
    QLabel *m_reconnectDelayCaption;
    QSpinBox *m_reconnectDelay;
    QLabel *m_relayLimitsCaption;
    QLabel *m_relayLimits;
    // The device, load and wire whose values refresh() last filled in. A typed value arrives when
    // its field loses the focus, which can happen around a click that selects something else, and a
    // selection change sends one still being typed first. So edits go to these rather than to the
    // selection.
    QString m_deviceId;
    QString m_loadId;
    QString m_wireId;
    QWidget *m_loadBox;
    QLabel *m_loadName;
    QLabel *m_loadType;
    QFormLayout *m_loadForm;
    QLabel *m_powerCaption;
    QSpinBox *m_power;
    QLabel *m_plugStatus;
    QLabel *m_socketContentsCaption;
    QLabel *m_socketContents;
    QWidget *m_loadEngineering;
    QLabel *m_loadEngineeringTitle;
    QFormLayout *m_loadEngineeringForm;
    QLabel *m_powerFactorCaption;
    QDoubleSpinBox *m_powerFactor;
    QLabel *m_faultResistanceCaption;
    QDoubleSpinBox *m_faultResistance;
    QWidget *m_wireBox;
    QLabel *m_wireTitle;
    QLabel *m_wireEnds;
    QFormLayout *m_wireForm;
    QLabel *m_sectionCaption;
    QComboBox *m_section;
    QLabel *m_lengthCaption;
    QDoubleSpinBox *m_length;
    QLabel *m_cableNote;
    QWidget *m_wireEngineering;
    QLabel *m_wireEngineeringTitle;
    QFormLayout *m_wireEngineeringForm;
    QLabel *m_materialCaption;
    QComboBox *m_material;
    QLabel *m_ampacityCaption;
    QSpinBox *m_ampacity;
    QLabel *m_wireTimeConstantCaption;
    QSpinBox *m_wireTimeConstant;
    QLabel *m_wireTimeConstantNote;
    QWidget *m_enclosureBox;
    QLabel *m_enclosureTitle;
    QLabel *m_sizeCaption;
    QComboBox *m_size;
    QWidget *m_supplyBox;
    QLabel *m_supplyTitle;
    QLabel *m_supplyVoltageCaption;
    QSpinBox *m_supplyVoltage;
    QLabel *m_loopImpedanceCaption;
    QDoubleSpinBox *m_loopImpedance;
    QLabel *m_upstreamCaption;
    QComboBox *m_upstreamCurve;
    QComboBox *m_upstreamRating;
    bool m_engineeringDetails = false;
};
