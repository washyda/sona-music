#include "Models.h"

#include <QDateTime>
#include <array>

namespace MediaFormat {

namespace {

uint32_t fnv1aHash(const QString& text) {
    uint32_t hash = 2166136261u;
    const QByteArray bytes = text.toUtf8();
    for (unsigned char c : bytes) {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

}  // namespace

QString formatDuration(int seconds) {
    if (seconds <= 0) {
        return QStringLiteral("0:00");
    }
    const int hours = seconds / 3600;
    const int mins = (seconds % 3600) / 60;
    const int secs = seconds % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(mins)
        .arg(secs, 2, 10, QLatin1Char('0'));
}

QString formatDurationMs(qint64 ms) {
    if (ms <= 0) {
        return QStringLiteral("0:00");
    }
    return formatDuration(static_cast<int>(ms / 1000));
}

QString formatAudioBadge(const QString& suffix, int bitRate) {
    const QString upper = suffix.trimmed().toUpper();
    if (!upper.isEmpty() && bitRate > 0) {
        return QStringLiteral("%1 · %2k").arg(upper).arg(bitRate);
    }
    if (bitRate > 0) {
        return QStringLiteral("%1 kbps").arg(bitRate);
    }
    return upper;
}

QString extractMonthGroup(const QString& isoTimestamp, int fallbackYear) {
    if (isoTimestamp.size() >= 7) {
        const QDateTime dt = QDateTime::fromString(isoTimestamp, Qt::ISODate);
        if (dt.isValid()) {
            return QStringLiteral("%1 年 %2 月").arg(dt.date().year()).arg(dt.date().month());
        }
        bool yOk = false;
        bool mOk = false;
        const int y = isoTimestamp.left(4).toInt(&yOk);
        const int m = isoTimestamp.mid(5, 2).toInt(&mOk);
        if (yOk && mOk && m >= 1 && m <= 12) {
            return QStringLiteral("%1 年 %2 月").arg(y).arg(m);
        }
    }
    if (fallbackYear > 0) {
        return QStringLiteral("%1 年").arg(fallbackYear);
    }
    return QStringLiteral("更早收录");
}

QColor albumSpineColor(const QString& key) {
    static constexpr std::array<QRgb, 12> kSpinePalette = {
        0xFF3A4E7A,  // navy slate
        0xFF7B3B58,  // plum rose
        0xFF2D6A5B,  // forest teal
        0xFF915B34,  // warm amber wood
        0xFF4F4685,  // deep lilac
        0xFF8C3B3B,  // brick crimson
        0xFF3B668C,  // cerulean
        0xFF5D534A,  // espresso
        0xFF6B4C7B,  // muted violet
        0xFF2F5E48,  // pine
        0xFF7A6332,  // ochre
        0xFF3E4454,  // charcoal ink
    };
    const uint32_t h = fnv1aHash(key);
    return QColor::fromRgb(kSpinePalette[h % kSpinePalette.size()]);
}

QColor genreAccentColor(const QString& name) {
    static constexpr std::array<QRgb, 8> kGenrePalette = {
        0xFF8B5CF6,  // lilac
        0xFF0EA5E9,  // sky
        0xFF10B981,  // mint
        0xFFF59E0B,  // sun
        0xFFF43F5E,  // rose
        0xFFF97316,  // flame
        0xFF6366F1,  // indigo
        0xFF14B8A6,  // teal
    };
    const uint32_t h = fnv1aHash(name);
    return QColor::fromRgb(kGenrePalette[h % kGenrePalette.size()]);
}

}  // namespace MediaFormat

// ---------------------------------------------------------------------------
// TrackListModel
// ---------------------------------------------------------------------------

TrackListModel::TrackListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int TrackListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant TrackListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const TrackItem& item = m_items.at(index.row());
    switch (role) {
        case IdRole: return item.id;
        case TitleRole: return item.title;
        case ArtistRole: return item.artist;
        case ArtistIdRole: return item.artistId;
        case AlbumRole: return item.album;
        case AlbumIdRole: return item.albumId;
        case CoverArtIdRole: return item.coverArtId;
        case DurationSecRole: return item.durationSec;
        case DurationTextRole: return item.durationText;
        case TrackNumberRole: return item.trackNumber;
        case YearRole: return item.year;
        case BitRateRole: return item.bitRate;
        case SuffixRole: return item.suffix;
        case BadgeRole: return item.audioBadge;
        case StarredRole: return item.starred;
        case MonthGroupRole: return item.monthGroup;
        case PlayCountRole: return item.playCount;
        default: return {};
    }
}

QHash<int, QByteArray> TrackListModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {IdRole, "trackId"},
        {TitleRole, "title"},
        {ArtistRole, "artist"},
        {ArtistIdRole, "artistId"},
        {AlbumRole, "album"},
        {AlbumIdRole, "albumId"},
        {CoverArtIdRole, "coverArtId"},
        {DurationSecRole, "durationSec"},
        {DurationTextRole, "durationText"},
        {TrackNumberRole, "trackNumber"},
        {YearRole, "year"},
        {BitRateRole, "bitRate"},
        {SuffixRole, "suffix"},
        {BadgeRole, "audioBadge"},
        {StarredRole, "starred"},
        {MonthGroupRole, "monthGroup"},
        {PlayCountRole, "playCount"},
    };
    return kRoles;
}

