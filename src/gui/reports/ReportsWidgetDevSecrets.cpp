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

#include "ReportsWidgetDevSecrets.h"

#include "core/Database.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "gui/Clipboard.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace
{
    constexpr int IndexRole = Qt::UserRole + 1;

    class NewSecretDialog : public QDialog
    {
    public:
        explicit NewSecretDialog(QWidget* parent)
            : QDialog(parent)
            , m_kind(new QComboBox(this))
            , m_title(new QLineEdit(this))
            , m_value(new QLineEdit(this))
            , m_envText(new QPlainTextEdit(this))
            , m_show(new QCheckBox(QObject::tr("Show the secret"), this))
            , m_detected(new QLabel(this))
            , m_service(new QLineEdit(this))
            , m_account(new QLineEdit(this))
            , m_scopes(new QLineEdit(this))
            , m_expiry(new QSpinBox(this))
        {
            setWindowTitle(QObject::tr("New developer secret"));
            auto* form = new QFormLayout(this);
            for (auto k : DevSecrets::allKinds()) {
                m_kind->addItem(DevSecrets::kindLabel(k), static_cast<int>(k));
            }
            form->addRow(QObject::tr("Type"), m_kind);
            form->addRow(QObject::tr("Name"), m_title);
            m_value->setEchoMode(QLineEdit::Password);
            m_envText->setPlaceholderText(QStringLiteral("NAME=value"));
            m_envText->setMinimumHeight(120);
            form->addRow(QObject::tr("Secret"), m_value);
            form->addRow(QString(), m_envText);
            form->addRow(QString(), m_show);
            m_detected->setWordWrap(true);
            form->addRow(m_detected);
            form->addRow(QObject::tr("Service or host"), m_service);
            form->addRow(QObject::tr("User name or client ID"), m_account);
            form->addRow(QObject::tr("Scopes, environment or notes"), m_scopes);
            m_expiry->setRange(0, 3650);
            m_expiry->setSpecialValueText(QObject::tr("Never"));
            m_expiry->setSuffix(QObject::tr(" days"));
            form->addRow(QObject::tr("Expires after"), m_expiry);
            auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
            form->addRow(buttons);
            connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
            connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
            connect(m_kind, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] { updateKind(); });
            connect(m_show, &QCheckBox::toggled, this, [this](bool on) {
                m_value->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
            });
            connect(m_value, &QLineEdit::textChanged, this, [this] { detect(m_value->text()); });
            connect(m_envText, &QPlainTextEdit::textChanged, this, [this] { detect(m_envText->toPlainText()); });
            updateKind();
        }

        DevSecrets::Spec spec() const
        {
            DevSecrets::Spec s;
            s.kind = kind();
            s.title = m_title->text();
            s.value = s.kind == DevSecrets::Kind::EnvFile ? m_envText->toPlainText() : m_value->text();
            s.service = m_service->text().trimmed();
            s.account = m_account->text().trimmed();
            s.scopes = m_scopes->text().trimmed();
            s.expiryDays = m_expiry->value();
            return s;
        }

    private:
        DevSecrets::Kind kind() const
        {
            return static_cast<DevSecrets::Kind>(m_kind->currentData().toInt());
        }

        void updateKind()
        {
            const bool env = kind() == DevSecrets::Kind::EnvFile;
            m_value->setVisible(!env);
            m_show->setVisible(!env);
            m_envText->setVisible(env);
        }

        void detect(const QString& value)
        {
            const auto d = DevSecrets::detect(value);
            if (!d.found) {
                m_detected->clear();
                return;
            }
            m_detected->setText(QObject::tr("Recognised: %1").arg(d.description));
            const int index = m_kind->findData(static_cast<int>(d.kind));
            if (index >= 0 && index != m_kind->currentIndex()) {
                m_kind->setCurrentIndex(index);
            }
        }

        QComboBox* m_kind;
        QLineEdit* m_title;
        QLineEdit* m_value;
        QPlainTextEdit* m_envText;
        QCheckBox* m_show;
        QLabel* m_detected;
        QLineEdit* m_service;
        QLineEdit* m_account;
        QLineEdit* m_scopes;
        QSpinBox* m_expiry;
    };
} // namespace

