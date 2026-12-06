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

#ifndef KEEGO_REPORTSWIDGETDEVSECRETS_H
#define KEEGO_REPORTSWIDGETDEVSECRETS_H

#include "core/DevSecrets.h"

#include <QPointer>
#include <QSharedPointer>
#include <QUuid>
#include <QWidget>

class Database;
class QLabel;
class QPushButton;
class QTreeWidget;

/** Report page: developer secrets (API keys, tokens, connection strings, .env files). */
class ReportsWidgetDevSecrets : public QWidget
{
    Q_OBJECT
public:
    explicit ReportsWidgetDevSecrets(QWidget* parent = nullptr);

    void loadSettings(QSharedPointer<Database> db);
    void saveSettings();

private slots:
    void newSecret();
    void importEnv();
    void copyValue();
    void copyAsEnvLine();
    void exportEnv();
    void updateButtons();

private:
    void refresh();
    bool currentItem(DevSecrets::Item& out) const;

    QSharedPointer<Database> m_db;
    QList<DevSecrets::Item> m_items;
    // KEEGO: entry identity of each row; the Entry* of m_items is re-resolved from it before every use
    QList<QUuid> m_itemUuids;
    QPointer<QTreeWidget> m_tree;
    QPointer<QLabel> m_summary;
    QPointer<QPushButton> m_newButton;
    QPointer<QPushButton> m_importButton;
    QPointer<QPushButton> m_copyButton;
    QPointer<QPushButton> m_copyEnvButton;
    QPointer<QPushButton> m_exportButton;
};

#endif // KEEGO_REPORTSWIDGETDEVSECRETS_H
