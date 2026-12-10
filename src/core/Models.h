#pragma once

#include <QAbstractListModel>
#include <QColor>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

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
QString formatDuration(int seconds);
QString formatDurationMs(qint64 ms);
QString formatAudioBadge(const QString& suffix, int bitRate);
QString extractMonthGroup(const QString& isoTimestamp, int fallbackYear);
QColor albumSpineColor(const QString& key);
QColor genreAccentColor(const QString& name);
}  // namespace MediaFormat

class TrackListModel : public QAbstractListModel {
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

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    const QVector<TrackItem>& items() const { return m_items; }
    void setItems(QVector<TrackItem> items);
    void appendItems(QVector<TrackItem> items);
    void clear();
    bool setStarred(const QString& songId, bool starred);

    Q_INVOKABLE QVariantMap get(int index) const;

signals:
    void countChanged();

private:
    QVector<TrackItem> m_items;
};

class AlbumListModel : public QAbstractListModel {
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

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    const QVector<AlbumItem>& items() const { return m_items; }
    void setItems(QVector<AlbumItem> items);
    void appendItems(QVector<AlbumItem> items);
    void clear();
    bool setStarred(const QString& albumId, bool starred);

    Q_INVOKABLE QVariantMap get(int index) const;
    Q_INVOKABLE QString albumIdAt(int index) const;
    Q_INVOKABLE QString coverArtIdAt(int index) const;
    Q_INVOKABLE QColor spineColorAt(int index) const;
    Q_INVOKABLE QString captionAt(int index) const;

signals:
    void countChanged();

private:
    QVector<AlbumItem> m_items;
};

class ArtistListModel : public QAbstractListModel {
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

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    const QVector<ArtistItem>& items() const { return m_items; }
    void setItems(QVector<ArtistItem> items);
    void clear();
    bool setStarred(const QString& artistId, bool starred);

signals:
    void countChanged();

private:
    QVector<ArtistItem> m_items;
};

class PlaylistListModel : public QAbstractListModel {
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

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    const QVector<PlaylistItem>& items() const { return m_items; }
    void setItems(QVector<PlaylistItem> items);
    void clear();

    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();

private:
    QVector<PlaylistItem> m_items;
};

class GenreListModel : public QAbstractListModel {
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

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    const QVector<GenreItem>& items() const { return m_items; }
    void setItems(QVector<GenreItem> items);
    void clear();

signals:
    void countChanged();

private:
    QVector<GenreItem> m_items;
};

class LyricsListModel : public QAbstractListModel {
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

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_items.size(); }
    const QVector<LyricLineItem>& items() const { return m_items; }
    void setItems(QVector<LyricLineItem> items);
    void clear();

    Q_INVOKABLE QVariantList wordsAt(int row) const;
    Q_INVOKABLE int lineGapMsAt(int row) const;

signals:
    void countChanged();

private:
    QVector<LyricLineItem> m_items;
};
