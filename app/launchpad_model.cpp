#include "launchpad_model.h"

#include "launchpad_settings.h"

#include <QColor>
#include <QFileInfo>
#include <QPainter>
#include <QSet>
#include <QTextDocument>

namespace {
constexpr int kPlaceholderSize = 128;

QString letterOf(const QString &label)
{
    const QString folded = LaunchpadModel::fold(label);
    if (folded.isEmpty())
        return QStringLiteral("#");
    const QChar c = folded.at(0);
    return c.isLetter() ? QString(c.toUpper()) : QStringLiteral("#");
}

/// Coloured rounded square with the first letter; used while the real icon is missing.
QPixmap makePlaceholder(const QString &pkgId, const QString &label)
{
    QPixmap pm(kPlaceholderSize, kPlaceholderSize);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const uint h = qHash(pkgId);
    p.setBrush(QColor::fromHsl(int(h % 360), 120, 110));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(4, 4, kPlaceholderSize - 8, kPlaceholderSize - 8), 28, 28);
    QFont f;
    f.setPixelSize(64);
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    const QString letter = letterOf(label);
    p.drawText(QRect(0, 0, kPlaceholderSize, kPlaceholderSize), Qt::AlignCenter, letter);
    return pm;
}
} // namespace

// ---------------------------------------------------------------- LaunchpadModel

LaunchpadModel::LaunchpadModel(QObject *parent) : QAbstractListModel(parent) {}

int LaunchpadModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QString LaunchpadModel::fold(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        out.append(c.toLower());
    }
    return out;
}

QString LaunchpadModel::sanitizeLabel(const QString &label)
{
    QString out;
    out.reserve(label.size());
    for (const QChar c : label) {
        if (c.category() == QChar::Other_Control)
            out.append(QLatin1Char(' '));
        else
            out.append(c);
    }
    out = out.simplified();
    if (out.size() > 80)
        out.truncate(80);
    return out;
}

QPixmap LaunchpadModel::iconFor(const Row &row) const
{
    const QString &pkg = row.app.pkgId;
    const auto it = m_iconCache.constFind(pkg);
    if (it != m_iconCache.constEnd())
        return it.value();
    QPixmap pm;
    if (!m_iconsDir.isEmpty() && launchpad::isValidPackageId(pkg))
        pm.load(m_iconsDir + (m_iconsDir.endsWith(QLatin1Char('/')) ? QString() : QStringLiteral("/")) + pkg);
    if (pm.isNull())
        pm = makePlaceholder(pkg, row.app.label);
    m_iconCache.insert(pkg, pm);
    return pm;
}

QVariant LaunchpadModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return QVariant();
    const Row &r = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case LabelRole:
        return r.app.label;
    case Qt::ToolTipRole:
        // The label comes from the phone: show it as plain text, never as rich text.
        return Qt::convertFromPlainText(r.app.label, Qt::WhiteSpaceNormal);
    case Qt::DecorationRole:
        return iconFor(r);
    case PkgIdRole:
        return r.app.pkgId;
    case ActivityRole:
        return r.app.activity;
    case PinnedRole:
        return m_pinOrder.contains(r.app.pkgId);
    case PinOrderRole:
        return m_pinOrder.value(r.app.pkgId, -1);
    case RecentRole:
        return m_recentRank.value(r.app.pkgId, -1);
    case LetterRole:
        return r.letter;
    case SearchKeyRole:
        return r.searchKey;
    default:
        return QVariant();
    }
}

Qt::ItemFlags LaunchpadModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags f = QAbstractListModel::flags(index);
    if (index.isValid())
        f |= Qt::ItemIsDragEnabled;
    return f;
}

void LaunchpadModel::setApps(const QList<LaunchpadApp> &apps)
{
    beginResetModel();
    m_rows.clear();
    QSet<QString> seen;
    for (const LaunchpadApp &in : apps) {
        if (!launchpad::isValidPackageId(in.pkgId))
            continue;
        const QString key = in.pkgId + QLatin1Char('/') + in.activity;
        if (seen.contains(key))
            continue;
        seen.insert(key);
        Row r;
        r.app = in;
        r.app.label = sanitizeLabel(in.label);
        if (r.app.label.isEmpty())
            r.app.label = in.pkgId;
        r.searchKey = fold(r.app.label);
        r.letter = letterOf(r.app.label);
        m_rows.append(r);
    }
    m_iconCache.clear();
    endResetModel();
}

