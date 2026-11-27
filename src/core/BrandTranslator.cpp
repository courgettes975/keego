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

#include "BrandTranslator.h"

#include <QRegularExpression>

namespace
{
    const QString UpstreamName = QStringLiteral("KeePassXC");
    const QString UpstreamNameAlt = QStringLiteral("KeepassXC"); // spelling found in a few upstream strings
    const QString ProductName = QStringLiteral("KEEGO");

    // Occurrences that must keep the upstream name: credits to the original team and the
    // names of the official companion components (browser extension, native messaging proxy).
    // Source (English) texts that credit the original team or announce the fork: they must keep the upstream
    // name whatever the translation says ("L'equipe de KeePassXC", "Fork non officiel de KeePassXC"...).
    const QRegularExpression& protectedSourcePattern()
    {
        static const QRegularExpression re(QStringLiteral("KeePassXC [Tt]eam|Unofficial fork"));
        return re;
    }

    const QRegularExpression& brandPattern()
    {
        static const QRegularExpression re(QStringLiteral("Kee[Pp]assXC(?!-Browser|-Proxy| Team| team)"));
        return re;
    }
} // namespace

BrandTranslator::BrandTranslator(QObject* parent)
    : QTranslator(parent)
{
}

void BrandTranslator::addDelegate(QTranslator* translator)
{
    if (translator && translator != this) {
        m_delegates.append(translator);
    }
}

QString BrandTranslator::rebrand(const QString& text)
{
    if (!text.contains(UpstreamName) && !text.contains(UpstreamNameAlt)) {
        return text;
    }
    QString out = text;
    out.replace(brandPattern(), ProductName);
    return out;
}

QString BrandTranslator::translate(const char* context, const char* sourceText, const char* disambiguation, int n) const
{
    QString result;
    for (const auto& delegate : m_delegates) {
        if (!delegate) {
            continue;
        }
        result = delegate->translate(context, sourceText, disambiguation, n);
        if (!result.isNull()) {
            break;
        }
    }

    if (result.isNull()) {
        // Not translated: the English source is displayed, so rebrand that one
        const auto source = QString::fromUtf8(sourceText);
        if (!source.contains(UpstreamName) && !source.contains(UpstreamNameAlt)) {
            return {}; // nothing to do, let Qt continue its normal lookup
        }
        result = source;
    }

    // Credits and the fork notice keep the upstream name (decided on the English source text)
    if (protectedSourcePattern().match(QString::fromUtf8(sourceText)).hasMatch()) {
        return result;
    }
    return rebrand(result);
}

bool BrandTranslator::isEmpty() const
{
    return false;
}
