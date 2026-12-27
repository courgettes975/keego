/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 */

#include "MainWindow.h"

#include "Biometrics.h"
#include "FilePicker.h"
#include "ExtraScreens.h"
#include "OtpQr.h"
#include "QrScanner.h"
#include "SecureClipboard.h"
#include "SharedStore.h"
#include "SiteIcons.h"
#include "WatchSync.h"
#include "core/Database.h"
#include "core/Base32.h"
#include "core/Entry.h"
#include "core/Group.h"
#include "core/Totp.h"
#include "crypto/Random.h"
#include "keys/CompositeKey.h"
#include "keys/FileKey.h"
#include "keys/PasswordKey.h"
#include "keys/fido2/Fido2Keyring.h"

#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QAbstractButton>
#include <QPaintEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <cmath>
#include <functional>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QInputDialog>
#include <QComboBox>
#include <QMessageBox>
#include <QClipboard>
#include <QInputDialog>
#include <QSettings>
#include <QStyleHints>
#include <QDir>
#include <QDateTime>
#include <QFrame>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScroller>
#include <QStyledItemDelegate>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QIODevice>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSizePolicy>
#include <QStandardPaths>
#include <QStackedWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace
{
    constexpr int IdleLockMs = 5 * 60 * 1000; // lock after 5 minutes without touch
    constexpr int ClipboardClearMs = 30 * 1000; // copied secrets leave the clipboard after 30 seconds
    constexpr int ControlHeight = 52; // comfortable touch target

    // user preferences kept on this device only
    QSettings& prefs()
    {
        static QSettings settings(QStringLiteral("KEEGO"), QStringLiteral("KEEGO-iOS"));
        return settings;
    }
    int prefLockSeconds() { return prefs().value(QStringLiteral("lockSeconds"), IdleLockMs / 1000).toInt(); }
    int prefClipboardSeconds() { return prefs().value(QStringLiteral("clipboardSeconds"), ClipboardClearMs / 1000).toInt(); }
    int prefAppearance() { return prefs().value(QStringLiteral("appearance"), 0).toInt(); } // 0 system, 1 light, 2 dark

    QPushButton* bigButton(const QString& text, QWidget* parent)
    {
        auto* button = new QPushButton(text, parent);
        button->setMinimumHeight(ControlHeight);
        return button;
    }

    QString tr(const char* text)
    {
        return QCoreApplication::translate("MainWindow", text);
    }
} // namespace

namespace {

// iOS only gives access to a file chosen in the Files picker (OneDrive, iCloud...) while the picker is open and
// the file is available on the device. We copy it at once into the app's private temporary folder.
const QString kImportPrefix = QStringLiteral("keego-import-");

QString importPickedFile(const QString& source, QString* error)
{
    if (!QFileInfo::exists(source)) {
        *error = QObject::tr("The selected file is not available on this device. In the OneDrive app, make it "
                             "available offline, then choose it again.");
        return {};
    }
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(
        kImportPrefix + QUuid::createUuid().toString(QUuid::Id128));
    if (!QDir().mkpath(dir)) {
        *error = QObject::tr("Cannot create a private folder for the file.");
        return {};
    }
    const QString target = QDir(dir).filePath(QFileInfo(source).fileName());

    // read and write by hand (instead of QFile::copy) so that the real reason of a failure can be shown
    QFile in(source);
    if (!in.open(QIODevice::ReadOnly)) {
        QDir(dir).removeRecursively();
        *error = QObject::tr("Cannot read the selected file (%1). If it is stored in OneDrive, make it available "
                             "offline, then choose it again.")
                     .arg(in.errorString());
        return {};
    }
    QFile out(target);
    if (!out.open(QIODevice::WriteOnly)) {
        QDir(dir).removeRecursively();
        *error = QObject::tr("Cannot write the private copy (%1).").arg(out.errorString());
        return {};
    }
    while (!in.atEnd()) {
        const QByteArray chunk = in.read(1 << 20);
        if (chunk.isEmpty() && !in.atEnd()) {
            out.close();
            QDir(dir).removeRecursively();
            *error = QObject::tr("Reading the selected file stopped early (%1).").arg(in.errorString());
            return {};
        }
        if (out.write(chunk) != chunk.size()) {
            out.close();
            QDir(dir).removeRecursively();
            *error = QObject::tr("Cannot write the private copy (%1).").arg(out.errorString());
            return {};
        }
    }
    out.close();
    return target;
}

void removeImportedFile(const QString& path)
{
    if (path.isEmpty() || !QFileInfo(path).dir().dirName().startsWith(kImportPrefix)) {
        return; // not one of our copies: never delete a file that we did not create
    }
    QDir(QFileInfo(path).absolutePath()).removeRecursively();
}

// the copy made by the iOS picker sits in the app's temporary folder: delete it once we hold our own copy
void removeInboxCopy(const QString& path)
{
    const QString temp = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).absolutePath();
    if (QFileInfo(path).absoluteFilePath().startsWith(temp + QLatin1Char('/'))) {
        QFile::remove(path);
    }
}

// error texts must not carry long file paths: they would widen the screen
QString withoutPaths(QString text)
{
    static const QRegularExpression path(QStringLiteral("(?:/[^/\\s]+)+/([^/\\s]+)"));
    return text.replace(path, QStringLiteral("\\1"));
}

} // namespace

namespace
{

// ---------------------------------------------------------------------------------------------------------------
// iOS look: grouped lists, cards, navigation bar, light and dark appearance (colors come from the palette)
// ---------------------------------------------------------------------------------------------------------------

enum ItemRole
{
    RoleUuid = Qt::UserRole,
    RoleKind,
    RoleSubtitle,
    RoleCount,
    RoleCode,
    RoleRemaining,
    RoleStep,
    RoleHost
};
enum ItemKind
{
    KindGroup = 0,
    KindEntry = 1
};

const QColor Accent(0x0A, 0x84, 0xFF);
const QColor SecondaryText(0x8E, 0x8E, 0x93);
const int NavSideWidth = 120;

const char* const StyleSheet = R"(
QPushButton#primary { background-color: #0A84FF; color: white; border: none; border-radius: 12px;
                      font-weight: 600; min-height: 52px; }
QPushButton#primary:pressed { background-color: #0060D0; }
QPushButton#primary:disabled { background-color: rgba(10, 132, 255, 110); }
QPushButton#navButton { background: transparent; color: #0A84FF; border: none; padding: 10px 6px; }
QPushButton#navButton:pressed { color: #0060D0; }
QPushButton#navButton:disabled { color: transparent; }
QPushButton#reveal { background: transparent; color: #0A84FF; border: none; padding: 8px 4px; }
QPushButton#secondary { background-color: rgba(10, 132, 255, 38); color: #0A84FF; border: none; border-radius: 12px;
                        font-weight: 600; min-height: 52px; }
QPushButton#secondary:pressed { background-color: rgba(10, 132, 255, 80); }
QPushButton#danger { background-color: rgba(255, 69, 58, 38); color: #FF453A; border: none; border-radius: 12px;
                     font-weight: 600; min-height: 52px; }
QPushButton#danger:pressed { background-color: rgba(255, 69, 58, 80); }
QPushButton#biometric { background-color: rgba(48, 209, 88, 38); color: #30B050; border: none; border-radius: 12px;
                        font-weight: 600; min-height: 52px; }
QPushButton#biometric:pressed { background-color: rgba(48, 209, 88, 80); }
QPushButton#banner { background-color: rgba(255, 159, 10, 40); color: #FF9F0A; border: none; border-radius: 10px;
                     font-weight: 600; padding: 10px; }
QPushButton#fab { background-color: #0A84FF; color: white; border: none; border-radius: 29px; font-size: 32px; }
QPushButton#fab:pressed { background-color: #0060D0; }
QComboBox { background-color: rgba(118, 118, 128, 40); border: none; border-radius: 8px; padding: 6px 10px; }
QWidget#tabBar { background-color: palette(window); border-top: 1px solid rgba(120, 120, 128, 76); }
QToolButton#tab { border: none; background: transparent; color: #8E8E93; font-size: 11px; padding: 4px 0; }
QSlider::groove:horizontal { height: 4px; background: rgba(120, 120, 128, 76); border-radius: 2px; }
QSlider::sub-page:horizontal { background: #0A84FF; border-radius: 2px; }
QSlider::handle:horizontal { background: #0A84FF; border: 3px solid white; width: 22px; height: 22px;
                             margin: -11px 0; border-radius: 14px; }
QLabel#navTitle { font-weight: 600; }
QLabel#caption { color: #8E8E93; }
QLabel#detailTitle { font-size: 22px; font-weight: 700; }
QLabel#toast { background-color: rgba(40, 40, 42, 235); color: white; border-radius: 18px; padding: 10px 20px; }
QFrame#card { background-color: palette(base); border-radius: 12px; }
QFrame#row { background: transparent; border: none; }
QFrame#separator { background-color: rgba(120, 120, 128, 76); border: none; }
QLineEdit#search { background-color: rgba(118, 118, 128, 46); border: none; border-radius: 10px;
                   padding: 0 12px; min-height: 40px; }
QLineEdit#field { background: transparent; border: none; padding: 0; }
QListWidget { background-color: palette(base); border: none; border-radius: 12px; outline: 0; }
QScrollArea { background: transparent; border: none; }
)";

// a stable color per title (the same entry always gets the same color)
QColor colorForText(const QString& text)
{
    uint h = 7;
    for (const QChar c : text.toLower()) {
        h = h * 31 + c.unicode();
    }
    return QColor::fromHsl(int(h % 360), 150, 118);
}

// rounded-square icon: blue folder for a group, colored initial for an entry
void paintIcon(QPainter* p, const QRectF& r, bool isGroup, const QString& title, const QPixmap& site = QPixmap())
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (!isGroup && !site.isNull()) {
        // website logo on a white tile
        const qreal radius = r.width() * 0.22;
        p->setPen(QPen(QColor(120, 120, 128, 60), 1));
        p->setBrush(Qt::white);
        p->drawRoundedRect(r, radius, radius);
        QPainterPath clip;
        clip.addRoundedRect(r, radius, radius);
        p->setClipPath(clip);
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF inner = r.adjusted(r.width() * 0.14, r.height() * 0.14, -r.width() * 0.14, -r.height() * 0.14);
        const QSizeF fitted = site.size().scaled(inner.size().toSize(), Qt::KeepAspectRatio);
        p->drawPixmap(QRectF(inner.center().x() - fitted.width() / 2, inner.center().y() - fitted.height() / 2,
                             fitted.width(), fitted.height()),
                      site, QRectF(site.rect()));
        p->restore();
        return;
    }
    p->setPen(Qt::NoPen);
    p->setBrush(isGroup ? Accent : colorForText(title));
    const qreal radius = r.width() * 0.22;
    p->drawRoundedRect(r, radius, radius);
    p->setBrush(Qt::white);
    if (isGroup) {
        const qreal w = r.width();
        p->drawRoundedRect(QRectF(r.left() + w * 0.22, r.top() + w * 0.22, w * 0.26, w * 0.14), w * 0.04, w * 0.04);
        p->drawRoundedRect(QRectF(r.left() + w * 0.22, r.top() + w * 0.30, w * 0.56, w * 0.42), w * 0.07, w * 0.07);
    } else {
        QFont font = p->font();
        font.setBold(true);
        font.setPixelSize(int(r.width() * 0.46));
        p->setFont(font);
        p->setPen(Qt::white);
        const QString initial = title.trimmed().left(1).toUpper();
        p->drawText(r, Qt::AlignCenter, initial.isEmpty() ? QStringLiteral("?") : initial);
    }
    p->restore();
}

QPixmap iconPixmap(bool isGroup, const QString& title, int size, const QPixmap& site = QPixmap())
{
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap pixmap(int(size * dpr), int(size * dpr));
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    paintIcon(&painter, QRectF(0, 0, size, size), isGroup, title, site);
    return pixmap;
}

// the application icon with rounded corners
QPixmap roundedAppIcon(int size)
{
    const qreal dpr = qApp->devicePixelRatio();
    QPixmap out(int(size * dpr), int(size * dpr));
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath path;
    path.addRoundedRect(QRectF(0, 0, size, size), size * 0.22, size * 0.22);
    painter.setClipPath(path);
    painter.drawPixmap(QRectF(0, 0, size, size), QPixmap(QStringLiteral(":/keego-icon.png")), QRectF());
    return out;
}

// one row of the entry list: icon, title, subtitle; groups also show a count and a chevron
class EntryDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        return QSize(0, 68);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect r = option.rect;
        const bool group = index.data(RoleKind).toInt() == KindGroup;
        const QString title = index.data(Qt::DisplayRole).toString();
        const QString subtitle = index.data(RoleSubtitle).toString();

        paintIcon(p, QRectF(r.left() + 16, r.top() + (r.height() - 42) / 2.0, 42, 42), group, title,
                  group ? QPixmap() : SiteIcons::instance()->icon(index.data(RoleHost).toString()));

        const int textLeft = r.left() + 16 + 42 + 14;
        int textRight = r.right() - 16;
        if (group) {
            textRight -= 54;
            const int cy = r.center().y();
            p->setPen(QPen(SecondaryText, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawLine(r.right() - 24, cy - 7, r.right() - 17, cy);
            p->drawLine(r.right() - 17, cy, r.right() - 24, cy + 7);
            p->setFont(option.font);
            p->drawText(QRect(r.right() - 80, r.top(), 48, r.height()), Qt::AlignVCenter | Qt::AlignRight,
                        QString::number(index.data(RoleCount).toInt()));
        }

        QFont titleFont = option.font;
        titleFont.setBold(true);
        QFont subFont = option.font;
        subFont.setPointSizeF(option.font.pointSizeF() * 0.88);
        const QFontMetrics titleMetrics(titleFont);
        const QFontMetrics subMetrics(subFont);
        const int width = qMax(0, textRight - textLeft);
        const int blockHeight = titleMetrics.height() + (subtitle.isEmpty() ? 0 : subMetrics.height() + 2);
        int y = r.top() + (r.height() - blockHeight) / 2;

        p->setFont(titleFont);
        p->setPen(option.palette.color(QPalette::Text));
        p->drawText(QRect(textLeft, y, width, titleMetrics.height()), Qt::AlignVCenter,
                    titleMetrics.elidedText(title, Qt::ElideRight, width));
        if (!subtitle.isEmpty()) {
            y += titleMetrics.height() + 2;
            p->setFont(subFont);
            p->setPen(SecondaryText);
            p->drawText(QRect(textLeft, y, width, subMetrics.height()), Qt::AlignVCenter,
                        subMetrics.elidedText(subtitle, Qt::ElideRight, width));
        }

        // separator, indented like the system lists
        p->setPen(QColor(120, 120, 128, 70));
        p->drawLine(textLeft, r.bottom(), r.right(), r.bottom());
        p->restore();
    }
};

