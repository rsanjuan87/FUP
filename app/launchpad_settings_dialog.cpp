#include "launchpad_settings_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QVBoxLayout>

/// Schematic drawing of a style, painted with palette colors (works in dark mode).
class LaunchpadStylePreview : public QWidget
{
public:
    explicit LaunchpadStylePreview(QWidget *parent = nullptr) : QWidget(parent)
    {
        setFixedSize(180, 130);
        setAccessibleName(QObject::tr("Style preview", "launchpad.settings.preview"));
    }
    void setStyle(LaunchpadStyle style)
    {
        m_style = style;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette &pal = palette();
        QColor ink = pal.color(QPalette::WindowText);
        QColor soft = ink;
        soft.setAlphaF(0.22);
        QColor strong = ink;
        strong.setAlphaF(0.55);
        // Fake desktop.
        p.setPen(Qt::NoPen);
        p.setBrush(pal.color(QPalette::AlternateBase));
        p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 8, 8);
        auto panel = [&](const QRectF &r) {
            p.setBrush(pal.color(QPalette::Window));
            p.setPen(QPen(strong, 1));
            p.drawRoundedRect(r, 7, 7);
            p.setPen(Qt::NoPen);
        };
        auto bar = [&](const QRectF &r) {
            p.setBrush(soft);
            p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        };
        auto tile = [&](const QRectF &r, int hue) {
            p.setBrush(QColor::fromHsl(hue, 120, 130));
            p.drawRoundedRect(r, 3, 3);
        };
        switch (m_style) {
        case LaunchpadStyle::Grid: {
            panel(QRectF(10, 8, 160, 114));
            bar(QRectF(50, 15, 80, 8));
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 5; ++c)
                    tile(QRectF(22 + c * 29, 33 + r * 28, 20, 20), (r * 5 + c) * 40 % 360);
            break;
        }
        case LaunchpadStyle::Start: {
            panel(QRectF(10, 20, 100, 104));
            bar(QRectF(18, 27, 84, 7));
            for (int c = 0; c < 4; ++c)
                tile(QRectF(18 + c * 21, 40 + 0, 16, 16), c * 80);
            for (int c = 0; c < 4; ++c)
                tile(QRectF(18 + c * 21, 60, 16, 16), 20 + c * 80);
            for (int i = 0; i < 4; ++i) {
                p.setBrush(strong);
                p.drawRect(QRectF(18, 82 + i * 9, 4, 4));
                bar(QRectF(27, 82 + i * 9, 60, 4));
            }
            break;
        }
        case LaunchpadStyle::List: {
            panel(QRectF(10, 10, 80, 112));
            bar(QRectF(16, 16, 68, 7));
            for (int i = 0; i < 8; ++i) {
                tile(QRectF(17, 30 + i * 11, 7, 7), i * 45);
                bar(QRectF(28, 31 + i * 11, 40 + (i % 3) * 8, 4));
            }
            break;
        }
        case LaunchpadStyle::Search: {
            panel(QRectF(20, 22, 140, 74));
            bar(QRectF(30, 30, 110, 9));
            for (int i = 0; i < 4; ++i) {
                tile(QRectF(30, 46 + i * 12, 8, 8), i * 90);
                bar(QRectF(44, 48 + i * 12, 70 - i * 6, 4));
            }
            break;
        }
        }
    }

private:
    LaunchpadStyle m_style = LaunchpadStyle::Grid;
};

LaunchpadSettingsPanel::LaunchpadSettingsPanel(const QString &deviceId, QWidget *parent)
    : QWidget(parent), m_deviceId(deviceId), m_settings(deviceId)
{
    if (!deviceId.isEmpty())
        m_settings.load();
    build();
}

