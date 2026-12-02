// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/propertiespanel.h"

#include "app/actiongate.h"
#include "app/editcommands.h"
#include "app/editorscene.h"
#include "app/language.h"
#include "app/sectiontext.h"
#include "core/catalog.h"
#include "core/project.h"
#include "core/simulation.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLocale>
#include <QSpinBox>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>

namespace {
// The length spin's smallest value: a cable to a load as always, a panel wire from 0.1 m.
constexpr double MinLoadWireLength = 0.5;
constexpr double MinPanelWireLength = 0.1;

QString catalogText(const QString &source)
{
    return QCoreApplication::translate("Catalog", source.toUtf8().constData());
}

QLabel *namedLabel(const char *name, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QString::fromLatin1(name));
    return label;
}

QComboBox *namedCombo(const char *name, QWidget *parent)
{
    auto *combo = new QComboBox(parent);
    combo->setObjectName(QString::fromLatin1(name));
    return combo;
}

QSpinBox *namedSpin(const char *name, int min, int max, QWidget *parent)
{
    auto *spin = new QSpinBox(parent);
    spin->setObjectName(QString::fromLatin1(name));
    spin->setRange(min, max);
    spin->setKeyboardTracking(false);
    return spin;
}
} // namespace

PropertiesPanel::PropertiesPanel(Project &project, QUndoStack &undoStack, EditorScene &scene,
                                 QWidget *parent)
    : QWidget(parent)
    , m_project(project)
    , m_undoStack(undoStack)
    , m_scene(scene)
{
    setObjectName(QStringLiteral("propertiesPanel"));
    auto *layout = new QVBoxLayout(this);

    m_hint = namedLabel("propertiesHint", this);
    m_hint->setWordWrap(true);
    m_hint->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    layout->addWidget(m_hint);

    m_deviceBox = new QWidget(this);
    auto *deviceLayout = new QVBoxLayout(m_deviceBox);
    deviceLayout->setContentsMargins(0, 0, 0, 0);
    m_designation = namedLabel("designationLabel", m_deviceBox);
    QFont bold = m_designation->font();
    bold.setBold(true);
    m_designation->setFont(bold);
    m_typeName = namedLabel("typeNameLabel", m_deviceBox);
    m_typeName->setWordWrap(true);
    deviceLayout->addWidget(m_designation);
    deviceLayout->addWidget(m_typeName);
    m_deviceForm = new QFormLayout;
    m_deviceForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    deviceLayout->addLayout(m_deviceForm);
    m_ratingCaption = new QLabel(m_deviceBox);
    m_rating = namedCombo("ratingCombo", m_deviceBox);
    m_deviceForm->addRow(m_ratingCaption, m_rating);
    // The pole count is a drop-down when the type has several variants, otherwise plain text.
    m_polesCaption = new QLabel(m_deviceBox);
    auto *polesField = new QWidget(m_deviceBox);
    auto *polesLayout = new QVBoxLayout(polesField);
    polesLayout->setContentsMargins(0, 0, 0, 0);
    m_poles = namedCombo("polesCombo", polesField);
    m_polesValue = namedLabel("polesValueLabel", polesField);
    polesLayout->addWidget(m_poles);
    polesLayout->addWidget(m_polesValue);
    m_deviceForm->addRow(m_polesCaption, polesField);
    m_curveCaption = new QLabel(m_deviceBox);
    // The curve is plain text, or a drop-down with the engineering details.
    m_curveField = new QWidget(m_deviceBox);
    auto *curveLayout = new QVBoxLayout(m_curveField);
    curveLayout->setContentsMargins(0, 0, 0, 0);
    m_curve = namedLabel("curveValueLabel", m_curveField);
    m_curveCombo = namedCombo("curveCombo", m_curveField);
    curveLayout->addWidget(m_curve);
    curveLayout->addWidget(m_curveCombo);
    m_deviceForm->addRow(m_curveCaption, m_curveField);
    m_residualCaption = new QLabel(m_deviceBox);
    m_residualField = new QWidget(m_deviceBox);
    auto *residualLayout = new QVBoxLayout(m_residualField);
    residualLayout->setContentsMargins(0, 0, 0, 0);
    m_residual = namedLabel("residualValueLabel", m_residualField);
    m_residualCombo = namedCombo("residualCombo", m_residualField);
    residualLayout->addWidget(m_residual);
    residualLayout->addWidget(m_residualCombo);
    m_deviceForm->addRow(m_residualCaption, m_residualField);
    m_rcdTypeCaption = new QLabel(m_deviceBox);
    m_rcdTypeField = new QWidget(m_deviceBox);
    auto *rcdTypeLayout = new QVBoxLayout(m_rcdTypeField);
    rcdTypeLayout->setContentsMargins(0, 0, 0, 0);
    m_rcdType = namedLabel("rcdTypeValueLabel", m_rcdTypeField);
    m_rcdTypeCombo = namedCombo("rcdTypeCombo", m_rcdTypeField);
    rcdTypeLayout->addWidget(m_rcdType);
    rcdTypeLayout->addWidget(m_rcdTypeCombo);
    m_deviceForm->addRow(m_rcdTypeCaption, m_rcdTypeField);
    m_deviceEngineering = new QWidget(m_deviceBox);
    auto *engineeringLayout = new QVBoxLayout(m_deviceEngineering);
    engineeringLayout->setContentsMargins(0, 0, 0, 0);
    m_deviceEngineeringTitle = namedLabel("deviceEngineeringLabel", m_deviceEngineering);
    m_deviceEngineeringTitle->setFont(bold);
    engineeringLayout->addWidget(m_deviceEngineeringTitle);
    m_engineeringForm = new QFormLayout;
    m_engineeringForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    engineeringLayout->addLayout(m_engineeringForm);
    m_timeConstantCaption = new QLabel(m_deviceEngineering);
    m_timeConstant = namedSpin("timeConstantSpin", int(MinDeviceTimeConstant),
                               int(MaxDeviceTimeConstant), m_deviceEngineering);
    m_engineeringForm->addRow(m_timeConstantCaption, m_timeConstant);
    m_relayUpperCaption = new QLabel(m_deviceEngineering);
    m_relayUpper = namedSpin("relayUpperSpin", int(MinRelayUpper), int(MaxRelayUpper),
                             m_deviceEngineering);
    m_engineeringForm->addRow(m_relayUpperCaption, m_relayUpper);
    m_relayLowerCaption = new QLabel(m_deviceEngineering);
    m_relayLower = namedSpin("relayLowerSpin", int(MinRelayLower), int(MaxRelayLower),
                             m_deviceEngineering);
    m_engineeringForm->addRow(m_relayLowerCaption, m_relayLower);
    m_reconnectDelayCaption = new QLabel(m_deviceEngineering);
    m_reconnectDelay = namedSpin("reconnectDelaySpin", int(MinReconnectDelay),
                                 int(MaxReconnectDelay), m_deviceEngineering);
    m_engineeringForm->addRow(m_reconnectDelayCaption, m_reconnectDelay);
    // Hidden from the start: showing the device box must not show these for a moment, which would
    // resize the docks.
    m_deviceEngineering->hide();
    m_curveCombo->hide();
    m_residualCombo->hide();
    m_rcdTypeCombo->hide();
    // Wrapped, so below the form, as in the load box.
    m_relayLimitsCaption = new QLabel(m_deviceBox);
    m_relayLimits = namedLabel("relayLimitsLabel", m_deviceBox);
    m_relayLimits->setWordWrap(true);
    deviceLayout->addWidget(m_relayLimitsCaption);
    deviceLayout->addWidget(m_relayLimits);
    deviceLayout->addWidget(m_deviceEngineering); // under the basic rows
    layout->addWidget(m_deviceBox);

    m_loadBox = new QWidget(this);
    m_loadBox->setObjectName(QStringLiteral("loadBox"));
    auto *loadLayout = new QVBoxLayout(m_loadBox);
    loadLayout->setContentsMargins(0, 0, 0, 0);
    m_loadName = namedLabel("loadNameLabel", m_loadBox);
    m_loadName->setFont(bold);
    m_loadType = namedLabel("loadTypeLabel", m_loadBox);
    m_loadType->setWordWrap(true);
    loadLayout->addWidget(m_loadName);
    loadLayout->addWidget(m_loadType);
    m_loadForm = new QFormLayout;
    m_loadForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    loadLayout->addLayout(m_loadForm);
    m_powerCaption = new QLabel(m_loadBox);
    m_power = new QSpinBox(m_loadBox);
    m_power->setObjectName(QStringLiteral("powerSpin"));
    m_power->setRange(1, MaxLoadPower);
    m_power->setKeyboardTracking(false);
    m_loadForm->addRow(m_powerCaption, m_power);
    // Wrapped labels go below the forms: inside a QFormLayout one squeezes the rows above it.
    m_plugStatus = namedLabel("plugStatusLabel", m_loadBox);
    m_plugStatus->setWordWrap(true);
    loadLayout->addWidget(m_plugStatus);
    m_socketContentsCaption = new QLabel(m_loadBox);
    m_socketContents = namedLabel("socketContentsLabel", m_loadBox);
    m_socketContents->setWordWrap(true);
    loadLayout->addWidget(m_socketContentsCaption);
    loadLayout->addWidget(m_socketContents);
    m_loadEngineering = new QWidget(m_loadBox);
    auto *loadEngineeringLayout = new QVBoxLayout(m_loadEngineering);
    loadEngineeringLayout->setContentsMargins(0, 0, 0, 0);
    m_loadEngineeringTitle = namedLabel("loadEngineeringLabel", m_loadEngineering);
    m_loadEngineeringTitle->setFont(bold);
    loadEngineeringLayout->addWidget(m_loadEngineeringTitle);
    m_loadEngineeringForm = new QFormLayout;
    m_loadEngineeringForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    loadEngineeringLayout->addLayout(m_loadEngineeringForm);
    m_powerFactorCaption = new QLabel(m_loadEngineering);
    m_powerFactor = new QDoubleSpinBox(m_loadEngineering);
    m_powerFactor->setObjectName(QStringLiteral("powerFactorSpin"));
    m_powerFactor->setDecimals(2);
    m_powerFactor->setRange(MinPowerFactor, 1);
    m_powerFactor->setSingleStep(0.01);
    m_powerFactor->setKeyboardTracking(false);
    m_loadEngineeringForm->addRow(m_powerFactorCaption, m_powerFactor);
    m_faultResistanceCaption = new QLabel(m_loadEngineering);
    m_faultResistance = new QDoubleSpinBox(m_loadEngineering);
    m_faultResistance->setObjectName(QStringLiteral("faultResistanceSpin"));
    m_faultResistance->setDecimals(3);
    m_faultResistance->setRange(MinFaultResistance, MaxFaultResistance);
    m_faultResistance->setKeyboardTracking(false);
    m_loadEngineeringForm->addRow(m_faultResistanceCaption, m_faultResistance);
    // Hidden from the start, like the device's engineering rows.
    m_loadEngineering->hide();
    loadLayout->addWidget(m_loadEngineering); // under the basic rows
    layout->addWidget(m_loadBox);

    m_wireBox = new QWidget(this);
    auto *wireLayout = new QVBoxLayout(m_wireBox);
    wireLayout->setContentsMargins(0, 0, 0, 0);
    m_wireTitle = new QLabel(m_wireBox);
    m_wireTitle->setFont(bold);
    m_wireEnds = namedLabel("wireEndsLabel", m_wireBox);
    m_wireEnds->setWordWrap(true);
    wireLayout->addWidget(m_wireTitle);
    wireLayout->addWidget(m_wireEnds);
    m_wireForm = new QFormLayout;
    m_wireForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    wireLayout->addLayout(m_wireForm);
    m_sectionCaption = new QLabel(m_wireBox);
    m_section = namedCombo("sectionCombo", m_wireBox);
    m_wireForm->addRow(m_sectionCaption, m_section);
    m_lengthCaption = new QLabel(m_wireBox);
    m_length = new QDoubleSpinBox(m_wireBox);
    m_length->setObjectName(QStringLiteral("lengthSpin"));
    m_length->setDecimals(1);
    m_length->setRange(0.5, MaxWireLength);
    m_length->setSingleStep(0.5);
    m_length->setKeyboardTracking(false);
    m_wireForm->addRow(m_lengthCaption, m_length);
    m_cableNote = namedLabel("cableNoteLabel", m_wireBox);
    m_cableNote->setWordWrap(true);
    wireLayout->addWidget(m_cableNote);
    m_wireEngineering = new QWidget(m_wireBox);
    auto *wireEngineeringLayout = new QVBoxLayout(m_wireEngineering);
    wireEngineeringLayout->setContentsMargins(0, 0, 0, 0);
    m_wireEngineeringTitle = namedLabel("wireEngineeringLabel", m_wireEngineering);
    m_wireEngineeringTitle->setFont(bold);
    wireEngineeringLayout->addWidget(m_wireEngineeringTitle);
    m_wireEngineeringForm = new QFormLayout;
    m_wireEngineeringForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    wireEngineeringLayout->addLayout(m_wireEngineeringForm);
    m_materialCaption = new QLabel(m_wireEngineering);
    m_material = namedCombo("materialCombo", m_wireEngineering);
    m_wireEngineeringForm->addRow(m_materialCaption, m_material);
    m_ampacityCaption = new QLabel(m_wireEngineering);
    m_ampacity = namedSpin("ampacitySpin", int(MinAmpacity), int(MaxAmpacity), m_wireEngineering);
    m_wireEngineeringForm->addRow(m_ampacityCaption, m_ampacity);
    m_wireTimeConstantCaption = new QLabel(m_wireEngineering);
    m_wireTimeConstant = namedSpin("wireTimeConstantSpin", int(MinWireTimeConstant),
                                   int(MaxWireTimeConstant), m_wireEngineering);
    m_wireEngineeringForm->addRow(m_wireTimeConstantCaption, m_wireTimeConstant);
    // Below the form, like the other wrapped labels.
    m_wireTimeConstantNote = namedLabel("wireTimeConstantNote", m_wireEngineering);
    m_wireTimeConstantNote->setWordWrap(true);
    wireEngineeringLayout->addWidget(m_wireTimeConstantNote);
    // Hidden from the start, like the device's engineering rows.
    m_wireEngineering->hide();
    wireLayout->addWidget(m_wireEngineering); // under the basic rows
    layout->addWidget(m_wireBox);

    m_enclosureBox = new QWidget(this);
    auto *enclosureLayout = new QVBoxLayout(m_enclosureBox);
    enclosureLayout->setContentsMargins(0, 0, 0, 0);
    m_enclosureTitle = new QLabel(m_enclosureBox);
    m_enclosureTitle->setFont(bold);
    enclosureLayout->addWidget(m_enclosureTitle);
    auto *enclosureForm = new QFormLayout;
    enclosureForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    enclosureLayout->addLayout(enclosureForm);
    m_sizeCaption = new QLabel(m_enclosureBox);
    m_size = namedCombo("enclosureSizeCombo", m_enclosureBox);
    for (const EnclosureType &enclosure : m_project.catalog().enclosures)
        m_size->addItem(QString::number(enclosure.modules), enclosure.id);
    enclosureForm->addRow(m_sizeCaption, m_size);
    layout->addWidget(m_enclosureBox);

    m_supplyBox = new QWidget(this);
    m_supplyBox->setObjectName(QStringLiteral("supplyBox"));
    auto *supplyLayout = new QVBoxLayout(m_supplyBox);
    supplyLayout->setContentsMargins(0, 0, 0, 0);
    m_supplyTitle = new QLabel(m_supplyBox);
    m_supplyTitle->setFont(bold);
    supplyLayout->addWidget(m_supplyTitle);
    auto *supplyForm = new QFormLayout;
    supplyForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    supplyLayout->addLayout(supplyForm);
    m_supplyVoltageCaption = new QLabel(m_supplyBox);
    m_supplyVoltage = namedSpin("supplyVoltageSpin", int(MinSupplyVoltage), int(MaxSupplyVoltage),
                                m_supplyBox);
    supplyForm->addRow(m_supplyVoltageCaption, m_supplyVoltage);
    m_loopImpedanceCaption = new QLabel(m_supplyBox);
    m_loopImpedance = new QDoubleSpinBox(m_supplyBox);
    m_loopImpedance->setObjectName(QStringLiteral("loopImpedanceSpin"));
    m_loopImpedance->setDecimals(2);
    m_loopImpedance->setRange(MinLoopImpedance, MaxLoopImpedance);
    m_loopImpedance->setSingleStep(0.1);
    m_loopImpedance->setKeyboardTracking(false);
    supplyForm->addRow(m_loopImpedanceCaption, m_loopImpedance);
    m_upstreamCaption = new QLabel(m_supplyBox);
    auto *upstreamField = new QWidget(m_supplyBox);
    auto *upstreamLayout = new QHBoxLayout(upstreamField);
    upstreamLayout->setContentsMargins(0, 0, 0, 0);
    m_upstreamCurve = namedCombo("upstreamCurveCombo", upstreamField);
    m_upstreamRating = namedCombo("upstreamRatingCombo", upstreamField);
    upstreamLayout->addWidget(m_upstreamCurve);
    upstreamLayout->addWidget(m_upstreamRating);
    supplyForm->addRow(m_upstreamCaption, upstreamField);
    layout->addWidget(m_supplyBox);
    layout->addStretch();
    m_wireBox->setObjectName(QStringLiteral("wireBox"));

    connect(m_rating, &QComboBox::activated, this, [this](int index) {
        const int current = m_rating->itemData(index).toInt();
        editDevice(
                [current](PlacedDevice &device) { device.parameters["ratedCurrent"] = current; });
    });
    connect(m_poles, &QComboBox::activated, this, [this](int index) {
        const QString poles = m_poles->itemText(index);
        editDevice([poles](PlacedDevice &device) { device.poles = poles; });
    });
    connect(m_residualCombo, &QComboBox::activated, this, [this](int index) {
        const int current = m_residualCombo->itemData(index).toInt();
        editDevice([current](PlacedDevice &device) {
            device.parameters["residualCurrent"] = current;
        });
    });
    connect(m_rcdTypeCombo, &QComboBox::activated, this, [this](int index) {
        const QString type = m_rcdTypeCombo->itemText(index);
        editDevice([type](PlacedDevice &device) { device.parameters["rcdType"] = type; });
    });
    connect(m_curveCombo, &QComboBox::activated, this, [this](int index) {
        const QString curve = m_curveCombo->itemText(index);
        editDevice([curve](PlacedDevice &device) { device.parameters["curve"] = curve; });
    });
    connect(m_timeConstant, &QSpinBox::valueChanged, this, &PropertiesPanel::changeTimeConstant);
    connect(m_relayUpper, &QSpinBox::valueChanged, this, &PropertiesPanel::changeRelayUpper);
    connect(m_relayLower, &QSpinBox::valueChanged, this, &PropertiesPanel::changeRelayLower);
    connect(m_reconnectDelay, &QSpinBox::valueChanged, this,
            &PropertiesPanel::changeReconnectDelay);
    connect(m_size, &QComboBox::activated, this, &PropertiesPanel::changeSize);
    connect(m_section, &QComboBox::activated, this, &PropertiesPanel::changeSection);
    connect(m_power, &QSpinBox::valueChanged, this, &PropertiesPanel::changePower);
    connect(m_length, &QDoubleSpinBox::valueChanged, this, &PropertiesPanel::changeLength);
    connect(m_material, &QComboBox::activated, this, &PropertiesPanel::changeMaterial);
    connect(m_ampacity, &QSpinBox::valueChanged, this, &PropertiesPanel::changeAmpacity);
    connect(m_wireTimeConstant, &QSpinBox::valueChanged, this,
            &PropertiesPanel::changeWireTimeConstant);
    connect(m_powerFactor, &QDoubleSpinBox::valueChanged, this,
            &PropertiesPanel::changePowerFactor);
    connect(m_faultResistance, &QDoubleSpinBox::valueChanged, this,
            &PropertiesPanel::changeFaultResistance);
    connect(m_supplyVoltage, &QSpinBox::valueChanged, this, &PropertiesPanel::changeSupplyVoltage);
    connect(m_loopImpedance, &QDoubleSpinBox::valueChanged, this,
            &PropertiesPanel::changeLoopImpedance);
    connect(m_upstreamCurve, &QComboBox::activated, this, &PropertiesPanel::changeUpstreamCurve);
    connect(m_upstreamRating, &QComboBox::activated, this, &PropertiesPanel::changeUpstreamRating);
    connect(&m_scene.simulation(), &Simulation::solved, this, [this] { refreshFault(); });
    // A value still being typed is sent to its object before the panel shows another one. Not on
    // Project::changed: that also comes from inside an undo, where a push would break the stack.
    connect(&m_scene, &QGraphicsScene::selectionChanged, this, [this] {
        sendTypedValues();
        refresh();
    });
    connect(&m_project, &Project::changed, this, &PropertiesPanel::refresh);
    m_power->installEventFilter(this);
    m_length->installEventFilter(this);
    for (QSpinBox *spin : { m_timeConstant, m_relayUpper, m_relayLower, m_reconnectDelay,
                            m_ampacity, m_wireTimeConstant, m_supplyVoltage })
        spin->installEventFilter(this);
    for (QDoubleSpinBox *spin : { m_powerFactor, m_faultResistance, m_loopImpedance })
        spin->installEventFilter(this);
    retranslate();
}

