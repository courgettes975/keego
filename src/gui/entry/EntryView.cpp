/*
 * Copyright (C) 2025 KeePassXC Team <team@keepassxc.org>
 * Copyright (C) 2010 Felix Geyer <debfx@fobos.de>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 or (at your option)
 * version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "EntryView.h"

#include <QAccessible>
#include <QActionGroup>
#include <QDrag>
#include <QGuiApplication>
#include <QHeaderView>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QRegularExpression>
#include <QShortcut>
#include <QApplication>
#include <QDateTime>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QWindow>

#include "core/Entry.h"
#include "core/Totp.h"
#include "gui/entry/EntryAvatar.h"
#include "gui/Application.h"
#include "gui/Icons.h"
#include "gui/SortFilterHideProxyModel.h"

#define ICON_ONLY_SECTION_SIZE 26

class PasswordStrengthItemDelegate : public QStyledItemDelegate
{
public:
    explicit PasswordStrengthItemDelegate(QObject* parent)
        : QStyledItemDelegate(parent) {};

    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        auto value = index.data(Qt::DecorationRole);
        if (value.isValid() && value.type() == QVariant::Color && option->rect.width() > 0) {
            // Rebuild the password strength icon to add a dark border
            QColor pen(Qt::black);
            if (option->widget) {
                pen = option->widget->palette().color(QPalette::Shadow);
            }
            auto size = option->decorationSize;
            QImage image(size.width(), size.height(), QImage::Format_ARGB32_Premultiplied);
            QPainter p(&image);
            p.setBrush(value.value<QColor>());
            p.setPen(pen);
            p.drawRect(0, 0, size.width() - 1, size.height() - 1);
            option->icon = QIcon(QPixmap::fromImage(image));
        }
    }
};

namespace
{
    constexpr int CARD_HEIGHT = 56;

    // KEEGO: paints the Title column as a card when the KEEGO themes are active, and as usual otherwise
    class EntryCardDelegate : public QStyledItemDelegate
    {
    public:
        explicit EntryCardDelegate(EntryView* view)
            : QStyledItemDelegate(view)
            , m_view(view)
        {
        }

        void setCardMode(bool on)
        {
            m_card = on;
        }

        QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
        {
            auto size = QStyledItemDelegate::sizeHint(option, index);
            if (m_card) {
                size.setHeight(qMax(size.height(), CARD_HEIGHT));
            }
            return size;
        }

        void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
        {
            if (!m_card) {
                QStyledItemDelegate::paint(painter, option, index);
                return;
            }

            // background, selection and focus come from the style; the content is drawn below
            QStyleOptionViewItem opt(option);
            initStyleOption(&opt, index);
            const QString title = opt.text;
            opt.text.clear();
            opt.icon = QIcon();
            opt.features &= ~(QStyleOptionViewItem::HasDecoration | QStyleOptionViewItem::HasDisplay);
            const QWidget* widget = opt.widget;
            QStyle* style = widget ? widget->style() : QApplication::style();
            style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

            const Entry* entry = m_view->entryFromIndex(index);
            const bool selected = opt.state & QStyle::State_Selected;
            const auto group = (opt.state & QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
            const QColor main = opt.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
            QColor muted = main;
            muted.setAlpha(selected ? 200 : 150);

            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setRenderHint(QPainter::TextAntialiasing, true);

            const QRect rect = opt.rect;
            const int padding = 10;
            const int diameter = 34;
            const QRect avatar(rect.left() + padding, rect.top() + (rect.height() - diameter) / 2, diameter, diameter);
            drawAvatar(painter, avatar, title, entry, opt);

            // one-time code on the right: shown for the selected entry only, a small clock for the others
            int rightEdge = rect.right() - padding;
            if (entry && entry->hasTotp()) {
                if (selected) {
                    rightEdge -= drawCode(painter, rect, rightEdge, entry, opt) + padding;
                } else {
                    drawClock(painter, QPoint(rightEdge - 7, rect.center().y()), muted);
                    rightEdge -= 14 + padding;
                }
            }

            // two lines: the title, then the user name (or the address when there is no user name)
            QString subtitle = index.sibling(index.row(), EntryModel::Username).data(Qt::DisplayRole).toString();
            if (subtitle.isEmpty()) {
                subtitle = index.sibling(index.row(), EntryModel::Url).data(Qt::DisplayRole).toString();
            }
            QFont titleFont = opt.font;
            titleFont.setWeight(QFont::DemiBold);
            QFont subtitleFont = opt.font;
            subtitleFont.setPointSizeF(qMax(7.0, opt.font.pointSizeF() - 1.0));
            const QFontMetrics titleMetrics(titleFont);
            const QFontMetrics subtitleMetrics(subtitleFont);
            const int left = avatar.right() + 12;
            const int width = qMax(0, rightEdge - left);
            const int total = titleMetrics.height() + subtitleMetrics.height() + 2;
            const int top = rect.top() + (rect.height() - total) / 2;

            painter->setFont(titleFont);
            painter->setPen(main);
            painter->drawText(QRect(left, top, width, titleMetrics.height()),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              titleMetrics.elidedText(title, Qt::ElideRight, width));
            painter->setFont(subtitleFont);
            painter->setPen(muted);
            painter->drawText(QRect(left, top + titleMetrics.height() + 2, width, subtitleMetrics.height()),
                              Qt::AlignLeft | Qt::AlignVCenter,
                              subtitleMetrics.elidedText(subtitle, Qt::ElideRight, width));
            painter->restore();
        }

    private:
        static void drawAvatar(QPainter* painter,
                               const QRect& area,
                               const QString& title,
                               const Entry* entry,
                               const QStyleOptionViewItem& opt)
        {
            if (entry && !entry->iconUuid().isNull()) {
                // an icon the user chose: keep it
                painter->setPen(Qt::NoPen);
                painter->setBrush(opt.palette.color(QPalette::Base));
                painter->drawEllipse(area);
                const auto pixmap = Icons::entryIconPixmap(entry);
                const QSize target(area.width() * 2 / 3, area.height() * 2 / 3);
                const auto scaled = pixmap.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                painter->drawPixmap(area.center().x() - scaled.width() / 2,
                                    area.center().y() - scaled.height() / 2,
                                    scaled);
                return;
            }
            // otherwise a coloured disc with the initials, the colour following the title
            const auto color = EntryAvatar::color(title);
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            painter->drawEllipse(area);
            QFont font = opt.font;
            font.setWeight(QFont::Bold);
            painter->setFont(font);
            painter->setPen(Qt::white);
            painter->drawText(area, Qt::AlignCenter, EntryAvatar::initials(title));
        }

        // returns the width used
        static int drawCode(QPainter* painter,
                            const QRect& rect,
                            int rightEdge,
                            const Entry* entry,
                            const QStyleOptionViewItem& opt)
        {
            bool valid = false;
            QString code = entry->totp(&valid);
            if (!valid || code.isEmpty()) {
                return 0;
            }
            const auto settings = entry->totpSettings();
            const uint step = (settings && settings->step) ? settings->step : Totp::DEFAULT_STEP;
            const uint left = step - static_cast<uint>(QDateTime::currentSecsSinceEpoch() % step);
            if (code.size() == 6) {
                code = code.left(3) + " " + code.mid(3);
            } else if (code.size() == 8) {
                code = code.left(4) + " " + code.mid(4);
            }
            QFont font = opt.font;
            font.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Menlo"), QStringLiteral("monospace")});
            font.setWeight(QFont::Bold);
            const QFontMetrics metrics(font);
            const int width = metrics.horizontalAdvance(code);
            painter->setFont(font);
            // the code turns red in its last seconds
            painter->setPen(left <= 5 ? QColor(0xFF, 0xC9, 0xC0) : opt.palette.color(QPalette::HighlightedText));
            painter->drawText(QRect(rightEdge - width, rect.top(), width, rect.height()),
                              Qt::AlignRight | Qt::AlignVCenter,
                              code);
            return width;
        }

        static void drawClock(QPainter* painter, const QPoint& center, const QColor& color)
        {
            painter->setPen(QPen(color, 1.4));
            painter->setBrush(Qt::NoBrush);
            painter->drawEllipse(center, 6, 6);
            painter->drawLine(center, center + QPoint(0, -4));
            painter->drawLine(center, center + QPoint(3, 1));
        }

        EntryView* const m_view;
        bool m_card = false;
    };
} // namespace

EntryView::EntryView(QWidget* parent)
    : QTreeView(parent)
    , m_model(new EntryModel(this))
    , m_sortModel(new SortFilterHideProxyModel(this))
    , m_lastIndex(-1)
    , m_lastOrder(Qt::AscendingOrder)
    , m_headerMenu(new QMenu(this))
{
    m_sortModel->setSourceModel(m_model);
    m_sortModel->setDynamicSortFilter(true);
    m_sortModel->setSortLocaleAware(true);
    m_sortModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    // Use Qt::UserRole as sort role, see EntryModel::data()
    m_sortModel->setSortRole(Qt::UserRole);
    QTreeView::setModel(m_sortModel);
    QTreeView::setItemDelegateForColumn(EntryModel::PasswordStrength, new PasswordStrengthItemDelegate(this));
    m_cardDelegate = new EntryCardDelegate(this);
    QTreeView::setItemDelegateForColumn(EntryModel::Title, m_cardDelegate);
    // repaints once a second so that the one-time code of the selected entry runs live in card mode
    m_cardTimer = new QTimer(this);
    m_cardTimer->setInterval(1000);
    connect(m_cardTimer, &QTimer::timeout, viewport(), qOverload<>(&QWidget::update));

    setUniformRowHeights(true);
    setRootIsDecorated(false);
    setAlternatingRowColors(true);
    setDragEnabled(true);
    setSortingEnabled(true);
    setSelectionMode(QAbstractItemView::ExtendedSelection);

    // QAbstractItemView::startDrag() uses this property as the default drag action
    setDefaultDropAction(Qt::MoveAction);

    connect(this, SIGNAL(doubleClicked(QModelIndex)), SLOT(emitEntryActivated(QModelIndex)));
    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        emit entrySelectionChanged(currentEntry());
    });

    new QShortcut(Qt::CTRL | Qt::Key_F10, this, SLOT(contextMenuShortcutPressed()), nullptr, Qt::WidgetShortcut);
    new QShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_J, this, SLOT(jumpToGroupShortcut()), nullptr, Qt::WidgetShortcut);

    resetViewToDefaults();

    // Actions to toggle column visibility, each carrying the corresponding
    // column index as data
    m_columnActions = new QActionGroup(this);
    m_columnActions->setExclusive(false);
    for (int visualIndex = 0; visualIndex < header()->count(); ++visualIndex) {
        int logicalIndex = header()->logicalIndex(visualIndex);
        auto caption = m_model->headerData(logicalIndex, Qt::Horizontal, Qt::DisplayRole);
        if (!caption.isValid()) {
            caption = m_model->headerData(logicalIndex, Qt::Horizontal, Qt::ToolTipRole);
            if (!caption.isValid()) {
                // Ignored column, skip it
                continue;
            }
        }

        auto action = m_headerMenu->addAction(caption.toString());
        action->setCheckable(true);
        action->setData(logicalIndex);
        m_columnActions->addAction(action);
    }
    connect(m_columnActions, SIGNAL(triggered(QAction*)), this, SLOT(toggleColumnVisibility(QAction*)));

    m_headerMenu->addSeparator();
    m_headerMenu->addAction(tr("Fit to window"), this, SLOT(fitColumnsToWindow()));
    m_headerMenu->addAction(tr("Fit to contents"), this, SLOT(fitColumnsToContents()));
    m_headerMenu->addSeparator();
    m_headerMenu->addAction(tr("Reset to defaults"), this, SLOT(resetViewToDefaults()));

    header()->setDefaultSectionSize(100);
    header()->setStretchLastSection(false);
    header()->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(header(), SIGNAL(customContextMenuRequested(QPoint)), SLOT(showHeaderMenu(QPoint)));
    connect(header(), SIGNAL(sectionCountChanged(int, int)), SIGNAL(viewStateChanged()));
    connect(header(), SIGNAL(sectionMoved(int, int, int)), SIGNAL(viewStateChanged()));
    connect(header(), SIGNAL(sectionResized(int, int, int)), SIGNAL(viewStateChanged()));
    connect(header(), SIGNAL(sortIndicatorChanged(int, Qt::SortOrder)), SLOT(sortIndicatorChanged(int, Qt::SortOrder)));

    applyCardMode();
    connect(kpxcApp, &Application::themeChanged, this, &EntryView::applyCardMode);
}

void EntryView::applyCardMode()
{
    setCardMode(config()->get(Config::GUI_ApplicationTheme).toString().startsWith(QLatin1String("keego-")));
}

void EntryView::setCardMode(bool on)
{
    if (on == m_cardMode) {
        return;
    }
    auto* delegate = static_cast<EntryCardDelegate*>(m_cardDelegate);
    if (on) {
        m_classicState = header()->saveState();
        m_cardMode = true;
        delegate->setCardMode(true);
        for (int i = 0; i < header()->count(); ++i) {
            if (i != EntryModel::Title) {
                header()->hideSection(i);
            }
        }
        header()->showSection(EntryModel::Title);
        header()->setStretchLastSection(true);
        m_cardTimer->start();
    } else {
        m_cardMode = false;
        delegate->setCardMode(false);
        m_cardTimer->stop();
        header()->setStretchLastSection(false);
        if (!m_classicState.isEmpty()) {
            header()->setSortIndicator(-1, Qt::AscendingOrder);
            header()->restoreState(m_classicState);
        }
        resetFixedColumns();
        onHeaderChanged();
    }
    doItemsLayout();
    viewport()->update();
}


void EntryView::contextMenuShortcutPressed()
{
    auto index = currentIndex();
    if (hasFocus() && index.isValid()) {
        emit customContextMenuRequested(visualRect(index).bottomLeft());
    }
}

void EntryView::sortIndicatorChanged(int logicalIndex, Qt::SortOrder order)
{
    int oldIndex = m_lastIndex;
    m_lastIndex = logicalIndex;
    Qt::SortOrder oldOrder = m_lastOrder;
    m_lastOrder = order;

    if (oldIndex == logicalIndex // same index
        && oldOrder == Qt::DescendingOrder // old order is descending
        && order == Qt::AscendingOrder) // new order is ascending
    {
        // a change from descending to ascending on the same column occurred
        // this sets the header into no sort order
        header()->setSortIndicator(-1, Qt::AscendingOrder);
        // do not emit any signals,  header()->setSortIndicator recursively calls this
        // function and the signals are emitted in the else part
    } else {
        // emit entrySelectionChanged even though the selection did not really change
        // this triggers the evaluation of the menu activation and anyway, the position
        // of the selected entry within the widget did change
        emit entrySelectionChanged(currentEntry());
        emit viewStateChanged();
    }

    header()->setSortIndicatorShown(true);
    resetFixedColumns();
}

void EntryView::keyPressEvent(QKeyEvent* event)
{
    if ((event->key() == Qt::Key_Enter || event->key() == Qt::Key_Return) && currentIndex().isValid()) {
        emitEntryActivated(currentIndex());
#ifdef Q_OS_MACOS
        // Pressing return does not emit the QTreeView::activated signal on mac os
        emit activated(currentIndex());
#endif
    }

    int last = m_model->rowCount() - 1;
    if (last > 0) {
        QAccessibleEvent accessibleEvent(this, QAccessible::PageChanged);
        if (event->key() == Qt::Key_Up && currentIndex().row() == 0) {
            QModelIndex index = m_sortModel->mapToSource(m_sortModel->index(last, 0));
            setCurrentEntry(m_model->entryFromIndex(index));
            QAccessible::updateAccessibility(&accessibleEvent);
            return;
        }

        if (event->key() == Qt::Key_Down && currentIndex().row() == last) {
            QModelIndex index = m_sortModel->mapToSource(m_sortModel->index(0, 0));
            setCurrentEntry(m_model->entryFromIndex(index));
            QAccessible::updateAccessibility(&accessibleEvent);
            return;
        }
    }

    QTreeView::keyPressEvent(event);
}

void EntryView::focusInEvent(QFocusEvent* event)
{
    emit entrySelectionChanged(currentEntry());
    QTreeView::focusInEvent(event);
}

void EntryView::displayGroup(Group* group)
{
    m_model->setGroup(group);
    header()->hideSection(EntryModel::ParentGroup);
    setFirstEntryActive();
    m_inSearchMode = false;
}

void EntryView::displaySearch(const QList<Entry*>& entries)
{
    m_model->setEntries(entries);
    header()->showSection(EntryModel::ParentGroup);

    setFirstEntryActive();

    // Reset sort column to 'Group', overrides DatabaseWidgetStateSync
    m_sortModel->sort(EntryModel::ParentGroup, Qt::AscendingOrder);
    sortByColumn(EntryModel::ParentGroup, Qt::AscendingOrder);

    m_inSearchMode = true;
}

void EntryView::setFirstEntryActive()
{
    if (m_model->rowCount() > 0) {
        QModelIndex index = m_sortModel->mapToSource(m_sortModel->index(0, 0));
        setCurrentEntry(m_model->entryFromIndex(index));
    } else {
        emit entrySelectionChanged(currentEntry());
    }
}

bool EntryView::inSearchMode()
{
    return m_inSearchMode;
}

bool EntryView::isSorted()
{
    return header()->sortIndicatorSection() != -1;
}

void EntryView::emitEntryActivated(const QModelIndex& index)
{
    Entry* entry = entryFromIndex(index);
    emit entryActivated(entry, static_cast<EntryModel::ModelColumn>(m_sortModel->mapToSource(index).column()));
}

void EntryView::setModel(QAbstractItemModel* model)
{
    Q_UNUSED(model);
    Q_ASSERT(false);
}

Entry* EntryView::currentEntry()
{
    QModelIndexList list = selectionModel()->selectedRows();
    if (list.size() == 1) {
        return m_model->entryFromIndex(m_sortModel->mapToSource(list.first()));
    } else {
        return nullptr;
    }
}

QList<Entry*> EntryView::selectedEntries()
{
    QList<Entry*> list;
    for (auto row : selectionModel()->selectedRows()) {
        list.append(m_model->entryFromIndex(m_sortModel->mapToSource(row)));
    }
    return list;
}

int EntryView::numberOfSelectedEntries()
{
    return selectionModel()->selectedRows().size();
}

void EntryView::setCurrentEntry(Entry* entry)
{
    auto index = m_model->indexFromEntry(entry);
    if (index.isValid()) {
        selectionModel()->setCurrentIndex(m_sortModel->mapFromSource(index),
                                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
}

Entry* EntryView::entryFromIndex(const QModelIndex& index)
{
    if (index.isValid()) {
        return m_model->entryFromIndex(m_sortModel->mapToSource(index));
    } else {
        return nullptr;
    }
}

QModelIndex EntryView::indexFromEntry(Entry* entry)
{
    return m_sortModel->mapFromSource(m_model->indexFromEntry(entry));
}

int EntryView::currentEntryIndex()
{
    QModelIndexList list = selectionModel()->selectedRows();
    if (list.size() == 1) {
        auto index = m_sortModel->mapToSource(list.first());
        return index.row();
    } else {
        return -1;
    }
}

/**
 * Get current view state
 */
