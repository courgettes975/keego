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

#include "ReportsPageDevSecrets.h"

#include "ReportsWidgetDevSecrets.h"
#include "gui/Icons.h"

#include <QCoreApplication>

QString ReportsPageDevSecrets::name()
{
    return QCoreApplication::translate("ReportsPageDevSecrets", "Developer secrets");
}

QIcon ReportsPageDevSecrets::icon()
{
    return icons()->icon("password-generator");
}

QWidget* ReportsPageDevSecrets::createWidget()
{
    return new ReportsWidgetDevSecrets();
}

void ReportsPageDevSecrets::loadSettings(QWidget* widget, QSharedPointer<Database> db)
{
    qobject_cast<ReportsWidgetDevSecrets*>(widget)->loadSettings(db);
}

void ReportsPageDevSecrets::saveSettings(QWidget* widget)
{
    qobject_cast<ReportsWidgetDevSecrets*>(widget)->saveSettings();
}