void PropertiesPanel::sendTypedValues()
{
    m_power->interpretText();
    m_length->interpretText();
    for (QSpinBox *spin : { m_timeConstant, m_relayUpper, m_relayLower, m_reconnectDelay,
                            m_ampacity, m_wireTimeConstant, m_supplyVoltage })
        spin->interpretText();
    for (QDoubleSpinBox *spin : { m_powerFactor, m_faultResistance, m_loopImpedance })
        spin->interpretText();
}

void PropertiesPanel::setEngineeringDetails(bool shown)
{
    m_engineeringDetails = shown;
    refresh();
}

void PropertiesPanel::setActionGate(ActionGate *gate)
{
    m_gate = gate;
}

void PropertiesPanel::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

// The fields keep the focus after Enter, and their own text undo would take the undo and redo keys.
// Not taking them over lets the window's Undo and Redo fire (ADR 0026); the refresh after an undo
// or redo shows the model's value in place of one still being typed.
bool PropertiesPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ShortcutOverride) {
        const auto *key = static_cast<QKeyEvent *>(event);
        const QKeyCombination combination = key->keyCombination();
        if (key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)
            || combination == (Qt::CTRL | Qt::Key_Y)
            || combination == (Qt::CTRL | Qt::SHIFT | Qt::Key_Z))
            return true; // left unaccepted, so the shortcut goes ahead
    }
    return QWidget::eventFilter(watched, event);
}

