#include "install_progress_dialog.h"

#include "mac_effects.h"
#include "popup_style.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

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

    auto *root = new QVBoxLayout(this);
    root->setSpacing(10);
    summary = new QLabel(this);
    QFont bold = summary->font();
    bold.setBold(true);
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
    area->setMinimumHeight(120);
    root->addWidget(area, 1);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    closeButton = new QPushButton(tr("Close", "apk.progress.close"), this);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::hide);
    buttons->addWidget(closeButton);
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
    row.bar = new QProgressBar(row.widget);
    row.bar->setTextVisible(false);
    row.bar->setFixedHeight(6);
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
    bringToFront();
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
}

void InstallProgressDialog::setFinished(int id, bool ok, const QString &error, const QString &detail)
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
        if (!detail.isEmpty())
            text += QStringLiteral("  (") + plain(detail, 80) + QLatin1Char(')');
        it->message->setText(text);
        p.setColor(QPalette::WindowText, QColor(0xD6, 0x3B, 0x3B));
    }
    it->message->setPalette(p);
    refreshSummary();
    if (!isVisible())
        bringToFront();
    scheduleAutoClose();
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
