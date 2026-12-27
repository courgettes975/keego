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

#ifndef KEEGO_HEALTHSUMMARY_H
#define KEEGO_HEALTHSUMMARY_H

#include <QCoreApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPen>
#include <QVBoxLayout>

// KEEGO: summary shown above the health check table with the KEEGO themes: a score ring and four counters.
// The numbers come from the same check as the table below, nothing is sent anywhere.
class HealthSummary : public QFrame
{
public:
    struct Data
    {
        int total = 0;  // entries with a password, not excluded from reports
        int good = 0;   // of them: a good password used only once
        int score = 0;  // share of them (percent) that have a good password used only once
        int weak = 0;   // password quality below "good"
        int reused = 0; // entries sharing a password with another entry
        int old = 0;    // not changed for more than a year
        int noTotp = 0; // without a one-time code
    };

    explicit HealthSummary(QWidget* parent = nullptr)
        : QFrame(parent)
    {
        setObjectName("healthSummary");
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(16, 14, 16, 14);
        row->setSpacing(14);

        m_ring = new Ring(this);
        row->addWidget(m_ring);

        auto* scoreBox = new QVBoxLayout();
        auto* scoreTitle = new QLabel(tr("Health score"), this);
        QFont bold = scoreTitle->font();
        bold.setWeight(QFont::DemiBold);
        scoreTitle->setFont(bold);
        m_scoreText = new QLabel(this);
        scoreBox->addStretch(1);
        scoreBox->addWidget(scoreTitle);
        scoreBox->addWidget(m_scoreText);
        scoreBox->addStretch(1);
        row->addLayout(scoreBox, 1);

        m_weak = addTile(row, tr("Weak passwords"));
        m_reused = addTile(row, tr("Reused passwords"));
        m_old = addTile(row, tr("Not changed for a year"));
        m_noTotp = addTile(row, tr("Without one-time code"));
    }

    void setData(const Data& data)
    {
        m_ring->setScore(data.total > 0 ? data.score : -1);
        m_scoreText->setText(data.total > 0
                                 ? tr("%1 of %2 passwords are strong and used once").arg(data.good).arg(data.total)
                                 : tr("No password to check"));
        setTile(m_weak, data.weak, true);
        setTile(m_reused, data.reused, true);
        setTile(m_old, data.old, true);
        setTile(m_noTotp, data.noTotp, false);
    }

private:
    static QString tr(const char* text)
    {
        return QCoreApplication::translate("HealthSummary", text);
    }

    struct Tile
    {
        QLabel* number = nullptr;
    };

    // the ring: green from 80, amber from 50, red below; grey when there is nothing to check
    class Ring : public QWidget
    {
    public:
        explicit Ring(QWidget* parent)
            : QWidget(parent)
        {
            setFixedSize(64, 64);
        }

        void setScore(int score)
        {
            m_score = score;
            update();
        }

    protected:
        void paintEvent(QPaintEvent*) override
        {
            QPainter painter(this);
            painter.setRenderHint(QPainter::Antialiasing, true);
            const QRectF area = QRectF(rect()).adjusted(5, 5, -5, -5);
            QPen pen(palette().color(QPalette::Mid), 6);
            painter.setPen(pen);
            painter.drawEllipse(area);
            if (m_score >= 0) {
                pen.setColor(m_score >= 80 ? QColor(0x07, 0x8A, 0x63)
                                           : (m_score >= 50 ? QColor(0xC9, 0x7A, 0x00) : QColor(0xE5, 0x4B, 0x3A)));
                pen.setCapStyle(Qt::RoundCap);
                painter.setPen(pen);
                painter.drawArc(area, 90 * 16, -m_score * 360 * 16 / 100);
            }
            QFont font = painter.font();
            font.setBold(true);
            font.setPointSizeF(font.pointSizeF() + 2);
            painter.setFont(font);
            painter.setPen(palette().color(QPalette::WindowText));
            painter.drawText(rect(), Qt::AlignCenter, m_score >= 0 ? QString::number(m_score) : QStringLiteral("-"));
        }

    private:
        int m_score = -1;
    };

    Tile addTile(QHBoxLayout* row, const QString& caption)
    {
        auto* tile = new QFrame(this);
        tile->setObjectName("healthTile");
        auto* box = new QVBoxLayout(tile);
        box->setContentsMargins(14, 8, 14, 8);
        box->setSpacing(0);
        Tile result;
        result.number = new QLabel(QStringLiteral("0"), tile);
        QFont big = result.number->font();
        big.setPointSizeF(big.pointSizeF() + 8);
        big.setBold(true);
        result.number->setFont(big);
        auto* label = new QLabel(caption, tile);
        label->setWordWrap(true);
        label->setProperty("muted", true);
        box->addWidget(result.number);
        box->addWidget(label);
        row->addWidget(tile);
        return result;
    }

    // a count above zero is a problem for the first three tiles: shown in red, otherwise in green
    static void setTile(const Tile& tile, int count, bool problem)
    {
        tile.number->setText(QString::number(count));
        tile.number->setStyleSheet(problem ? (count > 0 ? "color: #E54B3A;" : "color: #078A63;") : QString());
    }

    Ring* m_ring = nullptr;
    QLabel* m_scoreText = nullptr;
    Tile m_weak;
    Tile m_reused;
    Tile m_old;
    Tile m_noTotp;
};

#endif // KEEGO_HEALTHSUMMARY_H
