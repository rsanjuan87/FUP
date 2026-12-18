#include "launchpad_window.h"

#include "launchpad_settings_dialog.h"
#include "mac_effects.h"
#include "mac_material.h"
#include "ui/fup_badge.h"
#include "ui/fup_field.h"
#include "ui/fup_label.h"
#include "ui/fup_shadow.h"
#include "ui/fup_theme.h"

#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QSizeGrip>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWindow>

namespace {
constexpr int kRadius = 14;
constexpr int kLoadingTimeoutMs = 15000;
constexpr int kSearchRowHeight = 44;
constexpr int kSearchMaxRows = 8;

QString linkFor(const QString &deviceId, const QString &pkgId)
{
    return QStringLiteral("fup://launch?device=%1&pkg=%2")
        .arg(QString::fromLatin1(QUrl::toPercentEncoding(deviceId)),
             QString::fromLatin1(QUrl::toPercentEncoding(pkgId)));
}
} // namespace

// ---------------------------------------------------------------- LaunchpadDelegate

LaunchpadDelegate::LaunchpadDelegate(Mode mode, QObject *parent)
    : QStyledItemDelegate(parent), m_mode(mode) {}

QSize LaunchpadDelegate::cellSize() const
{
    const int w = qMax(88, m_iconSize + 40);
    const int h = m_iconSize + 20 + (m_showLabels ? 26 : 6);
    return QSize(w, h);
}

bool LaunchpadDelegate::hasSectionHeader(const QModelIndex &index) const
{
    if (!m_showSections || m_mode != Mode::Row)
        return false;
    const QString section = index.data(LaunchpadModel::SectionRole).toString();
    if (section.isEmpty())
        return false;
    if (index.row() == 0)
        return true;
    return index.sibling(index.row() - 1, 0).data(LaunchpadModel::SectionRole).toString() != section;
}

QSize LaunchpadDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const
{
    if (m_mode == Mode::Tile)
        return cellSize();
    return QSize(100, m_rowHeight + (hasSectionHeader(index) ? kSectionHeight : 0));
}

void LaunchpadDelegate::paint(QPainter *p, const QStyleOptionViewItem &opt,
                              const QModelIndex &index) const
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    const bool enabled = opt.state & QStyle::State_Enabled;
    if (!enabled)
        p->setOpacity(0.45);

    using T = FupTheme::Token;
    QRect r = opt.rect;
    if (hasSectionHeader(index)) {
        p->setFont(FupTheme::font(FupTheme::Role::Caption));
        p->setPen(FupTheme::color(T::SecondaryLabel));
        p->drawText(QRect(r.left() + 12, r.top() + 4, r.width() - 24, kSectionHeight - 4),
                    Qt::AlignLeft | Qt::AlignBottom,
                    index.data(LaunchpadModel::SectionRole).toString());
        r.setTop(r.top() + kSectionHeight);
    }

    const bool selected = opt.state & QStyle::State_Selected;
    const bool hover = (opt.state & QStyle::State_MouseOver) && enabled;
    const QRectF inner = QRectF(r).adjusted(2, 2, -2, -2);
    if (selected || hover) {
        // Kit look: hover is the neutral fill, the selection is the tinted accent with a ring (the
        // text keeps its normal color, so it stays readable without hue).
        const QColor accent = FupTheme::color(T::Accent);
        p->setBrush(selected ? FupTheme::tint(accent) : FupTheme::color(T::FillHover));
        if (selected)
            p->setPen(QPen(FupTheme::withAlpha(accent, 0.85), 1.5));
        else
            p->setPen(Qt::NoPen);
        p->drawRoundedRect(inner.adjusted(0.75, 0.75, -0.75, -0.75), 12, 12);
    }
    const QColor textColor = FupTheme::color(T::Label);
    const QPixmap icon = index.data(Qt::DecorationRole).value<QPixmap>();
    const QString label = index.data(LaunchpadModel::LabelRole).toString();
    p->setFont(opt.font);
    p->setPen(textColor);

    if (m_mode == Mode::Tile) {
        const QRect iconRect(int(inner.center().x()) - m_iconSize / 2, int(inner.top()) + 8, m_iconSize,
                             m_iconSize);
        if (!icon.isNull()) {
            // Soft contact shadow under big icons (cached nine-patch of the kit).
            if (m_iconSize >= 40) {
                // The icon files carry about 5 % of transparent margin: shadow the visible shape.
                const qreal m = m_iconSize * 0.05;
                FupShadow::paint(p, QRectF(iconRect).adjusted(m, m, -m, -m), m_iconSize * 0.2,
                                 FupTheme::Elevation::E1);
            }
            p->drawPixmap(iconRect, icon);
        }
        if (m_showLabels) {
            p->setFont(FupTheme::font(FupTheme::Role::Callout));
            const QFontMetrics fm(FupTheme::font(FupTheme::Role::Callout));
            const QRect textRect(int(inner.left()) + 4, iconRect.bottom() + 6, int(inner.width()) - 8,
                                 fm.height());
            p->drawText(textRect, Qt::AlignHCenter | Qt::AlignVCenter,
                        fm.elidedText(label, Qt::ElideRight, textRect.width()));
        }
    } else {
        const int s = m_iconSize;
        const QRect iconRect(int(inner.left()) + 10, int(inner.center().y()) - s / 2 + 1, s, s);
        if (!icon.isNull())
            p->drawPixmap(iconRect, icon);
        const QFontMetrics fm(opt.font);
        const QRect textRect(iconRect.right() + 10, int(inner.top()),
                             int(inner.right()) - iconRect.right() - 18, int(inner.height()));
        p->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                    fm.elidedText(label, Qt::ElideRight, textRect.width()));
    }
    p->restore();
}

// ---------------------------------------------------------------- LaunchpadAppView

LaunchpadAppView::LaunchpadAppView(QWidget *parent) : QListView(parent)
{
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setUniformItemSizes(false);
    setFrameShape(QFrame::NoFrame);
    setMouseTracking(true);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    viewport()->setAutoFillBackground(false);
    setAutoFillBackground(false);
    setTextElideMode(Qt::ElideRight);
}

void LaunchpadAppView::setReorderable(bool reorderable)
{
    m_reorderable = reorderable;
    setDragEnabled(reorderable);
    setAcceptDrops(reorderable);
    setDropIndicatorShown(reorderable);
    setDragDropMode(reorderable ? QAbstractItemView::InternalMove : QAbstractItemView::NoDragDrop);
    setDefaultDropAction(Qt::IgnoreAction);
}

void LaunchpadAppView::setAutoFitCells(const QSize &minCell)
{
    m_minCell = minCell;
    setGridSize(minCell);
    refitCells();
}

QModelIndex LaunchpadAppView::firstIndex() const
{
    return model() && model()->rowCount() > 0 ? model()->index(0, 0) : QModelIndex();
}

void LaunchpadAppView::refitCells()
{
    if (!m_minCell.isValid() || viewMode() != QListView::IconMode)
        return;
    // A few spare pixels so rounding never pushes the last column to the next row.
    int avail = width() - 2 * frameWidth() - 4;
    // QListView always keeps room for the vertical scroll bar when its policy is not AlwaysOff.
    avail -= style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, verticalScrollBar());
    const int cols = qMax(1, avail / qMax(1, m_minCell.width()));
    const QSize cell(avail / cols, m_minCell.height());
    if (cell != gridSize())
        setGridSize(cell);
}

void LaunchpadAppView::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    refitCells();
}

void LaunchpadAppView::focusInEvent(QFocusEvent *event)
{
    QListView::focusInEvent(event);
    emit viewFocused();
}

void LaunchpadAppView::mousePressEvent(QMouseEvent *event)
{
    m_pressed = (event->button() == Qt::LeftButton) ? QPersistentModelIndex(indexAt(event->pos()))
                                                    : QPersistentModelIndex();
    emit viewFocused();
    QListView::mousePressEvent(event);
}