ReportsWidgetDevSecrets::ReportsWidgetDevSecrets(QWidget* parent)
    : QWidget(parent)
    , m_tree(new QTreeWidget(this))
    , m_summary(new QLabel(this))
    , m_newButton(new QPushButton(tr("New…"), this))
    , m_importButton(new QPushButton(tr("Import a .env file…"), this))
    , m_copyButton(new QPushButton(tr("Copy value"), this))
    , m_copyEnvButton(new QPushButton(tr("Copy as NAME=value"), this))
    , m_exportButton(new QPushButton(tr("Export as .env…"), this))
{
    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("API keys, Git tokens, OAuth secrets, connection strings and .env files are "
                                "stored as entries of this database. Secrets are never shown in full here."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_tree->setColumnCount(6);
    m_tree->setHeaderLabels({tr("Name"), tr("Type"), tr("Service"), tr("Account"), tr("Value"), tr("Expires")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);
    layout->addWidget(m_summary);

    auto* row1 = new QHBoxLayout();
    row1->addWidget(m_newButton);
    row1->addWidget(m_importButton);
    row1->addStretch();
    row1->addWidget(m_copyButton);
    row1->addWidget(m_copyEnvButton);
    layout->addLayout(row1);
    auto* row2 = new QHBoxLayout();
    row2->addStretch();
    row2->addWidget(m_exportButton);
    layout->addLayout(row2);

    connect(m_newButton, &QPushButton::clicked, this, &ReportsWidgetDevSecrets::newSecret);
    connect(m_importButton, &QPushButton::clicked, this, &ReportsWidgetDevSecrets::importEnv);
    connect(m_copyButton, &QPushButton::clicked, this, &ReportsWidgetDevSecrets::copyValue);
    connect(m_copyEnvButton, &QPushButton::clicked, this, &ReportsWidgetDevSecrets::copyAsEnvLine);
    connect(m_exportButton, &QPushButton::clicked, this, &ReportsWidgetDevSecrets::exportEnv);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ReportsWidgetDevSecrets::updateButtons);
    updateButtons();
}

void ReportsWidgetDevSecrets::loadSettings(QSharedPointer<Database> db)
{
    m_db = std::move(db);
    refresh();
}

void ReportsWidgetDevSecrets::saveSettings()
{
}

bool ReportsWidgetDevSecrets::currentItem(DevSecrets::Item& out) const
{
    auto* item = m_tree->currentItem();
    if (!item || !item->isSelected()) {
        return false;
    }
    const int index = item->data(0, IndexRole).toInt();
    if (index < 0 || index >= m_items.size()) {
        return false;
    }
    // the cached Entry* may be stale (database reloaded, locked or changed by KeeShare): look it up again in the
    // live tree; an old, released database has an empty root group, so the lookup fails safely
    Entry* entry = (m_db && m_db->rootGroup() && index < m_itemUuids.size())
                       ? m_db->rootGroup()->findEntryByUuid(m_itemUuids[index])
                       : nullptr;
    if (!entry) {
        return false;
    }
    out = m_items[index];
    out.entry = entry;
    return true;
}

void ReportsWidgetDevSecrets::updateButtons()
{
    DevSecrets::Item it;
    const bool has = currentItem(it);
    const bool env = has && it.kind == DevSecrets::Kind::EnvFile;
    m_copyButton->setEnabled(has);
    m_copyEnvButton->setEnabled(has && !env);
    m_exportButton->setEnabled(env);
    m_newButton->setEnabled(static_cast<bool>(m_db));
    m_importButton->setEnabled(static_cast<bool>(m_db));
}

void ReportsWidgetDevSecrets::refresh()
{
    m_tree->clear();
    m_items.clear();
    m_itemUuids.clear();
    if (!m_db) {
        updateButtons();
        return;
    }
    m_items = DevSecrets::list(m_db.data());
    for (const auto& it : m_items) {
        m_itemUuids.append(it.entry->uuid());
    }
    int expired = 0;
    for (int i = 0; i < m_items.size(); ++i) {
        const auto& it = m_items[i];
        auto* row = new QTreeWidgetItem(m_tree);
        row->setText(0, it.entry->title());
        row->setText(1, DevSecrets::kindLabel(it.kind));
        row->setText(2, it.service);
        row->setText(3, it.account);
        row->setText(4, it.masked);
        const auto& ti = it.entry->timeInfo();
        if (ti.expires()) {
            row->setText(5, QLocale().toString(ti.expiryTime().toLocalTime(), QLocale::ShortFormat));
            if (it.entry->isExpired()) {
                ++expired;
                for (int c = 0; c < m_tree->columnCount(); ++c) {
                    row->setForeground(c, QBrush(QColor(0xc6, 0x28, 0x28)));
                }
            }
        } else {
            row->setText(5, tr("Never"));
        }
        row->setData(0, IndexRole, i);
        if (!it.variables.isEmpty()) {
            row->setToolTip(4, it.variables.join(QStringLiteral(", ")));
        }
    }
    m_summary->setText(m_items.isEmpty() ? tr("No developer secret in this database.")
                                         : tr("%n secret(s).", "", m_items.size()) + QLatin1Char(' ')
                                               + tr("%1 expired.").arg(expired));
    updateButtons();
}

void ReportsWidgetDevSecrets::newSecret()
{
    if (!m_db) {
        return;
    }
    NewSecretDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString error;
    if (!DevSecrets::create(m_db.data(), nullptr, dialog.spec(), &error)) {
        QMessageBox::warning(this, tr("New developer secret"), error);
        return;
    }
    refresh();
}

void ReportsWidgetDevSecrets::importEnv()
{
    if (!m_db) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tr("Import a .env file"));
    if (path.isEmpty()) {
        return;
    }
    QFile f(path);
    QString text;
    if (f.open(QIODevice::ReadOnly) && f.size() <= DevSecrets::MaxSecretSize) {
        text = QString::fromUtf8(f.readAll());
    }
    QStringList warnings;
    DevSecrets::parseEnv(text, &warnings);

    DevSecrets::Spec spec;
    spec.kind = DevSecrets::Kind::EnvFile;
    spec.title = QFileInfo(path).fileName();
    spec.value = text;
    QString error;
    if (!DevSecrets::create(m_db.data(), nullptr, spec, &error)) {
        QMessageBox::warning(this, tr("Import a .env file"), error);
        return;
    }
    if (!warnings.isEmpty()) {
        QMessageBox::information(this,
                                 tr("Import a .env file"),
                                 tr("%n line(s) were not understood and kept as they are in the stored text.",
                                    "",
                                    warnings.size()));
    }
    refresh();
}