QByteArray EntryView::viewState() const
{
    // KEEGO: while the cards are shown, the columns the user chose are the ones that are stored
    if (m_cardMode && !m_classicState.isEmpty()) {
        return m_classicState;
    }
    return header()->saveState();
}

/**
 * Set view state
 */
bool EntryView::setViewState(const QByteArray& state)
{
    // Reset to unsorted first (https://bugreports.qt.io/browse/QTBUG-86694)
    header()->setSortIndicator(-1, Qt::AscendingOrder);
    bool status = header()->restoreState(state);
    resetFixedColumns();
    m_columnsNeedRelayout = state.isEmpty();
    onHeaderChanged();
    if (m_cardMode) {
        // the restored columns are kept aside, the list stays in card form
        m_classicState = header()->saveState();
        for (int i = 0; i < header()->count(); ++i) {
            if (i != EntryModel::Title) {
                header()->hideSection(i);
            }
        }
        header()->showSection(EntryModel::Title);
        header()->setStretchLastSection(true);
    }
    return status;
}

/**
 * Sync checkable menu actions to current state and display header context
 * menu at specified position
 */
void EntryView::showHeaderMenu(const QPoint& position)
{
    const QList<QAction*> actions = m_columnActions->actions();
    for (auto& action : actions) {
        Q_ASSERT(static_cast<QMetaType::Type>(action->data().type()) == QMetaType::Int);
        if (static_cast<QMetaType::Type>(action->data().type()) != QMetaType::Int) {
            continue;
        }
        int columnIndex = action->data().toInt();
        action->setChecked(!isColumnHidden(columnIndex));
    }
    actions[EntryModel::ParentGroup]->setVisible(inSearchMode());

    m_headerMenu->popup(mapToGlobal(position));
}

