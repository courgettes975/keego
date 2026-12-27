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

#ifndef KEEGO_COUNTDOWNRING_H
#define KEEGO_COUNTDOWNRING_H

#include <QPainter>
#include <QPen>
#include <QWidget>

// KEEGO: a ring that empties as a one-time code runs out, with the seconds left in its middle
class CountdownRing : public QWidget
{
public:
    explicit CountdownRing(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(34, 34);
        setFocusPolicy(Qt::NoFocus);
    }

    void setValue(uint secondsLeft, uint step)
    {
        m_left = secondsLeft;
        m_step = step ? step : 30;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRectF area = QRectF(rect()).adjusted(4, 4, -4, -4);
        QPen pen(palette().color(QPalette::Mid), 3);
        painter.setPen(pen);
        painter.drawEllipse(area);

        // red in the last seconds
        pen.setColor(m_left <= 5 ? QColor(0xE5, 0x4B, 0x3A) : palette().color(QPalette::Highlight));
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        painter.drawArc(area, 90 * 16, static_cast<int>(-360.0 * 16.0 * m_left / m_step));

        QFont font = painter.font();
        font.setBold(true);
        font.setPointSizeF(qMax(6.5, font.pointSizeF() - 2.0));
        painter.setFont(font);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect(), Qt::AlignCenter, QString::number(m_left));
    }

private:
    uint m_left = 0;
    uint m_step = 30;
};

#endif // KEEGO_COUNTDOWNRING_H