void LaunchpadAppView::mouseReleaseEvent(QMouseEvent *event)
{
    QListView::mouseReleaseEvent(event);
    if (event->button() != Qt::LeftButton || !m_pressed.isValid())
        return;
    const QModelIndex now = indexAt(event->pos());
    if (now.isValid() && now == QModelIndex(m_pressed))
        emit appClicked(now);
    m_pressed = QPersistentModelIndex();
}

void LaunchpadAppView::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (currentIndex().isValid())
            emit appActivated(currentIndex());
        return;
    case Qt::Key_Escape:
        emit escapePressed();
        return;
    default:
        break;
    }
    const QString text = event->text();
    if (!text.isEmpty() && text.at(0).isPrint()
        && !(event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) {
        emit typedText(text);
        return;
    }
    QListView::keyPressEvent(event);
}

void LaunchpadAppView::startDrag(Qt::DropActions supportedActions)
{
    if (!m_reorderable)
        return;
    m_dragPkg = currentIndex().data(LaunchpadModel::PkgIdRole).toString();
    QListView::startDrag(supportedActions);
}

void LaunchpadAppView::dragEnterEvent(QDragEnterEvent *event)
{
    if (m_reorderable && event->source() == this)
        event->accept();
    else
        event->ignore();
}

void LaunchpadAppView::dragMoveEvent(QDragMoveEvent *event)
{
    if (m_reorderable && event->source() == this)
        event->accept();
    else
        event->ignore();
}

void LaunchpadAppView::dropEvent(QDropEvent *event)
{
    if (!m_reorderable || m_dragPkg.isEmpty() || event->source() != this) {
        event->ignore();
        return;
    }
    const QModelIndex target = indexAt(event->pos());
    const int toRow = target.isValid() ? target.row() : model()->rowCount() - 1;
    const QString pkg = m_dragPkg;
    m_dragPkg.clear();
    event->setDropAction(Qt::IgnoreAction);
    event->accept();
    emit reorderRequested(pkg, toRow);
}

// ---------------------------------------------------------------- LaunchpadView

LaunchpadView::LaunchpadView(const QString &deviceId, const QString &deviceName,
                                 const QIcon &deviceIcon, QWidget *parent)
    : QWidget(parent),
      m_deviceId(deviceId), m_deviceName(deviceName), m_deviceIcon(deviceIcon),
      m_settings(deviceId)
{
    setAttribute(Qt::WA_MacShowFocusRect, false);
    m_settings.load();

    m_model = new LaunchpadModel(this);
    m_model->setPinned(m_settings.pinned);
    m_model->setRecents(m_settings.recents);

    buildUi();
    applySettingsToViews();

    m_loadingTimer = new QTimer(this);
    m_loadingTimer->setSingleShot(true);
    connect(m_loadingTimer, &QTimer::timeout, this, [this]() {
        m_timedOut = true;
        updateContent();
    });
    m_loadingTimer->start(kLoadingTimeoutMs);

    m_messageTimer = new QTimer(this);
    m_messageTimer->setSingleShot(true);
    connect(m_messageTimer, &QTimer::timeout, this, [this]() {
        m_footerMessage.clear();
        updateFooter();
    });

    auto *closeShortcut = new QShortcut(QKeySequence::Close, this);
    connect(closeShortcut, &QShortcut::activated, this, &LaunchpadView::closeRequested);
    connect(this, &LaunchpadView::settingsRequested, this, [this]() {
        if (m_handleSettings)
            openSettingsDialog();
    });

    applyStyleLayout();
    updateContent();
    updateFooter();
}

LaunchpadView::~LaunchpadView() = default;

QToolButton *LaunchpadView::makeToolButton(const QString &accessibleName)
{
    auto *b = new QToolButton(this);
    b->setAutoRaise(true);
    b->setIconSize(QSize(18, 18));
    b->setFixedSize(30, 30);
    b->setAccessibleName(accessibleName);
    b->setToolTip(accessibleName);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}

LaunchpadAppView *LaunchpadView::makeView(LaunchpadDelegate *delegate, LaunchpadProxy *proxy)
{
    auto *v = new LaunchpadAppView(this);
    v->setModel(proxy);
    v->setItemDelegate(delegate);
    connect(v, &LaunchpadAppView::appClicked, this,
            [this, v](const QModelIndex &i) { activateIndex(v, i); });
    connect(v, &LaunchpadAppView::appActivated, this,
            [this, v](const QModelIndex &i) { activateIndex(v, i); });
    connect(v, &LaunchpadAppView::typedText, this, [this](const QString &t) {
        m_search->setFocus();
        m_search->insert(t);
    });
    connect(v, &LaunchpadAppView::escapePressed, this, &LaunchpadView::handleEscape);
    connect(v, &QWidget::customContextMenuRequested, this,
            [this, v](const QPoint &pos) { showContextMenu(v, pos); });
    connect(v, &LaunchpadAppView::viewFocused, this, [this, v]() {
        if (v == m_pinnedView || v == m_lettersView)
            m_activeStartView = v;
    });
    return v;
}

