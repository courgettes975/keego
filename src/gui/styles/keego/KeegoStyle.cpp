/*
 *  Copyright (C) 2026 KEEGO contributors
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "KeegoStyle.h"

#include <QAbstractButton>
#include <QColor>
#include <QDialog>
#include <QFile>
#include <QMainWindow>
#include <QMenuBar>
#include <QToolBar>

namespace
{
    // the colours of the design proposal (light and dark), one value per widget state
    struct Tone
    {
        QRgb active;
        QRgb inactive;
        QRgb disabled;
    };

    struct Tokens
    {
        Tone window, windowText, base, alternateBase, button, buttonText, highlight, highlightedText, placeholder;
        QRgb light, midlight, mid, dark, shadow, link, linkVisited, tipBase, tipText, border, muted, hairline;
    };

    const Tokens& tokens(bool dark)
    {
        static const Tokens lightTokens = {
            {0xF3F5F9, 0xF3F5F9, 0xECEFF5}, // window
            {0x151A27, 0x151A27, 0xA3AABB}, // window text and text
            {0xFFFFFF, 0xFFFFFF, 0xF1F3F8}, // base
            {0xF7F8FC, 0xF7F8FC, 0xEDF0F6}, // alternate base
            {0xFFFFFF, 0xFFFFFF, 0xF1F3F8}, // button
            {0x151A27, 0x3A4156, 0xA3AABB}, // button text
            {0x3050D8, 0xA9B7F0, 0xD5DCF7}, // highlight
            {0xFFFFFF, 0x151A27, 0xA3AABB}, // highlighted text
            {0x586074, 0x586074, 0xA3AABB}, // placeholder text
            0xFFFFFF, 0xF1F3F8, 0xD8DDE8, 0xC5CBDA, 0x8A93A8, 0x3050D8, 0x5B3FC4,
            0x151A27, 0xF3F5F9, 0xE1E5EE, 0x586074, 0xEDF0F6};
        static const Tokens darkTokens = {
            {0x0E1220, 0x0E1220, 0x141A2B}, // window
            {0xEDF0F7, 0xEDF0F7, 0x6B7491}, // window text and text
            {0x161B2C, 0x161B2C, 0x1C2236}, // base
            {0x1C2236, 0x1C2236, 0x222A42}, // alternate base
            {0x1C2236, 0x1C2236, 0x161B2C}, // button
            {0xEDF0F7, 0xC4CAD9, 0x6B7491}, // button text
            {0x8EA2FF, 0x3A4777, 0x2A3250}, // highlight
            {0x0E1220, 0xEDF0F7, 0x6B7491}, // highlighted text
            {0xA3ACC2, 0xA3ACC2, 0x6B7491}, // placeholder text
            0x3A4468, 0x2A3250, 0x2F3856, 0x0A0E1A, 0x05070E, 0x8EA2FF, 0xB9A6FF,
            0x2A3250, 0xEDF0F7, 0x2A3250, 0xA3ACC2, 0x232B45};
        return dark ? darkTokens : lightTokens;
    }

    void setTone(QPalette& palette, QPalette::ColorRole role, const Tone& tone)
    {
        palette.setColor(QPalette::Active, role, QRgb(tone.active));
        palette.setColor(QPalette::Inactive, role, QRgb(tone.inactive));
        palette.setColor(QPalette::Disabled, role, QRgb(tone.disabled));
    }
} // namespace

KeegoStyle::KeegoStyle(bool dark)
    : BaseStyle()
    , m_dark(dark)
{
#ifdef Q_OS_MACOS
    m_drawNativeMacOsToolBar = false; // our own colours, not the system toolbar
#endif
}

QPalette KeegoStyle::standardPalette() const
{
    const auto& t = tokens(m_dark);
    auto palette = BaseStyle::standardPalette();
    setTone(palette, QPalette::Window, t.window);
    setTone(palette, QPalette::WindowText, t.windowText);
    setTone(palette, QPalette::Text, t.windowText);
    setTone(palette, QPalette::PlaceholderText, t.placeholder);
    setTone(palette, QPalette::BrightText, t.window);
    setTone(palette, QPalette::Base, t.base);
    setTone(palette, QPalette::AlternateBase, t.alternateBase);
    setTone(palette, QPalette::Button, t.button);
    setTone(palette, QPalette::ButtonText, t.buttonText);
    setTone(palette, QPalette::Highlight, t.highlight);
    setTone(palette, QPalette::HighlightedText, t.highlightedText);

    palette.setColor(QPalette::All, QPalette::ToolTipBase, QRgb(t.tipBase));
    palette.setColor(QPalette::All, QPalette::ToolTipText, QRgb(t.tipText));
    palette.setColor(QPalette::All, QPalette::Light, QRgb(t.light));
    palette.setColor(QPalette::All, QPalette::Midlight, QRgb(t.midlight));
    palette.setColor(QPalette::All, QPalette::Mid, QRgb(t.mid));
    palette.setColor(QPalette::All, QPalette::Dark, QRgb(t.dark));
    palette.setColor(QPalette::All, QPalette::Shadow, QRgb(t.shadow));
    palette.setColor(QPalette::All, QPalette::Link, QRgb(t.link));
    palette.setColor(QPalette::All, QPalette::LinkVisited, QRgb(t.linkVisited));
    return palette;
}

QString KeegoStyle::getAppStyleSheet() const
{
    QFile file(QStringLiteral(":/styles/keego/keegostyle.qss"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning("Failed to load KEEGO theme stylesheet.");
        return {};
    }
    // the stylesheet is a template: one file for both modes, the colours come from the same tokens as the palette
    const auto& t = tokens(m_dark);
    QString css = QString::fromUtf8(file.readAll());
    css.replace(QStringLiteral("@window@"), QColor(QRgb(t.window.inactive)).name());
    css.replace(QStringLiteral("@windowDisabled@"), QColor(QRgb(t.window.disabled)).name());
    css.replace(QStringLiteral("@border@"), QColor(QRgb(t.border)).name());
    css.replace(QStringLiteral("@muted@"), QColor(QRgb(t.muted)).name());
    css.replace(QStringLiteral("@hairline@"), QColor(QRgb(t.hairline)).name());
    css.replace(QStringLiteral("@tipBase@"), QColor(QRgb(t.tipBase)).name());
    css.replace(QStringLiteral("@tipText@"), QColor(QRgb(t.tipText)).name());
    return css;
}

void KeegoStyle::polish(QWidget* widget)
{
    // hover feedback on natively painted buttons, as in the other themes
    if (qobject_cast<QAbstractButton*>(widget)) {
        widget->setAttribute(Qt::WA_Hover, true);
    }
    if (qobject_cast<QMainWindow*>(widget) || qobject_cast<QDialog*>(widget) || qobject_cast<QMenuBar*>(widget)
        || qobject_cast<QToolBar*>(widget)) {
        const auto& window = tokens(m_dark).window;
        auto palette = widget->palette();
        palette.setColor(QPalette::Active, QPalette::Window, QRgb(window.active));
        palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(window.inactive));
        palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(window.disabled));
        widget->setPalette(palette);
    }
}
