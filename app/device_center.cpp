#include "device_center.h"
#include "native_dialogs.h"

#include "config.h"
#include "device_profiles.h"
#include "device_settings_panel.h"
#include "ui/fup_badge.h"
#include "ui/fup_button.h"
#include "ui/fup_card.h"
#include "ui/fup_control.h"
#include "ui/fup_field.h"
#include "ui/fup_icon.h"
#include "ui/fup_label.h"
#include "ui/fup_section_header.h"
#include "ui/fup_theme.h"
#include "ui/spring_animation.h"

#include <QAbstractButton>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

/// Cross-fade-in of a panel: a spring drives an opacity effect that is removed from the render
/// path as soon as it reaches 1. With reduced motion the spring is the kit's 150 ms linear fade.
class DeviceFadeIn : public QObject
{
public:
    explicit DeviceFadeIn(QWidget *target) : QObject(target)
    {
        effect = new QGraphicsOpacityEffect(target);
        effect->setEnabled(false);
        target->setGraphicsEffect(effect);
        spring = new SpringAnimation(this);
        connect(spring, &SpringAnimation::valueChanged, this,
                [this](qreal v) { effect->setOpacity(qBound<qreal>(0.0, v, 1.0)); });
        connect(spring, &SpringAnimation::finished, this, [this]() { effect->setEnabled(false); });
    }
    void play() {
        effect->setOpacity(0.0);
        effect->setEnabled(true);
        spring->setValue(0.0);
        spring->animateTo(1.0);
    }

private:
    QGraphicsOpacityEffect *effect;
    SpringAnimation *spring;
};

/// Device icon in the detail header: clickable tile with a hover fill and a pencil badge that
/// fades in on hover or keyboard focus.
class DeviceIconTile : public FupControl
{
public:
    explicit DeviceIconTile(QWidget *parent = nullptr) : FupControl(parent)
    {
        setFixedSize(80, 80);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
    }
    void setPixmap(const QPixmap &value) {
        pixmap = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF body = bodyRect();
        using T = FupTheme::Token;
        beginBody(p, body);
        p.setPen(Qt::NoPen);
        QColor hover = FupTheme::color(T::Fill);
        hover.setAlphaF(hover.alphaF() * hoverProgress());
        p.setBrush(hover);
        p.drawRoundedRect(body, 18, 18);
        if (!pixmap.isNull()) {
            const QSizeF logical = QSizeF(pixmap.size()) / pixmap.devicePixelRatio();
            p.drawPixmap(QPointF(body.center().x() - logical.width() / 2, body.center().y() - logical.height() / 2),
                         pixmap);
        }
        // Pencil badge, bottom right.
        const qreal badgeOpacity = qMax(hoverProgress(), hasFocus() ? 1.0 : 0.0);
        if (badgeOpacity > 0.01) {
            p.setOpacity(badgeOpacity);
            const QRectF disc(body.right() - 22, body.bottom() - 22, 22, 22);
            p.setBrush(FupTheme::color(T::SecondaryBackground));
            p.setPen(QPen(FupTheme::color(T::Separator), 1.0));
            p.drawEllipse(disc);
            const QPixmap pencil = FupIcon::pixmap(QStringLiteral("pencil"), 12, FupTheme::color(T::Label),
                                                   devicePixelRatioF());
            p.drawPixmap(QPointF(disc.center().x() - 6, disc.center().y() - 6), pencil);
        }
        endBody(p);
        paintFocus(p, body, 18);
    }

private:
    QPixmap pixmap;
};

namespace {
constexpr int kDetailIconSize = 64;
constexpr int kNarrowWidth = 640;
const QSize kDefaultSize(760, 520);
const QSize kMinimumSize(600, 420);

QString idOf(const QListWidgetItem *item) {
    return item ? item->data(Qt::UserRole).toString() : QString();
}

/// Flat area painted with a theme token (and an optional hairline on some edges). Repaints when
/// the theme changes, so the window follows light/dark without any palette plumbing.
class Surface : public QWidget
{
public:
    explicit Surface(FupTheme::Token token, QWidget *parent = nullptr) : QWidget(parent), token(token)
    {
        connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
    }
    void setEdges(Qt::Edges value) {
        edges = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), FupTheme::color(token));
        if (!edges)
            return;
        p.setPen(QPen(FupTheme::color(FupTheme::Token::Separator), 1.0));
        const qreal w = width(), h = height();
        if (edges & Qt::RightEdge)
            p.drawLine(QPointF(w - 0.5, 0), QPointF(w - 0.5, h));
        if (edges & Qt::BottomEdge)
            p.drawLine(QPointF(0, h - 0.5), QPointF(w, h - 0.5));
        if (edges & Qt::TopEdge)
            p.drawLine(QPointF(0, 0.5), QPointF(w, 0.5));
    }

private:
    FupTheme::Token token;
    Qt::Edges edges;
};

/// A template glyph tinted with a token, optionally on a tinted disc.
class Glyph : public QWidget
{
public:
    Glyph(const QString &name, int size, FupTheme::Token token, int disc = 0, QWidget *parent = nullptr)
        : QWidget(parent), name(name), glyph(size), token(token), disc(disc)
    {
        const int side = disc > 0 ? disc : size;
        setFixedSize(side, side);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
    }
    void setName(const QString &value) {
        name = value;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor color = FupTheme::color(token);
        if (disc > 0) {
            p.setPen(Qt::NoPen);
            p.setBrush(FupTheme::tint(color));
            p.drawEllipse(rect());
        }
        const QPixmap pixmap = FupIcon::pixmap(name, glyph, color, devicePixelRatioF());
        p.drawPixmap((width() - glyph) / 2, (height() - glyph) / 2, pixmap);
    }

private:
    QString name;
    int glyph;
    FupTheme::Token token;
    int disc;
};

