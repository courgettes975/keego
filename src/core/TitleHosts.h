/*
 *  Copyright (C) 2026 KEEGO contributors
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

// KEEGO: guess which website an entry title refers to, to look for an icon when the entry URL gives none.
// Header-only and free of any network code, so the desktop app and the iOS app share it.
#ifndef KEEGO_TITLEHOSTS_H
#define KEEGO_TITLEHOSTS_H

#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

namespace TitleHosts
{
    // Host names a title may point to, most likely first, at most 3. Empty when the title says nothing usable.
    //  1. every word of the title that looks like a host name ("impots.gouv.fr (perso)" gives "impots.gouv.fr",
    //     "bob@example.org" gives "example.org");
    //  2. otherwise a guess "<name>.com" from the whole title when it has at most two words, then from its first
    //     word ("GitHub" gives "github.com", "Stack Overflow" gives "stackoverflow.com" and "stack.com").
    // Internal-looking suffixes (.local, .lan, .home, ...) are never returned: nothing is sent to a private name.
    inline QStringList fromTitle(const QString& title)
    {
        constexpr int maxHosts = 3;
        static const QRegularExpression separators(QStringLiteral(R"rx([\s,;:|/\\()\[\]{}<>"'«»@!?*=&#])rx"));
        static const QRegularExpression hostPattern(
            QStringLiteral(R"rx(^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+([a-z]{2,24})$)rx"));
        static const QSet<QString> internalSuffixes = {QStringLiteral("local"),
                                                       QStringLiteral("localhost"),
                                                       QStringLiteral("lan"),
                                                       QStringLiteral("home"),
                                                       QStringLiteral("internal"),
                                                       QStringLiteral("intranet"),
                                                       QStringLiteral("corp"),
                                                       QStringLiteral("localdomain"),
                                                       QStringLiteral("test"),
                                                       QStringLiteral("example"),
                                                       QStringLiteral("invalid"),
                                                       QStringLiteral("arpa"),
                                                       QStringLiteral("onion")};

        QStringList hosts;
        const auto add = [&hosts](const QString& host) {
            if (!hosts.contains(host) && hosts.size() < maxHosts) {
                hosts.append(host);
            }
        };

        const QString lowered = title.trimmed().toLower();
        const QStringList words = lowered.split(separators, Qt::SkipEmptyParts);

        bool namesPrivateHost = false;
        for (QString word : words) {
            if (word.startsWith(QStringLiteral("www."))) {
                word.remove(0, 4);
            }
            while (word.endsWith(QLatin1Char('.'))) {
                word.chop(1);
            }
            const auto match = hostPattern.match(word);
            if (!match.hasMatch()) {
                continue;
            }
            if (internalSuffixes.contains(match.captured(1))) {
                namesPrivateHost = true;
            } else {
                add(word);
            }
        }
        // A title like "nas.local" names a private machine: nothing to look for, and nothing to guess either
        if (!hosts.isEmpty() || namesPrivateHost) {
            return hosts;
        }

        // No host name in the title: keep letters and digits only (accents removed) and guess "<name>.com"
        const auto guess = [&add](const QString& text) {
            QString name;
            const QString decomposed = text.normalized(QString::NormalizationForm_D);
            for (const QChar c : decomposed) {
                if (c.category() == QChar::Mark_NonSpacing) {
                    continue;
                }
                const bool isLetter = c >= QLatin1Char('a') && c <= QLatin1Char('z');
                const bool isDigit = c >= QLatin1Char('0') && c <= QLatin1Char('9');
                if (isLetter || isDigit) {
                    name.append(c);
                }
            }
            static const QRegularExpression hasLetter(QStringLiteral("[a-z]"));
            if (name.size() >= 3 && name.size() <= 40 && name.contains(hasLetter)) {
                add(name + QStringLiteral(".com"));
            }
        };
        // A short title ("Stack Overflow") is probably the whole name; a longer one ("Amazon Prime perso") only
        // starts with it.
        if (words.size() <= 2) {
            guess(lowered);
        }
        if (!words.isEmpty()) {
            guess(words.first());
        }
        return hosts;
    }
} // namespace TitleHosts

#endif // KEEGO_TITLEHOSTS_H
