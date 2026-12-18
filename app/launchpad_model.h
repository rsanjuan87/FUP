#ifndef LAUNCHPAD_MODEL_H
#define LAUNCHPAD_MODEL_H

#include <QAbstractListModel>
#include <QCollator>
#include <QHash>
#include <QList>
#include <QPixmap>
#include <QSortFilterProxyModel>
#include <QStringList>

/// One launchable app of the phone. The label comes from the phone: it is plain text only.
struct LaunchpadApp {
    QString pkgId;
    QString activity;
    QString label;
};

/// Single model shared by every launchpad view: the apps of ONE device plus the pinned
/// and recent state. Icons are read lazily from the device icons folder.
class LaunchpadModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Role {
        PkgIdRole = Qt::UserRole + 1,
        ActivityRole,
        LabelRole,      ///< same text as Qt::DisplayRole
        PinnedRole,     ///< bool
        PinOrderRole,   ///< position in the pinned list, -1 when not pinned
        RecentRole,     ///< position in the recents (0 = newest), -1 when not recent
        LetterRole,     ///< upper-case first letter without accent, or "#"
        SearchKeyRole,  ///< label folded for case and accent insensitive search
        SectionRole     ///< section header text (only the proxy fills it)
    };

    explicit LaunchpadModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    /// Replaces the whole list. Duplicates (same package and activity) are dropped.
    void setApps(const QList<LaunchpadApp> &apps);
    /// Adds an app, or refreshes the icon of the existing one.
    void addApp(const LaunchpadApp &app);
    void clear();

    /// Folder with one icon file per package id (Defs::localIconsPath(deviceId)).
    void setIconsDirectory(const QString &dir);
    /// Forgets the cached icon of one package (or of all when empty) and reloads it.
    void reloadIcons(const QString &pkgId = QString());

    void setPinned(const QStringList &pkgIds);
    void setRecents(const QStringList &pkgIds);
    QStringList pinned() const { return m_pinned; }
    QStringList recents() const { return m_recents; }
    bool isPinned(const QString &pkgId) const { return m_pinOrder.contains(pkgId); }
    /// Returns true when something changed. Emits pinnedChanged().
    bool setPinnedFlag(const QString &pkgId, bool pin);
    /// Moves a pinned package to position `toIndex` of the pinned list.
    bool movePinned(const QString &pkgId, int toIndex);
    /// Puts the package at the front of the recents. Emits recentsChanged().
    void noteOpened(const QString &pkgId);

    int rowOfPackage(const QString &pkgId) const;
    LaunchpadApp appAt(int row) const;

    /// Lower case, no accents. Used for the search key and for the typed text.
    static QString fold(const QString &text);
    /// Control characters removed, trimmed, cut to 80 characters.
    static QString sanitizeLabel(const QString &label);

signals:
    void pinnedChanged(const QStringList &pinned);
    void recentsChanged(const QStringList &recents);

private:
    struct Row {
        LaunchpadApp app;
        QString searchKey;
        QString letter;
    };

    QPixmap iconFor(const Row &row) const;
    void emitStateChanged();
    void rebuildRanks();

    QList<Row> m_rows;
    QString m_iconsDir;
    QStringList m_pinned;
    QStringList m_recents;
    QHash<QString, int> m_pinOrder;
    QHash<QString, int> m_recentRank;
    mutable QHash<QString, QPixmap> m_iconCache;
};

/// Filtering and ordering of the shared model for one view.
class LaunchpadProxy : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    enum class Layout {
        Plain,       ///< flat list in the chosen sort order
        Letters,     ///< A-Z with a letter section header
        Grouped,     ///< favorites, recents, then everything else A-Z
        PinnedOnly,  ///< only pinned apps, in pin order
        SearchFirst  ///< pinned (or recents, or all) when the text is empty, matches otherwise
    };
    enum class SortMode { Alpha, Recent };

    explicit LaunchpadProxy(Layout layout, QObject *parent = nullptr);

    void setSourceModel(QAbstractItemModel *model) override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    void setSortMode(SortMode mode);
    /// Case and accent insensitive substring filter. Empty text shows the default content.
    void setFilterText(const QString &text);
    QString filterText() const { return m_text; }

    /// How many recents count as "Recientes" in the Grouped layout.
    static constexpr int kGroupedRecents = 5;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    int groupOf(const QModelIndex &src) const;
    int matchRank(const QModelIndex &src) const;
    int alphaCompare(const QModelIndex &l, const QModelIndex &r) const;
    bool hasAnyPinned() const;
    bool hasAnyRecent() const;

    Layout m_layout;
    SortMode m_sort = SortMode::Alpha;
    QString m_text;
    QCollator m_collator;
};

#endif // LAUNCHPAD_MODEL_H