void PropertiesPanel::retranslate()
{
    m_hint->setText(tr("Select a device on the panel to see its properties."));
    m_enclosureTitle->setText(tr("Enclosure"));
    m_supplyTitle->setText(tr("Supply"));
    m_supplyVoltageCaption->setText(tr("Voltage"));
    m_supplyVoltage->setSuffix(tr(" V"));
    m_loopImpedanceCaption->setText(tr("Loop impedance"));
    m_loopImpedance->setSuffix(tr(" \u03a9"));
    m_loadEngineeringTitle->setText(tr("Engineering"));
    m_powerFactorCaption->setText(tr("cos \u03c6"));
    m_faultResistanceCaption->setText(tr("Fault resistance"));
    m_faultResistance->setSuffix(tr(" \u03a9"));
    for (QDoubleSpinBox *spin : { m_powerFactor, m_faultResistance, m_loopImpedance })
        spin->setLocale(QLocale(languageCode(currentLanguage())));
    m_deviceEngineeringTitle->setText(tr("Engineering"));
    m_timeConstantCaption->setText(tr("Thermal time constant"));
    m_timeConstant->setSuffix(tr(" s"));
    m_relayUpperCaption->setText(tr("Upper limit"));
    m_relayUpper->setSuffix(tr(" V"));
    m_relayLowerCaption->setText(tr("Lower limit"));
    m_relayLower->setSuffix(tr(" V"));
    m_reconnectDelayCaption->setText(tr("Back-on delay"));
    m_reconnectDelay->setSuffix(tr(" s"));
    m_wireTitle->setText(tr("Wire"));
    m_sectionCaption->setText(tr("Section"));
    m_lengthCaption->setText(tr("Length"));
    m_length->setSuffix(tr(" m"));
    m_length->setLocale(QLocale(languageCode(currentLanguage()))); // "15,0 м", as sectionText()
    m_wireEngineeringTitle->setText(tr("Engineering"));
    m_materialCaption->setText(tr("Material"));
    m_ampacityCaption->setText(tr("Current rating"));
    m_ampacity->setSuffix(tr(" A"));
    m_wireTimeConstantCaption->setText(tr("Heating time constant"));
    m_wireTimeConstant->setSuffix(tr(" s"));
    m_cableNote->setText(tr("Applies to the whole cable: every wire between the same two places."));
    m_powerCaption->setText(tr("Power"));
    m_power->setSuffix(tr(" W"));
    m_socketContentsCaption->setText(tr("Plugged in"));
    m_ratingCaption->setText(tr("Rating"));
    m_polesCaption->setText(tr("Poles"));
    m_curveCaption->setText(tr("Curve"));
    m_residualCaption->setText(tr("Residual current"));
    m_rcdTypeCaption->setText(tr("RCD type"));
    m_relayLimitsCaption->setText(tr("Limits"));
    m_sizeCaption->setText(tr("Size, modules"));
    refresh();
}

