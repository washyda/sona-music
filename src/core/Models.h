#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QColor>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <cstdint>
#include <utility>

struct TrackItem {
    QString id;
    QString title;
    QString artist;
    QString artistId;
    QString album;
    QString albumId;
    QString coverArtId;
    int durationSec = 0;
    int trackNumber = 0;
    int year = 0;
    int bitRate = 0;
    QString suffix;
    bool starred = false;
    QString created;
    QString monthGroup;
    QString durationText;
    QString audioBadge;
    int playCount = 0;
};

struct AlbumItem {
    QString id;
    QString name;
    QString artist;
    QString artistId;
    QString coverArtId;
    int year = 0;
    int songCount = 0;
    int durationSec = 0;
    QString genre;
    int playCount = 0;
    bool starred = false;
    QString created;
    QColor spineColor;
    int spineWidth = 42;
    int spineHeight = 200;
};

struct ArtistItem {
    QString id;
    QString name;
    QString coverArtId;
    int albumCount = 0;
    bool starred = false;
};

struct PlaylistItem {
    QString id;
    QString name;
    QString coverArtId;
    int songCount = 0;
    int durationSec = 0;
    QString comment;
};

struct GenreItem {
    QString name;
    int songCount = 0;
    int albumCount = 0;
    QColor accentColor;
};

struct LyricWordItem {
    qint64 startMs = -1;
    qint64 endMs = -1;
    QString text;
};

struct LyricLineItem {
    qint64 startMs = -1;
    qint64 endMs = -1;
    bool hasExplicitEnd = false;
    QString text;
    QString translation;
    bool hasWordTiming = false;
    QVector<LyricWordItem> words;
};

namespace MediaFormat {
uint32_t fnv1a32(const QByteArray& bytes);
QString formatDuration(int seconds);
QString formatDurationMs(qint64 ms);
QString formatAudioBadge(const QString& suffix, int bitRate);
QString extractMonthGroup(const QString& isoTimestamp, int fallbackYear);
QColor albumSpineColor(const QString& key);
QColor genreAccentColor(const QString& name);
}  // namespace MediaFormat

template <typename Derived, typename Item>
class ListModelBase : public QAbstractListModel {
public:
    explicit ListModelBase(QObject* parent = nullptr)
        : QAbstractListModel(parent) {}

    int rowCount(const QModelIndex& parent = QModelIndex()) const override {
        return parent.isValid() ? 0 : m_items.size();
    }

    int count() const { return m_items.size(); }
    const QVector<Item>& items() const { return m_items; }

    void setItems(QVector<Item> items) {
        if (m_items.isEmpty() && items.isEmpty()) {
            return;
        }
        Derived::prepareItems(items);
        const int prevCount = m_items.size();
        beginResetModel();
        m_items = std::move(items);
        endResetModel();
        if (m_items.size() != prevCount) {
            emit static_cast<Derived*>(this)->countChanged();
        }
    }

    void appendItems(QVector<Item> items) {
        if (items.isEmpty()) {
            return;
        }
        Derived::prepareItems(items);
        const int start = m_items.size();
        beginInsertRows(QModelIndex(), start, start + items.size() - 1);
        // Let Qt grow geometrically instead of reallocating for each page.
        m_items.append(std::move(items));
        endInsertRows();
        emit static_cast<Derived*>(this)->countChanged();
    }

    void clear() {
        if (m_items.isEmpty()) {
            return;
        }
        beginResetModel();
        // QList::clear retains capacity, even allocating a new buffer when shared.
        m_items = QVector<Item>();
        endResetModel();
        emit static_cast<Derived*>(this)->countChanged();
    }

protected:
    static void prepareItems(QVector<Item>&) {}

    bool setStarredById(const QString& itemId, bool starred, int starredRole) {
        bool changed = false;
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items.at(i).id == itemId && m_items.at(i).starred != starred) {
                m_items[i].starred = starred;
                const QModelIndex idx = index(i, 0);
                emit dataChanged(idx, idx, {starredRole});
                changed = true;
            }
        }
        return changed;
    }

    QVector<Item> m_items;
};

class TrackListModel : public ListModelBase<TrackListModel, TrackItem> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        ArtistRole,
        ArtistIdRole,
        AlbumRole,
        AlbumIdRole,
        CoverArtIdRole,
        DurationSecRole,
        DurationTextRole,
        TrackNumberRole,
        YearRole,
        BitRateRole,
        SuffixRole,
        BadgeRole,
        StarredRole,
        MonthGroupRole,
        PlayCountRole
    };

    explicit TrackListModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool setStarred(const QString& songId, bool starred) { return setStarredById(songId, starred, StarredRole); }
    bool syncStarredSet(const QSet<QString>& starredIds);

    Q_INVOKABLE QVariantMap get(int index) const;

signals:
    void countChanged();

private:
    friend class ListModelBase<TrackListModel, TrackItem>;
    static void prepareItems(QVector<TrackItem>& items);
};

class AlbumListModel : public ListModelBase<AlbumListModel, AlbumItem> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        ArtistRole,
        ArtistIdRole,
        CoverArtIdRole,
        YearRole,
        SongCountRole,
        DurationSecRole,
        GenreRole,
        PlayCountRole,
        StarredRole,
        SpineColorRole,
        SpineWidthRole,
        SpineHeightRole
    };

    explicit AlbumListModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool setStarred(const QString& albumId, bool starred) { return setStarredById(albumId, starred, StarredRole); }

    Q_INVOKABLE QVariantMap get(int index) const;
    Q_INVOKABLE QString albumIdAt(int index) const;
    Q_INVOKABLE QString coverArtIdAt(int index) const;
    Q_INVOKABLE QColor spineColorAt(int index) const;
    Q_INVOKABLE QString captionAt(int index) const;

signals:
    void countChanged();
};

class ArtistListModel : public ListModelBase<ArtistListModel, ArtistItem> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        CoverArtIdRole,
        AlbumCountRole,
        StarredRole,
        InitialRole,
        BubbleSizeRole
    };

    explicit ArtistListModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool setStarred(const QString& artistId, bool starred) { return setStarredById(artistId, starred, StarredRole); }

signals:
    void countChanged();
};

class PlaylistListModel : public ListModelBase<PlaylistListModel, PlaylistItem> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        CoverArtIdRole,
        SongCountRole,
        DurationSecRole,
        CommentRole
    };

    explicit PlaylistListModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();
};

class GenreListModel : public ListModelBase<GenreListModel, GenreItem> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        SongCountRole,
        AlbumCountRole,
        AccentColorRole
    };

    explicit GenreListModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void countChanged();
};

class LyricsListModel : public ListModelBase<LyricsListModel, LyricLineItem> {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        StartMsRole = Qt::UserRole + 1,
        EndMsRole,
        TextRole,
        TranslationRole,
        HasWordTimingRole
    };

    explicit LyricsListModel(QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QVariantList wordsAt(int row) const;
    Q_INVOKABLE int lineGapMsAt(int row) const;

signals:
    void countChanged();
};
