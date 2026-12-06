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

#include "DevSecrets.h"

#include "core/Clock.h"
#include "core/Database.h"
#include "core/Entry.h"
#include "core/EntryAttributes.h"
#include "core/Group.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QUrl>

namespace
{
    QString tr(const char* text)
    {
        return QCoreApplication::translate("DevSecrets", text);
    }

    struct Pattern
    {
        const char* regex;
        DevSecrets::Kind kind;
        const char* provider;
        const char* description;
    };

    // Well-known prefixes (public documentation of each service); matching is by full-string pattern.
    const Pattern patterns[] = {
        {"^ghp_[A-Za-z0-9]{36}$", DevSecrets::Kind::GitToken, "GitHub", "GitHub personal access token (classic)"},
        {"^github_pat_[A-Za-z0-9_]{22,255}$", DevSecrets::Kind::GitToken, "GitHub", "GitHub fine-grained personal access token"},
        {"^(gho|ghu|ghs|ghr)_[A-Za-z0-9]{36}$", DevSecrets::Kind::GitToken, "GitHub", "GitHub OAuth, user, server or refresh token"},
        {"^glpat-[A-Za-z0-9_.-]{20,}$", DevSecrets::Kind::GitToken, "GitLab", "GitLab personal access token"},
        {"^(AKIA|ASIA)[0-9A-Z]{16}$", DevSecrets::Kind::ApiKey, "AWS", "AWS access key ID (the secret key is separate)"},
        {"^xox[abprs]-[A-Za-z0-9-]{10,}$", DevSecrets::Kind::ApiKey, "Slack", "Slack token"},
        {"^AIza[0-9A-Za-z_-]{35}$", DevSecrets::Kind::ApiKey, "Google", "Google API key"},
        {"^(sk|rk)_(live|test)_[0-9A-Za-z]{16,}$", DevSecrets::Kind::ApiKey, "Stripe", "Stripe API key"},
        {"^npm_[A-Za-z0-9]{36}$", DevSecrets::Kind::ApiKey, "npm", "npm access token"},
        {"^sk-[A-Za-z0-9_-]{20,}$", DevSecrets::Kind::ApiKey, "", "API key with an sk- prefix"},
    };