// Fills the widgets with signals blocked, so only user actions reach the activated handlers.
void PropertiesPanel::refresh()
{
    const PlacedDevice *device = m_project.device(m_scene.selectedDeviceId());
    const DeviceType *type = device ? m_project.catalog().deviceType(device->type) : nullptr;
    const Wire *wire = m_project.wire(m_scene.selectedWireId());
    const PlacedLoad *load = m_project.load(m_scene.selectedLoadId());
    const bool enclosure = !type && !wire && !load && m_scene.isEnclosureSelected();
    const bool supply = !type && !wire && !load && !enclosure && m_scene.isSupplySelected();
    m_hint->setVisible(!type && !wire && !load && !enclosure && !supply);
    m_deviceBox->setVisible(type);
    m_loadBox->setVisible(load);
    m_wireBox->setVisible(wire);
    m_enclosureBox->setVisible(enclosure);
    m_supplyBox->setVisible(supply);
    // Only now: hiding a field that has the focus sends its typed value, which goes to these.
    m_deviceId.clear();
    m_loadId.clear();
    m_wireId.clear();

    if (type) {
        m_deviceId = device->id;
        m_designation->setText(m_project.designation(device->id));
        m_typeName->setText(catalogText(type->name));
        const QSignalBlocker ratingBlocker(m_rating);
        m_rating->clear();
        for (const auto &value : type->allowedValues["ratedCurrent"].toArray())
            m_rating->addItem(QStringLiteral("%1 A").arg(value.toInt()), value.toInt());
        m_rating->setCurrentIndex(m_rating->findData(device->parameters["ratedCurrent"].toInt()));

        const QSignalBlocker polesBlocker(m_poles);
        m_poles->clear();
        for (const DeviceVariant &variant : type->variants) {
            const bool wide = variant.poles == u"3P" || variant.poles == u"4P";
            if (!wide || m_project.threePhase() || variant.poles == device->poles)
                m_poles->addItem(variant.poles);
        }
        const bool severalPoles = m_poles->count() > 1;
        m_poles->setCurrentText(device->poles);
        m_poles->setVisible(severalPoles);
        m_polesValue->setText(device->poles);
        m_polesValue->setVisible(!severalPoles);

        const bool hasCurve = device->parameters.contains("curve");
        m_curve->setText(device->parameters["curve"].toString());
        m_curve->setVisible(!m_engineeringDetails);
        m_curveCombo->setVisible(m_engineeringDetails);
        const QSignalBlocker curveBlocker(m_curveCombo);
        m_curveCombo->clear();
        for (const auto &value : type->allowedValues["curve"].toArray())
            m_curveCombo->addItem(value.toString());
        m_curveCombo->setCurrentText(device->parameters["curve"].toString());
        m_deviceForm->setRowVisible(m_curveField, hasCurve);
        const bool hasResidual = device->parameters.contains("residualCurrent");
        m_residual->setText(residualText(*device));
        const QJsonArray residuals = type->allowedValues["residualCurrent"].toArray();
        const bool severalResiduals = residuals.size() > 1;
        m_residual->setVisible(!m_engineeringDetails || !severalResiduals);
        m_residualCombo->setVisible(m_engineeringDetails && severalResiduals);
        const QSignalBlocker residualBlocker(m_residualCombo);
        m_residualCombo->clear();
        for (const auto &value : residuals)
            m_residualCombo->addItem(QStringLiteral("%1 mA").arg(value.toInt()), value.toInt());
        m_residualCombo->setCurrentIndex(
                m_residualCombo->findData(device->parameters["residualCurrent"].toInt()));
        m_deviceForm->setRowVisible(m_residualField, hasResidual);
        const bool hasRcdType = device->parameters.contains("rcdType");
        m_rcdType->setText(device->parameters["rcdType"].toString());
        m_rcdType->setVisible(!m_engineeringDetails);
        m_rcdTypeCombo->setVisible(m_engineeringDetails);
        const QSignalBlocker rcdTypeBlocker(m_rcdTypeCombo);
        m_rcdTypeCombo->clear();
        for (const auto &value : type->allowedValues["rcdType"].toArray())
            m_rcdTypeCombo->addItem(value.toString());
        m_rcdTypeCombo->setCurrentText(device->parameters["rcdType"].toString());
        m_deviceForm->setRowVisible(m_rcdTypeField, hasRcdType);
        const std::optional<VoltageRelaySpec> relay = m_project.relaySpec(*device);
        const bool hasTimeConstant = type->protection.has_value();
        m_deviceEngineering->setVisible(m_engineeringDetails && (hasTimeConstant || relay));
        const QSignalBlocker timeConstantBlocker(m_timeConstant);
        const QSignalBlocker upperBlocker(m_relayUpper);
        const QSignalBlocker lowerBlocker(m_relayLower);
        const QSignalBlocker delayBlocker(m_reconnectDelay);
        m_engineeringForm->setRowVisible(m_timeConstant, hasTimeConstant);
        m_engineeringForm->setRowVisible(m_relayUpper, relay.has_value());
        m_engineeringForm->setRowVisible(m_relayLower, relay.has_value());
        m_engineeringForm->setRowVisible(m_reconnectDelay, relay.has_value());
        if (hasTimeConstant)
            m_timeConstant->setValue(int(m_project.timeConstant(*device)));
        if (relay) {
            m_relayUpper->setValue(int(relay->upper));
            m_relayLower->setValue(int(relay->lower));
            m_reconnectDelay->setValue(int(relay->reconnectDelay));
            const VoltageRelaySpec &spec = *relay;
            m_relayLimits->setText(
                    tr("Off above %1 V and below %2 V; back on %3 s after the voltage is normal")
                            .arg(spec.upper)
                            .arg(spec.lower)
                            .arg(spec.reconnectDelay));
        }
        m_relayLimitsCaption->setVisible(relay.has_value());
        m_relayLimits->setVisible(relay.has_value());
    } else if (load) {
        m_loadId = load->id;
        const LoadType *loadType = m_project.catalog().loadType(load->type);
        m_loadName->setText(loadName(*load));
        m_loadType->setText(catalogText(loadType->name));
        m_loadType->setVisible(!loadType->plugsIn); // an appliance's name is already its type name
        const bool isSocket = !loadType->places.isEmpty();
        m_loadForm->setRowVisible(m_power, !isSocket);
        const QSignalBlocker powerBlocker(m_power);
        m_power->setValue(load->power);

        m_plugStatus->setVisible(loadType->plugsIn);
        const PlacedLoad *socket = m_project.load(load->socket);
        m_plugStatus->setText(socket ? tr("Plugged into %1").arg(loadName(*socket))
                                     : tr("Not plugged in"));
        m_socketContentsCaption->setVisible(isSocket);
        m_socketContents->setVisible(isSocket);
        QStringList appliances;
        for (const QString &id : m_project.pluggedInto(load->id)) {
            const PlacedLoad *appliance = m_project.load(id);
            appliances
                    << tr("%1, %2 W").arg(loadName(*appliance), QString::number(appliance->power));
        }
        m_socketContents->setText(appliances.isEmpty() ? tr("Nothing plugged in")
                                                       : appliances.join(QLatin1Char('\n')));
        {
            const QSignalBlocker powerFactorBlocker(m_powerFactor);
            m_powerFactor->setValue(load->powerFactor);
        }
        refreshFault(true);
    } else if (wire) {
        m_wireId = wire->id;
        m_wireEnds->setText(terminalText(wire->from) + QStringLiteral(" \u2192 ")
                            + terminalText(wire->to));
        const QSignalBlocker sectionBlocker(m_section);
        m_section->clear();
        for (double value : WireSections)
            m_section->addItem(sectionText(value), value);
        m_section->setCurrentIndex(m_section->findData(wire->section));

        const bool toLoad = m_project.load(terminalObject(wire->from))
                || m_project.load(terminalObject(wire->to));
        m_wireForm->setRowVisible(m_length, toLoad || m_engineeringDetails);
        m_cableNote->setVisible(toLoad);
        {
            const QSignalBlocker lengthBlocker(m_length);
            m_length->setMinimum(m_engineeringDetails ? MinPanelWireLength
                                                      : std::min(MinLoadWireLength, wire->length));
            m_length->setValue(wire->length);
        }
        m_wireEngineering->setVisible(m_engineeringDetails);
        const QSignalBlocker materialBlocker(m_material);
        const QSignalBlocker ampacityBlocker(m_ampacity);
        const QSignalBlocker wireTimeConstantBlocker(m_wireTimeConstant);
        m_material->clear();
        m_material->addItem(tr("Copper"), int(Material::Copper));
        m_material->addItem(tr("Aluminium"), int(Material::Aluminium));
        m_material->setCurrentIndex(m_material->findData(int(wire->material)));
        m_ampacity->setValue(int(m_project.ampacity(*wire)));
        const double wireConstant = m_project.timeConstant(*wire);
        m_wireTimeConstant->setValue(int(wireConstant));
        const double breakerConstant = m_project.largestBreakerTimeConstant();
        m_wireTimeConstantNote->setVisible(wireConstant < breakerConstant);
        m_wireTimeConstantNote->setText(
                tr("Shorter than a breaker's (%1 s): this wire can overheat before an overload "
                   "trips the breaker.")
                        .arg(breakerConstant));
    } else if (enclosure) {
        const QSignalBlocker sizeBlocker(m_size);
        m_size->setCurrentIndex(m_size->findData(m_project.enclosure().id));
    } else if (supply) {
        const SupplySettings &settings = m_project.supplySettings();
        const DeviceType *breaker = m_project.catalog().deviceType(u"breaker");
        const QSignalBlocker voltageBlocker(m_supplyVoltage);
        const QSignalBlocker impedanceBlocker(m_loopImpedance);
        const QSignalBlocker curveBlocker(m_upstreamCurve);
        const QSignalBlocker ratingBlocker(m_upstreamRating);
        // Two statements: lupdate would give the tr() of one the other's context.
        m_upstreamCaption->setText(tr("Upstream breaker"));
        if (m_project.threePhase())
            m_upstreamCaption->setText(
                    QCoreApplication::translate("EventText", "Breaker at the meter"));
        m_supplyVoltage->setValue(int(settings.voltage));
        m_loopImpedance->setValue(settings.impedance);
        m_upstreamCurve->clear();
        for (const auto &value : breaker->allowedValues["curve"].toArray())
            m_upstreamCurve->addItem(value.toString());
        m_upstreamCurve->setCurrentText(settings.upstreamCurve);
        m_upstreamRating->clear();
        for (const auto &value : breaker->allowedValues["ratedCurrent"].toArray())
            m_upstreamRating->addItem(QStringLiteral("%1 A").arg(value.toInt()), value.toInt());
        m_upstreamRating->setCurrentIndex(m_upstreamRating->findData(int(settings.upstreamRating)));
    }
}