void LaunchpadView::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 10);
    root->setSpacing(8);

    // Header: device icon, title and status.
    m_header = new QWidget(this);
    auto *hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(8);
    m_deviceIconLabel = new QLabel(m_header);
    m_deviceIconLabel->setFixedSize(28, 28);
    m_titleLabel = new FupLabel(QString(), FupTheme::Role::Headline, m_header);
    m_titleLabel->setMaxLines(1);
    m_statusLabel = new FupBadge(QString(), FupBadge::Tone::Neutral, m_header);
    hl->addWidget(m_deviceIconLabel);
    hl->addWidget(m_titleLabel, 1);
    hl->addWidget(m_statusLabel);
    root->addWidget(m_header);

    // Search row: search box, style switcher, settings.
    auto *sl = new QHBoxLayout();
    sl->setSpacing(6);
    m_spacerLeft = new QSpacerItem(0, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_spacerRight = new QSpacerItem(0, 0, QSizePolicy::Fixed, QSizePolicy::Minimum);
    m_searchField = FupField::search(this);
    m_search = m_searchField->lineEdit();
    m_searchField->setPlaceholderText(tr("Search apps", "launchpad.search.placeholder"));
    m_searchField->setAccessibleLabel(tr("Search apps", "launchpad.search.placeholder"));
    m_search->installEventFilter(this);
    connect(m_search, &QLineEdit::textChanged, this, &LaunchpadView::onSearchChanged);
    m_styleButton = makeToolButton(tr("Change view", "launchpad.style.button"));
    m_styleButton->setPopupMode(QToolButton::InstantPopup);
    m_styleMenu = new QMenu(this);
    auto *group = new QActionGroup(this);
    for (const LaunchpadStyle styleKind : {LaunchpadStyle::Grid, LaunchpadStyle::Start,
                                           LaunchpadStyle::List, LaunchpadStyle::Search}) {
        QString text;
        switch (styleKind) {
        case LaunchpadStyle::Grid: text = tr("Large grid", "launchpad.style.grid"); break;
        case LaunchpadStyle::Start: text = tr("Compact menu", "launchpad.style.start"); break;
        case LaunchpadStyle::List: text = tr("List", "launchpad.style.list"); break;
        case LaunchpadStyle::Search: text = tr("Search first", "launchpad.style.search"); break;
        }
        QAction *a = m_styleMenu->addAction(text);
        a->setCheckable(true);
        a->setActionGroup(group);
        a->setData(int(styleKind));
        m_styleActions << a;
        connect(a, &QAction::triggered, this,
                [this, styleKind]() { setStyle(styleKind); });
    }
    m_styleMenu->addSeparator();
    QAction *settingsAction = m_styleMenu->addAction(tr("Home settings...", "launchpad.settings.open"));
    connect(settingsAction, &QAction::triggered, this, [this]() { emit settingsRequested(m_deviceId); });
    // Desktop launcher of this Home; hidden until the host says the platform supports it.
    m_homeLauncherAction = m_styleMenu->addAction(QString());
    m_homeLauncherAction->setVisible(false);
    connect(m_homeLauncherAction, &QAction::triggered, this,
            [this]() { emit homeLauncherRequested(m_deviceId); });
    m_styleButton->setMenu(m_styleMenu);
    m_settingsButton = makeToolButton(tr("Home settings", "launchpad.settings.button"));
    connect(m_settingsButton, &QToolButton::clicked, this,
            [this]() { emit settingsRequested(m_deviceId); });
    sl->addSpacerItem(m_spacerLeft);
    sl->addWidget(m_searchField, 1);
    sl->addWidget(m_styleButton);
    sl->addWidget(m_settingsButton);
    sl->addSpacerItem(m_spacerRight);
    root->addLayout(sl);

    // Offline banner (there is a saved list but the phone is gone).
    m_banner = new QFrame(this);
    m_banner->setFrameShape(QFrame::NoFrame);
    m_banner->setAutoFillBackground(true);
    {
        QPalette bp = m_banner->palette();
        QColor bg = palette().color(QPalette::Window);
        const QColor fg = palette().color(QPalette::WindowText);
        bg = QColor::fromRgbF(bg.redF() * 0.88 + fg.redF() * 0.12, bg.greenF() * 0.88 + fg.greenF() * 0.12,
                              bg.blueF() * 0.88 + fg.blueF() * 0.12);
        bp.setColor(QPalette::Window, bg);
        m_banner->setPalette(bp);
    }
    auto *bl = new QHBoxLayout(m_banner);
    bl->setContentsMargins(10, 6, 10, 6);
    m_bannerLabel = new QLabel(m_banner);
    m_bannerLabel->setTextFormat(Qt::PlainText);
    m_bannerLabel->setWordWrap(true);
    auto *bannerButton = new QPushButton(tr("Reconnect", "launchpad.reconnect"), m_banner);
    connect(bannerButton, &QPushButton::clicked, this,
            [this]() { emit reconnectRequested(m_deviceId); });
    bl->addWidget(m_bannerLabel, 1);
    bl->addWidget(bannerButton);
    m_banner->hide();
    root->addWidget(m_banner);

    // Content: views, loading, and the empty/offline states.
    m_contentStack = new QStackedWidget(this);
    m_viewStack = new QStackedWidget(m_contentStack);

    m_gridProxy = new LaunchpadProxy(LaunchpadProxy::Layout::Plain, this);
    m_pinnedProxy = new LaunchpadProxy(LaunchpadProxy::Layout::PinnedOnly, this);
    m_lettersProxy = new LaunchpadProxy(LaunchpadProxy::Layout::Letters, this);
    m_listProxy = new LaunchpadProxy(LaunchpadProxy::Layout::Grouped, this);
    m_searchProxy = new LaunchpadProxy(LaunchpadProxy::Layout::SearchFirst, this);
    for (LaunchpadProxy *p : {m_gridProxy, m_pinnedProxy, m_lettersProxy, m_listProxy, m_searchProxy})
        p->setSourceModel(m_model);

    m_gridDelegate = new LaunchpadDelegate(LaunchpadDelegate::Mode::Tile, this);
    m_pinnedDelegate = new LaunchpadDelegate(LaunchpadDelegate::Mode::Tile, this);
    m_lettersDelegate = new LaunchpadDelegate(LaunchpadDelegate::Mode::Row, this);
    m_listDelegate = new LaunchpadDelegate(LaunchpadDelegate::Mode::Row, this);
    m_searchDelegate = new LaunchpadDelegate(LaunchpadDelegate::Mode::Row, this);
    m_lettersDelegate->setShowSections(true);
    m_listDelegate->setShowSections(true);

    m_gridView = makeView(m_gridDelegate, m_gridProxy);
    m_gridView->setViewMode(QListView::IconMode);
    m_gridView->setMovement(QListView::Static);
    m_gridView->setResizeMode(QListView::Adjust);
    m_gridView->setWrapping(true);
    m_gridView->setSpacing(0);

    m_pinnedView = makeView(m_pinnedDelegate, m_pinnedProxy);
    m_pinnedView->setViewMode(QListView::IconMode);
    m_pinnedView->setMovement(QListView::Static);
    m_pinnedView->setResizeMode(QListView::Adjust);
    m_pinnedView->setWrapping(true);
    m_pinnedView->setReorderable(true);
    m_pinnedView->installEventFilter(this);
    connect(m_pinnedView, &LaunchpadAppView::reorderRequested, this,
            [this](const QString &pkg, int toRow) {
                if (m_model->movePinned(pkg, toRow)) {
                    m_settings.pinned = m_model->pinned();
                    persist();
                }
            });
    connect(m_pinnedProxy, &QAbstractItemModel::rowsInserted, this, [this]() { updateStartLayout(); });
    connect(m_pinnedProxy, &QAbstractItemModel::rowsRemoved, this, [this]() { updateStartLayout(); });
    connect(m_pinnedProxy, &QAbstractItemModel::modelReset, this, [this]() { updateStartLayout(); });
    connect(m_pinnedProxy, &QAbstractItemModel::layoutChanged, this, [this]() { updateStartLayout(); });

    m_lettersView = makeView(m_lettersDelegate, m_lettersProxy);
    m_listView = makeView(m_listDelegate, m_listProxy);
    m_searchView = makeView(m_searchDelegate, m_searchProxy);

    // Start page: pinned tiles on top, A-Z list below.
    m_startPage = new QWidget(m_viewStack);
    auto *stl = new QVBoxLayout(m_startPage);
    stl->setContentsMargins(0, 0, 0, 0);
    stl->setSpacing(4);
    m_pinnedTitle = new QLabel(tr("Pinned", "launchpad.pinned"), m_startPage);
    m_allTitle = new QLabel(tr("All apps", "launchpad.section.all"), m_startPage);
    for (QLabel *l : {m_pinnedTitle, m_allTitle}) {
        l->setFont(FupTheme::font(FupTheme::Role::Headline));
        l->setContentsMargins(12, 2, 0, 0);
    }
    m_pinnedHint = new QLabel(tr("Pin apps from the right-click menu to see them here.",
                                 "launchpad.pinned.hint"), m_startPage);
    m_pinnedHint->setWordWrap(true);
    m_pinnedHint->setContentsMargins(12, 0, 12, 4);
    stl->addWidget(m_pinnedTitle);
    stl->addWidget(m_pinnedHint);
    stl->addWidget(m_pinnedView);
    stl->addWidget(m_allTitle);
    stl->addWidget(m_lettersView, 1);
    m_pinnedView->setParent(m_startPage);
    m_lettersView->setParent(m_startPage);

    m_viewStack->addWidget(m_gridView);    // 0
    m_viewStack->addWidget(m_startPage);   // 1
    m_viewStack->addWidget(m_listView);    // 2
    m_viewStack->addWidget(m_searchView);  // 3
    m_contentStack->addWidget(m_viewStack);  // 0

    auto *loading = new QWidget(m_contentStack);
    auto *ll = new QVBoxLayout(loading);
    ll->addStretch(1);
    auto *loadingLabel = new QLabel(tr("Loading apps...", "launchpad.loading"), loading);
    loadingLabel->setAlignment(Qt::AlignCenter);
    m_progress = new QProgressBar(loading);
    m_progress->setRange(0, 0);
    m_progress->setTextVisible(false);
    m_progress->setMaximumWidth(220);
    ll->addWidget(loadingLabel);
    ll->addWidget(m_progress, 0, Qt::AlignHCenter);
    ll->addStretch(1);
    m_contentStack->addWidget(loading);  // 1

    auto *empty = new QWidget(m_contentStack);
    auto *el = new QVBoxLayout(empty);
    el->addStretch(1);
    m_emptyTitle = new QLabel(empty);
    QFont ef = m_emptyTitle->font();
    ef.setBold(true);
    ef.setPointSizeF(ef.pointSizeF() + 2);
    m_emptyTitle->setFont(ef);
    m_emptyTitle->setAlignment(Qt::AlignCenter);
    m_emptyTitle->setTextFormat(Qt::PlainText);
    m_emptyTitle->setWordWrap(true);
    m_emptyBody = new QLabel(empty);
    m_emptyBody->setAlignment(Qt::AlignCenter);
    m_emptyBody->setTextFormat(Qt::PlainText);
    m_emptyBody->setWordWrap(true);
    m_emptyButton = new QPushButton(empty);
    connect(m_emptyButton, &QPushButton::clicked, this, &LaunchpadView::onEmptyButton);
    el->addWidget(m_emptyTitle);
    el->addWidget(m_emptyBody);
    el->addWidget(m_emptyButton, 0, Qt::AlignHCenter);
    el->addStretch(1);
    m_contentStack->addWidget(empty);  // 2
    root->addWidget(m_contentStack, 1);

    // Footer: count (or a short message) and the resize grip.
    m_footer = new QWidget(this);
    auto *fl = new QHBoxLayout(m_footer);
    fl->setContentsMargins(0, 0, 0, 0);
    m_countLabel = new FupLabel(QString(), FupTheme::Role::Caption, m_footer);
    m_countLabel->setToken(FupTheme::Token::SecondaryLabel);
    m_countLabel->setMaxLines(1);
    fl->addWidget(m_countLabel, 1);
    fl->addWidget(new QSizeGrip(m_footer), 0, Qt::AlignBottom | Qt::AlignRight);
    root->addWidget(m_footer);

    refreshGlyphs();
    setDeviceName(m_deviceName);
    setDeviceIcon(m_deviceIcon);
    setDeviceOnline(true);

    for (LaunchpadProxy *p : {m_gridProxy, m_lettersProxy, m_listProxy, m_searchProxy}) {
        auto refresh = [this]() {
            QMetaObject::invokeMethod(this, [this]() {
                updateContent();
                updateFooter();
                updateSearchHeight();
            }, Qt::QueuedConnection);
        };
        connect(p, &QAbstractItemModel::rowsInserted, this, refresh);
        connect(p, &QAbstractItemModel::rowsRemoved, this, refresh);
        connect(p, &QAbstractItemModel::modelReset, this, refresh);
        connect(p, &QAbstractItemModel::layoutChanged, this, refresh);
    }
}