/**
 * Toggle visibility of column referenced by triggering action
 */
void EntryView::toggleColumnVisibility(QAction* action)
{
    // Verify action carries a column index as data. Since QVariant.toInt()
    // below will accept anything that's interpretable as int, perform a type
    // check here to make sure data actually IS int
    Q_ASSERT(static_cast<QMetaType::Type>(action->data().type()) == QMetaType::Int);
    if (static_cast<QMetaType::Type>(action->data().type()) != QMetaType::Int) {
        return;
    }

    // Toggle column visibility. Visible columns will only be hidden if at
    // least one visible column remains, as the table header will disappear
    // entirely when all columns are hidden
    int columnIndex = action->data().toInt();
    if (columnIndex == EntryModel::Color) {
        m_model->setBackgroundColorVisible(!action->isChecked());
    }
    if (action->isChecked()) {
        header()->showSection(columnIndex);
        if (header()->sectionSize(columnIndex) == 0) {
            header()->resizeSection(columnIndex, header()->defaultSectionSize());
        }
        resetFixedColumns();
        return;
    }
    if ((header()->count() - header()->hiddenSectionCount()) > 1) {
        header()->hideSection(columnIndex);
        return;
    }
    action->setChecked(true);
}

/**
 * Resize columns to fit all visible columns within the available space
 *
 * NOTE:
 * If EntryView::resizeEvent() is overridden at some point in the future,
 * its implementation MUST call the corresponding parent method using
 * 'QTreeView::resizeEvent(event)'. Without this, fitting to window will
 * be broken and/or work unreliably (stumbled upon during testing)
 *
 * NOTE:
 * Testing showed that it is absolutely necessary to emit signal 'viewState
 * Changed' here. Without this, an incomplete view state might get saved by
 * 'DatabaseWidgetStateSync' (e.g. only some columns resized)
 */