void TrackListModel::setItems(QVector<TrackItem> items) {
    if (m_items.isEmpty() && items.isEmpty()) {
        return;
    }
    for (TrackItem& item : items) {
        if (item.durationText.isEmpty()) {
            item.durationText = MediaFormat::formatDuration(item.durationSec);
        }
        if (item.audioBadge.isEmpty() && (!item.suffix.isEmpty() || item.bitRate > 0)) {
            item.audioBadge = MediaFormat::formatAudioBadge(item.suffix, item.bitRate);
        }
    }
    const int prevCount = m_items.size();
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    if (m_items.size() != prevCount) {
        emit countChanged();
    }
}

void TrackListModel::appendItems(QVector<TrackItem> items) {
    if (items.isEmpty()) {
        return;
    }
    for (TrackItem& item : items) {
        if (item.durationText.isEmpty()) {
            item.durationText = MediaFormat::formatDuration(item.durationSec);
        }
        if (item.audioBadge.isEmpty() && (!item.suffix.isEmpty() || item.bitRate > 0)) {
            item.audioBadge = MediaFormat::formatAudioBadge(item.suffix, item.bitRate);
        }
    }
    const int start = m_items.size();
    beginInsertRows(QModelIndex(), start, start + items.size() - 1);
    m_items.reserve(start + items.size());
    for (TrackItem& item : items) {
        m_items.append(std::move(item));
    }
    endInsertRows();
    emit countChanged();
}

void TrackListModel::clear() {
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

bool TrackListModel::setStarred(const QString& songId, bool starred) {
    bool changed = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id == songId && m_items[i].starred != starred) {
            m_items[i].starred = starred;
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx, {StarredRole});
            changed = true;
        }
    }
    return changed;
}

QVariantMap TrackListModel::get(int row) const {
    QVariantMap map;
    if (row < 0 || row >= m_items.size()) {
        return map;
    }
    const auto& item = m_items.at(row);
    map.insert(QStringLiteral("trackId"), item.id);
    map.insert(QStringLiteral("title"), item.title);
    map.insert(QStringLiteral("artist"), item.artist);
    map.insert(QStringLiteral("artistId"), item.artistId);
    map.insert(QStringLiteral("album"), item.album);
    map.insert(QStringLiteral("albumId"), item.albumId);
    map.insert(QStringLiteral("coverArtId"), item.coverArtId);
    map.insert(QStringLiteral("durationSec"), item.durationSec);
    map.insert(QStringLiteral("durationText"), item.durationText.isEmpty() ? MediaFormat::formatDuration(item.durationSec) : item.durationText);
    map.insert(QStringLiteral("audioBadge"), item.audioBadge);
    map.insert(QStringLiteral("starred"), item.starred);
    return map;
}

// ---------------------------------------------------------------------------
// AlbumListModel
// ---------------------------------------------------------------------------

AlbumListModel::AlbumListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int AlbumListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant AlbumListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const AlbumItem& item = m_items.at(index.row());
    switch (role) {
        case IdRole: return item.id;
        case NameRole: return item.name;
        case ArtistRole: return item.artist;
        case ArtistIdRole: return item.artistId;
        case CoverArtIdRole: return item.coverArtId;
        case YearRole: return item.year;
        case SongCountRole: return item.songCount;
        case DurationSecRole: return item.durationSec;
        case GenreRole: return item.genre;
        case PlayCountRole: return item.playCount;
        case StarredRole: return item.starred;
        case SpineColorRole: return item.spineColor;
        case SpineWidthRole: return item.spineWidth;
        case SpineHeightRole: return item.spineHeight;
        default: return {};
    }
}

QHash<int, QByteArray> AlbumListModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {IdRole, "albumId"},
        {NameRole, "name"},
        {ArtistRole, "artist"},
        {ArtistIdRole, "artistId"},
        {CoverArtIdRole, "coverArtId"},
        {YearRole, "year"},
        {SongCountRole, "songCount"},
        {DurationSecRole, "durationSec"},
        {GenreRole, "genre"},
        {PlayCountRole, "playCount"},
        {StarredRole, "starred"},
        {SpineColorRole, "spineColor"},
        {SpineWidthRole, "spineWidth"},
        {SpineHeightRole, "spineHeight"},
    };
    return kRoles;
}