/// Wraps rows of widgets onto several lines when the panel is narrow (the kit buttons carry
/// their own focus inset, so the spacing here is only the visual gap minus that inset).
class FlowLayout : public QLayout
{
public:
    explicit FlowLayout(QWidget *parent) : QLayout(parent) { setContentsMargins(0, 0, 0, 0); }
    ~FlowLayout() override { qDeleteAll(items); }

    void addItem(QLayoutItem *item) override { items.append(item); }
    int count() const override { return items.size(); }
    QLayoutItem *itemAt(int index) const override { return items.value(index); }
    QLayoutItem *takeAt(int index) override {
        return index >= 0 && index < items.size() ? items.takeAt(index) : nullptr;
    }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return flow(QRect(0, 0, width, 0), true); }
    void setGeometry(const QRect &rect) override {
        QLayout::setGeometry(rect);
        flow(rect, false);
    }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override {
        QSize size;
        for (QLayoutItem *item : items)
            if (!item->isEmpty())
                size = size.expandedTo(item->minimumSize());
        const QMargins m = contentsMargins();
        return size + QSize(m.left() + m.right(), m.top() + m.bottom());
    }

private:
    int flow(const QRect &rect, bool testOnly) const {
        const QMargins m = contentsMargins();
        const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
        int x = area.x(), y = area.y(), lineHeight = 0;
        for (QLayoutItem *item : items) {
            if (item->isEmpty())
                continue;
            const QSize hint = item->sizeHint();
            if (x > area.x() && x + hint.width() > area.right() + 1) {
                x = area.x();
                y += lineHeight;
                lineHeight = 0;
            }
            if (!testOnly)
                item->setGeometry(QRect(QPoint(x, y), hint));
            x += hint.width();
            lineHeight = qMax(lineHeight, hint.height());
        }
        return y + lineHeight - rect.y() + m.bottom();
    }

    QList<QLayoutItem *> items;
};

QWidget *infoRow(const QString &label, QWidget *value, QWidget *parent, QWidget *trailing = nullptr) {
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(16, 0, trailing ? 8 : 16, 0);
    layout->setSpacing(12);
    auto *caption = new FupLabel(label, FupTheme::Role::Body, row);
    caption->setMinimumWidth(112);
    caption->setMaximumWidth(112);
    layout->addWidget(caption);
    layout->addWidget(value, 1);
    if (trailing)
        layout->addWidget(trailing, 0, Qt::AlignVCenter);
    return row;
}

FupLabel *valueLabel(QWidget *parent) {
    auto *label = new FupLabel(QString(), FupTheme::Role::Body, parent);
    label->setToken(FupTheme::Token::SecondaryLabel);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setWordWrap(true);
    label->setMaxLines(2);
    return label;
}

void setValue(FupLabel *label, const QString &text) {
    label->setText(text);
    label->setToolTip(text);
}

FupButton *actionButton(const QString &text, const QString &icon, FupButton::Variant variant, QWidget *parent) {
    auto *button = new FupButton(text, variant, parent);
    button->setIconName(icon);
    return button;
}

/// Header + plain card with a flowing row of buttons.
QWidget *actionGroup(const QString &title, const QList<FupButton *> &buttons, QWidget *parent) {
    auto *group = new QWidget(parent);
    auto *layout = new QVBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *header = new FupSectionHeader(title, group);
    header->setIndent(20);
    layout->addWidget(header);
    auto *card = new FupCard(group);
    card->setPadding(8);
    auto *holder = new QWidget(card);
    auto *flow = new FlowLayout(holder);
    for (FupButton *button : buttons) {
        button->setParent(holder);
        flow->addWidget(button);
    }
    card->addWidget(holder);
    layout->addWidget(card);
    return group;
}

/// Small modal picker: three presets, "Choose image..." and "Reset". Nothing is saved here:
/// the caller applies value() when the dialog is accepted.
class IconDialog : public QDialog
{
public:
    IconDialog(const QString &current, QWidget *parent)
        : QDialog(parent), _value(current)
    {
        setWindowTitle(tr("Device icon", "cc.icon.title"));
        auto *root = new QVBoxLayout(this);

        auto *presets = new QHBoxLayout;
        group = new QButtonGroup(this);
        group->setExclusive(true);
        const QStringList ids = DeviceProfiles::presetIds();
        const QStringList labels = {tr("Phone", "cc.icon.phone"), tr("Tablet", "cc.icon.tablet"),
                                    tr("Foldable", "cc.icon.foldable")};
        for (int i = 0; i < ids.size(); ++i) {
            auto *column = new QVBoxLayout;
            auto *button = new QToolButton(this);
            button->setCheckable(true);
            button->setAutoRaise(false);
            button->setFixedSize(64, 64);
            button->setIconSize(QSize(48, 48));
            button->setIcon(QIcon(DeviceProfiles::presetPixmap(ids[i], 48, devicePixelRatioF(), palette())));
            button->setAccessibleName(labels[i]);
            button->setToolTip(labels[i]);
            button->setProperty("preset", ids[i]);
            group->addButton(button);
            auto *caption = new QLabel(labels[i], this);
            caption->setAlignment(Qt::AlignCenter);
            column->addWidget(button, 0, Qt::AlignHCenter);
            column->addWidget(caption);
            presets->addLayout(column);
        }
        root->addLayout(presets);

        preview = new QLabel(this);
        preview->setAlignment(Qt::AlignCenter);
        preview->setFixedHeight(64);
        root->addWidget(preview);

        auto *row = new QHBoxLayout;
        auto *choose = new QPushButton(tr("Choose image...", "cc.icon.custom"), this);
        auto *reset = new QPushButton(tr("Reset", "cc.icon.reset"), this);
        row->addWidget(choose);
        row->addWidget(reset);
        row->addStretch(1);
        root->addLayout(row);

        errorLabel = new QLabel(this);
        errorLabel->setWordWrap(true);
        errorLabel->setTextFormat(Qt::PlainText);
        errorLabel->setAccessibleName(tr("Error", "cc.icon.error_name"));
        errorLabel->hide();
        root->addWidget(errorLabel);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("OK", "cc.icon.ok"));
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel", "cc.icon.cancel"));
        root->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        connect(group, QOverload<QAbstractButton *>::of(&QButtonGroup::buttonClicked), this, [this](QAbstractButton *b) {
            _value = DeviceProfiles::presetValue(b->property("preset").toString());
            errorLabel->hide();
            refreshPreview();
        });
        connect(choose, &QPushButton::clicked, this, [this] { chooseImage(); });
        connect(reset, &QPushButton::clicked, this, [this] {
            _value.clear();
            errorLabel->hide();
            refreshPreview();
        });
        refreshPreview();
    }

    QString value() const { return _value; }

