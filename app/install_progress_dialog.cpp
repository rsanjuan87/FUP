#include "install_progress_dialog.h"

#include "mac_effects.h"
#include "mac_material.h"
#include "native_dialogs.h"
#include "popup_style.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QIcon>
#include <QMouseEvent>
#include <QPainterPath>
#include <QWindow>
#include <QPainter>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

/// A thin rounded bar: determinate (range 0..max) or, with range 0..0, a segment that slides. The
/// system style of some platforms draws nothing for a bar this thin, so it is drawn here.
class ProgressStrip : public QWidget
{
public:
    explicit ProgressStrip(QWidget *parent) : QWidget(parent)
    {
        setFixedHeight(8);
        connect_ = new QTimer(this);
        connect_->setInterval(30);
        QObject::connect(connect_, &QTimer::timeout, this, [this]() { phase = (phase + 0.02) > 1.0 ? 0.0 : phase + 0.02; update(); });
    }
    void setRange(int min, int max)
    {
        minimum = min;
        maximum = max;
        if (maximum == minimum)
            connect_->start();
        else
            connect_->stop();
        update();
    }
    void setValue(int v) { value = v; update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF track = QRectF(rect()).adjusted(0, 1, 0, -1);
        const qreal r = track.height() / 2;
        QColor base = palette().color(QPalette::WindowText);
        base.setAlpha(45);
        p.setPen(Qt::NoPen);
        p.setBrush(base);
        p.drawRoundedRect(track, r, r);
        QColor fill = palette().color(QPalette::Active, QPalette::Highlight);
        p.setBrush(fill);
        if (maximum == minimum) {
            const qreal w = track.width() * 0.3;
            const qreal x = track.left() + (track.width() + w) * phase - w;
            p.setClipRect(track);
            p.drawRoundedRect(QRectF(x, track.top(), w, track.height()), r, r);
        } else {
            const qreal frac = qBound<qreal>(0, qreal(value - minimum) / (maximum - minimum), 1);
            p.drawRoundedRect(QRectF(track.left(), track.top(), track.width() * frac, track.height()), r, r);
        }
    }

private:
    QTimer *connect_ = nullptr;
    int minimum = 0, maximum = 1, value = 0;
    qreal phase = 0;
};

namespace {
constexpr int kAutoCloseMs = 4000;
constexpr int kMaxRows = 50;

QString plain(const QString &text, int maxLength)
{
    return popup_style::sanitizePlain(text, maxLength).replace(QLatin1Char('\n'), QLatin1Char(' '));
}
} // namespace

InstallProgressDialog::InstallProgressDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Install apps", "apk.progress.title"));
    // A small window that floats above FUP's others; the app keeps working behind it.
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    setMinimumWidth(440);
#ifdef Q_OS_MAC
    // The look of a system alert: no title bar, rounded translucent card, the app icon on top.
    alertLook = native_dialogs::enabled();
