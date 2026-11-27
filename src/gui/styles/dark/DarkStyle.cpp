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

#include "DarkStyle.h"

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

DarkStyle::DarkStyle()
    : BaseStyle()
{
#ifdef Q_OS_MACOS
    m_drawNativeMacOsToolBar = osUtils->isDarkMode();
#endif
}

QPalette DarkStyle::standardPalette() const
{
    auto palette = BaseStyle::standardPalette();
    palette.setColor(QPalette::Active, QPalette::Window, QRgb(0x262628));
    palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(0x28282A));
    palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(0x2C2C2E));

    palette.setColor(QPalette::Active, QPalette::WindowText, QRgb(0xF2F2F7));
    palette.setColor(QPalette::Inactive, QPalette::WindowText, QRgb(0xE5E5EA));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QRgb(0x6E6E73));

    palette.setColor(QPalette::Active, QPalette::Text, QRgb(0xF2F2F7));
    palette.setColor(QPalette::Inactive, QPalette::Text, QRgb(0xE5E5EA));
    palette.setColor(QPalette::Disabled, QPalette::Text, QRgb(0x6E6E73));

    palette.setColor(QPalette::Active, QPalette::PlaceholderText, QRgb(0x8E8E93));
    palette.setColor(QPalette::Inactive, QPalette::PlaceholderText, QRgb(0x8E8E93));
    palette.setColor(QPalette::Disabled, QPalette::PlaceholderText, QRgb(0x636366));

    palette.setColor(QPalette::Active, QPalette::BrightText, QRgb(0x252627));
    palette.setColor(QPalette::Inactive, QPalette::BrightText, QRgb(0x2D2D2F));
    palette.setColor(QPalette::Disabled, QPalette::BrightText, QRgb(0x333333));

    palette.setColor(QPalette::Active, QPalette::Base, QRgb(0x1E1E20));
    palette.setColor(QPalette::Inactive, QPalette::Base, QRgb(0x202022));
    palette.setColor(QPalette::Disabled, QPalette::Base, QRgb(0x2A2A2C));

    palette.setColor(QPalette::Active, QPalette::AlternateBase, QRgb(0x232325));
    palette.setColor(QPalette::Inactive, QPalette::AlternateBase, QRgb(0x242426));
    palette.setColor(QPalette::Disabled, QPalette::AlternateBase, QRgb(0x2E2E30));

    palette.setColor(QPalette::All, QPalette::ToolTipBase, QRgb(0x3A3A3C));
    palette.setColor(QPalette::All, QPalette::ToolTipText, QRgb(0xF2F2F7));

    palette.setColor(QPalette::Active, QPalette::Button, QRgb(0x3A3A3C));
    palette.setColor(QPalette::Inactive, QPalette::Button, QRgb(0x363638));
    palette.setColor(QPalette::Disabled, QPalette::Button, QRgb(0x2E2E30));

    palette.setColor(QPalette::Active, QPalette::ButtonText, QRgb(0xF2F2F7));
    palette.setColor(QPalette::Inactive, QPalette::ButtonText, QRgb(0xC7C7CC));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QRgb(0x6E6E73));

    palette.setColor(QPalette::Active, QPalette::Highlight, QRgb(0x0A84FF));
    palette.setColor(QPalette::Inactive, QPalette::Highlight, QRgb(0x34568A));
    palette.setColor(QPalette::Disabled, QPalette::Highlight, QRgb(0x1F3F66));

    palette.setColor(QPalette::Active, QPalette::HighlightedText, QRgb(0xFFFFFF));
    palette.setColor(QPalette::Inactive, QPalette::HighlightedText, QRgb(0xF2F2F7));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, QRgb(0x8E8E93));

    palette.setColor(QPalette::All, QPalette::Light, QRgb(0x48484A));
    palette.setColor(QPalette::All, QPalette::Midlight, QRgb(0x3A3A3C));
    palette.setColor(QPalette::All, QPalette::Mid, QRgb(0x38383A));
    palette.setColor(QPalette::All, QPalette::Dark, QRgb(0x1A1A1C));
    palette.setColor(QPalette::All, QPalette::Shadow, QRgb(0x0F0F10));

    palette.setColor(QPalette::All, QPalette::Link, QRgb(0x64A8FF));
    palette.setColor(QPalette::Disabled, QPalette::Link, QRgb(0x5A7FA8));
    palette.setColor(QPalette::All, QPalette::LinkVisited, QRgb(0xA29BFF));
    palette.setColor(QPalette::Disabled, QPalette::LinkVisited, QRgb(0x7C79B0));

    return palette;
}

QString DarkStyle::getAppStyleSheet() const
{
    QFile extStylesheetFile(QStringLiteral(":/styles/dark/darkstyle.qss"));
    if (extStylesheetFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return extStylesheetFile.readAll();
    }
    qWarning("Failed to load dark theme stylesheet.");
    return {};
}

void DarkStyle::polish(QWidget* widget)
{
    // KEEGO: needed for hover feedback on natively painted buttons
    if (qobject_cast<QAbstractButton*>(widget)) {
        widget->setAttribute(Qt::WA_Hover, true);
    }
    if (qobject_cast<QMainWindow*>(widget) || qobject_cast<QDialog*>(widget) || qobject_cast<QMenuBar*>(widget)
        || qobject_cast<QToolBar*>(widget)) {
        auto palette = widget->palette();
#if defined(Q_OS_MACOS)
        if (!osUtils->isDarkMode()) {
            palette.setColor(QPalette::Active, QPalette::Window, QRgb(0x2A2A2A));
            palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(0x2D2D2D));
            palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(0x2D2D2D));
        }
#else
        palette.setColor(QPalette::Active, QPalette::Window, QRgb(0x262628));
        palette.setColor(QPalette::Inactive, QPalette::Window, QRgb(0x28282A));
        palette.setColor(QPalette::Disabled, QPalette::Window, QRgb(0x2C2C2E));
#endif

        widget->setPalette(palette);
    }
}
