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

#ifndef KEEGO_REPORTSWIDGETPKI_H
#define KEEGO_REPORTSWIDGETPKI_H

#include "core/HardwarePki.h"

#include <QPointer>
#include <QSharedPointer>
#include <QWidget>

class Database;
class QComboBox;
class QLabel;
class QPushButton;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * Report page: PKI on hardware keys. Inventory of the public certificates of PIV cards (PC/SC) and of tokens
 * reachable through a PKCS#11 module chosen by the user, X.509 details, a readable diagnostic, and the
 * association of a certificate with a database entry. Never asks for a PIN, never uses a private key.
 */
class ReportsWidgetPki : public QWidget
{
    Q_OBJECT
public:
    explicit ReportsWidgetPki(QWidget* parent = nullptr);

    void loadSettings(QSharedPointer<Database> db);
    void saveSettings();

    /** The diagnostic as plain text (what the page shows), for copying and tests. */
    QString reportText() const;

    /**
     * Reads a PKCS#11 module. With `askConsent` the user must first confirm that the code of the module is
     * run (tests pass false). Returns false when the user declined.
     */
    bool scanModule(const QString& path, bool askConsent);

public slots:
    /** Reads the PIV certificates of the cards in the PC/SC readers (read-only, no PIN). */
    void scan();

private slots:
    void browseModule();
    void scanSelectedModule();
    void selectionChanged();
    void associateSelected();
    void exportSelected();
    void copyReport();

private:
    struct Row
    {
        HardwarePki::Token token;
        HardwarePki::Certificate certificate;
    };

    void rebuildTree();
    void refreshAssociations();
    void showDetails(const Row* row);
    const Row* currentRow() const;
    QString buildReport() const;
    void setReport(const QString& text);

    QSharedPointer<Database> m_db;
    QPointer<QComboBox> m_module;
    QPointer<QPushButton> m_browseButton;
    QPointer<QPushButton> m_pivButton;
    QPointer<QPushButton> m_moduleButton;
    QPointer<QTreeWidget> m_tree;
    QPointer<QTextBrowser> m_details;
    QPointer<QTreeWidget> m_associated;
    QPointer<QLabel> m_status;
    QPointer<QPushButton> m_associateButton;
    QPointer<QPushButton> m_exportButton;
    QPointer<QPushButton> m_copyButton;

    HardwarePki::PivResult m_piv;
    HardwarePki::Pkcs11Result m_pkcs11;
    bool m_pivScanned = false;
    bool m_moduleScanned = false;
    QList<Row> m_rows; // one per certificate shown in the tree
    QString m_text;
};

#endif // KEEGO_REPORTSWIDGETPKI_H