private:
    void chooseImage() {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Choose image...", "cc.icon.custom"), QDir::homePath(),
            tr("Images (*.png *.jpg *.jpeg *.svg)", "cc.icon.filter"));
        if (path.isEmpty())
            return;
        QImage image;
        if (!DeviceProfiles::loadIconImage(path, &image)) {
            errorLabel->setText(tr("Could not use that image. Choose a PNG, JPG or SVG under 10 MB.", "cc.icon.err"));
            errorLabel->show();
            return;
        }
        errorLabel->hide();
        _value = path;
        refreshPreview();
    }

    void refreshPreview() {
        const QString preset = DeviceProfiles::presetOf(_value);
        const QString shown = _value.isEmpty() ? QStringLiteral("phone") : preset;
        for (QAbstractButton *button : group->buttons())
            button->setChecked(button->property("preset").toString() == shown);
        if (!shown.isEmpty()) {
            preview->setPixmap(DeviceProfiles::presetPixmap(shown, 56, devicePixelRatioF(), palette()));
            return;
        }
        QImage image;
        if (DeviceProfiles::loadIconImage(_value, &image)) {
            QPixmap pixmap = QPixmap::fromImage(image.scaled(QSize(56, 56) * devicePixelRatioF(),
                                                             Qt::KeepAspectRatio, Qt::SmoothTransformation));
            pixmap.setDevicePixelRatio(devicePixelRatioF());
            preview->setPixmap(pixmap);
        }
    }

    QString _value;
    QButtonGroup *group;
    QLabel *preview;
    QLabel *errorLabel;
};

void writeGeometry(const QString &path, const QByteArray &geometry) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    {
        QSettings set(path, QSettings::IniFormat);
        set.setValue("deviceCenter/geometry", geometry);
        set.sync();
    }
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
}
} // namespace