// ---- glyphs -----------------------------------------------------------------

QColor LaunchpadView::secondaryText() const
{
    QColor c = palette().color(QPalette::WindowText);
    c.setAlphaF(0.62);
    return c;
}

QPixmap LaunchpadView::glyphPixmap(int kind, int size) const
{
    const qreal dpr = devicePixelRatioF();
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QColor c = palette().color(QPalette::WindowText);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    const qreal s = size;
    switch (kind) {
    case 0: { // grid: 3x3 dots
        const qreal d = s * 0.2, gap = (s - 3 * d) / 4;
        for (int r = 0; r < 3; ++r)
            for (int col = 0; col < 3; ++col)
                p.drawRoundedRect(QRectF(gap + col * (d + gap), gap + r * (d + gap), d, d), 1.5, 1.5);
        break;
    }
    case 1: { // start: 2x2 tiles above two lines
        const qreal d = s * 0.26;
        for (int r = 0; r < 2; ++r)
            for (int col = 0; col < 2; ++col)
                p.drawRoundedRect(QRectF(s * 0.16 + col * (d + s * 0.08), s * 0.1 + r * (d + s * 0.08), d, d), 1.5, 1.5);
        p.drawRoundedRect(QRectF(s * 0.16, s * 0.74, s * 0.68, s * 0.09), 1, 1);
        break;
    }
    case 2: // list: three rows
        for (int i = 0; i < 3; ++i) {
            const qreal y = s * (0.2 + 0.26 * i);
            p.drawEllipse(QRectF(s * 0.12, y, s * 0.14, s * 0.14));
            p.drawRoundedRect(QRectF(s * 0.34, y + s * 0.02, s * 0.54, s * 0.1), 1, 1);
        }
        break;
    case 3: { // search: magnifier
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, s * 0.1, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(QRectF(s * 0.14, s * 0.14, s * 0.5, s * 0.5));
        p.drawLine(QPointF(s * 0.58, s * 0.58), QPointF(s * 0.86, s * 0.86));
        break;
    }
    case 4: { // settings: ring with sliders
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, s * 0.09, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 3; ++i) {
            const qreal y = s * (0.25 + 0.25 * i);
            p.drawLine(QPointF(s * 0.15, y), QPointF(s * 0.85, y));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        const qreal xs[3] = {0.65, 0.35, 0.6};
        for (int i = 0; i < 3; ++i)
            p.drawEllipse(QPointF(s * xs[i], s * (0.25 + 0.25 * i)), s * 0.1, s * 0.1);
        break;
    }
    default: { // close
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(c, s * 0.1, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(s * 0.25, s * 0.25), QPointF(s * 0.75, s * 0.75));
        p.drawLine(QPointF(s * 0.75, s * 0.25), QPointF(s * 0.25, s * 0.75));
        break;
    }
    }
    return pm;
}

QIcon LaunchpadView::styleIcon(LaunchpadStyle style) const
{
    switch (style) {
    case LaunchpadStyle::Grid: return QIcon(glyphPixmap(0, 18));
    case LaunchpadStyle::Start: return QIcon(glyphPixmap(1, 18));
    case LaunchpadStyle::List: return QIcon(glyphPixmap(2, 18));
    case LaunchpadStyle::Search: return QIcon(glyphPixmap(3, 18));
    }
    return QIcon();
}

void LaunchpadView::refreshGlyphs()
{
    m_styleButton->setIcon(styleIcon(m_settings.style));
    for (QAction *a : m_styleActions)
        a->setIcon(styleIcon(LaunchpadStyle(a->data().toInt())));
    m_settingsButton->setIcon(QIcon(glyphPixmap(4, 18)));
    QPalette sp = m_pinnedHint->palette();
    sp.setColor(QPalette::WindowText, secondaryText());
    m_pinnedHint->setPalette(sp);
    m_emptyBody->setPalette(sp);
}

// ---- public setters -----------------------------------------------------------

void LaunchpadView::setApps(const QList<LaunchpadApp> &apps)
{
    m_model->setApps(apps);
    m_timedOut = false;
    if (apps.isEmpty())
        m_loadingTimer->start(kLoadingTimeoutMs);
    else
        m_loadingTimer->stop();
    updateStartLayout();
    updateContent();
    updateFooter();
    selectFirstMatch();
}

void LaunchpadView::addApp(const LaunchpadApp &app)
{
    m_model->addApp(app);
    m_timedOut = false;
    m_loadingTimer->stop();
    updateContent();
    updateFooter();
}

void LaunchpadView::setIconsDirectory(const QString &dir)
{
    m_model->setIconsDirectory(dir);
}

void LaunchpadView::reloadIcons(const QString &pkgId)
{
    m_model->reloadIcons(pkgId);
}

void LaunchpadView::setDeviceName(const QString &name)
{
    m_deviceName = name;
    m_titleLabel->setText(tr("Apps on %1", "home.title").arg(name));
    updateContent();
}

void LaunchpadView::setDeviceIcon(const QIcon &icon)
{
    m_deviceIcon = icon;
    m_deviceIconLabel->setPixmap(icon.pixmap(QSize(28, 28), QIcon::Normal));
    m_deviceIconLabel->setVisible(!icon.isNull());
}

