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

#ifndef KEEGO_REPORTSWIDGETCERTIFICATES_H
#define KEEGO_REPORTSWIDGETCERTIFICATES_H

#include <QPointer>
#include <QSharedPointer>
#include <QStringList>
#include <QWidget>

class Database;
class Entry;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QPushButton;
class QTreeWidget;

/** Report page: certificates of the vault with expiry status, and import of new certificates. */
class ReportsWidgetCertificates : public QWidget
{
    Q_OBJECT
public:
    explicit ReportsWidgetCertificates(QWidget* parent = nullptr);

    void loadSettings(QSharedPointer<Database> db);
    void saveSettings();

    /**
     * Asks where and how to export a vault entry (certificate only PEM/DER, or the original file, with a warning
     * when it holds a private key), then writes the file atomically. Used by this page and by the entry context
     * menu. Returns true when a file was written; `writtenPath` receives its path.
     */
    static bool exportEntry(QWidget* parent, Entry* entry, QString* writtenPath = nullptr);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void importCertificate();
    void copyFingerprint();
    void copyFingerprintHex();
    void deleteCertificate();
    void exportCertificate();
    void editNameAndDescription();
    void updateButtons();

private:
    void refresh();
    Entry* selectedEntry();
    void importFiles(const QStringList& paths);

    QSharedPointer<Database> m_db;
    QPointer<QTreeWidget> m_tree;
    QPointer<QLabel> m_summary;
    QPointer<QPushButton> m_importButton;
    QPointer<QPushButton> m_copyButton;
    QPointer<QPushButton> m_copyHexButton;
    QPointer<QPushButton> m_deleteButton;
    QPointer<QPushButton> m_exportButton;
    QPointer<QPushButton> m_editButton;
};

#endif // KEEGO_REPORTSWIDGETCERTIFICATES_H