DeviceCenter::DeviceCenter(DeviceProfiles *profilesArg, Config *configArg, QWidget *parent)
    : QWidget(parent, Qt::Window), profiles(profilesArg), config(configArg)
{
    FupTheme::init();
    setWindowTitle(tr("Control center", "cc.title"));
    setMinimumSize(kMinimumSize);
    resize(kDefaultSize);
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, [this]() {
        update();
        refreshIcons();
    });

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    stack = new QStackedWidget(this);
    root->addWidget(stack, 1);

    // Page 0: empty state.
    auto *empty = new Surface(FupTheme::Token::Background, stack);
    emptyPage = empty;
    auto *emptyLayout = new QVBoxLayout(empty);
    emptyLayout->setContentsMargins(24, 24, 24, 24);
    emptyLayout->addStretch(2);
    auto *emptyColumn = new QWidget(empty);
    emptyColumn->setMaximumWidth(360);
    auto *column = new QVBoxLayout(emptyColumn);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(8);
    auto *emptyGlyph = new Glyph(QStringLiteral("phone"), 36, FupTheme::Token::Accent, 88, emptyColumn);
    auto *emptyTitle = new FupLabel(tr("No devices yet", "cc.empty.title"), FupTheme::Role::Title, emptyColumn);
    emptyTitle->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    emptyTitle->setWordWrap(true);
    auto *emptyBody =
        new FupLabel(tr("Connect a phone and it will appear here.", "cc.empty.body"), FupTheme::Role::Body, emptyColumn);
    emptyBody->setToken(FupTheme::Token::SecondaryLabel);
    emptyBody->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    emptyBody->setWordWrap(true);
    setupButton = new FupButton(tr("Configure phone...", "cc.empty.setup"), FupButton::Variant::Primary, emptyColumn);
    setupButton->setSize(FupButton::Size::Large);
    setupButton->setIconName(QStringLiteral("phone"));
    column->addWidget(emptyGlyph, 0, Qt::AlignHCenter);
    column->addSpacing(8);
    column->addWidget(emptyTitle);
    column->addWidget(emptyBody);
    column->addSpacing(16);
    column->addWidget(setupButton, 0, Qt::AlignHCenter);
    emptyLayout->addWidget(emptyColumn, 0, Qt::AlignHCenter);
    emptyLayout->addStretch(3);
    stack->addWidget(empty);
    emptyFade = new DeviceFadeIn(empty);
    connect(setupButton, &FupButton::clicked, this, &DeviceCenter::setupRequested);

    // Page 1: list and detail.
    splitter = new QSplitter(Qt::Horizontal, stack);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(1);

    sidePane = new Surface(FupTheme::Token::SidebarFallback, splitter);
    sidePane->setMinimumWidth(260);
    auto *sideLayout = new QVBoxLayout(sidePane);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(0);
    auto *listTitle = new FupLabel(tr("Devices", "cc.list.name"), FupTheme::Role::Title, sidePane);
    auto *titleBox = new QWidget(sidePane);
    auto *titleLayout = new QHBoxLayout(titleBox);
    titleLayout->setContentsMargins(22, 18, 16, 8);
    titleLayout->addWidget(listTitle);
    sideLayout->addWidget(titleBox);

    list = new QListWidget(sidePane);
    list->setAccessibleName(tr("Devices", "cc.list.name"));
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setUniformItemSizes(true);
    list->setAlternatingRowColors(false);
    DeviceCardWidget::installListStyle(list);
    sideLayout->addWidget(list, 1);

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    detail = new Surface(FupTheme::Token::GroupedBackground, scroll);
    scroll->setWidget(detail);
    auto *outer = new QVBoxLayout(detail);
    outer->setContentsMargins(0, 0, 0, 0);
    detailContent = new QWidget(detail);
    detailContent->setMaximumWidth(680);
    outer->addWidget(detailContent, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);
    detailFade = new DeviceFadeIn(detailContent);

    // Cards carry a 4 px focus inset, so the content margin is 16 - 4.
    auto *d = new QVBoxLayout(detailContent);
    d->setContentsMargins(12, 20, 12, 24);
    d->setSpacing(0);

    // Header: icon tile, name, status badges.
    auto *header = new QHBoxLayout;
    header->setContentsMargins(4, 0, 4, 0);
    header->setSpacing(12);
    iconTile = new DeviceIconTile(detailContent);
    iconTile->setAccessibleName(tr("Change icon...", "cc.icon.change"));
    iconTile->setToolTip(tr("Change icon...", "cc.icon.change"));
    titleLabel = new FupLabel(QString(), FupTheme::Role::Title, detailContent);
    titleLabel->setWordWrap(true);
    titleLabel->setMaxLines(2);
    stateBadge = new FupBadge(QString(), FupBadge::Tone::Neutral, detailContent);
    transportBadge = new FupBadge(QString(), FupBadge::Tone::Neutral, detailContent);
    changeIconButton = actionButton(tr("Change icon...", "cc.icon.change"), QStringLiteral("pencil"),
                                    FupButton::Variant::Tertiary, detailContent);
    changeIconButton->setSize(FupButton::Size::Compact);
    auto *badges = new QHBoxLayout;
    badges->setContentsMargins(0, 0, 0, 0);
    badges->setSpacing(6);
    badges->addWidget(stateBadge);
    badges->addWidget(transportBadge);
    badges->addStretch(1);
    auto *titleColumn = new QVBoxLayout;
    titleColumn->setSpacing(6);
    titleColumn->addStretch(1);
    titleColumn->addWidget(titleLabel);
    titleColumn->addLayout(badges);
    titleColumn->addWidget(changeIconButton, 0, Qt::AlignLeft);
    titleColumn->addStretch(1);
    header->addWidget(iconTile, 0, Qt::AlignTop);
    header->addLayout(titleColumn, 1);
    d->addLayout(header);
    d->addSpacing(16);

    // Details card: name, then read-only facts.
    auto *details = new FupCard(detailContent);
    details->setGrouped(true);
    nameField = FupField::text(details);
    nameField->setAccessibleLabel(tr("Name", "cc.name.label"));
    nameEdit = nameField->lineEdit();
    nameEdit->setMaxLength(DeviceProfiles::kMaxNameLength);
    resetNameButton = actionButton(tr("Reset name", "cc.name.reset"), QString(), FupButton::Variant::Tertiary, details);
    resetNameButton->setSize(FupButton::Size::Compact);
    auto *nameRow = new QWidget(details);
    {
        auto *nameLayout = new QHBoxLayout(nameRow);
        nameLayout->setContentsMargins(16, 0, 8, 0);
        nameLayout->setSpacing(12);
        auto *caption = new FupLabel(tr("Name", "cc.name.label"), FupTheme::Role::Body, nameRow);
        caption->setMinimumWidth(112);
        caption->setMaximumWidth(112);
        nameLayout->addWidget(caption);
        nameLayout->addWidget(nameField, 1);
        nameLayout->addWidget(resetNameButton);
    }
    details->addRow(nameRow);
    connValue = valueLabel(details);
    pairValue = valueLabel(details);
    appValue = valueLabel(details);
    seenValue = valueLabel(details);
    idValue = valueLabel(details);
    idValue->setMaxLines(1);
    copyIdButton = new FupButton(QString(), FupButton::Variant::Tertiary, details);
    copyIdButton->setIconName(QStringLiteral("copy"));
    copyIdButton->setIconOnly(true);
    copyIdButton->setAccessibleLabel(tr("Copy identifier", "cc.f.id.copy"));
    copyIdButton->setToolTip(tr("Copy identifier", "cc.f.id.copy"));
    details->addRow(infoRow(tr("Connection", "cc.f.connection"), connValue, details));
    details->addRow(infoRow(tr("Pairing", "cc.f.pairing"), pairValue, details));
    details->addRow(infoRow(tr("FUP app", "cc.f.app"), appValue, details));
    details->addRow(infoRow(tr("Last seen", "cc.f.seen"), seenValue, details));
    details->addRow(infoRow(tr("Identifier", "cc.f.id"), idValue, details, copyIdButton));
    d->addWidget(details);

    copyTimer = new QTimer(this);
    copyTimer->setSingleShot(true);
    copyTimer->setInterval(1500);
    connect(copyTimer, &QTimer::timeout, this, [this]() { copyIdButton->setIconName(QStringLiteral("copy")); });

    reconnectButton = actionButton(tr("Reconnect", "cc.act.reconnect"), QStringLiteral("refresh"),
                                   FupButton::Variant::Secondary, detailContent);
    pairButton = actionButton(tr("Pair", "cc.act.pair"), QStringLiteral("link"), FupButton::Variant::Secondary,
                              detailContent);
    adbWifiButton = actionButton(tr("Link adb over Wi-Fi...", "cc.act.adbwifi_link"), QStringLiteral("link"),
                                 FupButton::Variant::Secondary, detailContent);
    d->addWidget(actionGroup(tr("Connection", "cc.group.connection"), {reconnectButton, pairButton, adbWifiButton},
                             detailContent));

    openHomeButton = actionButton(tr("Open Home", "cc.act.open_home"), QStringLiteral("home"),
                                  FupButton::Variant::Secondary, detailContent);
    homeLauncherButton = actionButton(tr("Add Home launcher", "cc.act.add_home"), QStringLiteral("launcher-add"),
                                      FupButton::Variant::Secondary, detailContent);
    configureHomeButton = actionButton(tr("Home settings...", "cc.act.configure_home"), QStringLiteral("gear"),
                                       FupButton::Variant::Secondary, detailContent);
    homeGroup = actionGroup(tr("Home", "cc.group.home"), {openHomeButton, homeLauncherButton, configureHomeButton},
                            detailContent);
    d->addWidget(homeGroup);

    addAllButton = actionButton(tr("Add all launchers", "cc.act.add_all"), QStringLiteral("plus"),
                                FupButton::Variant::Secondary, detailContent);
    removeAllButton = actionButton(tr("Remove all launchers", "cc.act.remove_all"), QStringLiteral("minus"),
                                   FupButton::Variant::Destructive, detailContent);
    appsGroup = actionGroup(tr("Apps on this device", "cc.group.apps"), {addAllButton, removeAllButton}, detailContent);
    d->addWidget(appsGroup);

    auto *forgetHolder = new QWidget(detailContent);
    auto *forgetLayout = new QHBoxLayout(forgetHolder);
    forgetLayout->setContentsMargins(4, 24, 4, 0);
    forgetButton = actionButton(tr("Forget device...", "cc.act.forget"), QStringLiteral("trash"),
                                FupButton::Variant::Destructive, forgetHolder);
    forgetLayout->addWidget(forgetButton);
    forgetLayout->addStretch(1);
    d->addWidget(forgetHolder);

    // With a Config the detail side is a tab widget: General (the page above) plus the settings tabs.
    if (config) {
        settings = new DeviceSettingsPanel(config, splitter);
        settings->setGeneralPage(scroll);
        splitter->addWidget(settings);
        configureHomeButton->hide(); // lives in the Home tab
        forgetHolder->hide();        // lives in the Advanced tab
        connect(settings, &DeviceSettingsPanel::configureHomeRequested, this, &DeviceCenter::configureHomeRequested);
        connect(settings, &DeviceSettingsPanel::homeSettingsApplied, this, &DeviceCenter::homeSettingsApplied);
        connect(settings, &DeviceSettingsPanel::homeLauncherRequested, this, [this](const QString &deviceId) {
            if (snapshotFor(deviceId).hasHomeLauncher)
                emit removeHomeLauncherRequested(deviceId);
            else
                emit addHomeLauncherRequested(deviceId);
        });
        connect(settings, &DeviceSettingsPanel::reconnectRequested, this, &DeviceCenter::reconnectRequested);
        connect(settings, &DeviceSettingsPanel::forgetClicked, this, [this] { confirmForget(); });
    } else {
        splitter->addWidget(scroll);
    }
    stack->addWidget(splitter);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({270, 490});

    // Footer: transient messages ("Reconnecting to %1...").
    auto *strip = new Surface(FupTheme::Token::Background, this);
    strip->setEdges(Qt::TopEdge);
    statusStrip = strip;
    auto *stripLayout = new QHBoxLayout(strip);
    stripLayout->setContentsMargins(16, 8, 16, 8);
    stripLayout->setSpacing(8);
    stripLayout->addWidget(new Glyph(QStringLiteral("info"), 14, FupTheme::Token::SecondaryLabel, 0, strip), 0,
                           Qt::AlignTop);
    statusLabel = new FupLabel(QString(), FupTheme::Role::Caption, strip);
    statusLabel->setToken(FupTheme::Token::SecondaryLabel);
    statusLabel->setWordWrap(true);
    statusLabel->setAccessibleName(tr("Status", "cc.status.name"));
    stripLayout->addWidget(statusLabel, 1);
    strip->hide();
    root->addWidget(strip);

    // Tab order: list, name, icon, then the actions.
    setTabOrder(list, nameEdit);
    setTabOrder(nameEdit, resetNameButton);
    setTabOrder(resetNameButton, copyIdButton);
    setTabOrder(copyIdButton, iconTile);
    setTabOrder(iconTile, changeIconButton);
    setTabOrder(changeIconButton, reconnectButton);
    setTabOrder(reconnectButton, pairButton);
    setTabOrder(pairButton, adbWifiButton);
    setTabOrder(adbWifiButton, openHomeButton);
    setTabOrder(openHomeButton, homeLauncherButton);
    setTabOrder(homeLauncherButton, configureHomeButton);
    setTabOrder(configureHomeButton, addAllButton);
    setTabOrder(addAllButton, removeAllButton);
    setTabOrder(removeAllButton, forgetButton);

    auto *rename = new QShortcut(QKeySequence(Qt::Key_F2), this);
    connect(rename, &QShortcut::activated, this, [this] {
        nameEdit->setFocus();
        nameEdit->selectAll();
    });

    connect(list, &QListWidget::currentItemChanged, this, [this] { onCurrentChanged(); });
    connect(list, &QListWidget::itemSelectionChanged, this, [this] {
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            if (auto *card = qobject_cast<DeviceCardWidget *>(list->itemWidget(item)))
                card->setSelected(item->isSelected());
        }
    });
    connect(nameEdit, &QLineEdit::editingFinished, this, &DeviceCenter::commitName);
    connect(resetNameButton, &FupButton::clicked, this, &DeviceCenter::resetName);
    connect(iconTile, &FupControl::clicked, this, &DeviceCenter::chooseIcon);
    connect(changeIconButton, &FupButton::clicked, this, &DeviceCenter::chooseIcon);
    connect(copyIdButton, &FupButton::clicked, this, &DeviceCenter::copyIdentifier);
    connect(forgetButton, &FupButton::clicked, this, &DeviceCenter::confirmForget);
    connect(reconnectButton, &FupButton::clicked, this, [this] { emit reconnectRequested(currentId); });
    connect(pairButton, &FupButton::clicked, this, [this] {
        const DeviceInfoSnapshot s = snapshotFor(currentId);
        if (s.paired)
            emit unpairRequested(currentId);
        else
            emit pairRequested(currentId);
    });
    connect(adbWifiButton, &FupButton::clicked, this, [this] { emit adbWifiRequested(currentId); });
    connect(openHomeButton, &FupButton::clicked, this, [this] { emit openHomeRequested(currentId); });
    connect(configureHomeButton, &FupButton::clicked, this, [this] { emit configureHomeRequested(currentId); });
    connect(homeLauncherButton, &FupButton::clicked, this, [this] {
        if (snapshotFor(currentId).hasHomeLauncher)
            emit removeHomeLauncherRequested(currentId);
        else
            emit addHomeLauncherRequested(currentId);
    });
    connect(addAllButton, &FupButton::clicked, this, [this] { emit addAllLaunchersRequested(currentId); });
    connect(removeAllButton, &FupButton::clicked, this, [this] { emit removeAllLaunchersRequested(currentId); });

    if (profiles) {
        connect(profiles, &DeviceProfiles::profileChanged, this, &DeviceCenter::onProfileChanged);
        connect(profiles, &DeviceProfiles::knownDevicesChanged, this, [this] { rebuild(); });
    }

    if (profiles) {
        QSettings set(profiles->settingsPath(), QSettings::IniFormat);
        const QByteArray geometry = set.value("deviceCenter/geometry").toByteArray();
        if (!geometry.isEmpty())
            restoreGeometry(geometry);
    }
    rebuild();
}