void LaunchpadModel::addApp(const LaunchpadApp &app)
{
    if (!launchpad::isValidPackageId(app.pkgId))
        return;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].app.pkgId == app.pkgId && m_rows[i].app.activity == app.activity) {
            m_iconCache.remove(app.pkgId);
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx);
            return;
        }
    }
    Row r;
    r.app = app;
    r.app.label = sanitizeLabel(app.label);
    if (r.app.label.isEmpty())
        r.app.label = app.pkgId;
    r.searchKey = fold(r.app.label);
    r.letter = letterOf(r.app.label);
    beginInsertRows(QModelIndex(), m_rows.size(), m_rows.size());
    m_rows.append(r);
    endInsertRows();
}

void LaunchpadModel::clear()
{
    setApps({});
}

void LaunchpadModel::setIconsDirectory(const QString &dir)
{
    m_iconsDir = dir;
    reloadIcons();
}

void LaunchpadModel::reloadIcons(const QString &pkgId)
{
    if (pkgId.isEmpty())
        m_iconCache.clear();
    else
        m_iconCache.remove(pkgId);
    if (m_rows.isEmpty())
        return;
    if (pkgId.isEmpty()) {
        emit dataChanged(index(0), index(m_rows.size() - 1), {Qt::DecorationRole});
        return;
    }
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].app.pkgId == pkgId) {
            emit dataChanged(index(i), index(i), {Qt::DecorationRole});
        }
    }
}

void LaunchpadModel::rebuildRanks()
{
    m_pinOrder.clear();
    for (int i = 0; i < m_pinned.size(); ++i)
        m_pinOrder.insert(m_pinned.at(i), i);
    m_recentRank.clear();
    for (int i = 0; i < m_recents.size(); ++i)
        m_recentRank.insert(m_recents.at(i), i);
}

void LaunchpadModel::emitStateChanged()
{
    if (m_rows.isEmpty())
        return;
    emit dataChanged(index(0), index(m_rows.size() - 1), {PinnedRole, PinOrderRole, RecentRole});
}

void LaunchpadModel::setPinned(const QStringList &pkgIds)
{
    m_pinned = pkgIds;
    rebuildRanks();
    emitStateChanged();
    emit pinnedChanged(m_pinned);
}

void LaunchpadModel::setRecents(const QStringList &pkgIds)
{
    m_recents = pkgIds;
    rebuildRanks();
    emitStateChanged();
    emit recentsChanged(m_recents);
}

bool LaunchpadModel::setPinnedFlag(const QString &pkgId, bool pin)
{
    if (pin) {
        if (m_pinned.contains(pkgId) || m_pinned.size() >= launchpad::kMaxPinned)
            return false;
        m_pinned << pkgId;
    } else if (m_pinned.removeAll(pkgId) == 0) {
        return false;
    }
    rebuildRanks();
    emitStateChanged();
    emit pinnedChanged(m_pinned);
    return true;
}

bool LaunchpadModel::movePinned(const QString &pkgId, int toIndex)
{
    const int from = m_pinned.indexOf(pkgId);
    if (from < 0)
        return false;
    toIndex = qBound(0, toIndex, m_pinned.size() - 1);
    if (from == toIndex)
        return false;
    m_pinned.move(from, toIndex);
    rebuildRanks();
    emitStateChanged();
    emit pinnedChanged(m_pinned);
    return true;
}

void LaunchpadModel::noteOpened(const QString &pkgId)
{
    m_recents.removeAll(pkgId);
    m_recents.prepend(pkgId);
    while (m_recents.size() > launchpad::kMaxRecents)
        m_recents.removeLast();
    rebuildRanks();
    emitStateChanged();
    emit recentsChanged(m_recents);
}

int LaunchpadModel::rowOfPackage(const QString &pkgId) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].app.pkgId == pkgId)
            return i;
    return -1;
}

LaunchpadApp LaunchpadModel::appAt(int row) const
{
    return (row >= 0 && row < m_rows.size()) ? m_rows.at(row).app : LaunchpadApp();
}

// ---------------------------------------------------------------- LaunchpadProxy

LaunchpadProxy::LaunchpadProxy(Layout layout, QObject *parent)
    : QSortFilterProxyModel(parent), m_layout(layout)
{
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_collator.setNumericMode(true);
    setDynamicSortFilter(true);
}

void LaunchpadProxy::setSourceModel(QAbstractItemModel *model)
{
    QSortFilterProxyModel::setSourceModel(model);
    if (auto *lm = qobject_cast<LaunchpadModel *>(model)) {
        // The order depends on the pinned and recent lists, not on a column of the rows.
        connect(lm, &LaunchpadModel::pinnedChanged, this, [this]() { invalidate(); });
        connect(lm, &LaunchpadModel::recentsChanged, this, [this]() { invalidate(); });
    }
    sort(0);
}

void LaunchpadProxy::setSortMode(SortMode mode)
{
    if (m_sort == mode)
        return;
    m_sort = mode;
    invalidate();
}