void LaunchpadSettingsPanel::build()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    auto *top = new QHBoxLayout();

    // Style choices with a one-line description each.
    auto *styleBox = new QVBoxLayout();
    auto *styleTitle = new QLabel(tr("View", "launchpad.settings.style"), this);
    QFont bold = styleTitle->font();
    bold.setBold(true);
    styleTitle->setFont(bold);
    styleBox->addWidget(styleTitle);
    struct Entry { LaunchpadStyle style; QString name; QString description; };
    const QList<Entry> entries = {
        {LaunchpadStyle::Grid, tr("Large grid", "launchpad.style.grid"),
         tr("Big icons centered on the screen, like Launchpad.", "launchpad.style.grid.desc")},
        {LaunchpadStyle::Start, tr("Compact menu", "launchpad.style.start"),
         tr("Pinned apps on top and an A-Z list below, like the Start menu.", "launchpad.style.start.desc")},
        {LaunchpadStyle::List, tr("List", "launchpad.style.list"),
         tr("A narrow menu with favorites and recent apps first.", "launchpad.style.list.desc")},
        {LaunchpadStyle::Search, tr("Search first", "launchpad.style.search"),
         tr("Just a search box. Type and press Enter.", "launchpad.style.search.desc")},
    };
    for (const Entry &e : entries) {
        auto *radio = new QRadioButton(e.name, this);
        radio->setChecked(m_settings.style == e.style);
        radio->setProperty("style", int(e.style));
        m_styleButtons << radio;
        auto *desc = new QLabel(e.description, this);
        desc->setWordWrap(true);
        desc->setContentsMargins(22, 0, 0, 6);
        QPalette dp = desc->palette();
        QColor c = dp.color(QPalette::WindowText);
        c.setAlphaF(0.62);
        dp.setColor(QPalette::WindowText, c);
        desc->setPalette(dp);
        styleBox->addWidget(radio);
        styleBox->addWidget(desc);
        connect(radio, &QRadioButton::toggled, this, [this]() { updatePreview(); });
    }
    styleBox->addStretch(1);
    top->addLayout(styleBox, 1);
    m_preview = new LaunchpadStylePreview(this);
    top->addWidget(m_preview, 0, Qt::AlignTop);
    root->addLayout(top);

    auto *grid = new QGridLayout();
    grid->addWidget(new QLabel(tr("Icon size", "launchpad.settings.icon_size"), this), 0, 0);
    m_iconSize = new QSlider(Qt::Horizontal, this);
    m_iconSize->setRange(launchpad::kMinIconSize, launchpad::kMaxIconSize);
    m_iconSize->setSingleStep(8);
    m_iconSize->setPageStep(16);
    m_iconSize->setValue(m_settings.iconSize);
    m_iconSize->setAccessibleName(tr("Icon size", "launchpad.settings.icon_size"));
    m_iconSizeValue = new QLabel(QString::number(m_settings.iconSize) + QStringLiteral(" px"), this);
    m_iconSizeValue->setMinimumWidth(48);
    connect(m_iconSize, &QSlider::valueChanged, this, [this](int v) {
        m_iconSizeValue->setText(QString::number(v) + QStringLiteral(" px"));
    });
    grid->addWidget(m_iconSize, 0, 1);
    grid->addWidget(m_iconSizeValue, 0, 2);

    grid->addWidget(new QLabel(tr("Order", "launchpad.settings.sort"), this), 1, 0);
    m_sort = new QComboBox(this);
    m_sort->addItem(tr("A to Z", "launchpad.settings.sort.alpha"), QStringLiteral("alpha"));
    m_sort->addItem(tr("Most recent first", "launchpad.settings.sort.recent"), QStringLiteral("recent"));
    m_sort->setCurrentIndex(qMax(0, m_sort->findData(m_settings.sort)));
    grid->addWidget(m_sort, 1, 1, 1, 2);
    root->addLayout(grid);

    m_showLabels = new QCheckBox(tr("Show app names", "launchpad.settings.labels"), this);
    m_showLabels->setChecked(m_settings.showLabels);
    m_closeOnOpen = new QCheckBox(tr("Close Home after opening an app", "launchpad.settings.close_on_open"), this);
    m_closeOnOpen->setChecked(m_settings.closeOnOpen);
    root->addWidget(m_showLabels);
    root->addWidget(m_closeOnOpen);

    auto *clearRow = new QHBoxLayout();
    m_clearPinned = new QPushButton(tr("Clear pinned apps", "launchpad.settings.clear_pinned"), this);
    m_clearRecents = new QPushButton(tr("Clear recent apps", "launchpad.settings.clear_recents"), this);
    m_clearPinned->setEnabled(!m_settings.pinned.isEmpty());
    m_clearRecents->setEnabled(!m_settings.recents.isEmpty());
    connect(m_clearPinned, &QPushButton::clicked, this, [this]() {
        m_pinnedCleared = true;
        m_clearPinned->setEnabled(false);
    });
    connect(m_clearRecents, &QPushButton::clicked, this, [this]() {
        m_recentsCleared = true;
        m_clearRecents->setEnabled(false);
    });
    clearRow->addWidget(m_clearPinned);
    clearRow->addWidget(m_clearRecents);
    clearRow->addStretch(1);
    root->addLayout(clearRow);

    // Desktop launcher ("Apps of <device>"): shown only when the host supports it.
    m_launcherRow = new QWidget(this);
    auto *launcherLayout = new QHBoxLayout(m_launcherRow);
    launcherLayout->setContentsMargins(0, 0, 0, 0);
    m_launcherButton = new QPushButton(m_launcherRow);
    connect(m_launcherButton, &QPushButton::clicked, this, [this]() { emit homeLauncherRequested(m_deviceId); });
    auto *launcherHint = new QLabel(tr("Opens this Home from the desktop, without the control center.",
                                       "launchpad.settings.launcher.hint"), m_launcherRow);
    launcherHint->setWordWrap(true);
    launcherHint->setEnabled(false);
    launcherLayout->addWidget(m_launcherButton);
    launcherLayout->addWidget(launcherHint, 1);
    root->addWidget(m_launcherRow);
    setHomeLauncherState(false, false);

    // Any edit: refresh the preview and, when embedded, save it at once.
    const auto notify = [this]() { edited(); };
    for (QRadioButton *r : m_styleButtons)
        connect(r, &QRadioButton::toggled, this, notify);
    connect(m_iconSize, &QSlider::valueChanged, this, notify);
    connect(m_sort, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notify);
    connect(m_showLabels, &QCheckBox::toggled, this, notify);
    connect(m_closeOnOpen, &QCheckBox::toggled, this, notify);
    connect(m_clearPinned, &QPushButton::clicked, this, notify);
    connect(m_clearRecents, &QPushButton::clicked, this, notify);

    updatePreview();
}