    QString quoteEnv(const QString& value)
    {
        // Shell-safe NAME=value line: a value made only of these characters is left bare; anything else
        // (spaces, ; | & < > ( ) * ? ~ ! # quotes, $, backtick...) is double-quoted. Inside the double quotes,
        // \, ", $ and ` are escaped: a POSIX shell then neither expands $VAR/$(...)/`...` nor runs anything,
        // and parseEnv decodes the same escapes.
        static const QString safe = QStringLiteral("_./:@%+,=-");
        bool needs = false;
        for (const QChar c : value) {
            const bool plain = (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
                               || (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || safe.contains(c);
            if (!plain) {
                needs = true;
                break;
            }
        }
        if (!needs) {
            return value;
        }
        QString out = QStringLiteral("\"");
        for (const QChar c : value) {
            if (c == QLatin1Char('\\')) {
                out += QStringLiteral("\\\\");
            } else if (c == QLatin1Char('"')) {
                out += QStringLiteral("\\\"");
            } else if (c == QLatin1Char('$')) {
                out += QStringLiteral("\\$");
            } else if (c == QLatin1Char('`')) {
                out += QStringLiteral("\\`");
            } else if (c == QLatin1Char('\n')) {
                out += QStringLiteral("\\n");
            } else if (c == QLatin1Char('\r')) {
                out += QStringLiteral("\\r");
            } else if (c == QLatin1Char('\t')) {
                out += QStringLiteral("\\t");
            } else {
                out += c;
            }
        }
        return out + QLatin1Char('"');
    }

    DevSecrets::ConnectionInfo parseUrlStyle(const QString& text)
    {
        DevSecrets::ConnectionInfo info;
        static const QRegularExpression re(QStringLiteral("^([A-Za-z][A-Za-z0-9+.-]*)://"));
        const auto m = re.match(text);
        if (!m.hasMatch()) {
            return info;
        }
        const QUrl url(text, QUrl::TolerantMode);
        if (!url.isValid() || url.host().isEmpty()) {
            return info;
        }
        info.scheme = m.captured(1).toLower();
        info.user = url.userName();
        info.password = url.password();
        info.hasPassword = !url.password().isEmpty();
        info.host = url.host();
        info.port = url.port(0);
        QString db = url.path();
        while (db.startsWith(QLatin1Char('/'))) {
            db.remove(0, 1);
        }
        info.database = db.section(QLatin1Char('/'), 0, 0);
        info.valid = true;
        return info;
    }

    DevSecrets::ConnectionInfo parseKeyValueStyle(const QString& text)
    {
        DevSecrets::ConnectionInfo info;
        if (text.contains(QLatin1Char('\n'))) {
            return info;
        }
        const auto parts = text.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        if (parts.size() < 2) {
            return info;
        }
        bool any = false;
        for (const QString& part : parts) {
            const int eq = part.indexOf(QLatin1Char('='));
            if (eq <= 0) {
                continue;
            }
            const QString key = part.left(eq).trimmed().toLower();
            QString value = part.mid(eq + 1).trimmed();
            if (value.size() >= 2 && ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))
                                      || (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
                value = value.mid(1, value.size() - 2);
            }
            if (key == QLatin1String("server") || key == QLatin1String("data source") || key == QLatin1String("host")
                || key == QLatin1String("address")) {
                info.host = value;
                any = true;
            } else if (key == QLatin1String("user id") || key == QLatin1String("uid") || key == QLatin1String("user")
                       || key == QLatin1String("username")) {
                info.user = value;
                any = true;
            } else if (key == QLatin1String("password") || key == QLatin1String("pwd")) {
                info.password = value;
                info.hasPassword = !value.isEmpty();
                any = true;
            } else if (key == QLatin1String("database") || key == QLatin1String("initial catalog")) {
                info.database = value;
                any = true;
            } else if (key == QLatin1String("port")) {
                info.port = value.toInt();
                any = true;
            }
        }
        info.valid = any && (!info.host.isEmpty() || info.hasPassword);
        return info;
    }

    Group* devGroup(Database* db)
    {
        const QString name = tr("Developer secrets");
        auto* root = db->rootGroup();
        if (auto* existing = root->findChildByName(name)) {
            return existing;
        }
        auto* group = new Group();
        group->setUuid(QUuid::createUuid());
        group->setName(name);
        group->setParent(root);
        return group;
    }
} // namespace

QString DevSecrets::kindId(Kind kind)
{
    switch (kind) {
    case Kind::ApiKey:
        return QStringLiteral("api-key");
    case Kind::GitToken:
        return QStringLiteral("git-token");
    case Kind::OAuthClient:
        return QStringLiteral("oauth-client");
    case Kind::ConnectionString:
        return QStringLiteral("connection-string");
    case Kind::EnvFile:
        return QStringLiteral("env-file");
    }
    return {};
}

bool DevSecrets::kindFromId(const QString& id, Kind* kind)
{
    for (Kind k : allKinds()) {
        if (kindId(k) == id) {
            if (kind) {
                *kind = k;
            }
            return true;
        }
    }
    return false;
}

QString DevSecrets::kindLabel(Kind kind)
{
    switch (kind) {
    case Kind::ApiKey:
        return tr("API key");
    case Kind::GitToken:
        return tr("Git token (GitHub, GitLab, PAT)");
    case Kind::OAuthClient:
        return tr("OAuth client secret");
    case Kind::ConnectionString:
        return tr("Connection string");
    case Kind::EnvFile:
        return tr(".env file");
    }
    return {};
}

QList<DevSecrets::Kind> DevSecrets::allKinds()
{
    return {Kind::ApiKey, Kind::GitToken, Kind::OAuthClient, Kind::ConnectionString, Kind::EnvFile};
}

DevSecrets::Detection DevSecrets::detect(const QString& rawValue)
{
    Detection result;
    const QString value = rawValue.trimmed();
    if (value.isEmpty() || value.size() > 4096) {
        return result;
    }

    if (!value.contains(QLatin1Char('\n')) && !value.contains(QLatin1Char(' '))) {
        for (const auto& p : patterns) {
            if (QRegularExpression(QString::fromLatin1(p.regex)).match(value).hasMatch()) {
                result.found = true;
                result.kind = p.kind;
                result.provider = QString::fromLatin1(p.provider);
                result.description = QCoreApplication::translate("DevSecrets", p.description);
                return result;
            }
        }
    }

    if (parseConnection(value).valid) {
        result.found = true;
        result.kind = Kind::ConnectionString;
        result.description = tr("Connection string");
        return result;
    }

    if (value.contains(QLatin1Char('\n')) && parseEnv(value).size() >= 2) {
        result.found = true;
        result.kind = Kind::EnvFile;
        result.description = tr(".env file");
    }
    return result;
}

QString DevSecrets::mask(const QString& rawValue)
{
    const QString value = rawValue.trimmed();
    if (value.isEmpty()) {
        return {};
    }
    if (value.size() <= 12) {
        return QStringLiteral("••••");
    }
    return value.left(4) + QStringLiteral("…") + value.right(2);
}

bool DevSecrets::isValidEnvName(const QString& name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    return re.match(name).hasMatch();
}

QList<DevSecrets::EnvVar> DevSecrets::parseEnv(const QString& text, QStringList* warnings)
{
    QList<EnvVar> result;
    QString normalized = text;
    normalized.remove(QLatin1Char('\r'));
    const QStringList lines = normalized.split(QLatin1Char('\n'));

    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines[i].trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1String("export ")) || line.startsWith(QLatin1String("export\t"))) {
            line = line.mid(7).trimmed();
        }
        const int eq = line.indexOf(QLatin1Char('='));
        const QString name = eq > 0 ? line.left(eq).trimmed() : QString();
        if (!isValidEnvName(name)) {
            if (warnings) {
                *warnings << QCoreApplication::translate("DevSecrets", "line %1: not a NAME=value line").arg(i + 1);
            }
            continue;
        }

        QString rest = line.mid(eq + 1);
        // keep leading spaces inside quotes: only trim before the quote
        const QString lead = rest.trimmed();
        QString value;

        if (lead.startsWith(QLatin1Char('"')) || lead.startsWith(QLatin1Char('\''))) {
            const QChar quote = lead.at(0);
            QString body = lead.mid(1);
            int startLine = i;
            bool closed = false;
            while (true) {
                int pos = 0;
                while (pos < body.size()) {
                    const QChar c = body.at(pos);
                    if (quote == QLatin1Char('"') && c == QLatin1Char('\\') && pos + 1 < body.size()) {
                        const QChar n = body.at(pos + 1);
                        if (n == QLatin1Char('n')) {
                            value += QLatin1Char('\n');
                        } else if (n == QLatin1Char('r')) {
                            value += QLatin1Char('\r');
                        } else if (n == QLatin1Char('t')) {
                            value += QLatin1Char('\t');
                        } else if (n == QLatin1Char('"') || n == QLatin1Char('\\') || n == QLatin1Char('$')
                                   || n == QLatin1Char('`')) {
                            value += n;
                        } else {
                            value += c;
                            value += n;
                        }
                        pos += 2;
                        continue;
                    }
                    if (c == quote) {
                        closed = true;
                        break;
                    }
                    value += c;
                    ++pos;
                }
                if (closed || i + 1 >= lines.size()) {
                    break;
                }
                value += QLatin1Char('\n'); // quoted value continues on the next line
                body = lines[++i];
            }
            if (!closed) {
                if (warnings) {
                    *warnings << QCoreApplication::translate("DevSecrets", "line %1: unterminated quote").arg(startLine + 1);
                }
                i = startLine; // do not swallow the rest of the file
                continue;
            }
        } else {
            value = lead;
            // inline comment: a '#' preceded by whitespace
            static const QRegularExpression comment(QStringLiteral("\\s#.*$"));
            value.remove(comment);
            value = value.trimmed();
        }
        result.append({name, value});
    }
    return result;
}

