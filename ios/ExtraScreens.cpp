// KEEGO iOS: see ExtraScreens.h

#include "ExtraScreens.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/TimeInfo.h"

#include <QDateTime>
#include <QDialog>
#include <QFont>
#include <QGuiApplication>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QObject>
#include <QPushButton>
#include <QScreen>
#include <QScroller>
#include <QVBoxLayout>

#include <cmath>

namespace
{
    // a full-screen sheet: heading, one list, one optional action button, a Close button
    struct Sheet
    {
        QDialog* dialog = nullptr;
        QListWidget* list = nullptr;
        QLabel* note = nullptr;
        QPushButton* action = nullptr;
    };

    Sheet makeSheet(QWidget* parent, const QString& title, const QString& actionText)
    {
        Sheet s;
        s.dialog = new QDialog(parent);
        // fill the whole screen (iOS otherwise sizes a dialog from its content)
        s.dialog->setWindowState(Qt::WindowFullScreen);
        if (const QScreen* screen = QGuiApplication::primaryScreen()) {
            s.dialog->setGeometry(screen->geometry());
        }
        auto* layout = new QVBoxLayout(s.dialog);
        layout->setContentsMargins(16, 56, 16, 24);
        layout->setSpacing(12);
        auto* heading = new QLabel(title, s.dialog);
        QFont font = heading->font();
        font.setBold(true);
        font.setPointSizeF(font.pointSizeF() * 1.3);
        heading->setFont(font);
        heading->setAlignment(Qt::AlignCenter);
        layout->addWidget(heading);
        s.note = new QLabel(s.dialog);
        s.note->setObjectName(QStringLiteral("caption"));
        s.note->setWordWrap(true);
        s.note->hide();
        layout->addWidget(s.note);
        s.list = new QListWidget(s.dialog);
        s.list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        QScroller::grabGesture(s.list->viewport(), QScroller::LeftMouseButtonGesture);
        layout->addWidget(s.list, 1);
        if (!actionText.isEmpty()) {
            s.action = new QPushButton(actionText, s.dialog);
            s.action->setObjectName(QStringLiteral("danger"));
            s.action->setMinimumHeight(52);
            layout->addWidget(s.action);
        }
        auto* close = new QPushButton(QObject::tr("Close"), s.dialog);
        close->setMinimumHeight(52);
        QObject::connect(close, &QPushButton::clicked, s.dialog, &QDialog::accept);
        layout->addWidget(close);
        return s;
    }

    QString titleOf(const Entry* entry)
    {
        return entry->title().isEmpty() ? QObject::tr("(no title)") : entry->title();
    }

    QString whenOf(const Entry* entry)
    {
        return entry->timeInfo().lastModificationTime().toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    }

    // estimate from length and kinds of characters only (the same idea as the generator): a rough guide
    double estimateBits(const QString& password)
    {
        bool lower = false;
        bool upper = false;
        bool digit = false;
        bool other = false;
        for (const QChar c : password) {
            if (c.isLower()) {
                lower = true;
            } else if (c.isUpper()) {
                upper = true;
            } else if (c.isDigit()) {
                digit = true;
            } else {
                other = true;
            }
        }
        const int alphabet = (lower ? 26 : 0) + (upper ? 26 : 0) + (digit ? 10 : 0) + (other ? 33 : 0);
        return password.size() * std::log2(double(qMax(2, alphabet)));
    }

    void addHeading(QListWidget* list, const QString& text)
    {
        auto* item = new QListWidgetItem(text);
        QFont font = item->font();
        font.setBold(true);
        item->setFont(font);
        item->setFlags(Qt::ItemIsEnabled);
        list->addItem(item);
    }
} // namespace

int ExtraScreens::trashCount(Database* db)
{
    int count = 0;
    if (db) {
        for (Entry* entry : db->rootGroup()->entriesRecursive()) {
            if (entry->isRecycled()) {
                ++count;
            }
        }
    }
    return count;
}