void LaunchpadSettingsPanel::setHomeLauncherState(bool supported, bool exists)
{
    m_launcherRow->setVisible(supported);
    m_launcherButton->setText(exists ? tr("Remove desktop launcher", "launchpad.settings.launcher.remove")
                                     : tr("Add desktop launcher", "launchpad.settings.launcher.add"));
}

void LaunchpadSettingsPanel::updatePreview()
{
    for (QRadioButton *r : m_styleButtons) {
        if (r->isChecked()) {
            m_preview->setStyle(LaunchpadStyle(r->property("style").toInt()));
            return;
        }
    }
}

void LaunchpadSettingsPanel::apply()
{
    if (m_deviceId.isEmpty())
        return;
    // Re-read first: only the fields of this dialog change, nothing else is overwritten.
    LaunchpadSettings s(m_deviceId);
    s.load();
    for (QRadioButton *r : m_styleButtons) {
        if (r->isChecked())
            s.style = LaunchpadStyle(r->property("style").toInt());
    }
    if (s.style != m_settings.style)
        s.hasLastPosition = false;
    s.iconSize = m_iconSize->value();
    s.showLabels = m_showLabels->isChecked();
    s.sort = m_sort->currentData().toString();
    s.closeOnOpen = m_closeOnOpen->isChecked();
    if (m_pinnedCleared)
        s.pinned.clear();
    if (m_recentsCleared)
        s.recents.clear();
    s.normalize();
    s.save();
    m_settings = s;
    m_pinnedCleared = false;
    m_recentsCleared = false;
    m_clearPinned->setEnabled(!s.pinned.isEmpty());
    m_clearRecents->setEnabled(!s.recents.isEmpty());
    emit settingsApplied(m_deviceId);
}

void LaunchpadSettingsPanel::edited()
{
    if (m_loading)
        return;
    updatePreview();
    if (m_autoApply)
        apply();
}

void LaunchpadSettingsPanel::refreshClearButtons()
{
    if (m_deviceId.isEmpty() || m_pinnedCleared || m_recentsCleared)
        return;
    LaunchpadSettings s(m_deviceId);
    s.load();
    m_clearPinned->setEnabled(!s.pinned.isEmpty());
    m_clearRecents->setEnabled(!s.recents.isEmpty());
}

void LaunchpadSettingsPanel::setDevice(const QString &deviceId)
{
    if (deviceId == m_deviceId && !deviceId.isEmpty())
        return;
    m_deviceId = deviceId;
    m_settings = LaunchpadSettings(deviceId);
    if (!deviceId.isEmpty())
        m_settings.load();
    m_loading = true;
    for (QRadioButton *r : m_styleButtons)
        r->setChecked(LaunchpadStyle(r->property("style").toInt()) == m_settings.style);
    m_iconSize->setValue(m_settings.iconSize);
    m_iconSizeValue->setText(QString::number(m_settings.iconSize) + QStringLiteral(" px"));
    m_sort->setCurrentIndex(qMax(0, m_sort->findData(m_settings.sort)));
    m_showLabels->setChecked(m_settings.showLabels);
    m_closeOnOpen->setChecked(m_settings.closeOnOpen);
    m_pinnedCleared = false;
    m_recentsCleared = false;
    m_clearPinned->setEnabled(!m_settings.pinned.isEmpty());
    m_clearRecents->setEnabled(!m_settings.recents.isEmpty());
    m_loading = false;
    updatePreview();
    setEnabled(!deviceId.isEmpty());
}

// ---- dialog ----------------------------------------------------------------------------------

LaunchpadSettingsDialog::LaunchpadSettingsDialog(const QString &deviceId, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Home settings", "launchpad.settings.title"));
    setModal(true);
    auto *root = new QVBoxLayout(this);
    m_panel = new LaunchpadSettingsPanel(deviceId, this);
    root->addWidget(m_panel);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK", "launchpad.settings.ok"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel", "launchpad.settings.cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
    connect(m_panel, &LaunchpadSettingsPanel::homeLauncherRequested, this, &LaunchpadSettingsDialog::homeLauncherRequested);
    connect(m_panel, &LaunchpadSettingsPanel::settingsApplied, this, &LaunchpadSettingsDialog::settingsApplied);
}

void LaunchpadSettingsDialog::setHomeLauncherState(bool supported, bool exists)
{
    m_panel->setHomeLauncherState(supported, exists);
}

void LaunchpadSettingsDialog::accept()
{
    m_panel->apply();
    QDialog::accept();
}