void LaunchpadView::setDeviceOnline(bool online)
{
    m_online = online;
    // Glyph and text together, never color alone.
    m_statusLabel->setText(online ? tr("Connected", "launchpad.status.online")
                                  : tr("Offline", "launchpad.status.offline"));
    m_statusLabel->setTone(online ? FupBadge::Tone::Success : FupBadge::Tone::Neutral);
    m_statusLabel->setIconName(online ? QStringLiteral("check-circle") : QStringLiteral("cloud-off"));
    m_viewStack->setEnabled(online);
    updateContent();
}

void LaunchpadView::showFooterMessage(const QString &message, int msec)
{
    m_footerMessage = message;
    m_messageTimer->start(msec);
    updateFooter();
}

void LaunchpadView::setLauncherActionsEnabled(bool enabled)
{
    m_launcherActions = enabled;
}

void LaunchpadView::setHomeLauncherState(bool supported, bool exists)
{
    m_homeLauncherSupported = supported;
    m_homeLauncherExists = exists;
    emit homeLauncherStateChanged(supported, exists);
    if (m_homeLauncherAction == nullptr)
        return;
    m_homeLauncherAction->setVisible(supported);
    m_homeLauncherAction->setText(exists ? tr("Remove desktop launcher", "launchpad.menu.remove_home_launcher")
                                         : tr("Add desktop launcher", "launchpad.menu.add_home_launcher"));
}

QString LaunchpadView::searchText() const
{
    return m_search->text();
}

void LaunchpadView::setSearchText(const QString &text)
{
    m_search->setText(text);
}

int LaunchpadView::visibleCount() const
{
    switch (m_settings.style) {
    case LaunchpadStyle::Grid: return m_gridProxy->rowCount();
    case LaunchpadStyle::Start: return m_lettersProxy->rowCount();
    case LaunchpadStyle::List: return m_listProxy->rowCount();
    case LaunchpadStyle::Search: return m_searchProxy->rowCount();
    }
    return 0;
}

// ---- style / settings ---------------------------------------------------------

void LaunchpadView::reloadSettings()
{
    m_settings.load();
    m_model->setPinned(m_settings.pinned);
    m_model->setRecents(m_settings.recents);
    applySettingsToViews();
    applyStyleLayout();
    emit styleChanged(m_deviceId, launchpad::styleId(m_settings.style));
}

void LaunchpadView::setStyle(LaunchpadStyle style)
{
    if (m_settings.style == style)
        return;
    m_settings.style = style;
    m_settings.hasLastPosition = false;
    persist();
    applyStyleLayout();
    emit styleChanged(m_deviceId, launchpad::styleId(style));
}

void LaunchpadView::applySettingsToViews()
{
    const int icon = m_settings.iconSize;
    m_gridDelegate->setIconSize(icon);
    m_gridDelegate->setShowLabels(m_settings.showLabels);
    m_gridView->setAutoFitCells(m_gridDelegate->cellSize());

    const int tile = qBound(40, icon * 2 / 3, 80);
    m_pinnedDelegate->setIconSize(tile);
    m_pinnedDelegate->setShowLabels(m_settings.showLabels);
    m_pinnedView->setAutoFitCells(m_pinnedDelegate->cellSize());

    m_lettersDelegate->setIconSize(28);
    m_lettersDelegate->setRowHeight(38);
    m_listDelegate->setIconSize(24);
    m_listDelegate->setRowHeight(34);
    m_searchDelegate->setIconSize(32);
    m_searchDelegate->setRowHeight(kSearchRowHeight);

    m_gridProxy->setSortMode(m_settings.sort == QLatin1String("recent")
                                 ? LaunchpadProxy::SortMode::Recent
                                 : LaunchpadProxy::SortMode::Alpha);
    for (LaunchpadAppView *v : {m_gridView, m_pinnedView, m_lettersView, m_listView, m_searchView}) {
        v->doItemsLayout();
        v->viewport()->update();
    }
    updateStartLayout();
}

void LaunchpadView::applyStyleLayout()
{
    const LaunchpadStyle st = m_settings.style;
    const bool grid = st == LaunchpadStyle::Grid;
    const bool search = st == LaunchpadStyle::Search;
    m_viewStack->setCurrentIndex(int(st));
    m_header->setVisible(!search && m_showHeader);
    m_footer->setVisible(!search && m_showFooter);
    m_searchField->setMaximumWidth(grid ? 420 : QWIDGETSIZE_MAX);
    m_spacerLeft->changeSize(0, 0, grid ? QSizePolicy::Expanding : QSizePolicy::Fixed,
                             QSizePolicy::Minimum);
    m_spacerRight->changeSize(0, 0, grid ? QSizePolicy::Expanding : QSizePolicy::Fixed,
                              QSizePolicy::Minimum);
    layout()->invalidate();
    if (auto *grip = m_footer->findChild<QSizeGrip *>())
        grip->setVisible(st == LaunchpadStyle::Start || st == LaunchpadStyle::List);
    for (QAction *a : m_styleActions)
        a->setChecked(a->data().toInt() == int(st));
    m_styleButton->setIcon(styleIcon(st));
    m_search->setPlaceholderText(search ? tr("Search apps and press Enter", "launchpad.search.first")
                                        : tr("Search apps", "launchpad.search.placeholder"));
    switch (st) {
    case LaunchpadStyle::Grid: setMinimumSize(560, 420); break;
    case LaunchpadStyle::Start: setMinimumSize(420, 420); break;
    case LaunchpadStyle::List: setMinimumSize(300, 360); break;
    case LaunchpadStyle::Search: setMinimumSize(480, 80); break;
    }
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    updateStartLayout();
    updateContent();
    updateFooter();
}

// ---- content states ---------------------------------------------------------------

void LaunchpadView::updateStartLayout()
{
    const bool searching = !m_search->text().trimmed().isEmpty();
    const bool hasPinned = m_pinnedProxy->rowCount() > 0;
    const bool showPinned = !searching;
    m_pinnedTitle->setVisible(showPinned);
    m_pinnedView->setVisible(showPinned && hasPinned);
    m_pinnedHint->setVisible(showPinned && !hasPinned);
    m_allTitle->setVisible(!searching);
    if (showPinned && hasPinned) {
        const QSize cell = m_pinnedView->gridSize().isValid() ? m_pinnedView->gridSize()
                                                             : m_pinnedDelegate->cellSize();
        const int cols = qMax(1, (m_pinnedView->width() > 0 ? m_pinnedView->width() : 520) / qMax(1, cell.width()));
        const int rows = qMin(2, (m_pinnedProxy->rowCount() + cols - 1) / cols);
        m_pinnedView->setFixedHeight(rows * cell.height() + 4);
    }
}

void LaunchpadView::updateContent()
{
    const int total = m_model->rowCount();
    const bool searching = !m_search->text().trimmed().isEmpty();
    if (total == 0) {
        m_content = !m_online ? Content::Offline : (m_timedOut ? Content::TimedOut : Content::Loading);
    } else if (searching && visibleCount() == 0) {
        m_content = Content::NoResults;
    } else {
        m_content = Content::Apps;
    }

    m_banner->setVisible(!m_online && total > 0);
    m_bannerLabel->setText(tr("%1 is offline. Showing the last saved list.", "launchpad.offline.banner")
                               .arg(m_deviceName));

    switch (m_content) {
    case Content::Apps:
        m_contentStack->setCurrentIndex(0);
        break;
    case Content::Loading:
        m_contentStack->setCurrentIndex(1);
        break;
    case Content::Offline:
        m_emptyTitle->setText(tr("Phone offline", "launchpad.empty.offline.title"));
        m_emptyBody->setText(tr("Connect %1 to see its apps.", "launchpad.empty.offline.body").arg(m_deviceName));
        m_emptyButton->setText(tr("Reconnect", "launchpad.reconnect"));
        m_emptyButton->show();
        m_contentStack->setCurrentIndex(2);
        break;
    case Content::TimedOut:
        m_emptyTitle->setText(tr("No apps yet", "launchpad.empty.none.title"));
        m_emptyBody->setText(tr("The phone has not sent its app list. Check that the FUP app is running.",
                                "launchpad.empty.none.body"));
        m_emptyButton->setText(tr("Refresh list", "launchpad.empty.refresh"));
        m_emptyButton->show();
        m_contentStack->setCurrentIndex(2);
        break;
    case Content::NoResults:
        m_emptyTitle->setText(tr("No results for \"%1\"", "launchpad.empty.noresults.title")
                                  .arg(m_search->text().trimmed()));
        m_emptyBody->setText(QString());
        m_emptyButton->setText(tr("Clear search", "launchpad.empty.clear"));
        m_emptyButton->show();
        m_contentStack->setCurrentIndex(2);
        break;
    }
    updateSearchHeight();
}