// a field of a card: small caption, value below, optional widgets on the right; a tap triggers onTap
class FieldRow : public QFrame
{
public:
    FieldRow(const QString& caption, const QString& value, QWidget* parent)
        : QFrame(parent)
    {
        setObjectName(QStringLiteral("row"));
        m_layout = new QHBoxLayout(this);
        m_layout->setContentsMargins(16, 10, 16, 10);
        m_column = new QVBoxLayout();
        m_column->setSpacing(2);
        auto* captionLabel = new QLabel(caption, this);
        captionLabel->setObjectName(QStringLiteral("caption"));
        captionLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // a long caption never widens the page
        m_value = new QLabel(value, this);
        m_value->setWordWrap(true);
        m_value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        m_column->addWidget(captionLabel);
        m_column->addWidget(m_value);
        m_layout->addLayout(m_column, 1);
    }

    QLabel* valueLabel() const { return m_value; }
    QVBoxLayout* column() const { return m_column; }
    void addTrailing(QWidget* widget) { m_layout->addWidget(widget); }

    std::function<void()> onTap;

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (onTap && rect().contains(event->pos())) {
            onTap();
        }
        QFrame::mouseReleaseEvent(event);
    }

private:
    QHBoxLayout* m_layout = nullptr;
    QVBoxLayout* m_column = nullptr;
    QLabel* m_value = nullptr;
};

// rows in a rounded card, with thin separators between them
QFrame* makeCard(const QList<QWidget*>& rows, QWidget* parent)
{
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    for (int i = 0; i < rows.size(); ++i) {
        if (i > 0) {
            auto* wrapper = new QWidget(card);
            wrapper->setFixedHeight(1);
            auto* wrapperLayout = new QHBoxLayout(wrapper);
            wrapperLayout->setContentsMargins(16, 0, 0, 0);
            auto* line = new QFrame(wrapper);
            line->setObjectName(QStringLiteral("separator"));
            line->setFixedHeight(1);
            wrapperLayout->addWidget(line);
            layout->addWidget(wrapper);
        }
        rows[i]->setParent(card);
        layout->addWidget(rows[i]);
    }
    return card;
}

// navigation bar: back button on the left, title in the middle, optional button on the right
QWidget* buildNavBar(QWidget* parent, QPushButton** back, QLabel** title, QPushButton** right, const QString& rightText)
{
    auto* bar = new QWidget(parent);
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(10, 6, 10, 6);
    *back = new QPushButton(bar);
    (*back)->setObjectName(QStringLiteral("navButton"));
    (*back)->setFixedWidth(NavSideWidth);
    (*back)->setStyleSheet(QStringLiteral("text-align: left;"));
    layout->addWidget(*back);
    *title = new QLabel(bar);
    (*title)->setObjectName(QStringLiteral("navTitle"));
    (*title)->setAlignment(Qt::AlignCenter);
    (*title)->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(*title, 1);
    if (right) {
        *right = new QPushButton(rightText, bar);
        (*right)->setObjectName(QStringLiteral("navButton"));
        (*right)->setFixedWidth(NavSideWidth);
        (*right)->setStyleSheet(QStringLiteral("text-align: right;"));
        layout->addWidget(*right);
    } else {
        auto* spacer = new QWidget(bar);
        spacer->setFixedWidth(NavSideWidth);
        layout->addWidget(spacer);
    }
    return bar;
}

// iOS-like switch (green when on)
class ToggleSwitch : public QAbstractButton
{
public:
    explicit ToggleSwitch(QWidget* parent = nullptr)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setFixedSize(51, 31);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(0, 0, width(), height());
        const int alpha = isEnabled() ? 255 : 110;
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? QColor(0x30, 0xD1, 0x58, alpha) : QColor(120, 120, 128, qMin(90, alpha)));
        p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        const qreal d = r.height() - 4;
        p.setBrush(QColor(255, 255, 255, alpha));
        p.drawEllipse(QRectF(isChecked() ? r.width() - d - 2 : 2, 2, d, d));
    }
};

// a row of a card: label on the left, switch on the right
QFrame* toggleRow(const QString& text, bool checked, ToggleSwitch** out, QWidget* parent)
{
    auto* row = new QFrame(parent);
    row->setObjectName(QStringLiteral("row"));
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(16, 10, 16, 10);
    auto* label = new QLabel(text, row);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(label, 1);
    *out = new ToggleSwitch(row);
    (*out)->setChecked(checked);
    layout->addWidget(*out);
    return row;
}

// tab bar icons, drawn in code (no image files): padlock, clock, dice, sliders
QPixmap tabPixmap(int kind, const QColor& color)
{
    const qreal dpr = qApp->devicePixelRatio();
    const int size = 28;
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    switch (kind) {
    case 0:
        p.drawRoundedRect(QRectF(5, 12, 18, 12), 3, 3);
        p.drawArc(QRectF(8.5, 3.5, 11, 14), 0, 180 * 16);
        p.drawLine(QPointF(8.5, 10.5), QPointF(8.5, 12));
        p.drawLine(QPointF(19.5, 10.5), QPointF(19.5, 12));
        p.setBrush(color);
        p.drawEllipse(QPointF(14, 18), 1.8, 1.8);
        break;
    case 1:
        p.drawEllipse(QPointF(14, 14), 10, 10);
        p.drawLine(QPointF(14, 14), QPointF(14, 8));
        p.drawLine(QPointF(14, 14), QPointF(18, 16.5));
        break;
    case 2:
        p.drawRoundedRect(QRectF(4, 4, 20, 20), 5, 5);
        p.setBrush(color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(10, 10), 1.9, 1.9);
        p.drawEllipse(QPointF(14, 14), 1.9, 1.9);
        p.drawEllipse(QPointF(18, 18), 1.9, 1.9);
        break;
    default:
        p.drawLine(QPointF(5, 9), QPointF(23, 9));
        p.drawLine(QPointF(5, 19), QPointF(23, 19));
        p.setBrush(color);
        p.drawEllipse(QPointF(10, 9), 3, 3);
        p.drawEllipse(QPointF(18, 19), 3, 3);
        break;
    }
    return pm;
}

QString formatCode(const QString& code);

// one row of the codes list: icon, title, big code, countdown ring
class CodeDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return QSize(0, 92); }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect r = option.rect;
        const QString title = index.data(Qt::DisplayRole).toString();
        const QString subtitle = index.data(RoleSubtitle).toString();
        const QString code = formatCode(index.data(RoleCode).toString());
        const int remaining = index.data(RoleRemaining).toInt();
        const int step = qMax(1, index.data(RoleStep).toInt());

        paintIcon(p, QRectF(r.left() + 16, r.top() + (r.height() - 42) / 2.0, 42, 42), false, title,
                  SiteIcons::instance()->icon(index.data(RoleHost).toString()));

        const int ring = 40;
        const int textLeft = r.left() + 16 + 42 + 14;
        const int textRight = r.right() - 16 - ring - 12;
        const int width = qMax(0, textRight - textLeft);

        QFont titleFont = option.font;
        titleFont.setBold(true);
        QFont codeFont = option.font;
        codeFont.setPointSizeF(option.font.pointSizeF() * 1.6);
        codeFont.setBold(true);
        QFont subFont = option.font;
        subFont.setPointSizeF(option.font.pointSizeF() * 0.88);
        const QFontMetrics tm(titleFont), cm(codeFont), sm(subFont);
        const int block = tm.height() + cm.height() + (subtitle.isEmpty() ? 0 : sm.height());
        int y = r.top() + (r.height() - block) / 2;

        p->setFont(titleFont);
        p->setPen(option.palette.color(QPalette::Text));
        p->drawText(QRect(textLeft, y, width, tm.height()), Qt::AlignVCenter, tm.elidedText(title, Qt::ElideRight, width));
        y += tm.height();
        p->setFont(codeFont);
        p->setPen(Accent);
        p->drawText(QRect(textLeft, y, width, cm.height()), Qt::AlignVCenter, code);
        y += cm.height();
        if (!subtitle.isEmpty()) {
            p->setFont(subFont);
            p->setPen(SecondaryText);
            p->drawText(QRect(textLeft, y, width, sm.height()), Qt::AlignVCenter,
                        sm.elidedText(subtitle, Qt::ElideRight, width));
        }

        // countdown ring: green, then orange, then red for the last seconds
        const QColor color = remaining > 10 ? QColor(0x30, 0xD1, 0x58) : (remaining > 5 ? QColor(0xFF, 0x9F, 0x0A) : QColor(0xFF, 0x45, 0x3A));
        const QRectF ringRect(r.right() - 16 - ring + 3, r.top() + (r.height() - ring) / 2.0 + 3, ring - 6, ring - 6);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(120, 120, 128, 70), 3.5));
        p->drawEllipse(ringRect);
        p->setPen(QPen(color, 3.5, Qt::SolidLine, Qt::RoundCap));
        p->drawArc(ringRect, 90 * 16, -int(16.0 * 360.0 * remaining / step));
        p->setFont(option.font);
        p->setPen(option.palette.color(QPalette::Text));
        p->drawText(ringRect, Qt::AlignCenter, QString::number(remaining));

        p->setPen(QColor(120, 120, 128, 70));
        p->drawLine(textLeft, r.bottom(), r.right(), r.bottom());
        p->restore();
    }
};

// password generator (uniform random picks from the platform random generator, one character of each class at least)
struct GenOptions
{
    int length = 20;
    bool upper = true;
    bool lower = true;
    bool digits = true;
    bool symbols = true;
    bool noAmbiguous = false;
};

QString generatePasswordFrom(const GenOptions& o, int* alphabetSize)
{
    static const QString kUpper = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    static const QString kLower = QStringLiteral("abcdefghijklmnopqrstuvwxyz");
    static const QString kDigits = QStringLiteral("0123456789");
    static const QString kSymbols = QStringLiteral("!@#$%^&*()-_=+[]{};:,.?/");
    static const QString kAmbiguous = QStringLiteral("Il1O0o");

    QStringList classes;
    auto add = [&](bool on, const QString& chars) {
        if (!on) {
            return;
        }
        QString kept;
        for (const QChar c : chars) {
            if (!(o.noAmbiguous && kAmbiguous.contains(c))) {
                kept += c;
            }
        }
        if (!kept.isEmpty()) {
            classes << kept;
        }
    };
    add(o.upper, kUpper);
    add(o.lower, kLower);
    add(o.digits, kDigits);
    add(o.symbols, kSymbols);
    if (classes.isEmpty()) {
        add(true, kLower);
    }
    QString all;
    for (const QString& c : classes) {
        all += c;
    }
    if (alphabetSize) {
        *alphabetSize = all.size();
    }
    auto pick = [](const QString& s) { return s.at(int(randomGen()->randomUInt(quint32(s.size())))); };

    QList<QChar> chars;
    for (const QString& c : classes) {
        chars << pick(c);
    }
    while (chars.size() < o.length) {
        chars << pick(all);
    }
    for (int i = chars.size() - 1; i > 0; --i) { // Fisher-Yates shuffle
        std::swap(chars[i], chars[int(randomGen()->randomUInt(quint32(i + 1)))]);
    }
    QString out;
    for (const QChar c : chars) {
        out += c;
    }
    return out;
}

// digits in blue, symbols in orange, letters in the normal text color
QString coloredPassword(const QString& password)
{
    QString html;
    for (const QChar c : password) {
        const QString escaped = QString(c).toHtmlEscaped();
        if (c.isDigit()) {
            html += QStringLiteral("<span style=\"color:#0A84FF\">%1</span>").arg(escaped);
        } else if (!c.isLetter()) {
            html += QStringLiteral("<span style=\"color:#FF9F0A\">%1</span>").arg(escaped);
        } else {
            html += escaped;
        }
    }
    return html;
}

QString elided(const QString& text, const QWidget* widget, int width)
{
    return QFontMetrics(widget->font()).elidedText(text, Qt::ElideRight, width);
}

