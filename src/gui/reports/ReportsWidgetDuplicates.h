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

#ifndef KEEGO_REPORTSWIDGETDUPLICATES_H
#define KEEGO_REPORTSWIDGETDUPLICATES_H

#include "core/DuplicateFinder.h"

#include <QPointer>
#include <QSharedPointer>
#include <QUuid>
#include <QWidget>

class Database;
class QCheckBox;
class QLabel;
class QPushButton;
class QTreeWidget;

/** Report page: search duplicate entries and move the extra copies to the recycle bin. */
class ReportsWidgetDuplicates : public QWidget
{
    Q_OBJECT
public:
    explicit ReportsWidgetDuplicates(QWidget* parent = nullptr);

    void loadSettings(QSharedPointer<Database> db);
    void saveSettings();

private slots:
    void scan();
    void keepSelected();
    void keepMostRecentEverywhere();
    void updateButtons();

private:
    bool confirmRemoval(int count) const;
    // jobs: (index in m_groupUuids, UUID of the entry to keep)
    void recycle(const QList<QPair<int, QUuid>>& jobs);

    QSharedPointer<Database> m_db;
    QList<DuplicateFinder::Group> m_groups;
    // KEEGO: identity of the entries of each group. The Entry* of m_groups are only used to fill the list right after
    // a scan; actions re-resolve the UUIDs in the live tree, because the database can be reloaded, locked or changed
    // by KeeShare between the scan and the click, or while the confirmation dialog is open.
    QList<QList<QUuid>> m_groupUuids;
    QList<QUuid> m_suggestedKeepUuids;

    QPointer<QCheckBox> m_samePassword;
    QPointer<QPushButton> m_scanButton;
    QPointer<QPushButton> m_keepSelectedButton;
    QPointer<QPushButton> m_keepRecentButton;
    QPointer<QLabel> m_summary;
    QPointer<QTreeWidget> m_tree;
};

#endif // KEEGO_REPORTSWIDGETDUPLICATES_H
