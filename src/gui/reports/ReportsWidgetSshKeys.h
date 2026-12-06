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

#ifndef KEEGO_REPORTSWIDGETSSHKEYS_H
#define KEEGO_REPORTSWIDGETSSHKEYS_H

#include "sshagent/SshKeyManager.h"

#include <QPointer>
#include <QSharedPointer>
#include <QUuid>
#include <QWidget>

class Database;
class QLabel;
class QPushButton;
class QTreeWidget;

/** Report page: SSH keys of the database, key generation, import and public key export. */
class ReportsWidgetSshKeys : public QWidget
{
    Q_OBJECT
public:
    explicit ReportsWidgetSshKeys(QWidget* parent = nullptr);

    void loadSettings(QSharedPointer<Database> db);
    void saveSettings();

private slots:
    void generateKey();
    void importKey();
    void copyPublicKey();
    void copyFingerprint();
    void savePublicKey();
    void exportPrivateKey();
    void updateButtons();

private:
    void refresh();
    bool currentKey(SshKeyManager::KeyInfo& out) const;

    QSharedPointer<Database> m_db;
    QList<SshKeyManager::KeyInfo> m_keys;
    // KEEGO: entry identity of each row; the Entry* of m_keys is re-resolved from it before every use, since the
    // database can be reloaded, locked or modified by KeeShare while the page or one of its dialogs is open
    QList<QUuid> m_keyUuids;
    QPointer<QTreeWidget> m_tree;
    QPointer<QLabel> m_summary;
    QPointer<QPushButton> m_generateButton;
    QPointer<QPushButton> m_importButton;
    QPointer<QPushButton> m_copyPublicButton;
    QPointer<QPushButton> m_copyFingerprintButton;
    QPointer<QPushButton> m_savePublicButton;
    QPointer<QPushButton> m_exportPrivateButton;
};

#endif // KEEGO_REPORTSWIDGETSSHKEYS_H