void EntryView::fitColumnsToWindow()
{
    header()->setSectionResizeMode(QHeaderView::Stretch);
    resetFixedColumns();
    QCoreApplication::processEvents();
    header()->setSectionResizeMode(QHeaderView::Interactive);
    resetFixedColumns();
    emit viewStateChanged();
}

/**
 * Resize columns to fit current table contents, i.e. make all contents
 * entirely visible
 */
void EntryView::fitColumnsToContents()
{
    header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    resetFixedColumns();
    QCoreApplication::processEvents();
    header()->setSectionResizeMode(QHeaderView::Interactive);
    resetFixedColumns();
    emit viewStateChanged();
}

/**
 * Mark icon-only columns as fixed and resize them to icon-only section size
 */
void EntryView::resetFixedColumns()
{
    for (const auto& col : {EntryModel::Paperclip, EntryModel::Totp, EntryModel::PasswordStrength}) {
        if (!isColumnHidden(col)) {
            header()->setSectionResizeMode(col, QHeaderView::Fixed);

            // Increase column width, if sorting, to accommodate icon and arrow
            auto width = ICON_ONLY_SECTION_SIZE;
            if (header()->sortIndicatorSection() == col
                && config()->get(Config::GUI_ApplicationTheme).toString() != "classic") {
                width += 18;
            }
            header()->resizeSection(col, width);
        }
    }
    header()->setMinimumSectionSize(1);
    header()->resizeSection(EntryModel::Color, ICON_ONLY_SECTION_SIZE);
}