// "123456" is easier to read as "123 456"
QString formatCode(const QString& code)
{
    if (code.size() == 6) {
        return code.left(3) + QLatin1Char(' ') + code.mid(3);
    }
    if (code.size() == 8) {
        return code.left(4) + QLatin1Char(' ') + code.mid(4);
    }
    return code;
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QWidget(parent)
{
    // link to the Apple Watch: when the watch state changes, refresh the Settings text and send the codes again
    {
        QPointer<MainWindow> self(this);
        WatchSync::start([self]() {
            if (self) {
                self->updateWatchUi();
                self->publishForWatch();
            }
        });
    }
    // remove copies of chosen files left over by a previous run (for example after the app was killed)
    const QDir tempDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation));
    const auto leftovers = tempDir.entryList({kImportPrefix + QLatin1Char('*')}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& name : leftovers) {
        QDir(tempDir.filePath(name)).removeRecursively();
    }

    setStyleSheet(QString::fromUtf8(StyleSheet));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_pages = new QStackedWidget(this);
    m_pages->addWidget(buildUnlockPage());
    m_pages->addWidget(buildBrowsePage());
    m_pages->addWidget(buildDetailPage());
    m_pages->addWidget(buildCodesPage());
    m_pages->addWidget(buildGeneratorPage());
    m_pages->addWidget(buildSettingsPage());
    m_pages->addWidget(buildEditorPage());
    layout->addWidget(m_pages, 1);

    // tab bar (Vault, Codes, Generator, Settings), shown on the main pages only
    m_tabBar = new QWidget(this);
    m_tabBar->setObjectName(QStringLiteral("tabBar"));
    auto* tabLayout = new QHBoxLayout(m_tabBar);
    tabLayout->setContentsMargins(8, 4, 8, 4);
    tabLayout->setSpacing(0);
    const QStringList tabNames = {tr("Vault"), tr("Codes"), tr("Generator"), tr("Settings")};
    const QList<QColor> tabColors = {QColor(0x0A, 0x84, 0xFF), QColor(0xFF, 0x9F, 0x0A), QColor(0x30, 0xD1, 0x58),
                                     QColor(0xBF, 0x5A, 0xF2)};
    for (int i = 0; i < 4; ++i) {
        auto* button = new QToolButton(m_tabBar);
        button->setObjectName(QStringLiteral("tab"));
        button->setText(tabNames[i]);
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setIconSize(QSize(28, 28));
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        button->setIcon(QIcon(tabPixmap(i, SecondaryText)));
        button->setStyleSheet(QStringLiteral("QToolButton:checked { color: %1; }").arg(tabColors[i].name()));
        const QColor color = tabColors[i];
        connect(button, &QToolButton::toggled, this, [button, i, color](bool on) {
            button->setIcon(QIcon(tabPixmap(i, on ? color : SecondaryText)));
        });
        connect(button, &QToolButton::clicked, this, [this, i] { selectTab(i); });
        tabLayout->addWidget(button);
        m_tabButtons << button;
    }
    m_tabBar->hide();
    layout->addWidget(m_tabBar);
    connect(m_pages, &QStackedWidget::currentChanged, this, &MainWindow::onPageChanged);

    // "+" button over the vault list
    m_addButton = new QPushButton(QStringLiteral("+"), this);
    m_addButton->setObjectName(QStringLiteral("fab"));
    m_addButton->setFixedSize(58, 58);
    m_addButton->hide();
    connect(m_addButton, &QPushButton::clicked, this, [this] { openEditor(QUuid()); });
    connect(SiteIcons::instance(), &SiteIcons::iconReady, this, [this] {
        m_list->viewport()->update();
        m_codesList->viewport()->update();
    });
    if (SharedStore::available()) {
        Biometrics::setAccessGroup(SharedStore::groupId());
    }
    restorePending();

    m_toast = new QLabel(this);
    m_toast->setObjectName(QStringLiteral("toast"));
    m_toast->hide();
    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(1800);
    connect(&m_toastTimer, &QTimer::timeout, m_toast, &QWidget::hide);

    m_totpTimer.setInterval(1000);
    connect(&m_totpTimer, &QTimer::timeout, this, &MainWindow::updateTotp);

    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(IdleLockMs);
    connect(&m_idleTimer, &QTimer::timeout, this, &MainWindow::lock);

    m_clipboardTimer.setSingleShot(true);
    m_clipboardTimer.setInterval(ClipboardClearMs);
    connect(&m_clipboardTimer, &QTimer::timeout, this, &MainWindow::clearClipboardIfUnchanged);

    connect(qApp, &QGuiApplication::applicationStateChanged, this, &MainWindow::onApplicationStateChanged);
    qApp->installEventFilter(this);
    applyPreferences();
}

MainWindow::~MainWindow()
{
    lock();
}

QWidget* MainWindow::buildUnlockPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 24, 20, 20);
    layout->setSpacing(16);
    layout->addStretch(1);

    auto* icon = new QLabel(page);
    icon->setPixmap(roundedAppIcon(96));
    icon->setAlignment(Qt::AlignCenter);
    layout->addWidget(icon);

    auto* title = new QLabel(tr("KEEGO"), page);
    title->setStyleSheet(QStringLiteral("font-size: 28px; font-weight: 700;"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto* subtitle = new QLabel(tr("Read-only access to your KeePass database, kept in OneDrive or Files."), page);
    subtitle->setObjectName(QStringLiteral("caption"));
    subtitle->setWordWrap(true);
    subtitle->setAlignment(Qt::AlignCenter);
    subtitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(subtitle);
    layout->addSpacing(8);

    // card: database, password, key file
    auto* databaseRow = new FieldRow(tr("Database"), tr("Tap to choose a database"), page);
    databaseRow->onTap = [this] { chooseDatabase(); };
    m_fileLabel = databaseRow->valueLabel();

    auto* passwordRow = new FieldRow(tr("Password (or recovery password)"), QString(), page);
    passwordRow->valueLabel()->hide();
    m_password = new QLineEdit(passwordRow);
    m_password->setObjectName(QStringLiteral("field"));
    m_password->setPlaceholderText(tr("Enter the password"));
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setMinimumHeight(30);
    m_password->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    connect(m_password, &QLineEdit::returnPressed, this, &MainWindow::unlock);
    passwordRow->column()->addWidget(m_password);
    auto* reveal = new QPushButton(tr("Show"), passwordRow);
    reveal->setObjectName(QStringLiteral("reveal"));
    reveal->setCheckable(true);
    const QString showText = tr("Show");
    const QString hideText = tr("Hide");
    connect(reveal, &QPushButton::toggled, this, [this, reveal, showText, hideText](bool on) {
        m_password->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        reveal->setText(on ? hideText : showText);
    });
    passwordRow->addTrailing(reveal);

    auto* keyFileRow = new FieldRow(tr("Key file (optional)"), tr("None"), page);
    keyFileRow->onTap = [this] { chooseKeyFile(); };
    m_keyFileLabel = keyFileRow->valueLabel();

    layout->addWidget(makeCard({databaseRow, passwordRow, keyFileRow}, page));

    m_unlockButton = new QPushButton(tr("Unlock"), page);
    m_unlockButton->setObjectName(QStringLiteral("primary"));
    connect(m_unlockButton, &QPushButton::clicked, this, &MainWindow::unlock);
    layout->addWidget(m_unlockButton);

    m_faceIdButton = new QPushButton(page);
    m_faceIdButton->setObjectName(QStringLiteral("biometric"));
    m_faceIdButton->hide();
    connect(m_faceIdButton, &QPushButton::clicked, this, &MainWindow::unlockWithBiometrics);
    layout->addWidget(m_faceIdButton);

    m_status = new QLabel(page);
    m_status->setWordWrap(true);
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_status);
    layout->addStretch(2);
    return page;
}

QWidget* MainWindow::buildBrowsePage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    QPushButton* lockButton = nullptr;
    layout->addWidget(buildNavBar(page, &m_backButton, &m_browseTitle, &lockButton, tr("Lock")));
    connect(m_backButton, &QPushButton::clicked, this, &MainWindow::goBack);
    connect(lockButton, &QPushButton::clicked, this, &MainWindow::lock);

    m_banner = new QPushButton(tr("Not sent yet \u00b7 tap to send to your cloud"), page);
    m_banner->setObjectName(QStringLiteral("banner"));
    m_banner->hide();
    connect(m_banner, &QPushButton::clicked, this, &MainWindow::sendToCloud);
    auto* bannerBox = new QHBoxLayout();
    bannerBox->setContentsMargins(16, 0, 16, 6);
    bannerBox->addWidget(m_banner);
    layout->addLayout(bannerBox);

    auto* body = new QWidget(page);
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(16, 4, 16, 16);
    bodyLayout->setSpacing(12);

    m_search = new QLineEdit(body);
    m_search->setObjectName(QStringLiteral("search"));
    m_search->setPlaceholderText(tr("Search"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, &MainWindow::refreshList);
    bodyLayout->addWidget(m_search);

    m_list = new QListWidget(body);
    m_list->setItemDelegate(new EntryDelegate(m_list));
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // touch scrolling, no desktop scroll bar
    m_list->setUniformItemSizes(true);
    QScroller::grabGesture(m_list->viewport(), QScroller::LeftMouseButtonGesture);
    connect(m_list, &QListWidget::itemClicked, this, &MainWindow::openItem);
    bodyLayout->addWidget(m_list, 1);

    layout->addWidget(body, 1);
    return page;
}

QWidget* MainWindow::buildDetailPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    QLabel* title = nullptr;
    layout->addWidget(buildNavBar(page, &m_detailBack, &title, &m_detailEdit, tr("Edit")));
    connect(m_detailEdit, &QPushButton::clicked, this, [this] { openEditor(m_currentEntry); });
    m_detailBack->setText(QStringLiteral("‹ ") + tr("Back"));
    connect(m_detailBack, &QPushButton::clicked, this, [this] {
        clearDetail();
        m_pages->setCurrentIndex(1);
    });

    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // touch scrolling, no desktop scroll bar
    m_detailContent = new QWidget();
    m_detailLayout = new QVBoxLayout(m_detailContent);
    m_detailLayout->setContentsMargins(16, 8, 16, 28);
    m_detailLayout->setSpacing(16);
    scroll->setWidget(m_detailContent);
    QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);
    layout->addWidget(scroll, 1);
    return page;
}

QWidget* MainWindow::buildCodesPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    QPushButton* back = nullptr;
    QLabel* title = nullptr;
    QPushButton* scan = nullptr;
    layout->addWidget(buildNavBar(page, &back, &title, &scan, tr("Scan")));
    back->setEnabled(false);
    title->setText(tr("One-time codes"));
    connect(scan, &QPushButton::clicked, this, [this] { scanOtp(true); });

    auto* body = new QWidget(page);
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(16, 4, 16, 16);
    m_codesList = new QListWidget(body);
    m_codesList->setItemDelegate(new CodeDelegate(m_codesList));
    m_codesList->setSelectionMode(QAbstractItemView::NoSelection);
    m_codesList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_codesList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_codesList->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // touch scrolling, no desktop scroll bar
    QScroller::grabGesture(m_codesList->viewport(), QScroller::LeftMouseButtonGesture);
    connect(m_codesList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        copyField(item->data(RoleCode).toString(), tr("One-time code"));
    });
    m_codesEmpty = new QLabel(tr("No one-time codes yet.\nTap Scan to add one from a QR code."), body);
    m_codesEmpty->setObjectName(QStringLiteral("caption"));
    m_codesEmpty->setAlignment(Qt::AlignCenter);
    m_codesEmpty->setWordWrap(true);
    m_codesEmpty->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    bodyLayout->addWidget(m_codesList, 1);
    bodyLayout->addWidget(m_codesEmpty, 1);
    layout->addWidget(body, 1);
    return page;
}

QWidget* MainWindow::buildGeneratorPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    QPushButton* back = nullptr;
    QLabel* title = nullptr;
    layout->addWidget(buildNavBar(page, &back, &title, nullptr, QString()));
    back->setEnabled(false);
    title->setText(tr("Generator"));

    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // touch scrolling, no desktop scroll bar
    auto* body = new QWidget();
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(16, 4, 16, 24);
    bodyLayout->setSpacing(14);
    scroll->setWidget(body);
    QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);
    layout->addWidget(scroll, 1);

    // result
    auto* outCard = new QFrame(body);
    outCard->setObjectName(QStringLiteral("card"));
    auto* outLayout = new QVBoxLayout(outCard);
    outLayout->setContentsMargins(16, 16, 16, 14);
    m_genOutput = new QLabel(outCard);
    m_genOutput->setTextFormat(Qt::RichText);
    m_genOutput->setAlignment(Qt::AlignCenter);
    m_genOutput->setWordWrap(true);
    m_genOutput->setMinimumHeight(84);
    m_genOutput->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_genOutput->setStyleSheet(QStringLiteral("font-family: Menlo; font-size: 22px; font-weight: 600;"));
    m_genStrength = new QLabel(outCard);
    m_genStrength->setTextFormat(Qt::RichText);
    m_genStrength->setAlignment(Qt::AlignCenter);
    outLayout->addWidget(m_genOutput);
    outLayout->addWidget(m_genStrength);
    bodyLayout->addWidget(outCard);

    auto* buttons = new QHBoxLayout();
    auto* regenerate = new QPushButton(tr("Regenerate"), body);
    regenerate->setObjectName(QStringLiteral("primary"));
    auto* copy = new QPushButton(tr("Copy"), body);
    copy->setObjectName(QStringLiteral("secondary"));
    buttons->addWidget(regenerate, 1);
    buttons->addWidget(copy, 1);
    bodyLayout->addLayout(buttons);
    connect(regenerate, &QPushButton::clicked, this, &MainWindow::regeneratePassword);
    connect(copy, &QPushButton::clicked, this, [this] { copyField(m_generated, tr("Password")); });

    // options
    auto* lengthRow = new QFrame(body);
    lengthRow->setObjectName(QStringLiteral("row"));
    auto* lengthLayout = new QVBoxLayout(lengthRow);
    lengthLayout->setContentsMargins(16, 12, 16, 12);
    auto* lengthHead = new QHBoxLayout();
    lengthHead->addWidget(new QLabel(tr("Length"), lengthRow), 1);
    m_genLengthLabel = new QLabel(QStringLiteral("20"), lengthRow);
    m_genLengthLabel->setStyleSheet(QStringLiteral("color: #0A84FF; font-weight: 600;"));
    lengthHead->addWidget(m_genLengthLabel);
    lengthLayout->addLayout(lengthHead);
    m_genLength = new QSlider(Qt::Horizontal, lengthRow);
    m_genLength->setRange(8, 64);
    m_genLength->setValue(20);
    lengthLayout->addWidget(m_genLength);

    ToggleSwitch* upper = nullptr;
    ToggleSwitch* lower = nullptr;
    ToggleSwitch* digits = nullptr;
    ToggleSwitch* symbols = nullptr;
    ToggleSwitch* ambiguous = nullptr;
    bodyLayout->addWidget(makeCard({lengthRow,
                                    toggleRow(tr("Uppercase letters (A-Z)"), true, &upper, body),
                                    toggleRow(tr("Lowercase letters (a-z)"), true, &lower, body),
                                    toggleRow(tr("Digits (0-9)"), true, &digits, body),
                                    toggleRow(tr("Symbols (!@#...)"), true, &symbols, body),
                                    toggleRow(tr("Avoid look-alike characters (Il1O0o)"), false, &ambiguous, body)},
                                   body));
    m_genUpper = upper;
    m_genLower = lower;
    m_genDigits = digits;
    m_genSymbols = symbols;
    m_genAmbiguous = ambiguous;
    for (QAbstractButton* button : {m_genUpper, m_genLower, m_genDigits, m_genSymbols, m_genAmbiguous}) {
        connect(button, &QAbstractButton::toggled, this, &MainWindow::regeneratePassword);
    }
    connect(m_genLength, &QSlider::valueChanged, this, [this](int value) {
        m_genLengthLabel->setText(QString::number(value));
        regeneratePassword();
    });
    bodyLayout->addStretch(1);
    regeneratePassword();
    return page;
}

