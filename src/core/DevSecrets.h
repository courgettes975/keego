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

#ifndef KEEGO_DEVSECRETS_H
#define KEEGO_DEVSECRETS_H

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

class Database;
class Entry;
class Group;

/**
 * Developer vault: API keys, Git tokens (GitHub, GitLab, PAT), OAuth client secrets, connection strings and
 * .env files stored as ordinary database entries.
 *
 * KEEGO extension, optional and documented (docs/keego-dev-vault.md). No new file format: an entry is a
 * developer secret when it carries the custom attribute "KEEGO.DevSecret.Kind". The secret itself is in the
 * entry's password field (or, for .env files, in the protected attribute "Env"); only non-secret descriptive
 * data is in plain attributes.
 */
namespace DevSecrets
{
    enum class Kind
    {
        ApiKey,
        GitToken,
        OAuthClient,
        ConnectionString,
        EnvFile
    };

    QString kindId(Kind kind);                       // stable identifier stored in the database
    bool kindFromId(const QString& id, Kind* kind);
    QString kindLabel(Kind kind);                    // translated, for display
    QList<Kind> allKinds();

    // --- recognition of well-known secret formats (heuristic) -------------------------------------------------
    struct Detection
    {
        bool found = false;
        Kind kind = Kind::ApiKey;
        QString provider;    // "GitHub", "GitLab"... or empty
        QString description; // "GitHub personal access token (classic)"...
    };
    /**
     * Recognises a pasted secret from its prefix and length. This is a convenience to pre-select a type; it
     * proves nothing about the validity of the secret and unknown formats are simply not recognised.
     */
    Detection detect(const QString& value);

    /** Display form that never shows the whole secret (first 4 and last 2 characters of long values). */
    QString mask(const QString& value);

    // --- .env files ---------------------------------------------------------------------------------------------
    struct EnvVar
    {
        QString name;
        QString value;
    };
    bool isValidEnvName(const QString& name);
    /**
     * Parses dotenv text: NAME=value, optional "export " prefix, comments (#), single quotes (literal), double
     * quotes (escapes \n \" \\ and multi-line values), unquoted values with an inline " # comment" removed.
     * Invalid lines are skipped; `warnings` receives "line N" messages (never the line content).
     */
    QList<EnvVar> parseEnv(const QString& text, QStringList* warnings = nullptr);
    /** Writes variables so that parseEnv() reads them back unchanged. */
    QString formatEnv(const QList<EnvVar>& vars);

    // --- connection strings ---------------------------------------------------------------------------------------
    struct ConnectionInfo
    {
        bool valid = false;
        QString scheme;   // "postgresql", "mongodb+srv"... (empty for key=value style)
        QString user;
        QString password; // never log or display
        QString host;
        int port = 0;
        QString database;
        bool hasPassword = false;
    };
    /** URL style (scheme://user:pass@host:port/db) and key=value style (Server=..;User Id=..;Password=..). */
    ConnectionInfo parseConnection(const QString& text);
    /** The same text with the password replaced by "****" (unchanged text if there is no password). */
    QString maskConnection(const QString& text);

    /** Conventional variable name for a secret (GITHUB_TOKEN, GITLAB_TOKEN, or the title in upper case). */
    QString suggestedEnvName(Kind kind, const QString& provider, const QString& title);

    // --- vault entries ----------------------------------------------------------------------------------------------
    struct Spec
    {
        Kind kind = Kind::ApiKey;
        QString title;
        QString value;    // the secret (token, key, client secret, connection string, or whole .env text)
        QString service;  // service or host: "github.com", "stripe", "prod-db"
        QString account;  // user name, client ID
        QString scopes;   // free text: scopes, environment, redirect URI...
        QString provider; // filled from detect() by create() if empty
        int expiryDays = 0; // <= 0: no expiry date
    };

    Entry* create(Database* db, Group* target, const Spec& spec, QString* error);
    bool isDevSecret(const Entry* entry);

    struct Item
    {
        Entry* entry = nullptr;
        Kind kind = Kind::ApiKey;
        QString service;
        QString provider;
        QString account;
        QString scopes;
        QString masked;    // safe display of the secret
        QStringList variables; // .env: variable names
    };
    /** Developer secrets of a database (recycle bin excluded), in database order. */
    QList<Item> list(const Database* db);
    /** The secret itself (password field, or the .env text). */
    QString secretOf(const Entry* entry);

    constexpr int MaxSecretSize = 256 * 1024;

    // attribute names
    QString kindAttribute();
    QString attribute(const char* name);
} // namespace DevSecrets

#endif // KEEGO_DEVSECRETS_H
