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

#ifndef KEEGO_BRANDTRANSLATOR_H
#define KEEGO_BRANDTRANSLATOR_H

#include <QList>
#include <QPointer>
#include <QTranslator>

/**
 * KEEGO fork: shows the product name "KEEGO" instead of "KeePassXC" in every translated UI text
 * without touching the ~100 languages catalogues (which keeps merging with upstream painless).
 *
 * It wraps the already installed catalogues ("delegates"), asks them for the translation and
 * rewrites the brand in the result. Upstream credits are preserved: "KeePassXC Team",
 * "KeePassXC team", "KeePassXC-Browser" and "KeePassXC-Proxy" are never rewritten.
 *
 * Install it last so that it takes precedence over the delegates.
 */
class BrandTranslator : public QTranslator
{
    Q_OBJECT

public:
    explicit BrandTranslator(QObject* parent = nullptr);

    void addDelegate(QTranslator* translator);

    QString translate(const char* context,
                      const char* sourceText,
                      const char* disambiguation = nullptr,
                      int n = -1) const override;
    bool isEmpty() const override;

    static QString rebrand(const QString& text);

private:
    QList<QPointer<QTranslator>> m_delegates;
};

#endif // KEEGO_BRANDTRANSLATOR_H