QString DevSecrets::formatEnv(const QList<EnvVar>& vars)
{
    QString out;
    for (const auto& v : vars) {
        out += v.name + QLatin1Char('=') + quoteEnv(v.value) + QLatin1Char('\n');
    }
    return out;
}

DevSecrets::ConnectionInfo DevSecrets::parseConnection(const QString& rawText)
{
    const QString text = rawText.trimmed();
    if (text.isEmpty() || text.size() > 8192) {
        return {};
    }
    auto info = parseUrlStyle(text);
    return info.valid ? info : parseKeyValueStyle(text);
}

QString DevSecrets::maskConnection(const QString& rawText)
{
    const QString text = rawText.trimmed();
    static const QString mask = QStringLiteral("****");

    const int scheme = text.indexOf(QLatin1String("://"));
    if (scheme > 0 && parseUrlStyle(text).valid) {
        int authEnd = text.size();
        for (const QChar sep : {QLatin1Char('/'), QLatin1Char('?'), QLatin1Char('#')}) {
            const int p = text.indexOf(sep, scheme + 3);
            if (p >= 0) {
                authEnd = qMin(authEnd, p);
            }
        }
        const QString authority = text.mid(scheme + 3, authEnd - (scheme + 3));
        const int at = authority.lastIndexOf(QLatin1Char('@'));
        if (at < 0) {
            return text;
        }
        const QString userinfo = authority.left(at);
        const int colon = userinfo.indexOf(QLatin1Char(':'));
        if (colon < 0) {
            return text;
        }
        return text.left(scheme + 3) + userinfo.left(colon + 1) + mask + text.mid(scheme + 3 + at);
    }

    static const QRegularExpression kv(QStringLiteral("((?:password|pwd)\\s*=\\s*)([^;]*)"),
                                       QRegularExpression::CaseInsensitiveOption);
    QString masked = text;
    masked.replace(kv, QStringLiteral("\\1") + mask);
    return masked;
}

