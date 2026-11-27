/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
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

#include "ReportsPageSshKeys.h"

#include "ReportsWidgetSshKeys.h"
#include "gui/Icons.h"

#include <QCoreApplication>

QString ReportsPageSshKeys::name()
{
    return QCoreApplication::translate("ReportsPageSshKeys", "SSH keys");
}

QIcon ReportsPageSshKeys::icon()
{
    return icons()->icon("utilities-terminal");
}

QWidget* ReportsPageSshKeys::createWidget()
{
    return new ReportsWidgetSshKeys();
}

void ReportsPageSshKeys::loadSettings(QWidget* widget, QSharedPointer<Database> db)
{
    qobject_cast<ReportsWidgetSshKeys*>(widget)->loadSettings(db);
}

void ReportsPageSshKeys::saveSettings(QWidget* widget)
{
    qobject_cast<ReportsWidgetSshKeys*>(widget)->saveSettings();
}