void AlbumListModel::setItems(QVector<AlbumItem> items) {
    if (m_items.isEmpty() && items.isEmpty()) {
        return;
    }
    const int prevCount = m_items.size();
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    if (m_items.size() != prevCount) {
        emit countChanged();
    }
}

void AlbumListModel::appendItems(QVector<AlbumItem> items) {
    if (items.isEmpty()) {
        return;
    }
    const int start = m_items.size();
    beginInsertRows(QModelIndex(), start, start + items.size() - 1);
    m_items.reserve(start + items.size());
    for (AlbumItem& item : items) {
        m_items.append(std::move(item));
    }
    endInsertRows();
    emit countChanged();
}

void AlbumListModel::clear() {
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

bool AlbumListModel::setStarred(const QString& albumId, bool starred) {
    bool changed = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id == albumId && m_items[i].starred != starred) {
            m_items[i].starred = starred;
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx, {StarredRole});
            changed = true;
        }
    }
    return changed;
}

QVariantMap AlbumListModel::get(int row) const {
    QVariantMap map;
    if (row < 0 || row >= m_items.size()) {
        return map;
    }
    const auto& item = m_items.at(row);
    map.insert(QStringLiteral("albumId"), item.id);
    map.insert(QStringLiteral("name"), item.name);
    map.insert(QStringLiteral("artist"), item.artist);
    map.insert(QStringLiteral("artistId"), item.artistId);
    map.insert(QStringLiteral("coverArtId"), item.coverArtId);
    map.insert(QStringLiteral("year"), item.year);
    map.insert(QStringLiteral("songCount"), item.songCount);
    map.insert(QStringLiteral("genre"), item.genre);
    map.insert(QStringLiteral("starred"), item.starred);
    return map;
}

QString AlbumListModel::albumIdAt(int row) const {
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    return m_items.at(row).id;
}

QString AlbumListModel::coverArtIdAt(int row) const {
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    return m_items.at(row).coverArtId;
}

QColor AlbumListModel::spineColorAt(int row) const {
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    return m_items.at(row).spineColor;
}

QString AlbumListModel::captionAt(int row) const {
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    const auto& item = m_items.at(row);
    if (item.name.isEmpty()) {
        return {};
    }
    QString out = item.name + QStringLiteral("  —  ") + item.artist;
    if (item.year > 0) {
        out += QStringLiteral(" · ") + QString::number(item.year);
    }
    return out;
}

// ---------------------------------------------------------------------------
// ArtistListModel
// ---------------------------------------------------------------------------

ArtistListModel::ArtistListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int ArtistListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant ArtistListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const ArtistItem& item = m_items.at(index.row());
    switch (role) {
        case IdRole: return item.id;
        case NameRole: return item.name;
        case CoverArtIdRole: return item.coverArtId;
        case AlbumCountRole: return item.albumCount;
        case StarredRole: return item.starred;
        case InitialRole: {
            if (item.name.isEmpty()) {
                return QStringLiteral("♪");
            }
            const int len = (item.name.size() >= 2 && item.name.at(0).isHighSurrogate() && item.name.at(1).isLowSurrogate()) ? 2 : 1;
            return item.name.left(len).toUpper();
        }
        case BubbleSizeRole: {
            const int base = 96 + std::min(item.albumCount, 12) * 4;
            return base;
        }
        default: return {};
    }
}

QHash<int, QByteArray> ArtistListModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {IdRole, "artistId"},
        {NameRole, "name"},
        {CoverArtIdRole, "coverArtId"},
        {AlbumCountRole, "albumCount"},
        {StarredRole, "starred"},
        {InitialRole, "initial"},
        {BubbleSizeRole, "bubbleSize"},
    };
    return kRoles;
}

void ArtistListModel::setItems(QVector<ArtistItem> items) {
    if (m_items.isEmpty() && items.isEmpty()) {
        return;
    }
    const int prevCount = m_items.size();
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    if (m_items.size() != prevCount) {
        emit countChanged();
    }
}

void ArtistListModel::clear() {
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

bool ArtistListModel::setStarred(const QString& artistId, bool starred) {
    bool changed = false;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id == artistId && m_items[i].starred != starred) {
            m_items[i].starred = starred;
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx, {StarredRole});
            changed = true;
        }
    }
    return changed;
}

// ---------------------------------------------------------------------------
// PlaylistListModel
// ---------------------------------------------------------------------------