void LaunchpadProxy::setFilterText(const QString &text)
{
    const QString folded = LaunchpadModel::fold(text.trimmed());
    if (folded == m_text)
        return;
    m_text = folded;
    invalidate();
}

bool LaunchpadProxy::hasAnyPinned() const
{
    auto *lm = qobject_cast<LaunchpadModel *>(sourceModel());
    return lm && !lm->pinned().isEmpty() && [lm]() {
        for (int i = 0; i < lm->rowCount(); ++i)
            if (lm->data(lm->index(i), LaunchpadModel::PinnedRole).toBool())
                return true;
        return false;
    }();
}

bool LaunchpadProxy::hasAnyRecent() const
{
    auto *lm = qobject_cast<LaunchpadModel *>(sourceModel());
    if (!lm)
        return false;
    for (int i = 0; i < lm->rowCount(); ++i)
        if (lm->data(lm->index(i), LaunchpadModel::RecentRole).toInt() >= 0)
            return true;
    return false;
}

int LaunchpadProxy::matchRank(const QModelIndex &src) const
{
    const QString key = src.data(LaunchpadModel::SearchKeyRole).toString();
    if (key.startsWith(m_text))
        return 0;
    if (key.contains(QLatin1Char(' ') + m_text))
        return 1;
    return key.contains(m_text) ? 2 : -1;
}

bool LaunchpadProxy::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex src = sourceModel()->index(sourceRow, 0, sourceParent);
    const bool pinned = src.data(LaunchpadModel::PinnedRole).toBool();
    if (!m_text.isEmpty()) {
        if (m_layout == Layout::PinnedOnly && !pinned)
            return false;
        return matchRank(src) >= 0;
    }
    switch (m_layout) {
    case Layout::PinnedOnly:
        return pinned;
    case Layout::SearchFirst:
        if (hasAnyPinned())
            return pinned;
        if (hasAnyRecent())
            return src.data(LaunchpadModel::RecentRole).toInt() >= 0;
        return true;
    default:
        return true;
    }
}

int LaunchpadProxy::groupOf(const QModelIndex &src) const
{
    if (src.data(LaunchpadModel::PinnedRole).toBool())
        return 0;
    const int recent = src.data(LaunchpadModel::RecentRole).toInt();
    if (recent >= 0 && recent < kGroupedRecents)
        return 1;
    return 2;
}

int LaunchpadProxy::alphaCompare(const QModelIndex &l, const QModelIndex &r) const
{
    return m_collator.compare(l.data(LaunchpadModel::LabelRole).toString(),
                              r.data(LaunchpadModel::LabelRole).toString());
}

bool LaunchpadProxy::lessThan(const QModelIndex &l, const QModelIndex &r) const
{
    if (!m_text.isEmpty()) {
        const int rl = matchRank(l);
        const int rr = matchRank(r);
        if (rl != rr)
            return rl < rr;
        return alphaCompare(l, r) < 0;
    }
    const int pinL = l.data(LaunchpadModel::PinOrderRole).toInt();
    const int pinR = r.data(LaunchpadModel::PinOrderRole).toInt();
    const int recL = l.data(LaunchpadModel::RecentRole).toInt();
    const int recR = r.data(LaunchpadModel::RecentRole).toInt();
    switch (m_layout) {
    case Layout::PinnedOnly:
        return pinL < pinR;
    case Layout::Grouped:
    case Layout::SearchFirst: {
        const int gl = groupOf(l);
        const int gr = groupOf(r);
        if (gl != gr)
            return gl < gr;
        if (gl == 0)
            return pinL < pinR;
        if (gl == 1 || m_layout == Layout::SearchFirst) {
            if (recL != recR && recL >= 0 && recR >= 0)
                return recL < recR;
        }
        return alphaCompare(l, r) < 0;
    }
    case Layout::Letters:
        return alphaCompare(l, r) < 0;
    case Layout::Plain:
        if (m_sort == SortMode::Recent && recL != recR) {
            if (recL < 0) return false;
            if (recR < 0) return true;
            return recL < recR;
        }
        return alphaCompare(l, r) < 0;
    }
    return false;
}

QVariant LaunchpadProxy::data(const QModelIndex &index, int role) const
{
    if (role != LaunchpadModel::SectionRole)
        return QSortFilterProxyModel::data(index, role);
    if (!m_text.isEmpty())
        return QString();
    const QModelIndex src = mapToSource(index);
    switch (m_layout) {
    case Layout::Letters:
        return src.data(LaunchpadModel::LetterRole);
    case Layout::Grouped:
        switch (groupOf(src)) {
        case 0: return tr("Favorites", "launchpad.section.favorites");
        case 1: return tr("Recent", "launchpad.section.recent");
        default: return tr("All apps", "launchpad.section.all");
        }
    default:
        return QString();
    }
}
