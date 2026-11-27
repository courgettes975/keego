/*
 *  Copyright (C) 2020 KeePassXC Team <team@keepassxc.org>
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

#include "LightStyle.h"

#include <QAbstractButton>
#include <QDialog>
#include <QFile>
#include <QMainWindow>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>

#ifdef Q_OS_MACOS
#include "gui/osutils/OSUtils.h"
#endif

LightStyle::LightStyle()
    : BaseStyle()
{
#ifdef Q_OS_MACOS
    m_drawNativeMacOsToolBar = !osUtils->isDarkMode();
#endif
}

QPalette LightStyle::standardPalette() const
{
    auto palette = BaseStyle::standardPalette();
    palette.setColor(QPalette::Active, QPalette::Window, QRgb(0xF5F5F7));
    palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(0xF5F5F7));
    palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(0xEBEBED));

    palette.setColor(QPalette::Active, QPalette::WindowText, QRgb(0x1D1D1F));
    palette.setColor(QPalette::Inactive, QPalette::WindowText, QRgb(0x1D1D1F));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QRgb(0xAEAEB2));

    palette.setColor(QPalette::Active, QPalette::Text, QRgb(0x1D1D1F));
    palette.setColor(QPalette::Inactive, QPalette::Text, QRgb(0x1D1D1F));
    palette.setColor(QPalette::Disabled, QPalette::Text, QRgb(0xAEAEB2));

    palette.setColor(QPalette::Active, QPalette::PlaceholderText, QRgb(0x8E8E93));
    palette.setColor(QPalette::Inactive, QPalette::PlaceholderText, QRgb(0x8E8E93));
    palette.setColor(QPalette::Disabled, QPalette::PlaceholderText, QRgb(0xC7C7CC));

    palette.setColor(QPalette::Active, QPalette::BrightText, QRgb(0xF3F3F4));
    palette.setColor(QPalette::Inactive, QPalette::BrightText, QRgb(0xEAEAEB));
    palette.setColor(QPalette::Disabled, QPalette::BrightText, QRgb(0xE4E5E7));

    palette.setColor(QPalette::Active, QPalette::Base, QRgb(0xFFFFFF));
    palette.setColor(QPalette::Inactive, QPalette::Base, QRgb(0xFFFFFF));
    palette.setColor(QPalette::Disabled, QPalette::Base, QRgb(0xF2F2F4));

    palette.setColor(QPalette::Active, QPalette::AlternateBase, QRgb(0xF7F7F9));
    palette.setColor(QPalette::Inactive, QPalette::AlternateBase, QRgb(0xF7F7F9));
    palette.setColor(QPalette::Disabled, QPalette::AlternateBase, QRgb(0xEDEDEF));

    palette.setColor(QPalette::All, QPalette::ToolTipBase, QRgb(0x2C2C2E));
    palette.setColor(QPalette::All, QPalette::ToolTipText, QRgb(0xF5F5F7));

    palette.setColor(QPalette::Active, QPalette::Button, QRgb(0xE8E8ED));
    palette.setColor(QPalette::Inactive, QPalette::Button, QRgb(0xECECF0));
    palette.setColor(QPalette::Disabled, QPalette::Button, QRgb(0xF0F0F3));

    palette.setColor(QPalette::Active, QPalette::ButtonText, QRgb(0x1D1D1F));
    palette.setColor(QPalette::Inactive, QPalette::ButtonText, QRgb(0x3A3A3C));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QRgb(0xAEAEB2));

    palette.setColor(QPalette::Active, QPalette::Highlight, QRgb(0x007AFF));
    palette.setColor(QPalette::Inactive, QPalette::Highlight, QRgb(0xA9C8F2));
    palette.setColor(QPalette::Disabled, QPalette::Highlight, QRgb(0xD6E8FF));

    palette.setColor(QPalette::Active, QPalette::HighlightedText, QRgb(0xFFFFFF));
    palette.setColor(QPalette::Inactive, QPalette::HighlightedText, QRgb(0x1D1D1F));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, QRgb(0xAEAEB2));

    palette.setColor(QPalette::All, QPalette::Light, QRgb(0xFFFFFF));
    palette.setColor(QPalette::All, QPalette::Midlight, QRgb(0xF0F0F3));
    palette.setColor(QPalette::All, QPalette::Mid, QRgb(0xD2D2D7));
    palette.setColor(QPalette::All, QPalette::Dark, QRgb(0xC7C7CC));
    palette.setColor(QPalette::All, QPalette::Shadow, QRgb(0x86868B));

    palette.setColor(QPalette::All, QPalette::Link, QRgb(0x0066CC));
    palette.setColor(QPalette::Disabled, QPalette::Link, QRgb(0x7AA7D9));
    palette.setColor(QPalette::All, QPalette::LinkVisited, QRgb(0x5856D6));
    palette.setColor(QPalette::Disabled, QPalette::LinkVisited, QRgb(0x9B9AE0));

    return palette;
}

QString LightStyle::getAppStyleSheet() const
{
    QFile extStylesheetFile(QStringLiteral(":/styles/light/lightstyle.qss"));
    if (extStylesheetFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return extStylesheetFile.readAll();
    }
    qWarning("Failed to load light theme stylesheet.");
    return {};
}

void LightStyle::polish(QWidget* widget)
{
    // KEEGO: needed for hover feedback on natively painted buttons
    if (qobject_cast<QAbstractButton*>(widget)) {
        widget->setAttribute(Qt::WA_Hover, true);
    }
    if (qobject_cast<QMainWindow*>(widget) || qobject_cast<QDialog*>(widget) || qobject_cast<QMenuBar*>(widget)
        || qobject_cast<QToolBar*>(widget)) {
        auto palette = widget->palette();
#if defined(Q_OS_MACOS)
        if (osUtils->isDarkMode()) {
            palette.setColor(QPalette::Active, QPalette::Window, QRgb(0xD4D4D4));
            palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(0xF5F5F5));
            palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(0xF5F5F5));
        }
#else
        palette.setColor(QPalette::Active, QPalette::Window, QRgb(0xF5F5F7));
        palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(0xF5F5F7));
        palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(0xEBEBED));
#endif

        widget->setPalette(palette);
    }
}
