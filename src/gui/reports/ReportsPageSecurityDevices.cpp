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

#include "ReportsPageSecurityDevices.h"

#include "ReportsWidgetSecurityDevices.h"
#include "gui/Icons.h"

#include <QCoreApplication>

QString ReportsPageSecurityDevices::name()
{
    return QCoreApplication::translate("ReportsPageSecurityDevices", "Security devices");
}

QIcon ReportsPageSecurityDevices::icon()
{
    return icons()->icon("database-lock");
}

QWidget* ReportsPageSecurityDevices::createWidget()
{
    return new ReportsWidgetSecurityDevices();
}

void ReportsPageSecurityDevices::loadSettings(QWidget* widget, QSharedPointer<Database> db)
{
    qobject_cast<ReportsWidgetSecurityDevices*>(widget)->loadSettings(db);
}

void ReportsPageSecurityDevices::saveSettings(QWidget* widget)
{
    qobject_cast<ReportsWidgetSecurityDevices*>(widget)->saveSettings();
}