QWidget* MainWindow::buildSettingsPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    QPushButton* back = nullptr;
    QLabel* title = nullptr;
    layout->addWidget(buildNavBar(page, &back, &title, nullptr, QString()));
    back->setEnabled(false);
    title->setText(tr("Settings"));

    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // touch scrolling, no desktop scroll bar
    auto* body = new QWidget();
    m_settingsLayout = new QVBoxLayout(body);
    m_settingsLayout->setContentsMargins(16, 8, 16, 24);
    m_settingsLayout->setSpacing(16);
    scroll->setWidget(body);
    QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);
    layout->addWidget(scroll, 1);

    auto* dbRow = new FieldRow(tr("Database"), QString(), body);
    m_settingsDb = dbRow->valueLabel();
    auto* countRow = new FieldRow(tr("Entries"), QString(), body);
    m_settingsCount = countRow->valueLabel();
    m_settingsLayout->addWidget(makeCard({dbRow, countRow}, body));

    ToggleSwitch* faceId = nullptr;
    auto* faceIdRow = toggleRow(tr("Unlock with Face ID"), false, &faceId, body);
    m_faceIdSwitch = faceId;
    auto* faceIdNote = new QLabel(tr("The password is kept in the iOS Keychain, protected by Face ID, on this device "
                                     "only. It is erased if the enrolled faces change."),
                                  body);
    faceIdNote->setObjectName(QStringLiteral("caption"));
    faceIdNote->setWordWrap(true);
    faceIdNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* faceIdBox = new QWidget(body);
    auto* faceIdLayout = new QVBoxLayout(faceIdBox);
    faceIdLayout->setContentsMargins(0, 0, 0, 0);
    faceIdLayout->setSpacing(8);
    faceIdLayout->addWidget(makeCard({faceIdRow}, faceIdBox));
    faceIdLayout->addWidget(faceIdNote);
    m_faceIdCard = faceIdBox;
    m_settingsLayout->addWidget(faceIdBox);
    connect(m_faceIdSwitch, &QAbstractButton::toggled, this, &MainWindow::setBiometricEnabled);

    ToggleSwitch* autofill = nullptr;
    auto* autofillRow = toggleRow(tr("Use for AutoFill"), false, &autofill, body);
    m_autofillSwitch = autofill;
    auto* autofillNote = new QLabel(tr("Lets KEEGO fill in passwords in Safari and other apps. KEEGO keeps an encrypted "
                                       "copy of the database (same password) for the AutoFill screen, refreshed each "
                                       "time you unlock or save here. Then choose KEEGO in iOS Settings, General, "
                                       "AutoFill & Passwords."),
                                    body);
    autofillNote->setObjectName(QStringLiteral("caption"));
    autofillNote->setWordWrap(true);
    autofillNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* autofillBox = new QWidget(body);
    auto* autofillLayout = new QVBoxLayout(autofillBox);
    autofillLayout->setContentsMargins(0, 0, 0, 0);
    autofillLayout->setSpacing(8);
    autofillLayout->addWidget(makeCard({autofillRow}, autofillBox));
    autofillLayout->addWidget(autofillNote);
    m_autofillCard = autofillBox;
    m_settingsLayout->addWidget(autofillBox);
    connect(m_autofillSwitch, &QAbstractButton::toggled, this, [this](bool on) {
        SharedStore::setAutofillEnabled(on);
        if (on) {
            publishForAutofill();
            showToast(tr("AutoFill ready"));
        }
    });

    // Apple Watch: opt-in, sends only the one-time codes
    ToggleSwitch* watchSwitch = nullptr;
    auto* watchRow = toggleRow(tr("Send codes to Apple Watch"), false, &watchSwitch, body);
    m_watchSwitch = watchSwitch;
    auto* watchNote = new QLabel(tr("Shows your one-time codes on your Apple Watch. Only the title, user name and secret "
                                    "key of each code are sent, never a password. Off by default. Turning it off erases "
                                    "them from the watch."),
                                 body);
    watchNote->setObjectName(QStringLiteral("caption"));
    watchNote->setWordWrap(true);
    watchNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_watchStatus = new QLabel(body);
    m_watchStatus->setObjectName(QStringLiteral("caption"));
    m_watchStatus->setWordWrap(true);
    m_watchStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto* watchBox = new QWidget(body);
    auto* watchLayout = new QVBoxLayout(watchBox);
    watchLayout->setContentsMargins(0, 0, 0, 0);
    watchLayout->setSpacing(8);
    watchLayout->addWidget(makeCard({watchRow}, watchBox));
    watchLayout->addWidget(watchNote);
    watchLayout->addWidget(m_watchStatus);
    m_watchCard = watchBox;
    m_settingsLayout->addWidget(watchBox);
    connect(m_watchSwitch, &QAbstractButton::toggled, this, [this](bool on) {
        WatchSync::setEnabled(on);
        if (on) {
            publishForWatch();
        } else {
            WatchSync::push(QByteArrayLiteral("[]")); // erases the codes on the watch
        }
        updateWatchUi();
    });

    ToggleSwitch* icons = nullptr;
    auto* iconsRow = toggleRow(tr("Show website icons"), false, &icons, body);
    m_iconsSwitch = icons;
    auto* iconsNote = new QLabel(tr("Off by default. When on, each icon is downloaded directly from the website of the "
                                    "entry (HTTPS only, no other service). Nothing from your database is sent."),
                                 body);
    iconsNote->setObjectName(QStringLiteral("caption"));
    iconsNote->setWordWrap(true);
    iconsNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_settingsLayout->addWidget(makeCard({iconsRow}, body));
    m_settingsLayout->addWidget(iconsNote);
    connect(m_iconsSwitch, &QAbstractButton::toggled, this, [this](bool on) {
        SiteIcons::instance()->setEnabled(on);
        refreshList();
        refreshCodes();
    });

    // preferences: auto-lock delay, clipboard delay, appearance
    auto makeChoice = [this, body](const QString& caption, const QStringList& labels, const QList<int>& values,
                                   const QString& key, int fallback) {
        auto* row = new FieldRow(caption, QString(), body);
        QLabel* valueLabel = row->valueLabel();
        auto show = [labels, values, key, fallback, valueLabel] {
            const int index = values.indexOf(prefs().value(key, fallback).toInt());
            valueLabel->setText(index >= 0 ? labels.at(index) : QString::number(prefs().value(key, fallback).toInt()));
        };
        show();
        row->onTap = [this, caption, labels, values, key, fallback, show] {
            bool ok = false;
            const int current = qMax(0, values.indexOf(prefs().value(key, fallback).toInt()));
            const QString chosen = QInputDialog::getItem(this, caption, caption, labels, current, false, &ok);
            if (ok && labels.contains(chosen)) {
                prefs().setValue(key, values.at(labels.indexOf(chosen)));
                prefs().sync();
                show();
                applyPreferences();
            }
        };
        return row;
    };
    m_settingsLayout->addWidget(makeCard(
        {makeChoice(tr("Lock after"), {tr("1 minute"), tr("5 minutes"), tr("15 minutes"), tr("Never (only when the app leaves the screen)")},
                    {60, 300, 900, 0}, QStringLiteral("lockSeconds"), IdleLockMs / 1000),
         makeChoice(tr("Clear the clipboard after"), {tr("15 seconds"), tr("30 seconds"), tr("1 minute"), tr("2 minutes"), tr("Never")},
                    {15, 30, 60, 120, 0}, QStringLiteral("clipboardSeconds"), ClipboardClearMs / 1000),
         makeChoice(tr("Appearance"), {tr("Automatic"), tr("Light"), tr("Dark")}, {0, 1, 2}, QStringLiteral("appearance"), 0)},
        body));

    // tools
    auto* trashRow = new FieldRow(tr("Trash"), QString(), body);
    m_trashValue = trashRow->valueLabel();
    trashRow->onTap = [this] { openTrash(); };
    auto* healthRow = new FieldRow(tr("Password health"), tr("Weak, reused and old passwords"), body);
    healthRow->onTap = [this] { openHealth(); };
    m_settingsLayout->addWidget(makeCard({trashRow, healthRow}, body));

    auto* lockNow = new QPushButton(tr("Lock now"), body);
    lockNow->setObjectName(QStringLiteral("danger"));
    connect(lockNow, &QPushButton::clicked, this, &MainWindow::lock);
    m_settingsLayout->addWidget(lockNow);

    m_sendButton = new QPushButton(tr("Send changes to your cloud"), body);
    m_sendButton->setObjectName(QStringLiteral("secondary"));
    m_sendButton->hide();
    connect(m_sendButton, &QPushButton::clicked, this, &MainWindow::sendToCloud);
    m_settingsLayout->addWidget(m_sendButton);
    m_discardButton = new QPushButton(tr("Discard unsent changes"), body);
    m_discardButton->setObjectName(QStringLiteral("danger"));
    m_discardButton->hide();
    connect(m_discardButton, &QPushButton::clicked, this, &MainWindow::discardLocalChanges);
    m_settingsLayout->addWidget(m_discardButton);

    auto* footer = new QLabel(tr("KEEGO for iOS 2.8.1. The database is locked as soon as the app leaves the screen, "
                                 "and after the delay chosen above without touch."),
                              body);
    footer->setObjectName(QStringLiteral("caption"));
    footer->setWordWrap(true);
    footer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_settingsLayout->addWidget(footer);

    // Licence notice: KEEGO is derived from KeePassXC and stays under the GPL
    auto* licence = new QLabel(tr("KEEGO is free software under the GNU GPL version 2 or 3, an unofficial fork of "
                                  "KeePassXC. Source code: https://github.com/courgettes975/keego"),
                               body);
    licence->setObjectName(QStringLiteral("caption"));
    licence->setWordWrap(true);
    licence->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_settingsLayout->addWidget(licence);
    m_settingsLayout->addStretch(1);
    return page;
}

void MainWindow::regeneratePassword()
{
    if (!m_genLength) {
        return;
    }
    GenOptions options;
    options.length = m_genLength->value();
    options.upper = m_genUpper->isChecked();
    options.lower = m_genLower->isChecked();
    options.digits = m_genDigits->isChecked();
    options.symbols = m_genSymbols->isChecked();
    options.noAmbiguous = m_genAmbiguous->isChecked();
    if (!options.upper && !options.lower && !options.digits && !options.symbols) {
        // at least one kind of character: lowercase letters come back
        QSignalBlocker blocker(m_genLower);
        m_genLower->setChecked(true);
        options.lower = true;
    }
    int alphabet = 1;
    m_generated = generatePasswordFrom(options, &alphabet);
    m_genOutput->setText(coloredPassword(m_generated));

    const double bits = options.length * std::log2(double(qMax(2, alphabet)));
    QString label;
    QString color;
    if (bits < 60) {
        label = tr("Weak");
        color = QStringLiteral("#FF453A");
    } else if (bits < 90) {
        label = tr("Good");
        color = QStringLiteral("#FF9F0A");
    } else {
        label = tr("Strong");
        color = QStringLiteral("#30D158");
    }
    m_genStrength->setText(QStringLiteral("<span style=\"color:%1; font-weight:600\">%2</span> \u00b7 %3 bits")
                               .arg(color, label)
                               .arg(int(bits)));
}

void MainWindow::selectTab(int tab)
{
    static const int pages[] = {PageVault, PageCodes, PageGenerator, PageSettings};
    if (!m_db || tab < 0 || tab > 3) {
        return;
    }
    m_pages->setCurrentIndex(pages[tab]);
    if (tab == 1) {
        updateCodeItems();
    }
    restartIdleTimer();
}

void MainWindow::onPageChanged(int index)
{
    // the tab bar shows on the four main pages only
    const bool main = index == PageVault || index == PageCodes || index == PageGenerator || index == PageSettings;
    m_tabBar->setVisible(main);
    m_addButton->setVisible(index == PageVault);
    positionAddButton();
    int tab = -1;
    switch (index) {
    case PageVault: tab = 0; break;
    case PageCodes: tab = 1; break;
    case PageGenerator: tab = 2; break;
    case PageSettings: tab = 3; break;
    default: break;
    }
    if (tab >= 0) {
        m_tabButtons[tab]->setChecked(true);
    }
}

void MainWindow::refreshCodes()
{
    m_codesList->clear();
    if (m_db && m_db->rootGroup()) {
        QList<Entry*> entries = m_db->rootGroup()->entriesRecursive(false);
        std::sort(entries.begin(), entries.end(), [](const Entry* a, const Entry* b) {
            return a->title().compare(b->title(), Qt::CaseInsensitive) < 0;
        });
        for (Entry* entry : entries) {
            if (entry->isRecycled() || !entry->hasTotp()) {
                continue;
            }
            auto* item = new QListWidgetItem(entry->title(), m_codesList);
            item->setData(RoleUuid, entry->uuid().toString());
            item->setData(RoleSubtitle, entry->username());
            item->setData(RoleHost, SiteIcons::hostOf(entry->url()));
            const auto settings = entry->totpSettings();
            item->setData(RoleStep, settings ? int(settings->step) : 30);
        }
    }
    m_codesEmpty->setVisible(m_codesList->count() == 0);
    m_codesList->setVisible(m_codesList->count() > 0);
    updateCodeItems();
}

void MainWindow::updateCodeItems()
{
    if (!m_db) {
        return;
    }
    for (int i = 0; i < m_codesList->count(); ++i) {
        QListWidgetItem* item = m_codesList->item(i);
        Entry* entry = m_db->rootGroup()->findEntryByUuid(QUuid::fromString(item->data(RoleUuid).toString()));
        if (!entry || !entry->hasTotp()) {
            continue;
        }
        const qint64 step = qMax(1, item->data(RoleStep).toInt());
        item->setData(RoleCode, entry->totp());
        item->setData(RoleRemaining, int(step - (QDateTime::currentSecsSinceEpoch() % step)));
    }
}

