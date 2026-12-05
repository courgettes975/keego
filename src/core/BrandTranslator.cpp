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

    // Source (English) texts that credit the original works or announce the fork: they must keep the upstream
    // name whatever the translation says ("Fork non officiel de KeePassXC", attribution of the About dialog...).
    const QRegularExpression& protectedSourcePattern()
    {
        static const QRegularExpression re(
            QStringLiteral("KeePassXC [Tt]eam|Unofficial fork|copyright their respective authors"));
        return re;
    }

    // KEEGO's own companion components: browser extension "KEEGO Browser" and native messaging proxy "keego-proxy"
    const QRegularExpression& browserPattern()
    {
        static const QRegularExpression re(QStringLiteral("Kee[Pp]assXC-Browser"));
        return re;
    }

    const QRegularExpression& proxyPattern()
    {
        static const QRegularExpression re(QStringLiteral("[Kk]ee[Pp]ass[Xx][Cc]-[Pp]roxy"));
        return re;
    }

    const QRegularExpression& brandPattern()
    {
        static const QRegularExpression re(QStringLiteral("Kee[Pp]assXC(?! Team| team)"));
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
    out.replace(browserPattern(), QStringLiteral("KEEGO Browser"));
    out.replace(proxyPattern(), QStringLiteral("keego-proxy"));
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