void PropertiesPanel::refreshFault(bool force)
{
    const PlacedLoad *load = m_project.load(m_loadId);
    if (!load)
        return;
    const LoadType *type = m_project.catalog().loadType(load->type);
    const bool hasPowerFactor = type->places.isEmpty();
    const bool hasFault = m_scene.simulation().fault(load->id) != Fault::None;
    m_loadEngineering->setVisible(m_engineeringDetails && (hasPowerFactor || hasFault));
    m_loadEngineeringForm->setRowVisible(m_powerFactor, hasPowerFactor);
    m_loadEngineeringForm->setRowVisible(m_faultResistance, hasFault);
    if (hasFault && (force || !m_faultResistance->hasFocus())) {
        const QSignalBlocker blocker(m_faultResistance);
        m_faultResistance->setValue(m_scene.simulation().faultResistance(load->id));
    }
}

QString PropertiesPanel::terminalText(const QString &terminalId) const
{
    const QString object = terminalObject(terminalId);
    QString name;
    if (object == QLatin1String("supply"))
        name = tr("Supply");
    else if (object == QLatin1String("nbar"))
        name = tr("N bar");
    else if (object == QLatin1String("pebar"))
        name = tr("PE bar");
    else if (const PlacedLoad *load = m_project.load(object))
        name = loadName(*load);
    else
        name = m_project.designation(object);
    return name + QLatin1Char(' ') + terminalName(terminalId);
}