void MainWindow::refreshSettings()
{
    if (!m_db) {
        return;
    }
    m_settingsDb->setText(m_fileLabel->text());
    m_trashValue->setText(QString::number(ExtraScreens::trashCount(m_db.data())));
    {
        QSignalBlocker blocker(m_iconsSwitch);
        m_iconsSwitch->setChecked(SiteIcons::instance()->enabled());
    }
    m_autofillCard->setVisible(SharedStore::available());
    updateWatchUi();
    {
        QSignalBlocker blocker(m_autofillSwitch);
        m_autofillSwitch->setChecked(SharedStore::autofillEnabled());
    }
    {
        const QString id = biometricId();
        const bool supported = !id.isEmpty() && Biometrics::available();
        m_faceIdCard->setVisible(supported);
        if (supported) {
            QSignalBlocker blocker(m_faceIdSwitch);
            m_faceIdSwitch->setChecked(Biometrics::hasSecret(id));
        }
    }
    int count = 0;
    for (const Entry* entry : m_db->rootGroup()->entriesRecursive(false)) {
        if (!entry->isRecycled()) {
            ++count;
        }
    }
    m_settingsCount->setText(QString::number(count));
}

QWidget* MainWindow::buildEditorPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    QPushButton* cancel = nullptr;
    QPushButton* save = nullptr;
    layout->addWidget(buildNavBar(page, &cancel, &m_edHeading, &save, tr("Save")));
    cancel->setText(tr("Cancel"));
    connect(cancel, &QPushButton::clicked, this, &MainWindow::leaveEditor);
    connect(save, &QPushButton::clicked, this, &MainWindow::saveEditor);

    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff); // touch scrolling, no desktop scroll bar
    auto* body = new QWidget();
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(16, 8, 16, 28);
    bodyLayout->setSpacing(16);
    scroll->setWidget(body);
    QScroller::grabGesture(scroll->viewport(), QScroller::LeftMouseButtonGesture);
    layout->addWidget(scroll, 1);

    m_edError = new QLabel(body);
    m_edError->setWordWrap(true);
    m_edError->setAlignment(Qt::AlignCenter);
    m_edError->setStyleSheet(QStringLiteral("color: #FF453A;"));
    m_edError->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_edError->hide();
    bodyLayout->addWidget(m_edError);

    // a field of a card: caption and one editable line
    auto field = [body](const QString& caption, QLineEdit** edit, bool secret) {
        auto* row = new FieldRow(caption, QString(), body);
        row->valueLabel()->hide();
        *edit = new QLineEdit(row);
        (*edit)->setObjectName(QStringLiteral("field"));
        (*edit)->setMinimumHeight(30);
        Qt::InputMethodHints hints = Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase;
        if (secret) {
            hints |= Qt::ImhSensitiveData;
        }
        (*edit)->setInputMethodHints(hints);
        row->column()->addWidget(*edit);
        return row;
    };

    auto* titleRow = field(tr("Title"), &m_edTitle, false);
    auto* userRow = field(tr("User name"), &m_edUser, false);
    auto* passwordRow = field(tr("Password"), &m_edPassword, true);
    m_edPassword->setEchoMode(QLineEdit::Password);
    auto* reveal = new QPushButton(tr("Show"), passwordRow);
    reveal->setObjectName(QStringLiteral("reveal"));
    reveal->setCheckable(true);
    const QString showText = tr("Show");
    const QString hideText = tr("Hide");
    connect(reveal, &QPushButton::toggled, this, [this, reveal, showText, hideText](bool on) {
        m_edPassword->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        reveal->setText(on ? hideText : showText);
    });
    auto* generate = new QPushButton(tr("Generate"), passwordRow);
    generate->setObjectName(QStringLiteral("reveal"));
    connect(generate, &QPushButton::clicked, this, [this, reveal] {
        regeneratePassword(); // uses the options chosen in the Generator tab
        m_edPassword->setText(m_generated);
        reveal->setChecked(true);
    });
    passwordRow->addTrailing(reveal);
    passwordRow->addTrailing(generate);
    auto* urlRow = field(tr("Website"), &m_edUrl, false);
    m_edUrl->setInputMethodHints(Qt::ImhUrlCharactersOnly | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    m_edUrl->setPlaceholderText(QStringLiteral("https://"));
    bodyLayout->addWidget(makeCard({titleRow, userRow, passwordRow, urlRow}, body));

    auto* totpRow = field(tr("One-time code"), &m_edTotp, true);
    m_edTotp->setPlaceholderText(tr("Secret key or otpauth:// link"));
    auto* scanButton = new QPushButton(tr("Scan"), totpRow);
    scanButton->setObjectName(QStringLiteral("reveal"));
    connect(scanButton, &QPushButton::clicked, this, [this] { scanOtp(false); });
    totpRow->addTrailing(scanButton);
    bodyLayout->addWidget(makeCard({totpRow}, body));

    auto* groupRow = new FieldRow(tr("Group"), QString(), body);
    groupRow->valueLabel()->hide();
    m_edGroup = new QComboBox(groupRow);
    m_edGroup->setMinimumHeight(34);
    groupRow->column()->addWidget(m_edGroup);
    auto* tagsRow = field(tr("Tags"), &m_edTags, false);
    m_edTags->setPlaceholderText(tr("work, family"));
    bodyLayout->addWidget(makeCard({groupRow, tagsRow}, body));

    auto* notesRow = new FieldRow(tr("Notes"), QString(), body);
    notesRow->valueLabel()->hide();
    m_edNotes = new QPlainTextEdit(notesRow);
    m_edNotes->setFrameShape(QFrame::NoFrame);
    m_edNotes->setStyleSheet(QStringLiteral("background: transparent;"));
    m_edNotes->setMinimumHeight(110);
    notesRow->column()->addWidget(m_edNotes);
    bodyLayout->addWidget(makeCard({notesRow}, body));

    m_edDelete = new QPushButton(tr("Move to trash"), body);
    m_edDelete->setObjectName(QStringLiteral("danger"));
    connect(m_edDelete, &QPushButton::clicked, this, &MainWindow::trashEntry);
    bodyLayout->addWidget(m_edDelete);
    bodyLayout->addStretch(1);
    return page;
}

void MainWindow::openEditor(const QUuid& entryUuid)
{
    if (!m_db) {
        return;
    }
    Group* root = m_db->rootGroup();
    Entry* entry = entryUuid.isNull() ? nullptr : root->findEntryByUuid(entryUuid);
    m_editingEntry = entry ? entry->uuid() : QUuid();
    m_edHeading->setText(entry ? tr("Edit entry") : tr("New entry"));
    m_edError->hide();
    m_edTitle->setText(entry ? entry->title() : QString());
    m_edUser->setText(entry ? entry->username() : QString());
    m_edPassword->setText(entry ? entry->password() : QString());
    m_edPassword->setEchoMode(QLineEdit::Password);
    m_edUrl->setText(entry ? entry->url() : QString());
    m_edNotes->setPlainText(entry ? entry->notes() : QString());
    m_edTags->setText(entry ? entry->tagList().join(QStringLiteral(", ")) : QString());
    m_edTotp->setText(entry && entry->hasTotp()
                          ? Totp::writeSettings(entry->totpSettings(), entry->title(), entry->username())
                          : QString());

    // groups, with their path ("Bank / Savings")
    m_edGroup->clear();
    Group* wanted = entry ? entry->group() : currentGroup();
    const QString databaseName = QFileInfo(m_displayName.isEmpty() ? m_dbPath : m_displayName).completeBaseName();
    std::function<void(Group*, const QString&)> add = [&](Group* group, const QString& prefix) {
        if (group->isRecycled()) {
            return;
        }
        const QString label = group == root ? databaseName : (prefix.isEmpty() ? group->name() : prefix + QStringLiteral(" / ") + group->name());
        m_edGroup->addItem(label, group->uuid().toString());
        if (group == wanted) {
            m_edGroup->setCurrentIndex(m_edGroup->count() - 1);
        }
        for (Group* child : group->children()) {
            add(child, group == root ? QString() : label);
        }
    };
    add(root, QString());
    m_edDelete->setVisible(entry != nullptr);
    m_pages->setCurrentIndex(PageEditor);
}

void MainWindow::leaveEditor()
{
    // the secrets typed in the form do not stay in the widgets
    m_edTitle->clear();
    m_edUser->clear();
    m_edPassword->clear();
    m_edUrl->clear();
    m_edNotes->clear();
    m_edTags->clear();
    m_edTotp->clear();
    Entry* entry = (m_db && !m_editingEntry.isNull()) ? m_db->rootGroup()->findEntryByUuid(m_editingEntry) : nullptr;
    m_editingEntry = QUuid();
    if (entry) {
        showEntryDetail(entry);
    } else {
        m_pages->setCurrentIndex(PageVault);
    }
}

void MainWindow::saveEditor()
{
    if (!m_db) {
        return;
    }
    auto fail = [this](const QString& text) {
        m_edError->setText(text);
        m_edError->show();
    };
    const QString title = m_edTitle->text().trimmed();
    if (title.isEmpty()) {
        fail(tr("Enter a title."));
        return;
    }

    // one-time code: a Base32 secret or an otpauth:// link
    QSharedPointer<Totp::Settings> totp;
    const QString totpText = m_edTotp->text().trimmed();
    if (!totpText.isEmpty()) {
        if (totpText.startsWith(QLatin1String("otpauth://"), Qt::CaseInsensitive)) {
            totp = Totp::parseSettings(totpText);
        } else {
            QString secret = totpText;
            secret.remove(QLatin1Char(' ')).remove(QLatin1Char('-'));
            totp = Totp::createSettings(secret.toUpper());
        }
        const QString problem = totp ? Totp::checkValidSettings(totp) : tr("not recognized");
        if (!problem.isEmpty()) {
            fail(tr("One-time code: %1").arg(problem));
            return;
        }
    }

    Group* root = m_db->rootGroup();
    Group* group = root->findGroupByUuid(QUuid::fromString(m_edGroup->currentData().toString()));
    if (!group) {
        group = root;
    }

    Entry* entry = nullptr;
    const bool isNew = m_editingEntry.isNull();
    bool totpChanged = true;
    if (isNew) {
        entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setGroup(group);
        entry->setTitle(title);
        entry->setUsername(m_edUser->text());
        entry->setPassword(m_edPassword->text());
        entry->setUrl(m_edUrl->text().trimmed());
        entry->setNotes(m_edNotes->toPlainText());
        entry->setTags(m_edTags->text());
    } else {
        entry = root->findEntryByUuid(m_editingEntry);
        if (!entry) {
            fail(tr("This entry no longer exists."));
            return;
        }
        const QString before = entry->hasTotp() ? Totp::writeSettings(entry->totpSettings(), entry->title(), entry->username())
                                                : QString();
        totpChanged = before != totpText;
        entry->beginUpdate(); // keeps the previous version in the entry history
        entry->setTitle(title);
        entry->setUsername(m_edUser->text());
        entry->setPassword(m_edPassword->text());
        entry->setUrl(m_edUrl->text().trimmed());
        entry->setNotes(m_edNotes->toPlainText());
        entry->setTags(m_edTags->text());
        entry->endUpdate();
        if (entry->group() != group) {
            entry->setGroup(group);
        }
    }
    if (totpChanged) {
        entry->setTotp(totp);
    }

    QString error;
    if (!persistChanges(&error)) {
        fail(tr("Cannot save: %1").arg(error));
        return;
    }
    const QUuid savedUuid = entry->uuid();
    leaveEditor();
    refreshList();
    refreshCodes();
    refreshSettings();
    showToast(tr("Saved on this device"));
    if (Entry* saved = m_db->rootGroup()->findEntryByUuid(savedUuid)) {
        if (!isNew) {
            showEntryDetail(saved);
        }
    }
}

void MainWindow::trashEntry()
{
    if (!m_db || m_editingEntry.isNull()) {
        return;
    }
    Entry* entry = m_db->rootGroup()->findEntryByUuid(m_editingEntry);
    if (!entry) {
        return;
    }
    if (QMessageBox::question(this, tr("Move to trash"), tr("Move \"%1\" to the trash?").arg(entry->title()))
        != QMessageBox::Yes) {
        return;
    }
    m_db->recycleEntry(entry);
    m_editingEntry = QUuid(); // the entry left the group: back to the list
    QString error;
    if (!persistChanges(&error)) {
        m_edError->setText(tr("Cannot save: %1").arg(error));
        m_edError->show();
        return;
    }
    leaveEditor();
    refreshList();
    refreshCodes();
    refreshSettings();
    showToast(tr("Moved to trash"));
}

// The database is modified in memory, then written at once to a protected copy kept by the app (never to the
// original in OneDrive: sending it back is a separate step that the user confirms).
bool MainWindow::persistChanges(QString* error)
{
    const QString dir = pendingDir();
    QDir().mkpath(dir);
    const QString target = dir + QStringLiteral("/database.kdbx");
    bool ok = m_db->filePath() == target ? m_db->save(Database::Atomic, QString(), error)
                                         : m_db->saveAs(target, Database::Atomic, QString(), error);
    if (!ok) {
        return false;
    }
    FilePicker::protectLocalFile(target);
    if (m_dbPath != target) {
        removeImportedFile(m_dbPath); // only deletes our own temporary copy
        m_dbPath = target;
    }
    QFile nameFile(dir + QStringLiteral("/name.txt"));
    if (nameFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        nameFile.write(m_displayName.toUtf8());
    }
    m_dirty = true;
    updateDirtyUi();
    publishForAutofill();
    publishForWatch();
    return true;
}

QString MainWindow::pendingDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/pending");
}

// the saved copy must open again with the same key and hold the same entries before anyone replaces the original
bool MainWindow::verifySavedCopy(QString* error)
{
    const QString path = m_dbPath;
    const auto key = m_db->key();
    const int expected = m_db->rootGroup()->entriesRecursive(false).size();
    auto future = QtConcurrent::run([path, key]() {
        auto fresh = QSharedPointer<Database>::create();
        QString openError;
        const bool opened = fresh->open(path, key, &openError);
        return std::make_tuple(opened, openError, opened ? int(fresh->rootGroup()->entriesRecursive(false).size()) : -1);
    });
    while (!future.isFinished()) {
        qApp->processEvents(QEventLoop::AllEvents, 50);
    }
    const auto [opened, openError, count] = future.result();
    if (!opened) {
        *error = tr("the saved copy does not open again (%1)").arg(openError);
        return false;
    }
    if (count != expected) {
        *error = tr("the saved copy holds %1 entries instead of %2").arg(count).arg(expected);
        return false;
    }
    return true;
}