/**
 * Reset item view to defaults.
 */
void EntryView::resetViewToDefaults()
{
    // Reduce number of columns that are shown by default
    if (m_inSearchMode) {
        header()->showSection(EntryModel::ParentGroup);
    } else {
        header()->hideSection(EntryModel::ParentGroup);
    }
    header()->showSection(EntryModel::Title);
    header()->showSection(EntryModel::Username);
    header()->showSection(EntryModel::Url);
    header()->showSection(EntryModel::Notes);
    header()->showSection(EntryModel::Modified);
    header()->showSection(EntryModel::Paperclip);
    header()->showSection(EntryModel::Totp);

    header()->hideSection(EntryModel::Password);
    header()->hideSection(EntryModel::Expires);
    header()->hideSection(EntryModel::Created);
    header()->hideSection(EntryModel::Attachments);
    header()->hideSection(EntryModel::Size);
    header()->hideSection(EntryModel::PasswordStrength);
    header()->hideSection(EntryModel::Color);
    header()->hideSection(EntryModel::ParentGroupPath);
    onHeaderChanged();

    // Reset column order to logical indices
    for (int i = 0; i < header()->count(); ++i) {
        header()->moveSection(header()->visualIndex(i), i);
    }

    // Reorder some columns
    header()->moveSection(header()->visualIndex(EntryModel::Paperclip), 1);
    header()->moveSection(header()->visualIndex(EntryModel::Totp), 2);

    // Sort by title or group (depending on the mode)
    m_sortModel->sort(EntryModel::Title, Qt::AscendingOrder);
    sortByColumn(EntryModel::Title, Qt::AscendingOrder);

    if (m_inSearchMode) {
        m_sortModel->sort(EntryModel::ParentGroup, Qt::AscendingOrder);
        sortByColumn(EntryModel::ParentGroup, Qt::AscendingOrder);
    }

    // The following call only relayouts reliably if the widget has been shown
    // already, so only do it if the widget is visible and let showEvent() handle
    // the initial default layout.
    if (isVisible()) {
        fitColumnsToWindow();
    }
}