void LaunchpadView::updateFooter()
{
    if (!m_footerMessage.isEmpty()) {
        m_countLabel->setText(m_footerMessage);
        return;
    }
    const bool searching = !m_search->text().trimmed().isEmpty();
    const int n = searching ? visibleCount() : m_model->rowCount();
    m_countLabel->setText(tr("%n app(s)", "launchpad.count", n));
}

void LaunchpadView::onEmptyButton()
{
    switch (m_content) {
    case Content::Offline: emit reconnectRequested(m_deviceId); break;
    case Content::TimedOut:
        m_timedOut = false;
        m_loadingTimer->start(kLoadingTimeoutMs);
        updateContent();
        emit refreshRequested(m_deviceId);
        break;
    case Content::NoResults: m_search->clear(); break;
    default: break;
    }
}

// ---- search and keyboard ------------------------------------------------------------

void LaunchpadView::onSearchChanged(const QString &text)
{
    for (LaunchpadProxy *p : {m_gridProxy, m_pinnedProxy, m_lettersProxy, m_listProxy, m_searchProxy})
        p->setFilterText(text);
    updateStartLayout();
    if (!text.trimmed().isEmpty())
        m_activeStartView = m_lettersView;
    updateContent();
    updateFooter();
    selectFirstMatch();
}

void LaunchpadView::selectFirstMatch()
{
    LaunchpadAppView *v = activeView();
    if (!v)
        return;
    for (LaunchpadAppView *o : {m_gridView, m_pinnedView, m_lettersView, m_listView, m_searchView}) {
        if (o != v)
            o->setCurrentIndex(QModelIndex());
    }
    if (!m_search->text().trimmed().isEmpty() && v->model()->rowCount() > 0)
        v->setCurrentIndex(v->firstIndex());
    else
        v->setCurrentIndex(QModelIndex());
}

LaunchpadAppView *LaunchpadView::activeView() const
{
    switch (m_settings.style) {
    case LaunchpadStyle::Grid: return m_gridView;
    case LaunchpadStyle::Start:
        if (m_activeStartView && m_activeStartView->isVisible())
            return m_activeStartView;
        return m_lettersView;
    case LaunchpadStyle::List: return m_listView;
    case LaunchpadStyle::Search: return m_searchView;
    }
    return m_gridView;
}

void LaunchpadView::toggleStartView()
{
    if (m_settings.style != LaunchpadStyle::Start || !m_pinnedView->isVisible())
        return;
    LaunchpadAppView *next = (activeView() == m_pinnedView) ? m_lettersView : m_pinnedView;
    m_activeStartView = next;
    for (LaunchpadAppView *o : {m_pinnedView, m_lettersView})
        if (o != next)
            o->setCurrentIndex(QModelIndex());
    if (!next->currentIndex().isValid())
        next->setCurrentIndex(next->firstIndex());
}

void LaunchpadView::forwardNavigation(QKeyEvent *event)
{
    LaunchpadAppView *view = activeView();
    if (!view || view->model()->rowCount() == 0)
        return;
    if (!view->currentIndex().isValid()) {
        view->setCurrentIndex(view->firstIndex());
        return;
    }
    const QModelIndex before = view->currentIndex();
    QKeyEvent copy(event->type(), event->key(), event->modifiers());
    QCoreApplication::sendEvent(view, &copy);
    if (view->currentIndex() != before || m_settings.style != LaunchpadStyle::Start)
        return;
    // Start menu: move between the pinned tiles and the A-Z list at the edges.
    if (event->key() == Qt::Key_Down && view == m_pinnedView) {
        m_activeStartView = m_lettersView;
        m_pinnedView->setCurrentIndex(QModelIndex());
        m_lettersView->setCurrentIndex(m_lettersView->firstIndex());
    } else if (event->key() == Qt::Key_Up && view == m_lettersView && m_pinnedView->isVisible()) {
        m_activeStartView = m_pinnedView;
        m_lettersView->setCurrentIndex(QModelIndex());
        const QModelIndex last = m_pinnedView->model()->index(m_pinnedView->model()->rowCount() - 1, 0);
        m_pinnedView->setCurrentIndex(last);
    }
}

void LaunchpadView::handleEscape()
{
    if (!m_search->text().isEmpty())
        m_search->clear();
    else
        emit closeRequested();
}

bool LaunchpadView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_pinnedView && event->type() == QEvent::Resize) {
        QTimer::singleShot(0, this, [this]() { updateStartLayout(); });
        return false;
    }
    if (watched != m_search || event->type() != QEvent::KeyPress)
        return QWidget::eventFilter(watched, event);
    auto *ke = static_cast<QKeyEvent *>(event);
    LaunchpadAppView *view = activeView();
    const bool iconMode = view && view->viewMode() == QListView::IconMode;
    switch (ke->key()) {
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        forwardNavigation(ke);
        return true;
    case Qt::Key_Left:
    case Qt::Key_Right:
        if (iconMode && view->currentIndex().isValid()) {
            forwardNavigation(ke);
            return true;
        }
        return false;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        openCurrentOrFirst();
        return true;
    case Qt::Key_Escape:
        handleEscape();
        return true;
    case Qt::Key_Tab:
        if (m_settings.style == LaunchpadStyle::Start) {
            toggleStartView();
            return true;
        }
        return false;
    default:
        return false;
    }
}

void LaunchpadView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        handleEscape();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ---- activation and menu -------------------------------------------------------------

QString LaunchpadView::pkgAt(const QModelIndex &proxyIndex) const
{
    return proxyIndex.data(LaunchpadModel::PkgIdRole).toString();
}

void LaunchpadView::openCurrentOrFirst()
{
    LaunchpadAppView *v = activeView();
    if (!v)
        return;
    QModelIndex idx = v->currentIndex();
    if (!idx.isValid() && !m_search->text().trimmed().isEmpty())
        idx = v->firstIndex();
    if (idx.isValid())
        activateIndex(v, idx);
}

void LaunchpadView::activateIndex(LaunchpadAppView *, const QModelIndex &index)
{
    if (!m_online || !index.isValid())
        return;
    const QString pkg = pkgAt(index);
    const QString activity = index.data(LaunchpadModel::ActivityRole).toString();
    if (pkg.isEmpty())
        return;
    m_model->noteOpened(pkg);
    m_settings.recents = m_model->recents();
    persist();
    emit appActivated(m_deviceId, pkg, activity);
    if (m_settings.closeOnOpen)
        emit closeRequested();
}