// ---------------------------------------------------------------- state in

void DeviceCenter::setDevices(const QList<DeviceInfoSnapshot> &devices)
{
    snapshots = devices;
    rebuild();
}

void DeviceCenter::updateDevice(const DeviceInfoSnapshot &snapshot)
{
    if (snapshot.id.isEmpty())
        return;
    bool found = false;
    for (DeviceInfoSnapshot &s : snapshots) {
        if (s.id == snapshot.id) {
            s = snapshot;
            found = true;
            break;
        }
    }
    if (!found)
        snapshots.append(snapshot);
    rebuild();
}

void DeviceCenter::selectDevice(const QString &id)
{
    if (QListWidgetItem *item = itemFor(id))
        list->setCurrentItem(item);
}

QString DeviceCenter::currentDeviceId() const
{
    return currentId;
}

void DeviceCenter::setStatusMessage(const QString &message)
{
    statusLabel->setText(message);
    statusStrip->setVisible(!message.isEmpty());
}

void DeviceCenter::setBusy(bool value)
{
    busy = value;
    refreshDetail();
}

// ---------------------------------------------------------------- list

DeviceInfoSnapshot DeviceCenter::snapshotFor(const QString &id) const
{
    for (const DeviceInfoSnapshot &s : snapshots)
        if (s.id == id)
            return s;
    DeviceInfoSnapshot offline;
    offline.id = id;
    return offline;
}