void EntryView::onHeaderChanged()
{
    m_model->setBackgroundColorVisible(isColumnHidden(EntryModel::Color));
    // Force hide accessed column
    header()->hideSection(EntryModel::Accessed);
}

void EntryView::showEvent(QShowEvent* event)
{
    QTreeView::showEvent(event);

    // Check if header columns need to be resized to sensible defaults.
    // This is only needed if no previous view state has been loaded.
    if (m_columnsNeedRelayout) {
        fitColumnsToWindow();
        m_columnsNeedRelayout = false;
    }
}

void EntryView::startDrag(Qt::DropActions supportedActions)
{
    auto selectedIndexes = selectionModel()->selectedRows(EntryModel::Title);
    if (selectedIndexes.isEmpty()) {
        return;
    }

    // Create a mime data object for the selected rows
    auto mimeData = m_sortModel->mimeData(selectedIndexes);
    if (!mimeData) {
        return;
    }

    // Create a temporary list widget to display the dragged items
    int i = 0;
    QListWidget listWidget;
    for (auto& index : selectedIndexes) {
        if (++i > 4) {
            int remaining = selectedIndexes.size() - i + 1;
            listWidget.addItem(tr("+ %1 entry(s)...", "", remaining).arg(remaining));
            break;
        }

        QIcon icon;
        icon.addPixmap(m_sortModel->data(index, Qt::DecorationRole).value<QPixmap>());

        auto item = new QListWidgetItem;
        item->setText(m_sortModel->data(index, Qt::DisplayRole).toString());
        item->setIcon(icon);
        listWidget.addItem(item);
    }

    listWidget.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listWidget.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listWidget.setStyleSheet("QListWidget { background-color: palette(highlight); border: 1px solid palette(dark); "
                             "padding: 4px; color: palette(highlighted-text); }");
    auto width = listWidget.sizeHintForColumn(0) + 2 * listWidget.frameWidth();
    auto height = listWidget.sizeHintForRow(0) * listWidget.count() + 2 * listWidget.frameWidth();
    listWidget.setFixedWidth(width);
    listWidget.setFixedHeight(height);

    // Grab the screen pixel ratio where the window resides
    // TODO: Use direct call to screen() when moving to Qt 6
    auto screen = QGuiApplication::screenAt(window()->geometry().center());
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }

    auto pixelRatio = screen->devicePixelRatio();

    // Render the list widget to a pixmap
    QPixmap pixmap(QSize(width, height) * pixelRatio);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(pixelRatio);
    listWidget.render(&pixmap);

    // Create a drag object and start the drag
    auto drag = new QDrag(this);
    drag->setMimeData(mimeData);
    drag->setPixmap(pixmap);
    drag->exec(supportedActions, defaultDropAction());
}

bool EntryView::isColumnHidden(int logicalIndex)
{
    return header()->isSectionHidden(logicalIndex) || header()->sectionSize(logicalIndex) == 0;
}

void EntryView::jumpToGroupShortcut()
{
    // Only allow jump to group in search mode
    if (!inSearchMode()) {
        return;
    }

    auto entry = currentEntry();
    if (entry) {
        // Emit the entryActivated signal with ParentGroup column to trigger jump to group
        emit entryActivated(entry, EntryModel::ParentGroup);
    }
}