void ReportsWidgetDevSecrets::copyValue()
{
    DevSecrets::Item it;
    if (currentItem(it)) {
        Clipboard::instance()->setText(DevSecrets::secretOf(it.entry), true, Clipboard::Kind::Token);
    }
}

void ReportsWidgetDevSecrets::copyAsEnvLine()
{
    DevSecrets::Item it;
    if (!currentItem(it) || it.kind == DevSecrets::Kind::EnvFile) {
        return;
    }
    const QString name = DevSecrets::suggestedEnvName(it.kind, it.provider, it.entry->title());
    QString line = DevSecrets::formatEnv({{name, DevSecrets::secretOf(it.entry)}});
    line.chop(1); // trailing newline
    Clipboard::instance()->setText(line, true, Clipboard::Kind::Token);
}

void ReportsWidgetDevSecrets::exportEnv()
{
    DevSecrets::Item it;
    if (!currentItem(it) || it.kind != DevSecrets::Kind::EnvFile) {
        return;
    }
    const auto answer = QMessageBox::warning(
        this,
        tr("Export as .env"),
        tr("The variables will be written to a file WITHOUT encryption. Anyone who can read that file can use "
           "the secrets. Continue?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Export as .env"), QStringLiteral(".env"));
    if (path.isEmpty()) {
        return;
    }
    // the dialogs ran nested event loops: resolve the entry again before reading it
    if (!currentItem(it) || it.kind != DevSecrets::Kind::EnvFile) {
        return;
    }
    QFile f(path);
    const QByteArray data = DevSecrets::secretOf(it.entry).toUtf8();
    // readable by the owner only (0600), set before any secret byte is written
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || f.write(data) != data.size()) {
        QMessageBox::warning(this, tr("Export as .env"), tr("Cannot write the file."));
    }
}