QListWidgetItem *DeviceCenter::itemFor(const QString &id) const
{
    for (int i = 0; i < list->count(); ++i)
        if (idOf(list->item(i)) == id)
            return list->item(i);
    return nullptr;
}

void DeviceCenter::sortSnapshots()
{
    auto seen = [this](const DeviceInfoSnapshot &s) {
        return s.lastSeen.isValid() ? s.lastSeen : (profiles ? profiles->lastSeen(s.id) : QDateTime());
    };
    auto nameOf = [this](const DeviceInfoSnapshot &s) {
        return profiles ? profiles->displayName(s.id, s.modelHint) : (s.modelHint.isEmpty() ? s.id : s.modelHint);
    };
    std::stable_sort(snapshots.begin(), snapshots.end(), [&](const DeviceInfoSnapshot &a, const DeviceInfoSnapshot &b) {
        if (a.connected != b.connected)
            return a.connected;
        const QDateTime sa = seen(a), sb = seen(b);
        if (sa != sb)
            return sa > sb;
        return nameOf(a).localeAwareCompare(nameOf(b)) < 0;
    });
}

void DeviceCenter::rebuild()
{
    // Known devices that nobody reported are shown offline from their stored history.
    if (profiles) {
        const QStringList known = profiles->knownDeviceIds();
        for (const QString &id : known) {
            bool present = false;
            for (const DeviceInfoSnapshot &s : snapshots)
                present = present || s.id == id;
            if (!present) {
                DeviceInfoSnapshot offline;
                offline.id = id;
                offline.modelHint = profiles->modelHint(id);
                snapshots.append(offline);
            }
        }
    }
    sortSnapshots();

    const QString keep = currentId;
    list->blockSignals(true);
    list->clear();
    for (const DeviceInfoSnapshot &s : snapshots) {
        auto *item = new QListWidgetItem(list);
        item->setData(Qt::UserRole, s.id);
        item->setSizeHint(QSize(0, DeviceCardWidget::kHeight));
        auto *card = new DeviceCardWidget(list);
        connect(card, &DeviceCardWidget::adbWifiRequested, this, &DeviceCenter::adbWifiRequested);
        list->setItemWidget(item, card);
        refreshRow(item);
    }
    list->blockSignals(false);

    const int page = snapshots.isEmpty() ? 0 : 1;
    if (stack->currentIndex() != page && page == 0)
        emptyFade->play();
    stack->setCurrentIndex(page);
    if (snapshots.isEmpty()) {
        currentId.clear();
        settingsDevice.clear();
        shownId.clear();
        return;
    }
    QListWidgetItem *target = itemFor(keep);
    if (!target)
        target = list->item(0);
    list->blockSignals(true);
    list->setCurrentItem(target);
    list->blockSignals(false);
    for (int i = 0; i < list->count(); ++i)
        if (auto *card = qobject_cast<DeviceCardWidget *>(list->itemWidget(list->item(i))))
            card->setSelected(list->item(i)->isSelected());
    currentId = idOf(target);
    refreshDetail();
}