QString PropertiesPanel::loadName(const PlacedLoad &load) const
{
    const LoadType *type = m_project.catalog().loadType(load.type);
    return type->plugsIn ? catalogText(type->name) : loadCaption(m_project, load, *type);
}

void PropertiesPanel::editDevice(const std::function<void(PlacedDevice &)> &change)
{
    const PlacedDevice *current = m_project.device(m_deviceId);
    if (!current)
        return;
    PlacedDevice after = *current;
    change(after);
    if (after == *current)
        return; // the value already shown was chosen again
    if (!allows({ .kind = UserAction::Kind::EditDevice, .id = after.id })) {
        refresh();
        return;
    }
    const QStringList orphaned = m_project.orphanedTerminals(after);
    if (!orphaned.isEmpty())
        emit hint(tr("Remove the wires from terminals %1 first.").arg(orphaned.join(", ")));
    else if (m_project.placement(after) == Placement::Fits)
        m_undoStack.push(new UpdateDeviceCommand(m_project, after));
    else
        emit hint(tr("Not enough room next to the device for more poles."));
    refresh();
}

void PropertiesPanel::changeTimeConstant(int seconds)
{
    const PlacedDevice *current = m_project.device(m_deviceId);
    if (current && seconds != m_project.timeConstant(*current))
        editDevice([seconds](PlacedDevice &device) { device.timeConstant = seconds; });
    else
        refresh();
}