QString DevSecrets::suggestedEnvName(Kind kind, const QString& provider, const QString& title)
{
    if (kind == Kind::GitToken && provider == QLatin1String("GitHub")) {
        return QStringLiteral("GITHUB_TOKEN");
    }
    if (kind == Kind::GitToken && provider == QLatin1String("GitLab")) {
        return QStringLiteral("GITLAB_TOKEN");
    }
    if (kind == Kind::ConnectionString) {
        return QStringLiteral("DATABASE_URL");
    }

    QString base = title.trimmed().isEmpty() ? provider + QStringLiteral("_API_KEY") : title;
    QString name;
    for (const QChar c : base.toUpper()) {
        name += (c.isLetterOrNumber() && c.unicode() < 128) ? c : QLatin1Char('_');
    }
    static const QRegularExpression multi(QStringLiteral("_+"));
    name.replace(multi, QStringLiteral("_"));
    while (name.startsWith(QLatin1Char('_'))) {
        name.remove(0, 1);
    }
    while (name.endsWith(QLatin1Char('_'))) {
        name.chop(1);
    }
    if (name.isEmpty()) {
        return QStringLiteral("SECRET");
    }
    if (name.at(0).isDigit()) {
        name.prepend(QLatin1Char('_'));
    }
    return name;
}

QString DevSecrets::kindAttribute()
{
    return QStringLiteral("KEEGO.DevSecret.Kind");
}

QString DevSecrets::attribute(const char* name)
{
    return QStringLiteral("KEEGO.DevSecret.") + QString::fromLatin1(name);
}

bool DevSecrets::isDevSecret(const Entry* entry)
{
    Kind k;
    return entry && kindFromId(entry->attributes()->value(kindAttribute()), &k);
}