void MainWindow::sendToCloud()
{
    if (!m_db || !m_dirty) {
        return;
    }
    QString error;
    if (!verifySavedCopy(&error)) {
        QMessageBox::warning(this, tr("Not sent"), tr("The original was not touched: %1").arg(error));
        return;
    }
    const auto choice = QMessageBox::question(
        this, tr("Send to your cloud"),
        tr("Choose the folder of the original file next, then \"Replace\". If the database was changed elsewhere "
           "since you opened it here, those changes would be overwritten."),
        QMessageBox::Cancel | QMessageBox::Ok);
    if (choice != QMessageBox::Ok) {
        return;
    }
    // the file keeps its name so that the picker offers to replace the original
    const QString exportPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                               + QStringLiteral("/") + kImportPrefix + QUuid::createUuid().toString(QUuid::Id128)
                               + QStringLiteral("-out");
    QDir().mkpath(exportPath);
    const QString sendName = m_displayName.isEmpty() ? QStringLiteral("database.kdbx") : QFileInfo(m_displayName).fileName();
    const QString sendPath = exportPath + QStringLiteral("/") + sendName;
    if (!QFile::copy(m_dbPath, sendPath)) {
        QMessageBox::warning(this, tr("Not sent"), tr("Cannot prepare the file."));
        return;
    }
    QPointer<MainWindow> self(this);
    FilePicker::exportFile(this, sendPath, [self, exportPath](bool done) {
        QDir(exportPath).removeRecursively(); // the temporary copy used for sending never stays
        if (!self || !done) {
            return;
        }
        self->m_dirty = false;
        QFile::remove(MainWindow::pendingDir() + QStringLiteral("/name.txt")); // no longer waiting to be sent
        self->updateDirtyUi();
        self->showToast(tr("Sent"));
    });
}

void MainWindow::discardLocalChanges()
{
    if (QMessageBox::question(this, tr("Discard local changes"),
                              tr("The changes that were not sent will be lost. The original in your cloud is not "
                                 "touched."))
        != QMessageBox::Yes) {
        return;
    }
    lock();
    m_dirty = false;
    QDir(pendingDir()).removeRecursively();
    SharedStore::removeDatabase();
    m_dbPath.clear();
    m_displayName.clear();
    m_fileLabel->setText(tr("Tap to choose a database"));
    updateDirtyUi();
}

void MainWindow::restorePending()
{
    const QString dir = pendingDir();
    const QString file = dir + QStringLiteral("/database.kdbx");
    if (!QFile::exists(file)) {
        QDir(dir).removeRecursively();
        return;
    }
    QFile nameFile(dir + QStringLiteral("/name.txt"));
    if (!nameFile.open(QIODevice::ReadOnly)) { // sent already: the copy is not needed any more
        QDir(dir).removeRecursively();
        return;
    }
    const QString name = QString::fromUtf8(nameFile.readAll());
    m_dbPath = file;
    m_displayName = name;
    m_dirty = true;
    m_fileLabel->setText(name);
    setStatus(tr("Changes made on this device are waiting to be sent."), false);
    updateDirtyUi();
    updateBiometricUi();
}

void MainWindow::updateDirtyUi()
{
    if (m_banner) {
        m_banner->setVisible(m_dirty && m_db);
    }
    if (m_discardButton) {
        m_discardButton->setVisible(m_dirty);
    }
    if (m_sendButton) {
        m_sendButton->setVisible(m_dirty && m_db);
    }
}

void MainWindow::positionAddButton()
{
    if (!m_addButton) {
        return;
    }
    const int bottom = m_tabBar->isVisible() ? m_tabBar->height() : 0;
    m_addButton->move(width() - m_addButton->width() - 20, height() - bottom - m_addButton->height() - 20);
    m_addButton->raise();
}

QString MainWindow::biometricId() const
{
    return Biometrics::idForName(m_displayName);
}

static QString declinedMarker(const QString& id)
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/biometric-") + id
           + QStringLiteral(".declined");
}

// keeps the encrypted copy used by the AutoFill extension up to date (only when the user turned AutoFill on)
void MainWindow::publishForAutofill()
{
    if (!SharedStore::autofillEnabled() || m_dbPath.isEmpty()) {
        return;
    }
    QString error;
    if (!SharedStore::publishDatabase(m_dbPath, m_displayName, &error)) {
        showToast(tr("AutoFill: %1").arg(error));
    }
}

QByteArray MainWindow::watchPayload() const
{
    if (!m_db || !m_db->rootGroup()) {
        return QByteArrayLiteral("[]");
    }
    QJsonArray accounts;
    const QList<Entry*> entries = m_db->rootGroup()->entriesRecursive(false);
    for (Entry* entry : entries) {
        if (entry->isRecycled() || !entry->hasTotp()) {
            continue;
        }
        const auto settings = entry->totpSettings();
        if (!settings || settings->key.isEmpty()) {
            continue;
        }
        QString algorithm = QStringLiteral("SHA1");
        if (settings->algorithm == Totp::Sha256) {
            algorithm = QStringLiteral("SHA256");
        } else if (settings->algorithm == Totp::Sha512) {
            algorithm = QStringLiteral("SHA512");
        }
        const bool steam = settings->encoder.shortName == Totp::STEAM_SHORTNAME;
        QJsonObject account;
        account[QStringLiteral("id")] = entry->uuid().toString(QUuid::WithoutBraces);
        account[QStringLiteral("issuer")] = entry->title();
        account[QStringLiteral("name")] = entry->username();
        account[QStringLiteral("key")] = QString::fromLatin1(Base32::sanitizeInput(settings->key.toLatin1()));
        account[QStringLiteral("digits")] = int(settings->digits);
        account[QStringLiteral("step")] = int(settings->step);
        account[QStringLiteral("algorithm")] = algorithm;
        account[QStringLiteral("steam")] = steam;
        accounts.append(account);
    }
    return QJsonDocument(accounts).toJson(QJsonDocument::Compact);
}

void MainWindow::publishForWatch()
{
    if (!WatchSync::enabled() || !m_db || !m_db->rootGroup()) {
        return;
    }
    QString error;
    if (!WatchSync::push(watchPayload(), &error)) {
        // not an error to shout about: the watch may be away or KEEGO not installed there yet; the Settings
        // screen says so
        Q_UNUSED(error);
    }
}

void MainWindow::updateWatchUi()
{
    if (!m_watchCard) {
        return;
    }
    const WatchSync::State state = WatchSync::state();
    m_watchCard->setVisible(state.supported);
    {
        QSignalBlocker blocker(m_watchSwitch);
        m_watchSwitch->setChecked(WatchSync::enabled());
    }
    m_watchStatus->setText(WatchSync::describe(state));
}

void MainWindow::updateBiometricUi()
{
    if (!m_faceIdButton) {
        return;
    }
    const QString id = biometricId();
    const bool offer = !id.isEmpty() && m_keyFilePath.isEmpty() && Biometrics::available() && Biometrics::hasSecret(id);
    m_faceIdButton->setVisible(offer);
    if (offer) {
        m_faceIdButton->setText(tr("Unlock with %1").arg(Biometrics::kindName()));
    }
}

void MainWindow::unlockWithBiometrics()
{
    const QString id = biometricId();
    if (id.isEmpty()) {
        return;
    }
    QPointer<MainWindow> self(this);
    Biometrics::readSecret(id, tr("Unlock your database"), [self](bool ok, const QString& secret, const QString& problem) {
        if (!self) {
            return;
        }
        if (!ok) {
            if (problem != QLatin1String("cancelled")) {
                self->setStatus(tr("%1 did not unlock: %2. Use the password.").arg(Biometrics::kindName(), problem), true);
            }
            return;
        }
        self->m_password->setText(secret);
        self->m_unlockViaBiometrics = true;
        self->unlock();
        self->m_password->clear();
    });
}

void MainWindow::offerBiometrics(const QString& password)
{
#ifdef KEEGO_IOS_UI_TEST
    if (qEnvironmentVariableIsSet("KEEGO_TEST_DB")) {
        return; // scripted test runs: no question
    }
#endif
    const QString id = biometricId();
    if (id.isEmpty() || password.isEmpty() || !m_keyFilePath.isEmpty() || !Biometrics::available()
        || Biometrics::hasSecret(id) || QFile::exists(declinedMarker(id))) {
        return;
    }
    const QString kind = Biometrics::kindName();
    QMessageBox box(this);
    box.setWindowTitle(tr("Unlock with %1?").arg(kind));
    box.setText(tr("Unlock this database with %1 next time? The password is kept in the iOS Keychain, protected by "
                   "%1, on this device only.")
                    .arg(kind));
    QPushButton* enable = box.addButton(tr("Enable"), QMessageBox::AcceptRole);
    box.addButton(tr("Not now"), QMessageBox::RejectRole);
    QPushButton* never = box.addButton(tr("Never"), QMessageBox::DestructiveRole);
    box.exec();
    if (box.clickedButton() == enable) {
        QString error;
        if (Biometrics::storeSecret(id, password, &error)) {
            showToast(tr("%1 enabled").arg(kind));
        } else {
            showToast(tr("Cannot enable %1: %2").arg(kind, error));
        }
    } else if (box.clickedButton() == never) {
        QDir().mkpath(QFileInfo(declinedMarker(id)).absolutePath());
        QFile marker(declinedMarker(id));
        marker.open(QIODevice::WriteOnly);
    }
}

void MainWindow::setBiometricEnabled(bool on)
{
    const QString id = biometricId();
    if (id.isEmpty()) {
        return;
    }
    auto revert = [this, on] {
        QSignalBlocker blocker(m_faceIdSwitch);
        m_faceIdSwitch->setChecked(!on);
    };
    if (!on) {
        Biometrics::removeSecret(id);
        return;
    }
    if (!m_keyFilePath.isEmpty()) {
        QMessageBox::information(this, tr("Not available"),
                                 tr("A database that needs a key file cannot be unlocked with %1.").arg(Biometrics::kindName()));
        revert();
        return;
    }
    bool accepted = false;
    const QString password = QInputDialog::getText(this, tr("Unlock with %1").arg(Biometrics::kindName()),
                                                   tr("Enter the password of this database once:"), QLineEdit::Password,
                                                   QString(), &accepted);
    if (!accepted || password.isEmpty()) {
        revert();
        return;
    }
    QString error;
    if (!Biometrics::storeSecret(id, password, &error)) {
        QMessageBox::warning(this, tr("Not enabled"), tr("Cannot store the password: %1").arg(error));
        revert();
        return;
    }
    QFile::remove(declinedMarker(id));
    showToast(tr("%1 enabled").arg(Biometrics::kindName()));
}

void MainWindow::scanProblem(const QString& text, bool newEntry)
{
    if (newEntry) {
        QMessageBox::warning(this, tr("Scan"), text);
    } else {
        m_edError->setText(text);
        m_edError->show();
    }
}

// Scan: from the editor it fills the one-time code of the entry; from the Codes tab it creates a new entry (or
// imports every account of a Google Authenticator export).
void MainWindow::scanOtp(bool newEntry)
{
    if (!m_db) {
        return;
    }
    QPointer<MainWindow> self(this);
    QrScanner::scan(this, [self, newEntry](const QString& text, const QString& error) {
        if (!self) {
            return;
        }
        if (!error.isEmpty()) {
            self->scanProblem(error, newEntry);
            return;
        }
        if (text.isEmpty()) {
            return; // cancelled
        }
        self->handleScannedOtp(text, newEntry);
    });
}

void MainWindow::handleScannedOtp(const QString& text, bool newEntry)
{
    QString problem;
    const QList<OtpQr::Account> found = OtpQr::parse(text, &problem);
    if (found.isEmpty()) {
        scanProblem(problem, newEntry);
        return;
    }

    if (found.size() == 1) {
        const OtpQr::Account& one = found.first();
        if (newEntry) {
            openEditor(QUuid());
        }
        m_edTotp->setText(one.uri);
        if (m_edTitle->text().trimmed().isEmpty()) {
            m_edTitle->setText(one.issuer.isEmpty() ? one.account : one.issuer);
        }
        if (m_edUser->text().trimmed().isEmpty()) {
            m_edUser->setText(one.account);
        }
        m_edError->hide();
        showToast(tr("One-time code scanned"));
        return;
    }

    if (!newEntry) {
        scanProblem(tr("This QR code holds %1 accounts. Use Scan in the Codes tab to import them all.").arg(found.size()),
                    false);
        return;
    }
    if (QMessageBox::question(this, tr("Import codes"), tr("Import %1 one-time codes as new entries?").arg(found.size()))
        != QMessageBox::Yes) {
        return;
    }
    Group* group = currentGroup();
    int created = 0;
    for (const OtpQr::Account& one : found) {
        const auto totp = Totp::parseSettings(one.uri);
        if (!totp || !Totp::checkValidSettings(totp).isEmpty()) {
            continue;
        }
        auto* entry = new Entry();
        entry->setUuid(QUuid::createUuid());
        entry->setGroup(group);
        entry->setTitle(one.issuer.isEmpty() ? one.account : one.issuer);
        entry->setUsername(one.account);
        entry->setTotp(totp);
        ++created;
    }
    QString error;
    if (created == 0 || !persistChanges(&error)) {
        scanProblem(created == 0 ? tr("No usable code in this QR code.") : tr("Cannot save: %1").arg(error), true);
        return;
    }
    refreshList();
    refreshCodes();
    refreshSettings();
    showToast(tr("%1 one-time codes imported").arg(created));
}

void MainWindow::setStatus(const QString& text, bool error)
{
    m_status->setStyleSheet(error ? QStringLiteral("color: #FF453A;") : QStringLiteral("color: #30B050;"));
    m_status->setText(withoutPaths(text));
}

void MainWindow::chooseDatabase()
{
    if (m_dirty) {
        setStatus(tr("Changes made on this device are waiting to be sent. Unlock the database and send them, or "
                     "discard them in Settings, before choosing another file."),
                  true);
        return;
    }
    // iOS Files picker in "copy" mode: OneDrive appears there when its app is installed, and iOS hands over a copy
    // that the app can read (see FilePicker.h)
    QPointer<MainWindow> self(this);
    FilePicker::pick(this, [self](const QString& picked, const QString& pickError) {
        if (!self) {
            return;
        }
        if (picked.isEmpty()) {
            if (!pickError.isEmpty()) {
                self->setStatus(tr("Cannot read the selected file: %1").arg(pickError), true);
            }
            return;
        }
        QString importError;
        const QString copy = importPickedFile(picked, &importError);
        removeInboxCopy(picked);
        if (copy.isEmpty()) {
            self->setStatus(importError, true);
            return;
        }
        self->removeImportedCopy();
        self->m_dbPath = copy;
        self->m_displayName = QFileInfo(picked).fileName();
        self->m_fileLabel->setText(self->m_displayName);
        self->setStatus(QString(), false);
        self->updateBiometricUi();
    });
}