void DeviceCenter::refreshRow(QListWidgetItem *item)
{
    const QString id = idOf(item);
    auto *card = qobject_cast<DeviceCardWidget *>(list->itemWidget(item));
    if (!card)
        return;
    const DeviceInfoSnapshot s = snapshotFor(id);
    const QString name = profiles ? profiles->displayName(id, s.modelHint) : (s.modelHint.isEmpty() ? id : s.modelHint);
    const QDateTime seen = s.lastSeen.isValid() ? s.lastSeen : (profiles ? profiles->lastSeen(id) : QDateTime());
    const qreal dpr = devicePixelRatioF();
    const QPixmap icon = profiles ? profiles->icon(id, DeviceCardWidget::kIconSize, dpr, palette())
                                  : DeviceProfiles::presetPixmap("phone", DeviceCardWidget::kIconSize, dpr, palette());
    card->setContent(s, name, icon, seen);
    item->setData(Qt::AccessibleTextRole, DeviceCardWidget::accessibleSummary(s, name, seen));
    item->setToolTip(name);
}

void DeviceCenter::onProfileChanged(const QString &id)
{
    if (QListWidgetItem *item = itemFor(id)) {
        refreshRow(item);
        if (id == currentId)
            refreshDetail();
    } else {
        rebuild();
    }
}

// ---------------------------------------------------------------- detail

void DeviceCenter::onCurrentChanged()
{
    // Save a half-typed name before the field switches device.
    if (!boundId.isEmpty() && boundId != idOf(list->currentItem()))
        commitName();
    currentId = idOf(list->currentItem());
    refreshDetail();
}

void DeviceCenter::refreshDetail()
{
    detail->setEnabled(!currentId.isEmpty());
    if (settings && settingsDevice != currentId) {
        // Only when the device changes: a state update must not overwrite a half-typed value.
        settingsDevice = currentId;
        settings->setDevice(currentId, snapshotFor(currentId).connected);
    }
    if (currentId.isEmpty())
        return;
    const DeviceInfoSnapshot s = snapshotFor(currentId);
    const QString name = profiles ? profiles->displayName(currentId, s.modelHint) : currentId;
    const QDateTime seen = s.lastSeen.isValid() ? s.lastSeen : (profiles ? profiles->lastSeen(currentId) : QDateTime());

    // A different device slides its facts in; a state update on the same one does not replay it.
    if (shownId != currentId) {
        shownId = currentId;
        detailFade->play();
    }

    boundId = currentId;
    titleLabel->setText(name);
    titleLabel->setToolTip(name);
    if (!nameEdit->isModified()) {
        nameEdit->setText(profiles ? profiles->customName(currentId) : QString());
        nameEdit->setModified(false);
    }
    nameField->setPlaceholderText(s.modelHint.isEmpty() ? tr("Device name", "cc.name.placeholder") : s.modelHint);
    resetNameButton->setEnabled(!busy && profiles && !profiles->customName(currentId).isEmpty());

    const qreal dpr = devicePixelRatioF();
    QPixmap icon = profiles ? profiles->icon(currentId, kDetailIconSize, dpr, palette())
                            : DeviceProfiles::presetPixmap("phone", kDetailIconSize, dpr, palette());
    if (!s.connected && !icon.isNull()) {
        QPixmap dimmed(icon.size());
        dimmed.setDevicePixelRatio(icon.devicePixelRatio());
        dimmed.fill(Qt::transparent);
        QPainter p(&dimmed);
        p.setOpacity(0.5);
        p.drawPixmap(0, 0, icon);
        icon = dimmed;
    }
    iconTile->setPixmap(icon);

    const DeviceCardWidget::StateStyle style = DeviceCardWidget::stateStyle(s);
    stateBadge->setText(style.text);
    stateBadge->setTone(style.tone);
    stateBadge->setIconName(style.icon);
    transportBadge->setVisible(s.connected);
    if (s.connected) {
        transportBadge->setText(DeviceCardWidget::connectionText(s));
        transportBadge->setIconName(s.transport == DeviceInfoSnapshot::Transport::Usb ? QStringLiteral("usb-cable")
                                                                                      : QStringLiteral("wifi"));
    }

    setValue(connValue, DeviceCardWidget::connectionText(s));
    setValue(pairValue, DeviceCardWidget::pairingText(s));
    setValue(appValue, DeviceCardWidget::appText(s));
    setValue(seenValue, DeviceCardWidget::lastSeenText(s, seen));
    setValue(idValue, currentId);

    // One primary action at a time: the next useful step for this device.
    const bool needsPairing = s.connected && !s.paired && !s.pairingPending;
    reconnectButton->setVariant(!s.connected ? FupButton::Variant::Primary : FupButton::Variant::Secondary);
    pairButton->setVariant(needsPairing ? FupButton::Variant::Primary : FupButton::Variant::Secondary);
    openHomeButton->setVariant(s.connected && s.paired ? FupButton::Variant::Primary : FupButton::Variant::Secondary);

    const QString offlineTip = tr("Connect the device to use this", "cc.tip.offline");
    pairButton->setText(s.paired ? tr("Unpair", "cc.act.unpair") : tr("Pair", "cc.act.pair"));
    pairButton->setIconName(s.paired ? QStringLiteral("link-broken") : QStringLiteral("link"));
    // Never disabled after unpairing: closing the command channel drops a Wi-Fi phone to "offline".
    const bool pairUsable = s.connected || !s.paired;
    pairButton->setEnabled(!busy && pairUsable);
    pairButton->setToolTip(pairUsable ? QString() : offlineTip);
    reconnectButton->setEnabled(!busy);
    adbWifiButton->setVisible(s.connected && s.transport == DeviceInfoSnapshot::Transport::Link);
    adbWifiButton->setEnabled(!busy);
    openHomeButton->setEnabled(!busy);
    configureHomeButton->setEnabled(!busy);
    homeLauncherButton->setText(s.hasHomeLauncher ? tr("Remove Home launcher", "cc.act.remove_home")
                                                  : tr("Add Home launcher", "cc.act.add_home"));
    homeLauncherButton->setIconName(s.hasHomeLauncher ? QStringLiteral("minus") : QStringLiteral("launcher-add"));
    homeLauncherButton->setEnabled(!busy);
    homeLauncherButton->setVisible(s.launchersSupported);
    if (settings)
        settings->setHomeLauncherState(s.launchersSupported, s.hasHomeLauncher);
    appsGroup->setVisible(s.launchersSupported);
    addAllButton->setEnabled(!busy);
    removeAllButton->setEnabled(!busy);
    forgetButton->setEnabled(!busy);
    iconTile->setEnabled(!busy);
    changeIconButton->setEnabled(!busy);
    nameField->setEnabled(!busy);
}