Entry* DevSecrets::create(Database* db, Group* target, const Spec& spec, QString* error)
{
    auto fail = [error](const QString& msg) -> Entry* {
        if (error) {
            *error = msg;
        }
        return nullptr;
    };

    if (!db || !db->rootGroup()) {
        return fail(tr("No database."));
    }
    const QString value = spec.kind == Kind::EnvFile ? spec.value : spec.value.trimmed();
    if (value.trimmed().isEmpty()) {
        return fail(tr("The secret is empty."));
    }
    if (value.size() > MaxSecretSize) {
        return fail(tr("The secret is too large."));
    }

    QStringList variables;
    ConnectionInfo conn;
    if (spec.kind == Kind::EnvFile) {
        const auto vars = parseEnv(value);
        if (vars.isEmpty()) {
            return fail(tr("No NAME=value line found."));
        }
        for (const auto& v : vars) {
            variables << v.name;
        }
    } else if (spec.kind == Kind::ConnectionString) {
        conn = parseConnection(value);
        if (!conn.valid) {
            return fail(tr("This is not a recognised connection string."));
        }
    }

    QString provider = spec.provider;
    if (provider.isEmpty()) {
        const auto d = detect(value);
        if (d.found && d.kind == spec.kind) {
            provider = d.provider;
        }
    }

    auto* entry = new Entry();
    entry->setUuid(QUuid::createUuid());
    entry->setGroup(target ? target : devGroup(db));
    entry->setTitle(spec.title.trimmed().isEmpty() ? kindLabel(spec.kind) : spec.title.trimmed());
    entry->setTags(QStringLiteral("dev"));

    auto* attrs = entry->attributes();
    attrs->set(kindAttribute(), kindId(spec.kind));
    if (!spec.service.isEmpty()) {
        attrs->set(attribute("Service"), spec.service);
        if (spec.service.contains(QLatin1String("://"))) {
            entry->setUrl(spec.service);
        }
    }
    if (!provider.isEmpty()) {
        attrs->set(attribute("Provider"), provider);
    }
    if (!spec.scopes.isEmpty()) {
        attrs->set(attribute("Scopes"), spec.scopes);
    }
    entry->setUsername(spec.account);

    if (spec.kind == Kind::EnvFile) {
        attrs->set(QStringLiteral("Env"), value, true); // protected attribute
        attrs->set(attribute("Variables"), variables.join(QLatin1String(", ")));
    } else {
        entry->setPassword(value);
        if (spec.kind == Kind::ConnectionString) {
            if (!conn.host.isEmpty()) {
                attrs->set(attribute("Service"), conn.host + (conn.port > 0 ? QLatin1Char(':') + QString::number(conn.port) : QString()));
            }
            if (!conn.database.isEmpty()) {
                attrs->set(attribute("Database"), conn.database);
            }
            if (spec.account.isEmpty() && !conn.user.isEmpty()) {
                entry->setUsername(conn.user);
            }
        }
    }

    if (spec.expiryDays > 0) {
        entry->setExpires(true);
        entry->setExpiryTime(Clock::currentDateTimeUtc().addDays(spec.expiryDays));
    }
    return entry;
}

QString DevSecrets::secretOf(const Entry* entry)
{
    if (!entry) {
        return {};
    }
    Kind kind;
    if (kindFromId(entry->attributes()->value(kindAttribute()), &kind) && kind == Kind::EnvFile) {
        return entry->attributes()->value(QStringLiteral("Env"));
    }
    return entry->password();
}

QList<DevSecrets::Item> DevSecrets::list(const Database* db)
{
    QList<Item> result;
    if (!db || !db->rootGroup()) {
        return result;
    }
    for (Entry* entry : db->rootGroup()->entriesRecursive(false)) {
        Kind kind;
        if (entry->isRecycled() || !kindFromId(entry->attributes()->value(kindAttribute()), &kind)) {
            continue;
        }
        Item item;
        item.entry = entry;
        item.kind = kind;
        const auto* a = entry->attributes();
        item.service = a->value(attribute("Service"));
        item.provider = a->value(attribute("Provider"));
        item.scopes = a->value(attribute("Scopes"));
        item.account = entry->username();
        if (kind == Kind::EnvFile) {
            const QString names = a->value(attribute("Variables"));
            item.variables = names.isEmpty() ? QStringList() : names.split(QLatin1String(", "));
            item.masked = QCoreApplication::translate("DevSecrets", "%n variable(s)", "", item.variables.size());
        } else if (kind == Kind::ConnectionString) {
            item.masked = maskConnection(entry->password());
        } else {
            item.masked = mask(entry->password());
        }
        result << item;
    }
    return result;
}