#endif
    auto *root = new QVBoxLayout(this);
    root->setSpacing(10);
    if (alertLook) {
        setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedWidth(460);
        root->setContentsMargins(26, 24, 26, 22);
        root->setSpacing(12);
        auto *icon = new QLabel(this);
        icon->setFixedSize(64, 64);
        // Scaled by hand: QIcon may hand back a bigger pixmap than asked for, and the label would crop it.
        const qreal dpr = qMax<qreal>(2.0, devicePixelRatioF());
        QPixmap pixmap = QPixmap(QStringLiteral(":/icon_mac")).scaled(QSize(64, 64) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        pixmap.setDevicePixelRatio(dpr);
        icon->setPixmap(pixmap);
        root->addWidget(icon, 0, Qt::AlignLeft);
        material = new MacMaterial(this, mac_effects::Material::Popover, mac_effects::Blending::BehindWindow, 26);
    }
    summary = new QLabel(this);
    QFont bold = summary->font();
    bold.setBold(true);
    if (alertLook)
        bold.setPixelSize(15);
    summary->setFont(bold);
    root->addWidget(summary);

    auto *area = new QScrollArea(this);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget(area);
    rows = new QVBoxLayout(content);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(8);
    rows->addStretch(1);
    area->setWidget(content);
    scrollArea = area;
    area->setMinimumHeight(0);
    if (alertLook) {
        // Part of the card, not a dark box on it.
        area->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; } QScrollArea > QWidget > QWidget { background: transparent; }"));
        area->viewport()->setAutoFillBackground(false);
        content->setAutoFillBackground(false);
    }
    root->addWidget(area, 1);

    auto *buttons = new QHBoxLayout;
    closeButton = new QPushButton(tr("Close", "apk.progress.close"), this);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::hide);
    if (alertLook) {
        // Full width, rounded, like the buttons of a system alert.
        closeButton->setFixedHeight(36);
        closeButton->setCursor(Qt::PointingHandCursor);
        const bool dark = popup_style::isDark(palette());
        closeButton->setStyleSheet(QStringLiteral(
            "QPushButton { border: none; border-radius: 18px; font-size: 14px; background: %1; color: %2; }"
            "QPushButton:hover { background: %3; }")
            .arg(dark ? QStringLiteral("rgba(255,255,255,0.14)") : QStringLiteral("rgba(0,0,0,0.08)"),
                 dark ? QStringLiteral("#F2F4F7") : QStringLiteral("#14161A"),
                 dark ? QStringLiteral("rgba(255,255,255,0.22)") : QStringLiteral("rgba(0,0,0,0.14)")));
        buttons->addWidget(closeButton, 1);
    } else {
        buttons->addStretch(1);
        buttons->addWidget(closeButton);
    }
    root->addLayout(buttons);

    closeTimer = new QTimer(this);
    closeTimer->setSingleShot(true);
    connect(closeTimer, &QTimer::timeout, this, &QDialog::hide);
    refreshSummary();
}

