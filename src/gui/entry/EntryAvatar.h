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

#ifndef KEEGO_ENTRYAVATAR_H
#define KEEGO_ENTRYAVATAR_H

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QString>

// KEEGO: the coloured disc with initials that stands for an entry in the list and in the preview (KEEGO themes)
namespace EntryAvatar
{
    // up to two letters: the first letter of the first two words of the title
    inline QString initials(const QString& title)
    {
        QString result;
        for (const auto& word : title.split(QRegularExpression("[\\s._-]+"), Qt::SkipEmptyParts)) {
            for (const QChar& c : word) {
                if (c.isLetterOrNumber()) {
                    result += c.toUpper();
                    break;
                }
            }
            if (result.size() == 2) {
                break;
            }
        }
        return result.isEmpty() ? QStringLiteral("?") : result;
    }

    // the colour follows the title, so the same entry always gets the same disc
    inline QColor color(const QString& title)
    {
        static const QList<QColor> palette = {QColor(0x30, 0x50, 0xD8),
                                              QColor(0x07, 0x6B, 0x50),
                                              QColor(0x9A, 0x5B, 0x00),
                                              QColor(0xB3, 0x32, 0x1F),
                                              QColor(0x5B, 0x3F, 0xC4),
                                              QColor(0x0B, 0x72, 0x85),
                                              QColor(0xA6, 0x1E, 0x4D),
                                              QColor(0x49, 0x50, 0x57)};
        return palette.at(static_cast<int>(qHash(title.toLower()) % palette.size()));
    }

    inline QPixmap pixmap(const QString& title, int size, qreal devicePixelRatio)
    {
        QPixmap result(QSize(size, size) * devicePixelRatio);
        result.setDevicePixelRatio(devicePixelRatio);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color(title));
        painter.drawEllipse(QRect(0, 0, size, size));
        QFont font = QApplication::font();
        font.setWeight(QFont::Bold);
        font.setPixelSize(qMax(10, size * 38 / 100));
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(QRect(0, 0, size, size), Qt::AlignCenter, initials(title));
        return result;
    }
} // namespace EntryAvatar

#endif // KEEGO_ENTRYAVATAR_H