void PropertiesPanel::changeRelayUpper(int volts)
{
    const PlacedDevice *current = m_project.device(m_deviceId);
    const auto spec = current ? m_project.relaySpec(*current) : std::nullopt;
    if (spec && volts != spec->upper)
        editDevice([volts](PlacedDevice &device) { device.relayUpper = volts; });
    else
        refresh();
}

void PropertiesPanel::changeRelayLower(int volts)
{
    const PlacedDevice *current = m_project.device(m_deviceId);
    const auto spec = current ? m_project.relaySpec(*current) : std::nullopt;
    if (spec && volts != spec->lower)
        editDevice([volts](PlacedDevice &device) { device.relayLower = volts; });
    else
        refresh();
}

void PropertiesPanel::changeReconnectDelay(int seconds)
{
    const PlacedDevice *current = m_project.device(m_deviceId);
    const auto spec = current ? m_project.relaySpec(*current) : std::nullopt;
    if (spec && seconds != spec->reconnectDelay)
        editDevice([seconds](PlacedDevice &device) { device.relayReconnectDelay = seconds; });
    else
        refresh();
}

void PropertiesPanel::changeSize(int index)
{
    const QString id = m_size->itemData(index).toString();
    if (id == m_project.enclosure().id)
        return;
    if (!allows({ .kind = UserAction::Kind::EditEnclosure })) {
        refresh();
        return;
    }
    if (m_project.fitsEnclosure(id))
        m_undoStack.push(new SetEnclosureCommand(m_project, id));
    else if (!m_project.keepsBarWires(id))
        emit hint(tr("Remove the wires from the bar holes that would be removed first."));
    else if (!m_project.keepsLoadsClear(id))
        emit hint(tr("Move the loads below the enclosure first: they would run into other loads."));
    else
        emit hint(tr("Move or delete the devices and comb busbars on the rows that would be "
                     "removed first."));
    refresh();
}