void DeviceCenter::refreshIcons()
{
    for (int i = 0; i < list->count(); ++i)
        refreshRow(list->item(i));
    refreshDetail();
}

void DeviceCenter::copyIdentifier()
{
    if (currentId.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(currentId);
    copyIdButton->setIconName(QStringLiteral("check"));
    copyTimer->start();
}

void DeviceCenter::commitName()
{
    if (!profiles || boundId.isEmpty() || !nameEdit->isModified())
        return;
    const QString id = boundId;
    const QString typed = DeviceProfiles::sanitizeName(nameEdit->text());
    nameEdit->setModified(false);
    if (typed == profiles->customName(id))
        return;
    // An empty name is the same as "reset": the model hint shows again.
    profiles->setProfile(id, typed, profiles->iconPath(id));
}

void DeviceCenter::resetName()
{
    if (!profiles || currentId.isEmpty())
        return;
    nameEdit->setModified(false);
    nameEdit->clear();
    profiles->setProfile(currentId, QString(), profiles->iconPath(currentId));
}

void DeviceCenter::chooseIcon()
{
    if (!profiles || currentId.isEmpty())
        return;
    const QString id = currentId;
    IconDialog dialog(profiles->iconPath(id), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QString error;
    if (!profiles->setProfile(id, profiles->customName(id), dialog.value(), &error))
        setStatusMessage(error);
}

void DeviceCenter::confirmForget()
{
    if (!profiles || currentId.isEmpty())
        return;
    const QString id = currentId;
    const QString name = profiles->displayName(id, snapshotFor(id).modelHint);

    QMessageBox box(QMessageBox::Warning, tr("Forget %1?", "cc.forget.title").arg(name),
                    tr("FUP will remove this device from the list and delete its name, icon, pairing, icon cache and "
                       "launchers. The app on the phone is not uninstalled. If it is still connected by USB it will "
                       "reappear as a new device and you will have to pair it again.",
                       "cc.forget.body"),
                    QMessageBox::NoButton, this);
    box.setTextFormat(Qt::PlainText);
    QPushButton *forget = box.addButton(tr("Forget", "cc.forget.ok"), QMessageBox::DestructiveRole);
    QPushButton *cancel = box.addButton(tr("Cancel", "cc.forget.cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    native_dialogs::exec(&box);
    if (box.clickedButton() != forget)
        return;

    nameEdit->setModified(false);
    boundId.clear();
    settingsDevice.clear();
    profiles->forget(id);
    if (config)
        config->clearDeviceSettings(id);
    for (int i = 0; i < snapshots.size(); ++i) {
        if (snapshots[i].id == id) {
            snapshots.removeAt(i);
            break;
        }
    }
    currentId.clear();
    rebuild();
    emit forgetRequested(id);
    setStatusMessage(tr("Device forgotten: %1", "cc.msg.forgotten").arg(name));
}

// ---------------------------------------------------------------- window

void DeviceCenter::updateOrientation()
{
    const Qt::Orientation wanted = width() < kNarrowWidth ? Qt::Vertical : Qt::Horizontal;
    if (splitter->orientation() != wanted)
        splitter->setOrientation(wanted);
}

void DeviceCenter::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), FupTheme::color(FupTheme::Token::Background));
}

void DeviceCenter::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateOrientation();
}

void DeviceCenter::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateOrientation();
}

void DeviceCenter::saveGeometrySetting()
{
    if (profiles)
        writeGeometry(profiles->settingsPath(), saveGeometry());
}

void DeviceCenter::closeEvent(QCloseEvent *event)
{
    commitName();
    saveGeometrySetting();
    QWidget::closeEvent(event);
}
