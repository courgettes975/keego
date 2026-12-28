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

#ifndef KEEGO_TAGICON_H
#define KEEGO_TAGICON_H

#include "gui/Icons.h"

#include <QColor>
#include <QIcon>
#include <QPainter>
#include <QPixmap>

// KEEGO: icon of a tag. The usual tag icon, or a disc in the tag's colour when one was chosen.
inline QIcon tagIcon(const QString& color)
{
    if (color.isEmpty() || !QColor::isValidColorName(color)) {
        return icons()->icon("tag");
    }
    constexpr int size = 16;
    constexpr int ratio = 2;
    QPixmap pixmap(size * ratio, size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor::fromString(color));
    painter.drawEllipse(QRectF(2, 2, size - 4, size - 4));
    painter.end();
    return QIcon(pixmap);
}

#endif // KEEGO_TAGICON_H