bool ExtraScreens::trash(QWidget* parent, Database* db)
{
    if (!db) {
        return false;
    }
    bool changed = false;
    Sheet s = makeSheet(parent, QObject::tr("Trash"), QObject::tr("Empty the trash"));
    QDialog* dlg = s.dialog;
    QListWidget* list = s.list;
    QLabel* note = s.note;

    auto fill = [&] {
        list->clear();
        for (Entry* entry : db->rootGroup()->entriesRecursive()) {
            if (!entry->isRecycled()) {
                continue;
            }
            auto* item = new QListWidgetItem(titleOf(entry) + QStringLiteral("  \u00b7  ") + whenOf(entry));
            item->setData(Qt::UserRole, entry->uuid().toString());
            list->addItem(item);
        }
        note->setText(list->count() == 0 ? QObject::tr("The trash is empty.")
                                         : QObject::tr("Tap an entry to restore it or delete it for good."));
        note->show();
        s.action->setEnabled(list->count() > 0);
    };
    fill();

    QObject::connect(list, &QListWidget::itemClicked, dlg, [&](QListWidgetItem* item) {
        Entry* entry = db->rootGroup()->findEntryByUuid(QUuid::fromString(item->data(Qt::UserRole).toString()));
        if (!entry) {
            return;
        }
        QMessageBox box(dlg);
        box.setWindowTitle(titleOf(entry));
        box.setText(QObject::tr("What do you want to do with this entry?"));
        QPushButton* restore = box.addButton(QObject::tr("Restore"), QMessageBox::AcceptRole);
        QPushButton* remove = box.addButton(QObject::tr("Delete for good"), QMessageBox::DestructiveRole);
        box.addButton(QObject::tr("Cancel"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == restore) {
            Group* target = entry->previousParentGroup();
            if (!target || target->isRecycled()) {
                target = db->rootGroup();
            }
            entry->setGroup(target);
            changed = true;
        } else if (box.clickedButton() == remove) {
            delete entry;
            changed = true;
        }
        fill();
    });
    QObject::connect(s.action, &QPushButton::clicked, dlg, [&] {
        if (QMessageBox::question(dlg, QObject::tr("Empty the trash"),
                                  QObject::tr("Delete all entries in the trash for good? This cannot be undone."))
            == QMessageBox::Yes) {
            db->emptyRecycleBin();
            changed = true;
            fill();
        }
    });
    dlg->exec();
    delete dlg;
    return changed;
}

bool ExtraScreens::history(QWidget* parent, Entry* entry)
{
    if (!entry) {
        return false;
    }
    bool changed = false;
    Sheet s = makeSheet(parent, QObject::tr("History"), QString());
    QDialog* dlg = s.dialog;
    // newest first
    const QList<Entry*> versions = entry->historyItems();
    for (int i = versions.size() - 1; i >= 0; --i) {
        auto* item = new QListWidgetItem(whenOf(versions.at(i)) + QStringLiteral("  \u00b7  ") + titleOf(versions.at(i)));
        item->setData(Qt::UserRole, i);
        s.list->addItem(item);
    }
    s.note->setText(versions.isEmpty() ? QObject::tr("No earlier version.")
                                       : QObject::tr("Tap a version to restore it. The current one stays in the history."));
    s.note->show();
    QObject::connect(s.list, &QListWidget::itemClicked, dlg, [&](QListWidgetItem* item) {
        const int index = item->data(Qt::UserRole).toInt();
        const QList<Entry*> current = entry->historyItems();
        if (index < 0 || index >= current.size()) {
            return;
        }
        if (QMessageBox::question(dlg, QObject::tr("Restore"), QObject::tr("Restore this version?")) != QMessageBox::Yes) {
            return;
        }
        const Entry* old = current.at(index);
        entry->beginUpdate(); // keeps the current version in the history
        entry->setTitle(old->title());
        entry->setUsername(old->username());
        entry->setPassword(old->password());
        entry->setUrl(old->url());
        entry->setNotes(old->notes());
        entry->setTags(old->tags());
        entry->endUpdate();
        changed = true;
        dlg->accept();
    });
    dlg->exec();
    delete dlg;
    return changed;
}

void ExtraScreens::health(QWidget* parent, Database* db)
{
    if (!db) {
        return;
    }
    Sheet s = makeSheet(parent, QObject::tr("Password health"), QString());
    s.note->setText(QObject::tr("Estimated from length and kinds of characters only, on this device. Only titles are "
                                "shown, never a password."));
    s.note->show();

    QList<Entry*> weak;
    QList<Entry*> old;
    QHash<QString, QList<Entry*>> byPassword;
    const QDateTime limit = QDateTime::currentDateTimeUtc().addDays(-365);
    for (Entry* entry : db->rootGroup()->entriesRecursive()) {
        const QString password = entry->password();
        if (entry->isRecycled() || password.isEmpty()) {
            continue;
        }
        if (estimateBits(password) < 60) {
            weak << entry;
        }
        if (entry->timeInfo().lastModificationTime() < limit) {
            old << entry;
        }
        byPassword[password] << entry;
    }
    QList<Entry*> reused;
    for (auto it = byPassword.constBegin(); it != byPassword.constEnd(); ++it) {
        if (it.value().size() > 1) {
            reused << it.value();
        }
    }

    auto section = [&](const QString& heading, const QList<Entry*>& entries) {
        addHeading(s.list, heading + QStringLiteral(" (%1)").arg(entries.size()));
        for (Entry* entry : entries) {
            auto* item = new QListWidgetItem(titleOf(entry));
            item->setFlags(Qt::ItemIsEnabled);
            s.list->addItem(item);
        }
    };
    section(QObject::tr("Weak passwords"), weak);
    section(QObject::tr("Reused passwords"), reused);
    section(QObject::tr("Not changed for a year"), old);
    s.dialog->exec();
    delete s.dialog;
}