void MainWindow::chooseKeyFile()
{
    QPointer<MainWindow> self(this);
    FilePicker::pick(this, [self](const QString& picked, const QString& pickError) {
        if (!self) {
            return;
        }
        if (picked.isEmpty()) {
            if (!pickError.isEmpty()) {
                self->setStatus(tr("Cannot read the selected file: %1").arg(pickError), true);
            }
            return;
        }
        QString importError;
        const QString copy = importPickedFile(picked, &importError);
        removeInboxCopy(picked);
        if (copy.isEmpty()) {
            self->setStatus(importError, true);
            return;
        }
        removeImportedFile(self->m_keyFilePath);
        self->m_keyFilePath = copy;
        self->m_keyFileLabel->setText(QFileInfo(picked).fileName());
        self->updateBiometricUi();
    });
}

void MainWindow::unlock()
{
    if (m_dbPath.isEmpty()) {
        setStatus(tr("Choose a database first."), true);
        return;
    }
    const bool viaBiometrics = m_unlockViaBiometrics;
    m_unlockViaBiometrics = false;
    m_unlockButton->setEnabled(false);
    setStatus(tr("Unlocking..."), false);
    qApp->processEvents();

    QString error;
    auto db = QSharedPointer<Database>::create();

    // 1) public header only: tells whether a KEEGO FIDO2 security key is part of the key
    db->open(m_dbPath, nullptr, &error);
    Fido2KeyData fido;
    const bool fidoRequired = Fido2KeyData::read(db->publicCustomData(), fido, nullptr);

    auto key = QSharedPointer<CompositeKey>::create();
    const QString password = m_password->text();

    if (fidoRequired) {
        if (!(fido.keyOnly && fido.passwordWrap.isValid())) {
            m_unlockButton->setEnabled(true);
            setStatus(tr("This database needs a FIDO2 security key, which iOS cannot use. Only databases created "
                         "with a recovery password can be opened here."),
                      true);
            return;
        }
        if (password.isEmpty()) {
            m_unlockButton->setEnabled(true);
            setStatus(tr("Enter the recovery password of this database."), true);
            return;
        }
        // the recovery password unwraps the key component (Argon2: off the interface thread)
        const QByteArray passwordKey = PasswordKey(password).rawKey();
        const auto wrap = fido.passwordWrap;
        QByteArray component;
        auto future = QtConcurrent::run([&]() { return Fido2Keyring::unlockWithPassword(passwordKey, wrap, component); });
        while (!future.isFinished()) {
            qApp->processEvents(QEventLoop::AllEvents, 50);
        }
        if (!future.result()) {
            m_unlockButton->setEnabled(true);
            setStatus(tr("Incorrect recovery password."), true);
            return;
        }
        key->addKey(QSharedPointer<Fido2ComponentKey>::create(component));
        component.fill('\0');
    } else {
        if (!password.isEmpty()) {
            key->addKey(QSharedPointer<PasswordKey>::create(password));
        }
        if (!m_keyFilePath.isEmpty()) {
            auto fileKey = QSharedPointer<FileKey>::create();
            QString keyError;
            if (!fileKey->load(m_keyFilePath, &keyError)) {
                m_unlockButton->setEnabled(true);
                setStatus(tr("Key file: %1").arg(keyError), true);
                return;
            }
            key->addKey(fileKey);
        }
    }

    // 2) the real unlock (Argon2 / AES-KDF run here: off the interface thread)
    auto future = QtConcurrent::run([&]() {
        auto fresh = QSharedPointer<Database>::create();
        QString openError;
        const bool ok = fresh->open(m_dbPath, key, &openError);
        return std::make_tuple(ok, openError, fresh);
    });
    while (!future.isFinished()) {
        qApp->processEvents(QEventLoop::AllEvents, 50);
    }
    const auto [ok, openError, opened] = future.result();
    m_unlockButton->setEnabled(true);
    if (!ok) {
        if (viaBiometrics) {
            // the stored password no longer opens the database (changed elsewhere): forget it
            Biometrics::removeSecret(biometricId());
            updateBiometricUi();
            setStatus(tr("The stored password no longer works. Unlock with your password."), true);
            return;
        }
        setStatus(tr("Cannot unlock: %1").arg(openError), true);
        return;
    }

    m_db = opened;
    m_password->clear();
    setStatus(QString(), false);
    m_search->clear();
    m_currentGroup = QUuid();
    refreshList();
    refreshCodes();
    refreshSettings();
    updateDirtyUi();
    publishForAutofill();
    publishForWatch();
    m_totpTimer.start();
    m_pages->setCurrentIndex(PageVault);
    restartIdleTimer();
    if (!viaBiometrics) {
        offerBiometrics(password);
    }
}

Group* MainWindow::currentGroup() const
{
    if (!m_db || !m_db->rootGroup()) {
        return nullptr;
    }
    Group* group = m_currentGroup.isNull() ? nullptr : m_db->rootGroup()->findGroupByUuid(m_currentGroup);
    return group ? group : m_db->rootGroup();
}