void PropertiesPanel::changeSection(int index)
{
    const Wire *current = m_project.wire(m_scene.selectedWireId());
    if (!current)
        return;
    Wire after = *current;
    after.section = m_section->itemData(index).toDouble();
    after.ampacity.reset(); // a custom rating belongs to the section it was set for
    if (after.section != current->section)
        editWire(after);
    else
        refresh();
}

void PropertiesPanel::changeMaterial(int index)
{
    const Wire *current = m_project.wire(m_wireId);
    if (!current)
        return;
    Wire after = *current;
    after.material = Material(m_material->itemData(index).toInt());
    after.ampacity.reset();
    if (after.material != current->material)
        editWire(after);
    else
        refresh();
}

void PropertiesPanel::changeAmpacity(int amperes)
{
    const Wire *current = m_project.wire(m_wireId);
    if (current && amperes != m_project.ampacity(*current)) {
        Wire after = *current;
        after.ampacity = amperes;
        editWire(after);
    } else {
        refresh();
    }
}

void PropertiesPanel::changeWireTimeConstant(int seconds)
{
    const Wire *current = m_project.wire(m_wireId);
    if (current && seconds != m_project.timeConstant(*current)) {
        Wire after = *current;
        after.timeConstant = seconds;
        editWire(after);
    } else {
        refresh();
    }
}

void PropertiesPanel::changePowerFactor(double powerFactor)
{
    const PlacedLoad *current = m_project.load(m_loadId);
    if (!current)
        return;
    PlacedLoad after = *current;
    after.powerFactor = powerFactor;
    if (after != *current && m_project.loadPlacement(after) == LoadPlacement::Fits
        && allows({ .kind = UserAction::Kind::EditLoad, .id = after.id }))
        m_undoStack.push(new UpdateLoadCommand(m_project, after));
    refresh();
}

void PropertiesPanel::changeFaultResistance(double ohms)
{
    Simulation &simulation = m_scene.simulation();
    if (ohms != simulation.faultResistance(m_loadId)
        && allows({ .kind = UserAction::Kind::SetFaultResistance, .id = m_loadId }))
        simulation.setFaultResistance(m_loadId, ohms);
    refreshFault(true);
}

void PropertiesPanel::changeSupplyVoltage(int volts)
{
    SupplySettings after = m_project.supplySettings();
    after.voltage = volts;
    editSupply(after);
}

void PropertiesPanel::changeLoopImpedance(double ohms)
{
    SupplySettings after = m_project.supplySettings();
    after.impedance = ohms;
    editSupply(after);
}

void PropertiesPanel::changeUpstreamCurve(int index)
{
    SupplySettings after = m_project.supplySettings();
    after.upstreamCurve = m_upstreamCurve->itemText(index);
    editSupply(after);
}

void PropertiesPanel::changeUpstreamRating(int index)
{
    SupplySettings after = m_project.supplySettings();
    after.upstreamRating = m_upstreamRating->itemData(index).toInt();
    editSupply(after);
}

void PropertiesPanel::editSupply(const SupplySettings &after)
{
    if (after != m_project.supplySettings() && allows({ .kind = UserAction::Kind::EditSupply }))
        m_undoStack.push(new SetSupplyCommand(m_project, after));
    refresh();
}

void PropertiesPanel::editWire(const Wire &after)
{
    if (!allows({ .kind = UserAction::Kind::EditWire, .id = after.id })) {
        refresh();
        return;
    }
    if (m_project.wireCheck(after) == WireCheck::NoAluminiumRating)
        emit hint(tr("Aluminium wire starts at 2.5 mm²."));
    else if (m_project.wireCheck(after) == WireCheck::Ok)
        m_undoStack.push(new UpdateWireCommand(m_project, after));
    refresh();
}

void PropertiesPanel::changePower(int power)
{
    const PlacedLoad *current = m_project.load(m_loadId);
    if (!current)
        return;
    PlacedLoad after = *current;
    after.power = power;
    if (after != *current && m_project.loadPlacement(after) == LoadPlacement::Fits
        && allows({ .kind = UserAction::Kind::EditLoad, .id = after.id }))
        m_undoStack.push(new UpdateLoadCommand(m_project, after));
    refresh();
}

void PropertiesPanel::changeLength(double length)
{
    const Wire *current = m_project.wire(m_wireId);
    if (!current)
        return;
    if (current->length != length) {
        if (!m_project.cableWires(current->from, current->to).isEmpty()) {
            if (allows({ .kind = UserAction::Kind::EditWire, .id = m_wireId }))
                m_undoStack.push(new SetCableLengthCommand(m_project, m_wireId, length));
        } else {
            Wire after = *current;
            after.length = length;
            editWire(after);
        }
    }
    refresh();
}

bool PropertiesPanel::allows(UserAction action)
{
    const QString refusal = m_gate ? m_gate->refusal(action) : QString();
    if (!refusal.isEmpty())
        emit hint(refusal);
    return refusal.isEmpty();
}
