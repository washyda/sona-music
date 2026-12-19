#pragma once

#include "Models.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QTimer>

#include <functional>
#include <optional>

class SettingsStore;
class SubsonicClient;

class LibraryController : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool connected READ connected NOTIFY connectionChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectionChanged)
    Q_PROPERTY(QString connectError READ connectError NOTIFY connectionChanged)
    Q_PROPERTY(QString serverType READ serverType NOTIFY serverInfoChanged)
    Q_PROPERTY(QString serverVersion READ serverVersion NOTIFY serverInfoChanged)
    Q_PROPERTY(bool openSubsonic READ openSubsonic NOTIFY serverInfoChanged)
    Q_PROPERTY(QString cacheSummaryText READ cacheSummaryText NOTIFY catalogCacheChanged)

    Q_PROPERTY(AlbumListModel* frequentAlbums READ frequentAlbums CONSTANT)
    Q_PROPERTY(AlbumListModel* newestAlbums READ newestAlbums CONSTANT)
    Q_PROPERTY(AlbumListModel* randomAlbums READ randomAlbums CONSTANT)
    Q_PROPERTY(TrackListModel* randomSongs READ randomSongs CONSTANT)
    Q_PROPERTY(AlbumListModel* starredAlbums READ starredAlbums CONSTANT)
    Q_PROPERTY(TrackListModel* starredSongs READ starredSongs CONSTANT)
    Q_PROPERTY(ArtistListModel* starredArtists READ starredArtists CONSTANT)
    Q_PROPERTY(bool starredLoading READ starredLoading NOTIFY starredStateChanged)
    Q_PROPERTY(QString starredError READ starredError NOTIFY starredStateChanged)

    Q_PROPERTY(AlbumListModel* libraryAlbums READ libraryAlbums CONSTANT)
    Q_PROPERTY(QString albumSortMode READ albumSortMode NOTIFY albumBrowseChanged)
    Q_PROPERTY(QString activeGenre READ activeGenre NOTIFY albumBrowseChanged)
    Q_PROPERTY(bool loadingMoreAlbums READ loadingMoreAlbums NOTIFY albumBrowseChanged)
    Q_PROPERTY(bool hasMoreAlbums READ hasMoreAlbums NOTIFY albumBrowseChanged)
    Q_PROPERTY(QString albumsError READ albumsError NOTIFY albumBrowseChanged)

    Q_PROPERTY(ArtistListModel* artists READ artists CONSTANT)
    Q_PROPERTY(bool artistsLoading READ artistsLoading NOTIFY artistsStateChanged)
    Q_PROPERTY(QString artistsError READ artistsError NOTIFY artistsStateChanged)
    Q_PROPERTY(TrackListModel* allSongs READ allSongs CONSTANT)
    Q_PROPERTY(bool loadingMoreSongs READ loadingMoreSongs NOTIFY songsBrowseChanged)
    Q_PROPERTY(bool hasMoreSongs READ hasMoreSongs NOTIFY songsBrowseChanged)
    Q_PROPERTY(QString songsError READ songsError NOTIFY songsBrowseChanged)
    Q_PROPERTY(PlaylistListModel* playlists READ playlists CONSTANT)
    Q_PROPERTY(bool playlistsLoading READ playlistsLoading NOTIFY playlistsStateChanged)
    Q_PROPERTY(QString playlistsError READ playlistsError NOTIFY playlistsStateChanged)
    Q_PROPERTY(GenreListModel* genres READ genres CONSTANT)
    Q_PROPERTY(bool genresLoading READ genresLoading NOTIFY genresStateChanged)
    Q_PROPERTY(QString genresError READ genresError NOTIFY genresStateChanged)

    Q_PROPERTY(QString detailKind READ detailKind NOTIFY detailChanged)
    Q_PROPERTY(QString detailId READ detailId NOTIFY detailChanged)
    Q_PROPERTY(QString detailTitle READ detailTitle NOTIFY detailChanged)
    Q_PROPERTY(QString detailSubtitle READ detailSubtitle NOTIFY detailChanged)
    Q_PROPERTY(QString detailBio READ detailBio NOTIFY detailChanged)
    Q_PROPERTY(QString detailCoverId READ detailCoverId NOTIFY detailChanged)
    Q_PROPERTY(bool detailStarred READ detailStarred NOTIFY detailChanged)
    Q_PROPERTY(bool detailLoading READ detailLoading NOTIFY detailChanged)
    Q_PROPERTY(QString detailError READ detailError NOTIFY detailChanged)
    Q_PROPERTY(TrackListModel* detailTracks READ detailTracks CONSTANT)
    Q_PROPERTY(AlbumListModel* detailAlbums READ detailAlbums CONSTANT)

    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchChanged)
    Q_PROPERTY(bool searchPending READ searchPending NOTIFY searchChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchChanged)
    Q_PROPERTY(ArtistListModel* searchArtists READ searchArtists CONSTANT)
    Q_PROPERTY(AlbumListModel* searchAlbums READ searchAlbums CONSTANT)
    Q_PROPERTY(TrackListModel* searchSongs READ searchSongs CONSTANT)