void MainWindow::refreshList()
{
    m_list->clear();
    Group* current = currentGroup();
    if (!current) {
        return;
    }
    Group* root = m_db->rootGroup();
    const QString filter = m_search->text().trimmed();
    const bool searching = !filter.isEmpty();

    // navigation bar: the title is the group (or the database at the top), the back button names the parent group
    const QString databaseName = QFileInfo(m_displayName.isEmpty() ? m_dbPath : m_displayName).completeBaseName();
    if (searching) {
        m_browseTitle->setText(tr("Search"));
    } else {
        m_browseTitle->setText(current == root ? databaseName : current->name());
    }
    const bool canGoBack = !searching && current != root && current->parentGroup();
    m_backButton->setEnabled(canGoBack);
    if (canGoBack) {
        Group* parent = current->parentGroup();
        const QString parentName = parent == root ? databaseName : parent->name();
        m_backButton->setText(QStringLiteral("‹ ") + elided(parentName, m_backButton, NavSideWidth - 36));
    } else {
        m_backButton->setText(QString());
    }

    if (!searching) {
        QList<Group*> groups = current->children();
        std::sort(groups.begin(), groups.end(), [](const Group* a, const Group* b) {
            return a->name().compare(b->name(), Qt::CaseInsensitive) < 0;
        });
        for (Group* group : groups) {
            if (group->isRecycled()) {
                continue;
            }
            auto* item = new QListWidgetItem(group->name(), m_list);
            item->setData(RoleUuid, group->uuid().toString());
            item->setData(RoleKind, KindGroup);
            item->setData(RoleCount, group->entriesRecursive(false).size());
        }
    }

    QList<Entry*> entries = searching ? root->entriesRecursive(false) : current->entries();
    std::sort(entries.begin(), entries.end(), [](const Entry* a, const Entry* b) {
        return a->title().compare(b->title(), Qt::CaseInsensitive) < 0;
    });
    for (Entry* entry : entries) {
        if (entry->isRecycled()) {
            continue;
        }
        const QString user = entry->username();
        if (searching && !entry->title().contains(filter, Qt::CaseInsensitive)
            && !user.contains(filter, Qt::CaseInsensitive) && !entry->url().contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        QString subtitle = user;
        if (searching && entry->group()) {
            subtitle += (subtitle.isEmpty() ? QString() : QStringLiteral(" · ")) + entry->group()->name();
        }
        auto* item = new QListWidgetItem(entry->title(), m_list);
        item->setData(RoleUuid, entry->uuid().toString());
        item->setData(RoleKind, KindEntry);
        item->setData(RoleSubtitle, subtitle);
        item->setData(RoleHost, SiteIcons::hostOf(entry->url()));
    }
}

void MainWindow::openItem(QListWidgetItem* item)
{
    if (!m_db || !item) {
        return;
    }
    const QUuid uuid = QUuid::fromString(item->data(RoleUuid).toString());
    if (item->data(RoleKind).toInt() == KindGroup) {
        m_currentGroup = uuid;
        m_search->clear();
        refreshList();
        restartIdleTimer();
        return;
    }
    if (Entry* entry = m_db->rootGroup()->findEntryByUuid(uuid)) {
        showEntryDetail(entry);
    }
}

void MainWindow::goBack()
{
    Group* current = currentGroup();
    if (current && current->parentGroup()) {
        m_currentGroup = current->parentGroup()->uuid();
        refreshList();
        restartIdleTimer();
    }
}

void MainWindow::clearDetail()
{
    m_totpCode = nullptr;
    m_totpRemaining = nullptr;
    m_currentEntry = QUuid();
    if (!m_detailLayout) {
        return;
    }
    // deleting the rows also drops the secrets that they hold
    while (QLayoutItem* item = m_detailLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
}

void MainWindow::showEntryDetail(Entry* entry)
{
    clearDetail();
    m_currentEntry = entry->uuid();
    const QUuid uuid = entry->uuid();
    const QString title = entry->title();

    // header: icon, title, group
    auto* icon = new QLabel(m_detailContent);
    icon->setPixmap(iconPixmap(false, title, 76, SiteIcons::instance()->icon(SiteIcons::hostOf(entry->url()))));
    icon->setAlignment(Qt::AlignCenter);
    m_detailLayout->addWidget(icon);
    auto* titleLabel = new QLabel(title, m_detailContent);
    titleLabel->setObjectName(QStringLiteral("detailTitle"));
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setWordWrap(true);
    titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_detailLayout->addWidget(titleLabel);
    if (entry->group()) {
        auto* groupLabel = new QLabel(entry->group()->name(), m_detailContent);
        groupLabel->setObjectName(QStringLiteral("caption"));
        groupLabel->setAlignment(Qt::AlignCenter);
        m_detailLayout->addWidget(groupLabel);
    }

    // fields: tap a row to copy it
    QList<QWidget*> rows;
    const QString user = entry->resolveMultiplePlaceholders(entry->username());
    if (!user.isEmpty()) {
        auto* row = new FieldRow(tr("User name"), user, m_detailContent);
        row->onTap = [this, user] { copyField(user, tr("User name")); };
        rows << row;
    }

    const QString password = entry->resolveMultiplePlaceholders(entry->password());
    if (!password.isEmpty()) {
        const QString mask(10, QChar(0x2022));
        auto* row = new FieldRow(tr("Password"), mask, m_detailContent);
        auto* reveal = new QPushButton(tr("Show"), row);
        reveal->setObjectName(QStringLiteral("reveal"));
        reveal->setCheckable(true);
        const QString showText = tr("Show");
        const QString hideText = tr("Hide");
        connect(reveal, &QPushButton::toggled, row, [row, reveal, password, mask, showText, hideText](bool on) {
            // shown: digits in blue, symbols in orange (same as the generator); hidden: plain dots
            row->valueLabel()->setTextFormat(on ? Qt::RichText : Qt::PlainText);
            row->valueLabel()->setText(on ? coloredPassword(password) : mask);
            reveal->setText(on ? hideText : showText);
        });
        row->addTrailing(reveal);
        row->onTap = [this, password] { copyField(password, tr("Password")); };
        rows << row;
    }

    if (!entry->tagList().isEmpty()) {
        rows << new FieldRow(tr("Tags"), entry->tagList().join(QStringLiteral(", ")), m_detailContent);
    }

    if (entry->hasTotp()) {
        auto* row = new FieldRow(tr("One-time code"), QString(), m_detailContent);
        row->valueLabel()->setStyleSheet(QStringLiteral("font-size: 24px; font-weight: 600;"));
        m_totpCode = row->valueLabel();
        m_totpRemaining = new QLabel(row);
        m_totpRemaining->setObjectName(QStringLiteral("caption"));
        row->addTrailing(m_totpRemaining);
        row->onTap = [this, uuid] {
            if (Entry* e = m_db ? m_db->rootGroup()->findEntryByUuid(uuid) : nullptr) {
                copyField(e->totp(), tr("One-time code"));
            }
        };
        rows << row;
    }

    const QString url = entry->resolveMultiplePlaceholders(entry->url());
    if (!url.isEmpty()) {
        auto* row = new FieldRow(tr("Website"), url, m_detailContent);
        row->onTap = [this, url] { copyField(url, tr("Website")); };
        rows << row;
    }
    if (!rows.isEmpty()) {
        m_detailLayout->addWidget(makeCard(rows, m_detailContent));
    }

    if (!entry->notes().isEmpty()) {
        m_detailLayout->addWidget(makeCard({new FieldRow(tr("Notes"), entry->notes(), m_detailContent)}, m_detailContent));
    }
    if (!entry->historyItems().isEmpty()) {
        auto* historyButton = new QPushButton(tr("History (%1)").arg(entry->historyItems().size()), m_detailContent);
        historyButton->setObjectName(QStringLiteral("secondary"));
        connect(historyButton, &QPushButton::clicked, this, [this] { openHistory(); });
        m_detailLayout->addWidget(historyButton);
    }
    m_detailLayout->addStretch(1);

    if (m_totpCode) {
        updateTotp();
        m_totpTimer.start();
    }
    m_pages->setCurrentIndex(2);
    restartIdleTimer();
}

void MainWindow::updateTotp()
{
    if (!m_db) {
        return;
    }
    if (m_totpCode) {
        Entry* entry = m_db->rootGroup()->findEntryByUuid(m_currentEntry);
        if (entry && entry->hasTotp()) {
            m_totpCode->setText(formatCode(entry->totp()));
            const auto settings = entry->totpSettings();
            const qint64 step = settings ? qint64(settings->step) : 30;
            m_totpRemaining->setText(QStringLiteral("%1 s").arg(step - (QDateTime::currentSecsSinceEpoch() % step)));
        }
    }
    if (m_pages->currentIndex() == PageCodes) {
        updateCodeItems();
    }
}

void MainWindow::copyField(const QString& value, const QString& what)
{
    if (value.isEmpty()) {
        return;
    }
    SecureClipboard::copy(value, prefClipboardSeconds()); // local to this device, expires by itself
    m_lastCopied = value;
    if (prefClipboardSeconds() > 0) {
        m_clipboardTimer.start();
    }
    showToast(tr("%1 copied").arg(what));
    restartIdleTimer();
}

void MainWindow::showToast(const QString& text)
{
    m_toast->setText(text);
    m_toast->adjustSize();
    m_toast->move((width() - m_toast->width()) / 2, height() - m_toast->height() - (m_tabBar->isVisible() ? 150 : 90));
    m_toast->show();
    m_toast->raise();
    m_toastTimer.start();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    positionAddButton();
    if (m_toast && m_toast->isVisible()) {
        m_toast->move((width() - m_toast->width()) / 2, height() - m_toast->height() - (m_tabBar->isVisible() ? 150 : 90));
    }
}

void MainWindow::clearClipboardIfUnchanged()
{
    auto* clipboard = QGuiApplication::clipboard();
    if (!m_lastCopied.isEmpty() && clipboard->text() == m_lastCopied) {
        clipboard->clear();
    }
    m_lastCopied.clear();
}

void MainWindow::lock()
{
    lockNow(true);
}

void MainWindow::lockNow(bool clearClipboard)
{
    if (clearClipboard) {
        clearClipboardIfUnchanged();
    }
    m_idleTimer.stop();
    clearDetail();
    m_currentGroup = QUuid();
    if (m_list) {
        m_list->clear();
    }
    if (m_search) {
        m_search->clear();
    }
    m_totpTimer.stop();
    if (m_codesList) {
        m_codesList->clear();
    }
    m_generated.clear();
    m_editingEntry = QUuid();
    m_db.reset(); // the decrypted database leaves memory
    if (m_pages) {
        m_pages->setCurrentIndex(PageUnlock);
    }
    updateDirtyUi();
    updateBiometricUi();
}

void MainWindow::removeImportedCopy()
{
    // delete the private copies of the chosen files (never anything that is not our own copy)
    removeImportedFile(m_dbPath);
    removeImportedFile(m_keyFilePath);
}

void MainWindow::onApplicationStateChanged(Qt::ApplicationState state)
{
    // the app goes to the background (app switcher, home, another app to paste into): lock at once. The clipboard is
    // left alone: the user is most likely leaving to paste what was just copied, and iOS removes it by itself when
    // the delay chosen in the settings is over.
    if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended) {
        lockNow(false);
    }
}

void MainWindow::restartIdleTimer()
{
    if (m_db && prefLockSeconds() > 0) {
        m_idleTimer.start();
    }
}

void MainWindow::applyPreferences()
{
    const int lockSeconds = prefLockSeconds();
    m_idleTimer.setInterval(qMax(lockSeconds, 1) * 1000);
    if (lockSeconds <= 0) {
        m_idleTimer.stop();
    } else {
        restartIdleTimer();
    }
    m_clipboardTimer.setInterval(qMax(prefClipboardSeconds(), 1) * 1000);
    const int appearance = prefAppearance();
    QGuiApplication::styleHints()->setColorScheme(appearance == 1   ? Qt::ColorScheme::Light
                                                  : appearance == 2 ? Qt::ColorScheme::Dark
                                                                    : Qt::ColorScheme::Unknown);
}

void MainWindow::openTrash()
{
    if (!m_db || !ExtraScreens::trash(this, m_db.data())) {
        refreshSettings();
        return;
    }
    QString error;
    if (!persistChanges(&error)) {
        showToast(tr("Cannot save: %1").arg(error));
    } else {
        showToast(tr("Saved on this device"));
    }
    refreshList();
    refreshCodes();
    refreshSettings();
}

void MainWindow::openHistory()
{
    Entry* entry = (m_db && !m_currentEntry.isNull()) ? m_db->rootGroup()->findEntryByUuid(m_currentEntry) : nullptr;
    if (!entry || !ExtraScreens::history(this, entry)) {
        return;
    }
    QString error;
    if (!persistChanges(&error)) {
        showToast(tr("Cannot save: %1").arg(error));
    } else {
        showToast(tr("Version restored"));
    }
    refreshList();
    refreshCodes();
    showEntryDetail(entry);
}

void MainWindow::openHealth()
{
    if (m_db) {
        ExtraScreens::health(this, m_db.data());
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::TouchBegin
        || event->type() == QEvent::KeyPress) {
        restartIdleTimer();
    }
    return QWidget::eventFilter(watched, event);
}

#ifdef KEEGO_IOS_UI_TEST
#include "autofill/AutoFillVault.h"
namespace
{
    // results of the scripted steps, written to the file named by KEEGO_TEST_LOG
    void testLog(const QString& text)
    {
        const QString path = qEnvironmentVariable("KEEGO_TEST_LOG");
        if (path.isEmpty()) {
            return;
        }
        QFile file(path);
        if (file.open(QIODevice::Append | QIODevice::Text)) {
            file.write(text.toUtf8() + "\n");
        }
    }
} // namespace

// steps, separated by commas: open:N (tap row N), back, search:text, lock, tab:N, gen,
// add:title|user|password|url|totp, edit:N=new title, verify, new (open the empty editor)
void MainWindow::runTestStep(const QString& dbPath, const QString& password, const QString& steps)
{
    if (!dbPath.startsWith(pendingDir())) {
        QDir(pendingDir()).removeRecursively(); // a test starts from a clean state
        m_dirty = false;
    }
    m_dbPath = dbPath;
    m_displayName = QFileInfo(dbPath).fileName();
    m_fileLabel->setText(m_displayName);
    m_password->setText(password);
    unlock();
    testLog(QStringLiteral("unlocked=%1 entries=%2 pending=%3").arg(!m_db.isNull()).arg(m_list->count()).arg(pendingDir()));
    if (!m_db) {
        testLog(QStringLiteral("status: ") + m_status->text());
        return; // the status label shows why
    }
    for (const QString& step : steps.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        if (step.startsWith(QLatin1String("open:"))) {
            openItem(m_list->item(step.mid(5).toInt()));
        } else if (step.startsWith(QLatin1String("search:"))) {
            m_search->setText(step.mid(7));
        } else if (step == QLatin1String("back")) {
            goBack();
        } else if (step == QLatin1String("trash") || step == QLatin1String("health") || step == QLatin1String("history")) {
            // the sheets run their own event loop: open them after this step so a screenshot can show them
            QTimer::singleShot(300, this, [this, step] {
                if (step == QLatin1String("trash")) {
                    openTrash();
                } else if (step == QLatin1String("health")) {
                    openHealth();
                } else {
                    openHistory();
                }
            });
        } else if (step == QLatin1String("reveal")) {
            // press "Show" on the password row of the open entry
            const auto buttons = m_detailContent->findChildren<QPushButton*>(QStringLiteral("reveal"));
            for (QPushButton* button : buttons) {
                button->setChecked(true);
            }
        } else if (step.startsWith(QLatin1String("tab:"))) {
            selectTab(step.mid(4).toInt());
        } else if (step == QLatin1String("gen")) {
            regeneratePassword();
        } else if (step == QLatin1String("copy")) {
            // test only: copy a fixed value the way a tap on a field does, then say what the clipboard holds
            copyField(QStringLiteral("KEEGO-CLIP-TEST-7391"), QStringLiteral("Test value"));
            testLog(QStringLiteral("copied; clipboard now: '%1'").arg(QGuiApplication::clipboard()->text()));
        } else if (step == QLatin1String("new")) {
            openEditor(QUuid());
            m_edTitle->setText(QStringLiteral("Exemple"));
            m_edUser->setText(QStringLiteral("alice"));
            m_edPassword->setText(QStringLiteral("S3cret!"));
        } else if (step.startsWith(QLatin1String("add:"))) {
            const QStringList f = step.mid(4).split(QLatin1Char('|'));
            openEditor(QUuid());
            m_edTitle->setText(f.value(0));
            m_edUser->setText(f.value(1));
            m_edPassword->setText(f.value(2));
            m_edUrl->setText(f.value(3));
            m_edTotp->setText(f.value(4));
            saveEditor();
            testLog(QStringLiteral("add %1: error='%2' dirty=%3 file=%4").arg(f.value(0), m_edError->isVisible() ? m_edError->text() : QString()).arg(m_dirty).arg(m_dbPath));
        } else if (step.startsWith(QLatin1String("edit:"))) {
            const QStringList f = step.mid(5).split(QLatin1Char('='));
            if (QListWidgetItem* item = m_list->item(f.value(0).toInt())) {
                openEditor(QUuid::fromString(item->data(RoleUuid).toString()));
                m_edTitle->setText(f.value(1));
                saveEditor();
                testLog(QStringLiteral("edit -> %1: error='%2'").arg(f.value(1), m_edError->isVisible() ? m_edError->text() : QString()));
            }
        } else if (step == QLatin1String("icons:on") || step == QLatin1String("icons:off")) {
            SiteIcons::instance()->setEnabled(step.endsWith(QLatin1String("on")));
            refreshList();
            refreshCodes();
        } else if (step.startsWith(QLatin1String("af:"))) {
            // what the AutoFill extension would show for this website
            AutoFillVault vault;
            QString problem;
            const bool opened = vault.open(m_dbPath, password, &problem);
            QStringList matched;
            for (const VaultEntry& entry : vault.entries()) {
                if (AutoFillVault::hostMatches(entry.host, AutoFillVault::hostOf(step.mid(3)))) {
                    matched << entry.title + QStringLiteral(" / ") + entry.username
                                   + QStringLiteral(" / pw=%1 / totp=%2").arg(vault.password(entry.uuid).size()).arg(vault.totp(entry.uuid).size());
                }
            }
            testLog(QStringLiteral("af %1: opened=%2 %3 entries=%4 matches=[%5]")
                        .arg(step.mid(3)).arg(opened).arg(problem).arg(vault.entries().size()).arg(matched.join(QStringLiteral("; "))));
        } else if (step.startsWith(QLatin1String("qr:")) || step.startsWith(QLatin1String("qrnew:"))) {
            const bool isNew = step.startsWith(QLatin1String("qrnew:"));
            const QString text = QrScanner::decodeImageFile(step.mid(step.indexOf(QLatin1Char(':')) + 1));
            QString problem;
            const QList<OtpQr::Account> found = OtpQr::parse(text, &problem);
            QStringList described;
            for (const OtpQr::Account& one : found) {
                described << one.issuer + QStringLiteral("|") + one.account + QStringLiteral("|") + one.uri;
            }
            testLog(QStringLiteral("qr decoded=%1 accounts=%2 problem='%3' [%4]")
                        .arg(!text.isEmpty()).arg(found.size()).arg(problem, described.join(QStringLiteral(" ; "))));
            if (found.size() == 1) {
                handleScannedOtp(text, isNew);
                testLog(QStringLiteral("qr editor: title='%1' user='%2' totp='%3'").arg(m_edTitle->text(), m_edUser->text(), m_edTotp->text()));
            }
        } else if (step == QLatin1String("save")) {
            saveEditor();
            testLog(QStringLiteral("save: dirty=%1 error='%2'").arg(m_dirty).arg(m_edError->isVisible() ? m_edError->text() : QString()));
        } else if (step == QLatin1String("watch:status")) {
            const WatchSync::State s = WatchSync::state();
            testLog(QStringLiteral("watch supported=%1 activated=%2 paired=%3 installed=%4 enabled=%5")
                        .arg(s.supported).arg(s.activated).arg(s.paired).arg(s.installed).arg(WatchSync::enabled()));
        } else if (step == QLatin1String("watch:payload")) {
            // test only: what would be sent, and the code of the KEEGO core for each account at a fixed time
            QFile out(qEnvironmentVariable("KEEGO_TEST_PAYLOAD"));
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                out.write(watchPayload());
            }
            QStringList codes;
            for (Entry* entry : m_db->rootGroup()->entriesRecursive(false)) {
                if (!entry->isRecycled() && entry->hasTotp() && entry->totpSettings()) {
                    codes << entry->uuid().toString(QUuid::WithoutBraces) + QLatin1Char('=')
                                 + Totp::generateTotp(entry->totpSettings(), nullptr, 1700000000);
                }
            }
            testLog(QStringLiteral("core codes at 1700000000: %1").arg(codes.join(QLatin1Char(' '))));
        } else if (step == QLatin1String("watch:on")) {
            WatchSync::setEnabled(true);
            publishForWatch();
            updateWatchUi();
            testLog(QStringLiteral("watch on"));
        } else if (step == QLatin1String("watch:off")) {
            WatchSync::setEnabled(false);
            WatchSync::push(QByteArrayLiteral("[]"));
            updateWatchUi();
            testLog(QStringLiteral("watch off"));
        } else if (step == QLatin1String("bio:status")) {
            testLog(QStringLiteral("bio available=%1 kind=%2 has=%3 id=%4")
                        .arg(Biometrics::available()).arg(Biometrics::kindName()).arg(Biometrics::hasSecret(biometricId())).arg(biometricId()));
        } else if (step == QLatin1String("bio:store")) {
            QString problem;
            const bool stored = Biometrics::storeSecret(biometricId(), QStringLiteral("Test-Passw0rd"), &problem);
            testLog(QStringLiteral("bio store ok=%1 problem=%2 has=%3").arg(stored).arg(problem).arg(Biometrics::hasSecret(biometricId())));
        } else if (step == QLatin1String("bio:read")) {
            Biometrics::readSecret(biometricId(), QStringLiteral("test"), [](bool ok, const QString& secret, const QString& problem) {
                testLog(QStringLiteral("bio read ok=%1 secretLength=%2 problem=%3").arg(ok).arg(secret.size()).arg(problem));
            });
        } else if (step == QLatin1String("bio:remove")) {
            Biometrics::removeSecret(biometricId());
            testLog(QStringLiteral("bio removed has=%1").arg(Biometrics::hasSecret(biometricId())));
        } else if (step == QLatin1String("verify")) {
            QString problem;
            testLog(verifySavedCopy(&problem) ? QStringLiteral("verify ok") : QStringLiteral("verify FAILED: ") + problem);
        } else if (step == QLatin1String("lock")) {
            lock();
        }
    }
    testLog(QStringLiteral("done entries=%1").arg(m_db ? m_db->rootGroup()->entriesRecursive(false).size() : -1));
}
#endif