void LaunchpadView::showContextMenu(LaunchpadAppView *view, const QPoint &pos)
{
    const QModelIndex idx = view->indexAt(pos);
    if (!idx.isValid())
        return;
    view->setCurrentIndex(idx);
    const QString pkg = pkgAt(idx);
    const bool pinned = m_model->isPinned(pkg);
    QMenu menu(this);
    QAction *open = menu.addAction(tr("Open", "launchpad.menu.open"));
    open->setEnabled(m_online);
    QAction *pin = menu.addAction(pinned ? tr("Unpin from Home", "launchpad.menu.unpin")
                                         : tr("Pin to Home", "launchpad.menu.pin"));
    QAction *addLauncher = nullptr;
    if (m_launcherActions) {
        menu.addSeparator();
        addLauncher = menu.addAction(tr("Add launcher", "launchpad.menu.add_launcher"));
    }
    QAction *copy = menu.addAction(tr("Copy link", "launchpad.menu.copy_link"));
    // The app on the phone itself; the host checks that adb is there and asks before the destructive ones.
    menu.addSeparator();
    QAction *forceStop = menu.addAction(tr("Force stop", "launchpad.menu.force_stop"));
    QAction *clearCache = menu.addAction(tr("Clear cache", "launchpad.menu.clear_cache"));
    QAction *clearData = menu.addAction(tr("Clear data...", "launchpad.menu.clear_data"));
    QAction *uninstall = menu.addAction(tr("Uninstall...", "launchpad.menu.uninstall"));
    for (QAction *a : {forceStop, clearCache, clearData, uninstall})
        a->setEnabled(m_online);

    m_menuOpen = true;
    QAction *chosen = menu.exec(view->viewport()->mapToGlobal(pos));
    m_menuOpen = false;
    if (!chosen)
        return;
    if (chosen == open) {
        activateIndex(view, idx);
    } else if (chosen == pin) {
        if (m_model->setPinnedFlag(pkg, !pinned)) {
            m_settings.pinned = m_model->pinned();
            persist();
            updateStartLayout();
            updateContent();
        }
    } else if (chosen == addLauncher) {
        emit appContextAction(m_deviceId, pkg, QStringLiteral("add_launcher"));
    } else if (chosen == copy) {
        QGuiApplication::clipboard()->setText(linkFor(m_deviceId, pkg));
        emit appContextAction(m_deviceId, pkg, QStringLiteral("copy_link"));
    } else if (chosen == forceStop) {
        emit appContextAction(m_deviceId, pkg, QStringLiteral("force_stop"));
    } else if (chosen == clearCache) {
        emit appContextAction(m_deviceId, pkg, QStringLiteral("clear_cache"));
    } else if (chosen == clearData) {
        emit appContextAction(m_deviceId, pkg, QStringLiteral("clear_data"));
    } else if (chosen == uninstall) {
        emit appContextAction(m_deviceId, pkg, QStringLiteral("uninstall"));
    }
}

void LaunchpadView::openSettingsDialog()
{
    LaunchpadSettingsDialog dlg(m_deviceId, this);
    connect(&dlg, &LaunchpadSettingsDialog::settingsApplied, this,
            [this]() { reloadSettings(); });
    // The host owns the launcher; this only asks for it and shows the state it pushes back.
    dlg.setHomeLauncherState(m_homeLauncherSupported, m_homeLauncherExists);
    connect(&dlg, &LaunchpadSettingsDialog::homeLauncherRequested, this, &LaunchpadView::homeLauncherRequested);
    connect(this, &LaunchpadView::homeLauncherStateChanged, &dlg, &LaunchpadSettingsDialog::setHomeLauncherState);
    m_menuOpen = true;
    dlg.exec();
    m_menuOpen = false;
    m_search->setFocus();
}

void LaunchpadView::persist()
{
    m_settings.save();
}

// ---- window behavior --------------------------------------------------------------------


// ---- sizing helpers for the host (window or embedding shell) ---------------------------

void LaunchpadView::updateSearchHeight()
{
    if (m_settings.style == LaunchpadStyle::Search)
        emit preferredSizeChanged();
}

QSize LaunchpadView::preferredSize(const QRect &avail) const
{
    QSize sz;
    switch (m_settings.style) {
    case LaunchpadStyle::Grid:
        sz = QSize(qBound(640, int(avail.width() * 0.8), 1200),
                   qBound(480, int(avail.height() * 0.8), 820));
        break;
    case LaunchpadStyle::Start: sz = QSize(560, 640); break;
    case LaunchpadStyle::List: sz = QSize(380, 560); break;
    case LaunchpadStyle::Search: {
        int content = 0;
        if (m_content == Content::Apps) {
            content = qMin(kSearchMaxRows, m_searchProxy->rowCount()) * kSearchRowHeight + 8;
        } else if (m_content != Content::Loading) {
            content = 140;
        } else {
            content = 90;
        }
        const int bannerH = m_banner->isVisible() ? m_banner->sizeHint().height() + 8 : 0;
        // margins + search row + content + banner
        sz = QSize(640, 12 + 32 + 10 + (content > 0 ? content + 8 : 0) + bannerH);
        break;
    }
    }
    return sz.boundedTo(avail.size() - QSize(24, 24));
}

void LaunchpadView::focusSearch()
{
    m_search->setFocus();
}

void LaunchpadView::clearSearch()
{
    m_search->clear();
}

void LaunchpadView::setHeaderVisible(bool visible)
{
    m_showHeader = visible;
    applyStyleLayout();
}

void LaunchpadView::setFooterVisible(bool visible)
{
    m_showFooter = visible;
    applyStyleLayout();
}

void LaunchpadView::rememberPosition(const QPoint &pos)
{
    m_settings.lastPosition = pos;
    m_settings.hasLastPosition = true;
    persist();
}

void LaunchpadView::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && m_styleButton)
        refreshGlyphs();
}

// ---------------------------------------------------------------- LaunchpadWindow

LaunchpadWindow::LaunchpadWindow(const QString &deviceId, const QString &deviceName,
                                 const QIcon &deviceIcon, QWidget *parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(tr("Home of %1", "home.window.name").arg(deviceName));
    m_view = new LaunchpadView(deviceId, deviceName, deviceIcon, this);
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(kShadow, kShadow, kShadow, kShadow);
    l->addWidget(m_view);

#ifdef Q_OS_MACOS
    // Vibrancy (NSVisualEffectView, "menu" material) behind the rounded body; the transparent
    // margin around it keeps the system shadow. Falls back to the solid fill in paintEvent().
    m_material = new MacMaterial(this, mac_effects::Material::Menu,
                                 mac_effects::Blending::BehindWindow, kRadius,
                                 QMargins(kShadow, kShadow, kShadow, kShadow));
    connect(m_material, &MacMaterial::activeChanged, this, [this]() { update(); });
    // FUP_LAUNCHPAD_QT_SHADOW=1 keeps the drawn shadow (to compare with the system one).
    m_systemShadow = qEnvironmentVariableIsEmpty("FUP_LAUNCHPAD_QT_SHADOW");
#endif

    connect(m_view, &LaunchpadView::closeRequested, this, &QWidget::close);
    connect(m_view, &LaunchpadView::appActivated, this, &LaunchpadWindow::appActivated);
    connect(m_view, &LaunchpadView::appActivated, this, &LaunchpadWindow::appRequested);
    connect(m_view, &LaunchpadView::appContextAction, this, &LaunchpadWindow::appContextAction);
    connect(m_view, &LaunchpadView::settingsRequested, this, &LaunchpadWindow::settingsRequested);
    connect(m_view, &LaunchpadView::homeLauncherRequested, this, &LaunchpadWindow::homeLauncherRequested);
    connect(m_view, &LaunchpadView::reconnectRequested, this, &LaunchpadWindow::reconnectRequested);
    connect(m_view, &LaunchpadView::refreshRequested, this, &LaunchpadWindow::refreshRequested);
    connect(m_view, &LaunchpadView::styleChanged, this, &LaunchpadWindow::styleChanged);
    connect(m_view, &LaunchpadView::styleChanged, this, [this]() {
        m_userMoved = false;
        place();
    });
    connect(m_view, &LaunchpadView::preferredSizeChanged, this, [this]() {
        if (m_view->style() != LaunchpadStyle::Search)
            return;
        QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
        const QSize want = m_view->preferredSize(scr->availableGeometry());
        if (want.height() + 2 * kShadow != height()) {
            m_placing = true;
            resize(width(), want.height() + 2 * kShadow);
            m_placing = false;
        }
    });
}