public:
    explicit LibraryController(SubsonicClient* client, SettingsStore* settings, QObject* parent = nullptr);

    bool connected() const { return m_connected; }
    bool connecting() const { return m_connecting; }
    QString connectError() const { return m_connectError; }
    QString serverType() const { return m_serverType; }
    QString serverVersion() const { return m_serverVersion; }
    bool openSubsonic() const { return m_openSubsonic; }
    QString cacheSummaryText() const;

    AlbumListModel* frequentAlbums() { return &m_frequentAlbums; }
    AlbumListModel* newestAlbums() { return &m_newestAlbums; }
    AlbumListModel* randomAlbums() { return &m_randomAlbums; }
    TrackListModel* randomSongs() { return &m_randomSongs; }
    AlbumListModel* starredAlbums() { return &m_starredAlbums; }
    TrackListModel* starredSongs() { return &m_starredSongs; }
    ArtistListModel* starredArtists() { return &m_starredArtists; }
    bool starredLoading() const { return m_starredLoading; }
    QString starredError() const { return m_starredError; }

    AlbumListModel* libraryAlbums() { return &m_libraryAlbums; }
    QString albumSortMode() const { return m_albumSortMode; }
    QString activeGenre() const { return m_activeGenre; }
    bool loadingMoreAlbums() const { return m_loadingMoreAlbums; }
    bool hasMoreAlbums() const { return m_hasMoreAlbums; }
    QString albumsError() const { return m_albumsError; }

    ArtistListModel* artists() { return &m_artists; }
    bool artistsLoading() const { return m_artistsLoading; }
    QString artistsError() const { return m_artistsError; }
    TrackListModel* allSongs() { return &m_allSongs; }
    bool loadingMoreSongs() const { return m_loadingMoreSongs; }
    bool hasMoreSongs() const { return m_hasMoreSongs; }
    QString songsError() const { return m_songsError; }
    PlaylistListModel* playlists() { return &m_playlists; }
    bool playlistsLoading() const { return m_playlistsLoading; }
    QString playlistsError() const { return m_playlistsError; }
    GenreListModel* genres() { return &m_genres; }
    bool genresLoading() const { return m_genresLoading; }
    QString genresError() const { return m_genresError; }

    QString detailKind() const { return m_detailKind; }
    QString detailId() const { return m_detailId; }
    QString detailTitle() const { return m_detailTitle; }
    QString detailSubtitle() const { return m_detailSubtitle; }
    QString detailBio() const { return m_detailBio; }
    QString detailCoverId() const { return m_detailCoverId; }
    bool detailStarred() const { return m_detailStarred; }
    bool detailLoading() const { return m_detailLoading; }
    QString detailError() const { return m_detailError; }
    TrackListModel* detailTracks() { return &m_detailTracks; }
    AlbumListModel* detailAlbums() { return &m_detailAlbums; }

    QString searchQuery() const { return m_searchQuery; }
    bool searching() const { return m_searching; }
    bool searchPending() const { return m_searchPending; }
    QString searchError() const { return m_searchError; }

    void setSongStarLookup(std::function<std::optional<bool>(const QString&)> lookup);
    Q_INVOKABLE void clearConnectError();
    Q_INVOKABLE void retryDetail();
    ArtistListModel* searchArtists() { return &m_searchArtists; }
    AlbumListModel* searchAlbums() { return &m_searchAlbums; }
    TrackListModel* searchSongs() { return &m_searchSongs; }

    Q_INVOKABLE void connectToServer(const QString& serverUrl, const QString& username, const QString& password);
    Q_INVOKABLE void tryAutoConnect();
    Q_INVOKABLE void disconnect();

    Q_INVOKABLE void refreshHome();
    Q_INVOKABLE void refreshRandomSongs();
    Q_INVOKABLE void clearCatalogCache();
    Q_INVOKABLE void ensureLibraryAlbumsLoaded();
    Q_INVOKABLE void ensureArtistsLoaded();
    Q_INVOKABLE void ensureAllSongsLoaded();
    Q_INVOKABLE void ensureGenresLoaded();
    Q_INVOKABLE void ensureStarredLoaded();
    Q_INVOKABLE void ensurePlaylistsLoaded();

    Q_INVOKABLE void setAlbumSortMode(const QString& mode);
    Q_INVOKABLE void filterAlbumsByGenre(const QString& genre);
    Q_INVOKABLE void loadMoreAlbums();
    Q_INVOKABLE void loadMoreSongs();

    Q_INVOKABLE void openAlbum(const QString& albumId);
    Q_INVOKABLE void openArtist(const QString& artistId);
    Q_INVOKABLE void openPlaylist(const QString& playlistId);
    Q_INVOKABLE void setSearchQuery(const QString& query);

    Q_INVOKABLE void toggleStarSong(const QString& songId);
    Q_INVOKABLE void toggleStarAlbum(const QString& albumId);
    Q_INVOKABLE void toggleStarArtist(const QString& artistId);