PlaylistListModel::PlaylistListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int PlaylistListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant PlaylistListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const PlaylistItem& item = m_items.at(index.row());
    switch (role) {
        case IdRole: return item.id;
        case NameRole: return item.name;
        case CoverArtIdRole: return item.coverArtId;
        case SongCountRole: return item.songCount;
        case DurationSecRole: return item.durationSec;
        case CommentRole: return item.comment;
        default: return {};
    }
}

QHash<int, QByteArray> PlaylistListModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {IdRole, "playlistId"},
        {NameRole, "name"},
        {CoverArtIdRole, "coverArtId"},
        {SongCountRole, "songCount"},
        {DurationSecRole, "durationSec"},
        {CommentRole, "comment"},
    };
    return kRoles;
}

void PlaylistListModel::setItems(QVector<PlaylistItem> items) {
    if (m_items.isEmpty() && items.isEmpty()) {
        return;
    }
    const int prevCount = m_items.size();
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    if (m_items.size() != prevCount) {
        emit countChanged();
    }
}

void PlaylistListModel::clear() {
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

QVariantMap PlaylistListModel::get(int row) const {
    QVariantMap map;
    if (row < 0 || row >= m_items.size()) {
        return map;
    }
    const auto& item = m_items.at(row);
    map.insert(QStringLiteral("playlistId"), item.id);
    map.insert(QStringLiteral("name"), item.name);
    map.insert(QStringLiteral("coverArtId"), item.coverArtId);
    map.insert(QStringLiteral("songCount"), item.songCount);
    map.insert(QStringLiteral("durationSec"), item.durationSec);
    map.insert(QStringLiteral("comment"), item.comment);
    return map;
}

// ---------------------------------------------------------------------------
// GenreListModel
// ---------------------------------------------------------------------------

GenreListModel::GenreListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int GenreListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant GenreListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const GenreItem& item = m_items.at(index.row());
    switch (role) {
        case NameRole: return item.name;
        case SongCountRole: return item.songCount;
        case AlbumCountRole: return item.albumCount;
        case AccentColorRole: return item.accentColor;
        default: return {};
    }
}

QHash<int, QByteArray> GenreListModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {NameRole, "name"},
        {SongCountRole, "songCount"},
        {AlbumCountRole, "albumCount"},
        {AccentColorRole, "accentColor"},
    };
    return kRoles;
}

void GenreListModel::setItems(QVector<GenreItem> items) {
    if (m_items.isEmpty() && items.isEmpty()) {
        return;
    }
    const int prevCount = m_items.size();
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    if (m_items.size() != prevCount) {
        emit countChanged();
    }
}

void GenreListModel::clear() {
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

// ---------------------------------------------------------------------------
// LyricsListModel
// ---------------------------------------------------------------------------

LyricsListModel::LyricsListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int LyricsListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_items.size();
}

QVariant LyricsListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const LyricLineItem& item = m_items.at(index.row());
    switch (role) {
        case StartMsRole: return item.startMs;
        case EndMsRole: return item.endMs;
        case TextRole: return item.text;
        case TranslationRole: return item.translation;
        case HasWordTimingRole: return item.hasWordTiming;
        default: return {};
    }
}

QHash<int, QByteArray> LyricsListModel::roleNames() const {
    static const QHash<int, QByteArray> kRoles{
        {StartMsRole, "startMs"},
        {EndMsRole, "endMs"},
        {TextRole, "text"},
        {TranslationRole, "translation"},
        {HasWordTimingRole, "hasWordTiming"},
    };
    return kRoles;
}

void LyricsListModel::setItems(QVector<LyricLineItem> items) {
    if (m_items.isEmpty() && items.isEmpty()) {
        return;
    }
    const int prevCount = m_items.size();
    beginResetModel();
    m_items = std::move(items);
    endResetModel();
    if (m_items.size() != prevCount) {
        emit countChanged();
    }
}

void LyricsListModel::clear() {
    if (m_items.isEmpty()) {
        return;
    }
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

QVariantList LyricsListModel::wordsAt(int row) const {
    QVariantList out;
    if (row < 0 || row >= m_items.size()) {
        return out;
    }
    const auto& words = m_items.at(row).words;
    out.reserve(words.size());
    for (const auto& w : words) {
        QVariantMap m;
        m.insert(QStringLiteral("startMs"), w.startMs);
        m.insert(QStringLiteral("endMs"), w.endMs);
        m.insert(QStringLiteral("text"), w.text);
        out.append(std::move(m));
    }
    return out;
}

int LyricsListModel::lineGapMsAt(int row) const {
    if (row < 0 || row + 1 >= m_items.size()) {
        return 0;
    }
    const qint64 s0 = m_items.at(row).startMs;
    const qint64 s1 = m_items.at(row + 1).startMs;
    if (s0 < 0 || s1 <= s0) {
        return 0;
    }
    return static_cast<int>(std::min<qint64>(s1 - s0, 60000));
}