int InstallProgressDialog::addJob(const QString &fileName, const QString &deviceName)
{
    // Finished rows of an earlier batch go away when a new batch starts.
    bool allFinished = !byId.isEmpty();
    for (const Row &r : std::as_const(byId))
        allFinished = allFinished && r.finished;
    if (allFinished || byId.size() >= kMaxRows) {
        for (const Row &r : std::as_const(byId))
            r.widget->deleteLater();
        byId.clear();
    }
    closeTimer->stop();

    Row row;
    row.widget = new QWidget(this);
    auto *layout = new QHBoxLayout(row.widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    row.state = new QLabel(QStringLiteral("•"), row.widget);
    row.state->setFixedWidth(20);
    row.state->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    row.title = new QLabel(row.widget);
    row.title->setTextFormat(Qt::PlainText);
    row.title->setText(tr("%1 on %2", "apk.progress.row").arg(plain(fileName, 96), plain(deviceName, 64)));
    row.message = new QLabel(tr("Waiting...", "apk.progress.waiting"), row.widget);
    row.message->setTextFormat(Qt::PlainText);
    row.message->setWordWrap(true);
    QPalette p = row.message->palette();
    p.setColor(QPalette::WindowText, popup_style::secondaryText(palette()));
    row.message->setPalette(p);
    row.bar = new ProgressStrip(row.widget);
    row.bar->setRange(0, 1);
    row.bar->setValue(0);
    row.bar->hide();
    text->addWidget(row.title);
    text->addWidget(row.message);
    text->addWidget(row.bar);
    layout->addWidget(row.state, 0, Qt::AlignTop);
    layout->addLayout(text, 1);
    rows->insertWidget(rows->count() - 1, row.widget);

    const int id = nextId++;
    byId.insert(id, row);
    refreshSummary();
    QTimer::singleShot(0, this, [this]() { fitHeight(); });
    bringToFront();
    QTimer::singleShot(0, this, [this]() { fitHeight(); });
    return id;
}

void InstallProgressDialog::setRunning(int id)
{
    auto it = byId.find(id);
    if (it == byId.end())
        return;
    it->state->setText(QStringLiteral("▶"));
    it->message->setText(tr("Installing...", "apk.progress.installing"));
    it->bar->setRange(0, 0);   // busy: adb does not report progress
    it->bar->show();
    refreshSummary();
    fitHeight();
}

void InstallProgressDialog::setStage(int id, const QString &stage, int percent)
{
    auto it = byId.find(id);
    if (it == byId.end() || it->finished)
        return;
    it->state->setText(QStringLiteral("\u25B6"));
    const bool barWasHidden = !it->bar->isVisible();
    it->bar->show();
    if (barWasHidden)
        QTimer::singleShot(0, this, [this]() { fitHeight(); });
    if (stage == QLatin1String("push")) {
        it->message->setText(tr("Sending to the phone... %1%", "apk.progress.push").arg(qBound(0, percent, 100)));
        it->bar->setRange(0, 100);
        it->bar->setValue(qBound(0, percent, 100));
    } else if (stage == QLatin1String("build")) {
        it->message->setText(tr("Preparing the bundle...", "apk.progress.build"));
        it->bar->setRange(0, 0);
    } else {
        it->message->setText(tr("Installing on the phone...", "apk.progress.install"));
        it->bar->setRange(0, 0);
    }
}

void InstallProgressDialog::setFinished(int id, bool ok, const QString &error, const QString &code, const QString &details)
{
    auto it = byId.find(id);
    if (it == byId.end())
        return;
    it->finished = true;
    it->failed = !ok;
    it->bar->hide();
    QPalette p = it->message->palette();
    if (ok) {
        it->state->setText(QStringLiteral("✓"));
        it->message->setText(tr("Installed.", "apk.progress.done"));
        p.setColor(QPalette::WindowText, QColor(0x2E, 0x9E, 0x4F));
    } else {
        it->state->setText(QStringLiteral("✗"));
        QString text = plain(error, 400);
        if (!code.isEmpty())
            text += QStringLiteral("  (") + plain(code, 80) + QLatin1Char(')');
        it->message->setText(text);
        p.setColor(QPalette::WindowText, QColor(0xD6, 0x3B, 0x3B));
        // "View details": the whole output of the tool, selectable, with a copy button.
        QString full = code.isEmpty() ? QString() : code + QStringLiteral("\n\n");
        full += details.isEmpty() ? error : details;
        auto *box = new QWidget(it->widget);
        auto *boxLayout = new QVBoxLayout(box);
        boxLayout->setContentsMargins(0, 2, 0, 0);
        boxLayout->setSpacing(6);
        auto *buttonRow = new QHBoxLayout;
        buttonRow->setSpacing(10);
        auto *toggle = new QPushButton(tr("View details", "apk.progress.details"), box);
        toggle->setFlat(true);
        toggle->setCursor(Qt::PointingHandCursor);
        auto *copy = new QPushButton(tr("Copy", "apk.progress.copy"), box);
        copy->setFlat(true);
        copy->setCursor(Qt::PointingHandCursor);
        QPalette linkPalette = toggle->palette();
        linkPalette.setColor(QPalette::ButtonText, palette().color(QPalette::Active, QPalette::Highlight));
        toggle->setPalette(linkPalette);
        copy->setPalette(linkPalette);
        buttonRow->addWidget(toggle);
        buttonRow->addWidget(copy);
        buttonRow->addStretch(1);
        boxLayout->addLayout(buttonRow);
        auto *text_ = new QPlainTextEdit(box);
        text_->setReadOnly(true);
        text_->setPlainText(popup_style::sanitizePlain(full, 9000));
        text_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        QFont mono(QStringLiteral("Menlo"));
        mono.setStyleHint(QFont::Monospace);
        mono.setPixelSize(11);
        text_->setFont(mono);
        text_->setFixedHeight(150);
        text_->hide();
        boxLayout->addWidget(text_);
        connect(toggle, &QPushButton::clicked, this, [this, text_, toggle]() {
            const bool show = !text_->isVisible();
            text_->setVisible(show);
            toggle->setText(show ? tr("Hide details", "apk.progress.details_hide") : tr("View details", "apk.progress.details"));
            QTimer::singleShot(0, this, [this]() { fitHeight(); });
        });
        const QString copied = full;
        connect(copy, &QPushButton::clicked, this, [copied]() { QGuiApplication::clipboard()->setText(copied); });
        // Under the message, in the text column of the row.
        if (auto *rowLayout = qobject_cast<QHBoxLayout *>(it->widget->layout())) {
            if (rowLayout->count() > 1) {
                if (auto *column = qobject_cast<QVBoxLayout *>(rowLayout->itemAt(1)->layout()))
                    column->addWidget(box);
            }
        }
        it->detailBox = box;
    }
    it->message->setPalette(p);
    refreshSummary();
    QTimer::singleShot(0, this, [this]() { fitHeight(); });
    if (!isVisible())
        bringToFront();
    scheduleAutoClose();
}

void InstallProgressDialog::paintEvent(QPaintEvent *event)
{
    if (!alertLook) {
        QDialog::paintEvent(event);
        return;
    }
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 26, 26);
    const bool dark = popup_style::isDark(palette());
    QColor tint = dark ? QColor(0x2A, 0x2A, 0x2C) : QColor(0xF6, 0xF6, 0xF6);
    // The vibrancy is the surface; a tint keeps the text readable. Without it the tint is solid.
    tint.setAlpha(material != nullptr && material->isActive() ? (dark ? 120 : 140) : 255);
    p.fillPath(path, tint);
    p.setPen(QPen(dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 30), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

void InstallProgressDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
#ifdef Q_OS_MAC
    if (alertLook)
        mac_effects::setSystemShadow(this, true);
#endif
}

void InstallProgressDialog::mousePressEvent(QMouseEvent *event)
{
    // No title bar in the alert look: dragging the surface moves the window.
    if (alertLook && event->button() == Qt::LeftButton && windowHandle() != nullptr)
        windowHandle()->startSystemMove();
    QDialog::mousePressEvent(event);
}

void InstallProgressDialog::bringToFront()
{
    // The user just asked for this from a file manager, so FUP (a menu bar app, maybe hidden behind
    // other windows) comes forward: the window must be seen without hunting for it.
    show();
    raise();
    activateWindow();
#ifdef Q_OS_MAC
    mac_effects::setPanelBehavior(this);   // also over a full-screen app, in the active Space
#endif
}

void InstallProgressDialog::fitHeight()
{
    if (scrollArea == nullptr || scrollArea->widget() == nullptr)
        return;
    scrollArea->widget()->adjustSize();
    constexpr int kMaxListHeight = 300;
    const int wanted = qMin(scrollArea->widget()->sizeHint().height() + 2, kMaxListHeight);
    scrollArea->setFixedHeight(qMax(0, wanted));
    adjustSize();
}

void InstallProgressDialog::refreshSummary()
{
    int done = 0, failed = 0, running = 0;
    for (const Row &r : std::as_const(byId)) {
        if (r.finished && r.failed)
            ++failed;
        else if (r.finished)
            ++done;
        else
            ++running;
    }
    if (byId.isEmpty())
        summary->setText(QString());
    else if (running > 0)
        summary->setText(tr("Installing: %n app(s) left", "apk.progress.summary.running", running));
    else if (failed > 0)
        summary->setText(tr("%1 installed, %2 failed", "apk.progress.summary.failed").arg(done).arg(failed));
    else
        summary->setText(tr("%n app(s) installed", "apk.progress.summary.ok", done));
}

void InstallProgressDialog::scheduleAutoClose()
{
    bool allOk = !byId.isEmpty();
    for (const Row &r : std::as_const(byId))
        allOk = allOk && r.finished && !r.failed;
    // Everything went well: it can go by itself. A failure stays so the reason can be read.
    if (allOk)
        closeTimer->start(kAutoCloseMs);
}