signals:
    void connectionChanged();
    void serverInfoChanged();
    void albumBrowseChanged();
    void artistsStateChanged();
    void songsBrowseChanged();
    void playlistsStateChanged();
    void genresStateChanged();
    void starredStateChanged();
    void detailChanged();
    void searchChanged();
    void catalogCacheChanged();
    void songStarredUpdated(const QString& songId, bool starred);
    void starredSongsSynced(const QSet<QString>& starredIds);

private:
    template <typename Model, typename Signal, typename FetchFn>
    void loadCollectionOnce(bool& loaded, bool& loading, QString& error, Model& model, Signal stateSignal, FetchFn&& fetch) {
        if (!m_connected || !m_client || loaded || loading) {
            return;
        }
        loading = true;
        error.clear();
        emit (this->*stateSignal)();
        const quint64 gen = m_sessionGeneration;
        const quint64 catalogGen = m_catalogGeneration;
        QPointer<LibraryController> self(this);
        fetch([self, gen, catalogGen, &loaded, &loading, &error, &model, stateSignal](auto items, const QString& err) {
            if (!self || gen != self->m_sessionGeneration || catalogGen != self->m_catalogGeneration) {
                return;
            }
            loading = false;
            if (err.isEmpty()) {
                loaded = true;
                error.clear();
                model.setItems(std::move(items));
                emit self->catalogCacheChanged();
            } else {
                error = err;
            }
            emit (self.data()->*stateSignal)();
        });
    }

    quint64 beginDetailLoad(const QString& kind, const QString& id, const QString& loadingTitle);
    void clearSessionState(bool clearClientCredentials);
    void refreshStarred();
    void loadInitialCatalog();
    void reloadLibraryAlbums();
    void executeSearch();
    bool isSongStarred(const QString& songId) const;
    bool isAlbumStarred(const QString& albumId) const;
    bool isArtistStarred(const QString& artistId) const;
    void propagateSongStar(const QString& songId, bool starred);
    void propagateAlbumStar(const QString& albumId, bool starred);
    void propagateArtistStar(const QString& artistId, bool starred);

    QPointer<SubsonicClient> m_client;
    QPointer<SettingsStore> m_settings;

    quint64 m_sessionGeneration = 0;
    quint64 m_catalogGeneration = 0;
    quint64 m_albumBrowseGeneration = 0;
    quint64 m_detailGeneration = 0;
    quint64 m_searchGeneration = 0;
    quint64 m_homeGeneration = 0;
    quint64 m_randomSongsGeneration = 0;
    quint64 m_starredGeneration = 0;
    struct PendingStarOp {
        quint64 latestSeq = 0;
        int inFlight = 0;
        bool baselineStarred = false;
        bool desiredStarred = false;
        bool anySucceeded = false;
        bool latestFailed = false;
        QString kind;
        QString id;
    };
    void toggleStarItem(const QString& kind, const QString& id, bool currentStarred);
    void applyStarLocally(const QString& kind, const QString& id, bool starred);

    quint64 m_nextStarOpSeq = 1;
    QHash<QString, PendingStarOp> m_pendingStarOps;
    std::function<std::optional<bool>(const QString&)> m_songStarLookup;

    bool m_connected = false;
    bool m_connecting = false;
    QString m_connectError;
    QString m_serverType;
    QString m_serverVersion;
    bool m_openSubsonic = false;

    AlbumListModel m_frequentAlbums;
    AlbumListModel m_newestAlbums;
    AlbumListModel m_randomAlbums;
    TrackListModel m_randomSongs;
    AlbumListModel m_starredAlbums;
    TrackListModel m_starredSongs;
    ArtistListModel m_starredArtists;

    AlbumListModel m_libraryAlbums;
    QString m_albumSortMode = QStringLiteral("alphabeticalByName");
    QString m_activeGenre;
    int m_albumOffset = 0;
    bool m_loadingMoreAlbums = false;
    bool m_hasMoreAlbums = true;
    QString m_albumsError;

    ArtistListModel m_artists;
    TrackListModel m_allSongs;
    int m_songOffset = 0;
    bool m_loadingMoreSongs = false;
    bool m_hasMoreSongs = true;
    QString m_songsError;
    PlaylistListModel m_playlists;
    GenreListModel m_genres;

    bool m_libraryAlbumsLoaded = false;
    bool m_artistsLoaded = false;
    bool m_artistsLoading = false;
    QString m_artistsError;
    bool m_songsLoaded = false;
    bool m_genresLoaded = false;
    bool m_genresLoading = false;
    QString m_genresError;
    bool m_starredLoaded = false;
    bool m_starredLoading = false;
    QString m_starredError;
    bool m_playlistsLoaded = false;
    bool m_playlistsLoading = false;
    QString m_playlistsError;

    QString m_detailKind;
    QString m_detailId;
    QString m_detailTitle;
    QString m_detailSubtitle;
    QString m_detailBio;
    QString m_detailCoverId;
    bool m_detailStarred = false;
    bool m_detailLoading = false;
    QString m_detailError;
    TrackListModel m_detailTracks;
    AlbumListModel m_detailAlbums;

    QString m_searchQuery;
    bool m_searching = false;
    bool m_searchPending = false;
    QString m_searchError;
    QTimer m_searchTimer;
    ArtistListModel m_searchArtists;
    AlbumListModel m_searchAlbums;
    TrackListModel m_searchSongs;
};
