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

#ifndef KEEGO_REPORTSWIDGETSECURITYDEVICES_H
#define KEEGO_REPORTSWIDGETSECURITYDEVICES_H

#include <QPointer>
#include <QSharedPointer>
#include <QWidget>

class Database;
class QLabel;
class QPushButton;
class QTextBrowser;

/** Report page: security devices of this computer (USB keys, TPM, Windows Hello). Read-only. */
class ReportsWidgetSecurityDevices : public QWidget
{
    Q_OBJECT
public:
    explicit ReportsWidgetSecurityDevices(QWidget* parent = nullptr);

    void loadSettings(QSharedPointer<Database> db);
    void saveSettings();

    /** The report as plain text (what the page shows), for copying and tests. */
    QString reportText() const;

private slots:
    void scan();
    void copyReport();

private:
    QPointer<QTextBrowser> m_view;
    QPointer<QLabel> m_status;
    QPointer<QPushButton> m_scanButton;
    QPointer<QPushButton> m_copyButton;
    QString m_text;
};

#endif // KEEGO_REPORTSWIDGETSECURITYDEVICES_H
