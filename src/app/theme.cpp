// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/theme.h"

#include "core/catalog.h"

#include <QApplication>
#include <QStyle>
#include <QStyleFactory>

namespace Theme {

namespace {
const QColor windowColor(45, 45, 48);
const QColor baseColor(30, 30, 32);
const QColor textColor(224, 224, 224);
const QColor buttonColor(58, 58, 62);
const QColor accentColor(42, 130, 218);
const QColor disabledTextColor(128, 128, 128);
Mode appliedMode = Mode::Dark;
} // namespace

QPalette darkPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, windowColor);
    palette.setColor(QPalette::WindowText, textColor);
    palette.setColor(QPalette::Base, baseColor);
    palette.setColor(QPalette::AlternateBase, windowColor);
    palette.setColor(QPalette::ToolTipBase, buttonColor);
    palette.setColor(QPalette::ToolTipText, textColor);
    palette.setColor(QPalette::Text, textColor);
    palette.setColor(QPalette::Button, buttonColor);
    palette.setColor(QPalette::ButtonText, textColor);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, accentColor);
    palette.setColor(QPalette::Highlight, accentColor);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, disabledTextColor);
    palette.setColor(QPalette::Light, buttonColor.lighter(130));
    palette.setColor(QPalette::Midlight, buttonColor.lighter(115));
    palette.setColor(QPalette::Mid, buttonColor.darker(130));
    palette.setColor(QPalette::Dark, baseColor.darker(130));
    palette.setColor(QPalette::Shadow, Qt::black);

    for (QPalette::ColorRole role :
         { QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText })
        palette.setColor(QPalette::Disabled, role, disabledTextColor);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, buttonColor);
    return palette;
}

QPalette lightPalette()
{
    const QColor window(240, 240, 240);
    const QColor text(30, 30, 30);
    const QColor button(225, 225, 225);
    const QColor disabledText(150, 150, 150);

    QPalette palette;
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, Qt::white);
    palette.setColor(QPalette::AlternateBase, window);
    palette.setColor(QPalette::ToolTipBase, Qt::white);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, button);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, accentColor);
    palette.setColor(QPalette::Highlight, accentColor);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, disabledText);
    palette.setColor(QPalette::Light, Qt::white);
    palette.setColor(QPalette::Midlight, button.lighter(105));
    palette.setColor(QPalette::Mid, button.darker(130));
    palette.setColor(QPalette::Dark, button.darker(150));
    palette.setColor(QPalette::Shadow, QColor(100, 100, 100));

    for (QPalette::ColorRole role :
         { QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText })
        palette.setColor(QPalette::Disabled, role, disabledText);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, button);
    return palette;
}

void apply(Mode mode)
{
    if (QApplication::style()->name().compare(QStringLiteral("fusion"), Qt::CaseInsensitive) != 0)
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    appliedMode = mode; // first, for what asks for it on the palette's change
    QApplication::setPalette(mode == Mode::Light ? lightPalette() : darkPalette());
}

Mode currentMode()
{
    return appliedMode;
}

QColor selectionColor()
{
    return accentColor;
}

QColor refusedColor()
{
    return { 220, 40, 40 };
}

QColor liveColor()
{
    return { 0x7c, 0xe0, 0x5a };
}

QColor lampGlowColor()
{
    return { 0xff, 0xd5, 0x4f };
}

QColor trippedColor()
{
    return { 0xe5, 0x39, 0x35 };
}

QColor overloadedColor()
{
    return { 0xff, 0x98, 0x00 };
}

QColor faultMarkColor()
{
    return { 0xff, 0xc1, 0x07 };
}

QColor enclosureTextColor()
{
    return { 214, 216, 220 };
}

QColor ringColor()
{
    return { 0xff, 0xab, 0x00 };
}

QColor ringEdgeColor()
{
    return { 0x1c, 0x1e, 0x21 };
}

QColor conductorColor(Conductor conductor)
{
    switch (conductor) {
    case Conductor::L:
    case Conductor::L1:
        return { 0x8a, 0x4b, 0x24 };
    case Conductor::L2:
        return { 0x1c, 0x1e, 0x21 };
    case Conductor::L3:
        return { 0x8c, 0x91, 0x97 };
    case Conductor::N:
        return { 0x2f, 0x6f, 0xd0 };
    case Conductor::PE:
        return { 0x2e, 0x9a, 0x46 };
    }
    return {};
}

QColor earthStripeColor()
{
    return { 0xe8, 0xcf, 0x2e };
}

QColor wireEdgeColor(Conductor conductor)
{
    // The black L2 wire needs a light edge to show on the dark theme.
    if (conductor == Conductor::L2)
        return { 0xc3, 0xc7, 0xcc };
    return wireEdgeColor();
}

QColor wireEdgeColor()
{
    return { 0x1c, 0x1e, 0x21 };
}

} // namespace Theme
