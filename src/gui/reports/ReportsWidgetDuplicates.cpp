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

#include "ReportsWidgetDuplicates.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    // Item data: pointer to the entry (children) / index of the group (top-level items)
    constexpr int EntryRole = Qt::UserRole + 1;
    constexpr int GroupRole = Qt::UserRole + 2;
} // namespace

ReportsWidgetDuplicates::ReportsWidgetDuplicates(QWidget* parent)
    : QWidget(parent)
    , m_samePassword(new QCheckBox(tr("Only entries with the same password"), this))
    , m_scanButton(new QPushButton(tr("Search for duplicates"), this))
    , m_keepSelectedButton(new QPushButton(tr("Keep selected entry, recycle the others"), this))
    , m_keepRecentButton(new QPushButton(tr("Keep the most recent of each group"), this))
    , m_summary(new QLabel(this))
    , m_tree(new QTreeWidget(this))
{
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("Entries with the same title, user name and address are duplicates. "
                                "Extra copies are moved to the recycle bin; nothing is deleted for good "
                                "unless the recycle bin is disabled for this database."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* top = new QHBoxLayout();
    top->addWidget(m_samePassword);
    top->addStretch();
    top->addWidget(m_scanButton);
    layout->addLayout(top);

    m_tree->setColumnCount(4);
    m_tree->setHeaderLabels({tr("Title"), tr("User name"), tr("Group"), tr("Modified")});
    m_tree->setRootIsDecorated(true);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    layout->addWidget(m_summary);

    auto* bottom = new QHBoxLayout();
    bottom->addStretch();
    bottom->addWidget(m_keepSelectedButton);
    bottom->addWidget(m_keepRecentButton);
    layout->addLayout(bottom);

    connect(m_scanButton, &QPushButton::clicked, this, &ReportsWidgetDuplicates::scan);
    connect(m_keepSelectedButton, &QPushButton::clicked, this, &ReportsWidgetDuplicates::keepSelected);
    connect(m_keepRecentButton, &QPushButton::clicked, this, &ReportsWidgetDuplicates::keepMostRecentEverywhere);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ReportsWidgetDuplicates::updateButtons);
    updateButtons();
}

void ReportsWidgetDuplicates::loadSettings(QSharedPointer<Database> db)
{
    m_db = std::move(db);
    m_groups.clear();
    m_tree->clear();
    m_summary->setText(tr("Click \"Search for duplicates\" to start. The search only reads the database."));
    updateButtons();
}

void ReportsWidgetDuplicates::saveSettings()
{
}

void ReportsWidgetDuplicates::scan()
{
    m_tree->clear();
    m_groups.clear();
    m_groupUuids.clear();
    m_suggestedKeepUuids.clear();
    if (!m_db) {
        return;
    }

    DuplicateFinder::Options options;
    options.requirePassword = m_samePassword->isChecked();
    m_groups = DuplicateFinder::find(m_db.data(), options);

    int extra = 0;
    for (int i = 0; i < m_groups.size(); ++i) {
        const auto& group = m_groups[i];
        extra += group.entries.size() - 1;
        QList<QUuid> uuids;
        for (const Entry* entry : group.entries) {
            uuids.append(entry->uuid());
        }
        m_groupUuids.append(uuids);
        m_suggestedKeepUuids.append(group.suggestedKeep->uuid());
        auto* top = new QTreeWidgetItem(m_tree);
        top->setText(0, tr("%n copies: %1", "", group.entries.size()).arg(group.suggestedKeep->title()));
        top->setData(0, GroupRole, i);
        for (Entry* entry : group.entries) {
            auto* item = new QTreeWidgetItem(top);
            item->setText(0, entry->title() + (entry == group.suggestedKeep ? tr(" (most recent)") : QString()));
            item->setText(1, entry->username());
            item->setText(2, entry->group() ? entry->group()->name() : QString());
            item->setText(3, QLocale().toString(entry->timeInfo().lastModificationTime().toLocalTime(), QLocale::ShortFormat));
            item->setData(0, EntryRole, entry->uuid());
        }
        top->setExpanded(true);
    }

    m_summary->setText(m_groups.isEmpty() ? tr("No duplicates found.")
                                          : tr("%1 group(s) of duplicates, %n extra copy(ies).", "", extra)
                                                .arg(m_groups.size()));
    updateButtons();
}

void ReportsWidgetDuplicates::updateButtons()
{
    m_keepRecentButton->setEnabled(!m_groups.isEmpty());
    auto* item = m_tree->currentItem();
    m_keepSelectedButton->setEnabled(item && item->parent() && item->isSelected());
}

bool ReportsWidgetDuplicates::confirmRemoval(int count) const
{
    QString text = tr("Move %n entry(ies) to the recycle bin?", "", count);
    if (DuplicateFinder::permanentDeletion(m_db.data())) {
        text = tr("The recycle bin is disabled: %n entry(ies) will be DELETED permanently. Continue?", "", count);
    }
    return QMessageBox::question(const_cast<ReportsWidgetDuplicates*>(this),
                                 tr("Remove duplicates"),
                                 text,
                                 QMessageBox::Yes | QMessageBox::No,
                                 QMessageBox::No)
           == QMessageBox::Yes;
}

void ReportsWidgetDuplicates::recycle(const QList<QPair<int, QUuid>>& jobs)
{
    int count = 0;
    for (const auto& job : jobs) {
        if (job.first >= 0 && job.first < m_groupUuids.size()) {
            count += m_groupUuids[job.first].size() - 1;
        }
    }
    if (count == 0 || !confirmRemoval(count)) {
        return;
    }

    // The confirmation ran a nested event loop: rebuild every group from the entries that still exist in the live
    // tree (an old, released database has an empty root group, so nothing is found and nothing is touched).
    int done = 0;
    for (const auto& job : jobs) {
        if (!m_db || !m_db->rootGroup() || job.first < 0 || job.first >= m_groupUuids.size()) {
            continue;
        }
        DuplicateFinder::Group live;
        for (const QUuid& uuid : m_groupUuids[job.first]) {
            Entry* entry = m_db->rootGroup()->findEntryByUuid(uuid);
            if (entry && !entry->isRecycled()) {
                live.entries.append(entry);
            }
        }
        Entry* keep = m_db->rootGroup()->findEntryByUuid(job.second);
        if (keep && live.entries.size() > 1) {
            done += DuplicateFinder::recycleExtras(m_db.data(), live, keep);
        }
    }
    scan(); // refresh the list (pointers of removed entries are no longer valid)
    m_summary->setText(tr("%n entry(ies) removed. ", "", done) + m_summary->text());
}

void ReportsWidgetDuplicates::keepSelected()
{
    auto* item = m_tree->currentItem();
    if (!item || !item->parent()) {
        return;
    }
    const int index = item->parent()->data(0, GroupRole).toInt();
    const QUuid keep = item->data(0, EntryRole).toUuid();
    if (index < 0 || index >= m_groupUuids.size() || keep.isNull()) {
        return;
    }
    recycle({qMakePair(index, keep)});
}

void ReportsWidgetDuplicates::keepMostRecentEverywhere()
{
    QList<QPair<int, QUuid>> jobs;
    for (int i = 0; i < m_suggestedKeepUuids.size(); ++i) {
        jobs.append(qMakePair(i, m_suggestedKeepUuids[i]));
    }
    recycle(jobs);
}