void LaunchpadWindow::setDeviceName(const QString &name)
{
    m_view->setDeviceName(name);
    setWindowTitle(tr("Home of %1", "home.window.name").arg(name));
}

void LaunchpadWindow::place(const QPoint *anchor)
{
    QScreen *scr = anchor ? QGuiApplication::screenAt(*anchor) : nullptr;
    if (!scr)
        scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    if (!scr)
        return;
    const QRect avail = scr->availableGeometry();
    const LaunchpadStyle st = m_view->style();
    m_placing = true;
    QSize sz = m_view->preferredSize(avail.adjusted(kShadow, kShadow, -kShadow, -kShadow));
    resize(sz + QSize(2 * kShadow, 2 * kShadow));
    sz = size();
    QPoint pos;
    if (anchor) {
        // Open on the side of the anchor that has room, like a menu.
        const int x = anchor->x() + sz.width() > avail.right() ? anchor->x() - sz.width()
                                                               : anchor->x();
        const int y = anchor->y() + sz.height() > avail.bottom() ? anchor->y() - sz.height()
                                                                 : anchor->y();
        pos = QPoint(x, y);
    } else if (st == LaunchpadStyle::Grid) {
        pos = avail.center() - QPoint(sz.width() / 2, sz.height() / 2);
    } else if (st == LaunchpadStyle::Search) {
        pos = QPoint(avail.center().x() - sz.width() / 2, avail.top() + int(avail.height() * 0.18));
    } else {
        pos = QPoint(avail.left() + 12 - kShadow, avail.bottom() - sz.height() - 12 + kShadow);
    }
    pos.setX(qBound(avail.left(), pos.x(), qMax(avail.left(), avail.right() - sz.width())));
    pos.setY(qBound(avail.top(), pos.y(), qMax(avail.top(), avail.bottom() - sz.height())));
    move(pos);
    // The popup grows out of its anchor: it enters from the anchored edge (above when it opens
    // downwards, below when it was flipped to open upwards).
    m_slide = (anchor && pos.y() < anchor->y()) ? -8 : 8;
    m_placing = false;
}

void LaunchpadWindow::applyNativeChrome()
{
#ifdef Q_OS_MACOS
    mac_effects::setPanelBehavior(this);
    if (m_systemShadow)
        m_systemShadow = mac_effects::setSystemShadow(this, true);
#endif
}

void LaunchpadWindow::setVisible(bool visible)
{
    if (visible) {
        const bool wasHiding = m_hiding;
        if (m_anim)
            m_anim->stop();
        m_hiding = false;
        if (!isVisible() || wasHiding) {
            // Capture the resting position (place() ran just before) and start from the
            // current progress when an exit animation is being reverted.
            if (!wasHiding)
                m_basePos = pos();
            if (m_animated && !wasHiding) {
                applyProgress(0.0);
            }
        }
        const bool wasVisible = isVisible();
        QWidget::setVisible(true);
        if (!wasVisible)
            applyNativeChrome();
        if (m_animated)
            animateTo(true);
        else
            applyProgress(1.0);
        return;
    }
    if (!isVisible()) {
        QWidget::setVisible(false);
        return;
    }
    if (m_hiding)
        return;
    if (!m_animated) {
        QWidget::setVisible(false);
        return;
    }
    m_hiding = true;
    animateTo(false);
}

void LaunchpadWindow::applyProgress(double t)
{
    m_progress = t;
    const bool reduced = FupTheme::reducedMotion();
    setWindowOpacity(qBound(0.0, t, 1.0));
    const QPoint offset(0, reduced ? 0 : int(qRound(m_slide * (1.0 - t))));
    m_placing = true;
    move(m_basePos + offset);
    m_placing = false;
}

void LaunchpadWindow::animateTo(bool show)
{
    if (!m_anim) {
        m_anim = new QVariantAnimation(this);
        connect(m_anim, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &v) { applyProgress(v.toDouble()); });
        connect(m_anim, &QVariantAnimation::finished, this, [this]() {
            // stop() also emits finished(): only a run that reached its end completes the hide.
            if (m_hiding && m_anim->currentTime() >= m_anim->duration())
                finishHide();
        });
    }
    const bool reduced = FupTheme::reducedMotion();
    // Design 4.5: ~280 ms spring in, ~160 ms out; reduced motion is a plain 120 ms fade.
    const int duration = reduced ? 120 : (show ? 220 : 150);
    const double from = m_progress;
    const double to = show ? 1.0 : 0.0;
    m_anim->stop();
    m_anim->setEasingCurve(show ? QEasingCurve::OutCubic : QEasingCurve::InCubic);
    m_anim->setDuration(int(duration * qMax(0.15, qAbs(to - from))));
    m_anim->setStartValue(from);
    m_anim->setEndValue(to);
    m_anim->start();
}

void LaunchpadWindow::finishHide()
{
    m_hiding = false;
    // Back to the resting position while still mapped (a move on a hidden window is not always
    // forwarded to the platform window) and only then hide; the window is fully transparent here.
    m_placing = true;
    move(m_basePos);
    m_placing = false;
    QWidget::setVisible(false);
    setWindowOpacity(1.0);
    m_progress = 1.0;
}

void LaunchpadWindow::showLaunchpad()
{
    m_view->clearSearch();
    place();
    show();
    raise();
    activateWindow();
    m_view->focusSearch();
}

void LaunchpadWindow::showAt(const QPoint &globalAnchor)
{
    m_view->clearSearch();
    place(&globalAnchor);
    show();
    raise();
    activateWindow();
    m_view->focusSearch();
}

void LaunchpadWindow::toggle()
{
    if (isVisible() && !m_hiding)
        hide();
    else
        showLaunchpad();
}

void LaunchpadWindow::toggleAt(const QPoint &globalAnchor)
{
    if (isVisible() && !m_hiding)
        hide();
    else
        showAt(globalAnchor);
}

void LaunchpadWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(kShadow, kShadow, -kShadow, -kShadow);
    // Soft shadow: stacked translucent rounded rects, offset a little downwards.
    p.setPen(Qt::NoPen);
    const bool nativeMaterial = m_material && m_material->isActive();
    for (int i = m_systemShadow ? 0 : kShadow; i > 0; --i) {
        QColor c(0, 0, 0);
        c.setAlphaF(0.30 * (1.0 - double(i) / (kShadow + 1)) * (1.0 - double(i) / (kShadow + 1)) / 2.0);
        p.setBrush(c);
        p.drawRoundedRect(body.adjusted(-i, -i + 3, i, i + 3), kRadius + i, kRadius + i);
    }
    const QRectF r = body.adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, kRadius, kRadius);
    // Always paint a body fill so the window can never end up fully transparent: a moderate wash
    // over the native material (which only counts as active while its view is really on
    // screen), or a nearly opaque surface when there is none / "Reduce transparency" is on.
    QColor background = palette().color(QPalette::Window);
    if (mac_effects::reduceTransparency())
        background.setAlphaF(1.0);
    else
        background.setAlphaF(nativeMaterial ? 0.40 : 0.84);
    p.fillPath(path, background);
    QColor border = palette().color(QPalette::WindowText);
    border.setAlphaF(0.18);
    p.setPen(QPen(border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

void LaunchpadWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && !isActiveWindow())
        scheduleCloseCheck();
}

void LaunchpadWindow::scheduleCloseCheck()
{
    if (!m_closeOnDeactivate)
        return;
    QTimer::singleShot(150, this, [this]() {
        if (!m_closeOnDeactivate || !isVisible() || m_view->isMenuOpen() || isActiveWindow())
            return;
        if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
            return;
        QWidget *active = QApplication::activeWindow();
        if (active && (active == this || active->parentWidget() == this || isAncestorOf(active)))
            return;
        close();
    });
}

void LaunchpadWindow::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    if (!m_placing && isVisible())
        m_userMoved = true;
}

void LaunchpadWindow::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    emit dismissed();
}
