#include "LibraryController.h"
#include "SettingsStore.h"
#include "SubsonicClient.h"

namespace {
constexpr int kHomeShelfSize = 18;
constexpr int kAlbumPageSize = 60;
constexpr int kSongPageSize = 120;
constexpr int kSearchDebounceMs = 260;
}  // namespace

LibraryController::LibraryController(SubsonicClient* client, SettingsStore* settings, QObject* parent)
    : QObject(parent)
    , m_client(client)
    , m_settings(settings) {
    m_searchTimer.setSingleShot(true);
    m_searchTimer.setInterval(kSearchDebounceMs);
    connect(&m_searchTimer, &QTimer::timeout, this, &LibraryController::executeSearch);
}

void LibraryController::setSongStarLookup(std::function<std::optional<bool>(const QString&)> lookup) {
    m_songStarLookup = std::move(lookup);
}

void LibraryController::clearConnectError() {
    if (m_connectError.isEmpty()) {
        return;
    }
    m_connectError.clear();
    emit connectionChanged();
}

void LibraryController::retryDetail() {
    if (m_detailId.isEmpty()) {
        return;
    }
    if (m_detailKind == QLatin1String("album")) {
        openAlbum(m_detailId);
    } else if (m_detailKind == QLatin1String("artist")) {
        openArtist(m_detailId);
    } else if (m_detailKind == QLatin1String("playlist")) {
        openPlaylist(m_detailId);
    }
}

void LibraryController::tryAutoConnect() {
    if (!m_settings || !m_settings->hasSavedCredentials()) {
        return;
    }
    connectToServer(m_settings->serverUrl(), m_settings->username(), m_settings->password());
}

void LibraryController::connectToServer(const QString& serverUrl, const QString& username, const QString& password) {
    if (m_connecting) {
        return;
    }
    if (!m_client) {
        m_connectError = QStringLiteral("内部网络客户端不可用。");
        emit connectionChanged();
        return;
    }
    bool validUrl = false;
    const QString normalized = SettingsStore::normalizeServerUrl(serverUrl, &validUrl);
    if (!validUrl) {
        m_connectError = QStringLiteral("请输入合法的 http:// 或 https:// 服务器地址。");
        emit connectionChanged();
        return;
    }
    const QString cleanUser = username.trimmed();
    if (cleanUser.isEmpty()) {
        m_connectError = QStringLiteral("请输入用户名。");
        emit connectionChanged();
        return;
    }

    if (m_connected) {
        clearSessionState(false);
    }

    const quint64 gen = ++m_sessionGeneration;
    m_connecting = true;
    m_connectError.clear();
    emit connectionChanged();

    m_client->setCredentials(normalized, cleanUser, password);
    QPointer<LibraryController> self(this);
    m_client->ping([self, gen, normalized, cleanUser, password](const ServerInfoResult& info, const QString& err) {
        if (!self || gen != self->m_sessionGeneration) {
            return;
        }
        self->m_connecting = false;
        if (!err.isEmpty()) {
            self->m_connected = false;
            self->m_connectError = err;
            emit self->connectionChanged();
            return;
        }

        if (self->m_settings) {
            self->m_settings->saveCredentials(normalized, cleanUser, password);
        }
        self->m_connected = true;
        self->m_connectError.clear();
        self->m_serverType = info.serverType.isEmpty() ? QStringLiteral("Navidrome") : info.serverType;
        self->m_serverVersion = info.serverVersion;
        self->m_openSubsonic = info.openSubsonic;
        emit self->serverInfoChanged();
        emit self->connectionChanged();

        self->loadInitialCatalog();
    });
}

void LibraryController::clearSessionState(bool clearClientCredentials) {
    ++m_sessionGeneration;
    ++m_albumBrowseGeneration;
    ++m_detailGeneration;
    ++m_searchGeneration;
    ++m_homeGeneration;
    ++m_randomSongsGeneration;
    ++m_starredGeneration;
    m_pendingStarOps.clear();
    m_searchTimer.stop();

    if (clearClientCredentials && m_client) {
        m_client->clearCredentials();
    }
    m_connected = false;
    m_connecting = false;
    m_connectError.clear();
    m_serverType.clear();
    m_serverVersion.clear();
    m_openSubsonic = false;

    m_frequentAlbums.clear();
    m_newestAlbums.clear();
    m_randomAlbums.clear();
    m_randomSongs.clear();
    m_starredAlbums.clear();
    m_starredSongs.clear();
    m_starredArtists.clear();
    m_libraryAlbums.clear();
    m_artists.clear();
    m_allSongs.clear();
    m_playlists.clear();
    m_genres.clear();
    m_detailTracks.clear();
    m_detailAlbums.clear();
    m_searchArtists.clear();
    m_searchAlbums.clear();
    m_searchSongs.clear();

    m_libraryAlbumsLoaded = false;
    m_artistsLoaded = false;
    m_artistsLoading = false;
    m_artistsError.clear();
    m_songsLoaded = false;
    m_genresLoaded = false;
    m_genresLoading = false;
    m_genresError.clear();
    m_starredLoaded = false;
    m_starredLoading = false;
    m_starredError.clear();
    m_playlistsLoaded = false;
    m_playlistsLoading = false;
    m_playlistsError.clear();
    m_albumOffset = 0;
    m_loadingMoreAlbums = false;
    m_hasMoreAlbums = true;
    m_albumsError.clear();
    m_songOffset = 0;
    m_loadingMoreSongs = false;
    m_hasMoreSongs = true;
    m_songsError.clear();
    m_activeGenre.clear();

    m_detailKind.clear();
    m_detailId.clear();
    m_detailTitle.clear();
    m_detailSubtitle.clear();
    m_detailBio.clear();
    m_detailCoverId.clear();
    m_detailStarred = false;
    m_detailLoading = false;
    m_detailError.clear();

    m_searchQuery.clear();
    m_searching = false;
    m_searchPending = false;
    m_searchError.clear();

    emit serverInfoChanged();
    emit connectionChanged();
    emit albumBrowseChanged();
    emit artistsStateChanged();
    emit songsBrowseChanged();
    emit playlistsStateChanged();
    emit genresStateChanged();
    emit starredStateChanged();
    emit detailChanged();
    emit searchChanged();
}

void LibraryController::disconnect() {
    clearSessionState(true);
}

void LibraryController::loadInitialCatalog() {
    refreshHome();
    ensurePlaylistsLoaded();
    ensureStarredLoaded();
}

void LibraryController::ensureLibraryAlbumsLoaded() {
    if (!m_connected || m_libraryAlbumsLoaded || m_loadingMoreAlbums) {
        return;
    }
    reloadLibraryAlbums();
}

void LibraryController::refreshHome() {
    if (!m_connected || !m_client) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 homeGen = ++m_homeGeneration;
    QPointer<LibraryController> self(this);

    m_client->getAlbumList2(QStringLiteral("frequent"), kHomeShelfSize, 0, {}, [self, sessionGen, homeGen](QVector<AlbumItem> items, const QString& err) {
        if (self && sessionGen == self->m_sessionGeneration && homeGen == self->m_homeGeneration && err.isEmpty()) {
            self->m_frequentAlbums.setItems(std::move(items));
        }
    });
    m_client->getAlbumList2(QStringLiteral("newest"), kHomeShelfSize, 0, {}, [self, sessionGen, homeGen](QVector<AlbumItem> items, const QString& err) {
        if (self && sessionGen == self->m_sessionGeneration && homeGen == self->m_homeGeneration && err.isEmpty()) {
            self->m_newestAlbums.setItems(std::move(items));
        }
    });
    m_client->getAlbumList2(QStringLiteral("random"), kHomeShelfSize, 0, {}, [self, sessionGen, homeGen](QVector<AlbumItem> items, const QString& err) {
        if (self && sessionGen == self->m_sessionGeneration && homeGen == self->m_homeGeneration && err.isEmpty()) {
            self->m_randomAlbums.setItems(std::move(items));
        }
    });
    refreshRandomSongs();
}

void LibraryController::refreshRandomSongs() {
    if (!m_connected || !m_client) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 randGen = ++m_randomSongsGeneration;
    QPointer<LibraryController> self(this);
    m_client->getRandomSongs(20, [self, sessionGen, randGen](QVector<TrackItem> tracks, const QString& err) {
        if (self && sessionGen == self->m_sessionGeneration && randGen == self->m_randomSongsGeneration && err.isEmpty()) {
            self->m_randomSongs.setItems(std::move(tracks));
        }
    });
}

void LibraryController::ensureArtistsLoaded() {
    if (!m_connected || !m_client || m_artistsLoaded || m_artistsLoading) {
        return;
    }
    m_artistsLoading = true;
    m_artistsError.clear();
    emit artistsStateChanged();
    const quint64 gen = m_sessionGeneration;
    QPointer<LibraryController> self(this);
    m_client->getArtists([self, gen](QVector<ArtistItem> items, const QString& err) {
        if (!self || gen != self->m_sessionGeneration) {
            return;
        }
        self->m_artistsLoading = false;
        if (err.isEmpty()) {
            self->m_artistsLoaded = true;
            self->m_artistsError.clear();
            self->m_artists.setItems(std::move(items));
        } else {
            self->m_artistsError = err;
        }
        emit self->artistsStateChanged();
    });
}

void LibraryController::ensureAllSongsLoaded() {
    if (!m_connected || m_songsLoaded || m_loadingMoreSongs) {
        return;
    }
    loadMoreSongs();
}

void LibraryController::loadMoreSongs() {
    if (!m_connected || !m_client || m_loadingMoreSongs || !m_hasMoreSongs) {
        return;
    }
    const quint64 gen = m_sessionGeneration;
    m_loadingMoreSongs = true;
    m_songsError.clear();
    emit songsBrowseChanged();

    QPointer<LibraryController> self(this);
    m_client->search3(
        QString(),
        0,
        0,
        kSongPageSize,
        [self, gen](QVector<ArtistItem>, QVector<AlbumItem>, QVector<TrackItem> tracks, const QString& err) {
            if (!self || gen != self->m_sessionGeneration) {
                return;
            }
            self->m_loadingMoreSongs = false;
            if (err.isEmpty()) {
                self->m_songsLoaded = true;
                self->m_songsError.clear();
                const int received = tracks.size();
                if (self->m_songOffset == 0) {
                    self->m_allSongs.setItems(std::move(tracks));
                } else {
                    self->m_allSongs.appendItems(std::move(tracks));
                }
                self->m_songOffset += received;
                self->m_hasMoreSongs = received >= kSongPageSize;
            } else {
                self->m_songsError = err;
            }
            emit self->songsBrowseChanged();
        },
        m_songOffset);
}

void LibraryController::ensureGenresLoaded() {
    if (!m_connected || !m_client || m_genresLoaded || m_genresLoading) {
        return;
    }
    m_genresLoading = true;
    m_genresError.clear();
    emit genresStateChanged();
    const quint64 gen = m_sessionGeneration;
    QPointer<LibraryController> self(this);
    m_client->getGenres([self, gen](QVector<GenreItem> genres, const QString& err) {
        if (!self || gen != self->m_sessionGeneration) {
            return;
        }
        self->m_genresLoading = false;
        if (err.isEmpty()) {
            self->m_genresLoaded = true;
            self->m_genresError.clear();
            self->m_genres.setItems(std::move(genres));
        } else {
            self->m_genresError = err;
        }
        emit self->genresStateChanged();
    });
}

void LibraryController::ensureStarredLoaded() {
    if (!m_connected || !m_client || m_starredLoaded || m_starredLoading) {
        return;
    }
    refreshStarred();
}

void LibraryController::refreshStarred() {
    if (!m_connected || !m_client) {
        return;
    }
    m_starredLoading = true;
    m_starredError.clear();
    emit starredStateChanged();
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 starredGen = ++m_starredGeneration;
    QPointer<LibraryController> self(this);
    m_client->getStarred2([self, sessionGen, starredGen](QVector<ArtistItem> artists, QVector<AlbumItem> albums, QVector<TrackItem> songs, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || starredGen != self->m_starredGeneration) {
            return;
        }
        self->m_starredLoading = false;
        if (!err.isEmpty()) {
            self->m_starredLoaded = false;
            self->m_starredError = err;
            emit self->starredStateChanged();
            return;
        }
        self->m_starredLoaded = true;
        self->m_starredError.clear();
        self->m_starredArtists.setItems(std::move(artists));
        self->m_starredAlbums.setItems(std::move(albums));
        self->m_starredSongs.setItems(std::move(songs));
        for (const auto& op : std::as_const(self->m_pendingStarOps)) {
            self->applyStarLocally(op.kind, op.id, op.desiredStarred);
        }
        emit self->starredStateChanged();
    });
}

void LibraryController::ensurePlaylistsLoaded() {
    if (!m_connected || !m_client || m_playlistsLoaded || m_playlistsLoading) {
        return;
    }
    m_playlistsLoading = true;
    m_playlistsError.clear();
    emit playlistsStateChanged();
    const quint64 gen = m_sessionGeneration;
    QPointer<LibraryController> self(this);
    m_client->getPlaylists([self, gen](QVector<PlaylistItem> list, const QString& err) {
        if (!self || gen != self->m_sessionGeneration) {
            return;
        }
        self->m_playlistsLoading = false;
        if (err.isEmpty()) {
            self->m_playlistsLoaded = true;
            self->m_playlistsError.clear();
            self->m_playlists.setItems(std::move(list));
        } else {
            self->m_playlistsError = err;
        }
        emit self->playlistsStateChanged();
    });
}

void LibraryController::setAlbumSortMode(const QString& mode) {
    if (m_albumSortMode == mode && m_activeGenre.isEmpty()) {
        return;
    }
    m_albumSortMode = mode;
    if (!m_activeGenre.isEmpty() && mode != QLatin1String("byGenre")) {
        m_activeGenre.clear();
    }
    if (!m_connected) {
        emit albumBrowseChanged();
        return;
    }
    reloadLibraryAlbums();
}

void LibraryController::filterAlbumsByGenre(const QString& genre) {
    m_activeGenre = genre.trimmed();
    if (!m_connected) {
        emit albumBrowseChanged();
        return;
    }
    reloadLibraryAlbums();
}

void LibraryController::reloadLibraryAlbums() {
    if (!m_connected || !m_client) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 browseGen = ++m_albumBrowseGeneration;
    m_libraryAlbumsLoaded = false;
    m_albumOffset = 0;
    m_hasMoreAlbums = true;
    m_loadingMoreAlbums = true;
    m_albumsError.clear();
    m_libraryAlbums.clear();
    emit albumBrowseChanged();

    const QString listType = m_activeGenre.isEmpty() ? m_albumSortMode : QStringLiteral("byGenre");
    QPointer<LibraryController> self(this);
    m_client->getAlbumList2(listType, kAlbumPageSize, 0, m_activeGenre, [self, sessionGen, browseGen](QVector<AlbumItem> items, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || browseGen != self->m_albumBrowseGeneration) {
            return;
        }
        self->m_loadingMoreAlbums = false;
        if (err.isEmpty()) {
            self->m_libraryAlbumsLoaded = true;
            self->m_albumsError.clear();
            self->m_albumOffset = items.size();
            self->m_hasMoreAlbums = items.size() >= kAlbumPageSize;
            self->m_libraryAlbums.setItems(std::move(items));
        } else {
            self->m_albumsError = err;
            self->m_hasMoreAlbums = true;
        }
        emit self->albumBrowseChanged();
    });
}

void LibraryController::loadMoreAlbums() {
    if (!m_connected || !m_client || m_loadingMoreAlbums || !m_hasMoreAlbums) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 browseGen = m_albumBrowseGeneration;
    m_loadingMoreAlbums = true;
    m_albumsError.clear();
    emit albumBrowseChanged();

    const QString listType = m_activeGenre.isEmpty() ? m_albumSortMode : QStringLiteral("byGenre");
    QPointer<LibraryController> self(this);
    m_client->getAlbumList2(listType, kAlbumPageSize, m_albumOffset, m_activeGenre, [self, sessionGen, browseGen](QVector<AlbumItem> items, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || browseGen != self->m_albumBrowseGeneration) {
            return;
        }
        self->m_loadingMoreAlbums = false;
        if (err.isEmpty()) {
            self->m_libraryAlbumsLoaded = true;
            self->m_albumsError.clear();
            self->m_albumOffset += items.size();
            self->m_hasMoreAlbums = items.size() >= kAlbumPageSize;
            self->m_libraryAlbums.appendItems(std::move(items));
        } else {
            self->m_albumsError = err;
        }
        emit self->albumBrowseChanged();
    });
}

void LibraryController::openAlbum(const QString& albumId) {
    if (!m_connected || !m_client || albumId.isEmpty()) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 detailGen = ++m_detailGeneration;

    m_detailKind = QStringLiteral("album");
    m_detailId = albumId;
    m_detailTitle = QStringLiteral("加载专辑…");
    m_detailSubtitle.clear();
    m_detailBio.clear();
    m_detailCoverId.clear();
    m_detailStarred = false;
    m_detailLoading = true;
    m_detailError.clear();
    m_detailTracks.clear();
    m_detailAlbums.clear();
    emit detailChanged();

    QPointer<LibraryController> self(this);
    m_client->getAlbum(albumId, [self, sessionGen, detailGen](AlbumItem album, QVector<TrackItem> tracks, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || detailGen != self->m_detailGeneration) {
            return;
        }
        self->m_detailLoading = false;
        if (err.isEmpty()) {
            self->m_detailError.clear();
            self->m_detailTitle = album.name;
            QStringList meta;
            if (!album.artist.isEmpty()) {
                meta << album.artist;
            }
            if (album.year > 0) {
                meta << QString::number(album.year);
            }
            if (!album.genre.isEmpty()) {
                meta << album.genre;
            }
            meta << QStringLiteral("%1 首 · %2").arg(tracks.size()).arg(MediaFormat::formatDuration(album.durationSec));
            self->m_detailSubtitle = meta.join(QStringLiteral(" · "));
            self->m_detailCoverId = album.coverArtId.isEmpty() ? album.id : album.coverArtId;
            self->m_detailStarred = album.starred;
            self->m_detailTracks.setItems(std::move(tracks));
        } else {
            self->m_detailTitle = QStringLiteral("专辑加载失败");
            self->m_detailError = err;
        }
        emit self->detailChanged();
    });

    m_client->getAlbumInfo2(albumId, [self, sessionGen, detailGen](const AlbumInfoResult& info, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || detailGen != self->m_detailGeneration) {
            return;
        }
        if (err.isEmpty() && !info.notes.isEmpty()) {
            self->m_detailBio = info.notes;
            emit self->detailChanged();
        }
    });
}

void LibraryController::openArtist(const QString& artistId) {
    if (!m_connected || !m_client || artistId.isEmpty()) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 detailGen = ++m_detailGeneration;

    m_detailKind = QStringLiteral("artist");
    m_detailId = artistId;
    m_detailTitle = QStringLiteral("加载艺术家…");
    m_detailSubtitle.clear();
    m_detailBio.clear();
    m_detailCoverId.clear();
    m_detailStarred = false;
    m_detailLoading = true;
    m_detailError.clear();
    m_detailTracks.clear();
    m_detailAlbums.clear();
    emit detailChanged();

    QPointer<LibraryController> self(this);
    m_client->getArtist(artistId, [self, sessionGen, detailGen](ArtistItem artist, QVector<AlbumItem> albums, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || detailGen != self->m_detailGeneration) {
            return;
        }
        self->m_detailLoading = false;
        if (err.isEmpty()) {
            self->m_detailError.clear();
            self->m_detailTitle = artist.name;
            self->m_detailSubtitle = QStringLiteral("%1 张专辑").arg(albums.size());
            self->m_detailCoverId = artist.coverArtId;
            self->m_detailStarred = artist.starred;
            self->m_detailAlbums.setItems(std::move(albums));

            if (!artist.name.isEmpty() && self->m_client) {
                self->m_client->getTopSongs(artist.name, 15, [self, sessionGen, detailGen](QVector<TrackItem> topTracks, const QString& topErr) {
                    if (self && sessionGen == self->m_sessionGeneration && detailGen == self->m_detailGeneration && topErr.isEmpty()) {
                        self->m_detailTracks.setItems(std::move(topTracks));
                    }
                });
            }
        } else {
            self->m_detailTitle = QStringLiteral("艺术家加载失败");
            self->m_detailError = err;
        }
        emit self->detailChanged();
    });

    m_client->getArtistInfo2(artistId, [self, sessionGen, detailGen](const ArtistInfoResult& info, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || detailGen != self->m_detailGeneration) {
            return;
        }
        if (err.isEmpty() && !info.biography.isEmpty()) {
            self->m_detailBio = info.biography;
            emit self->detailChanged();
        }
    });
}

void LibraryController::openPlaylist(const QString& playlistId) {
    if (!m_connected || !m_client || playlistId.isEmpty()) {
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 detailGen = ++m_detailGeneration;

    m_detailKind = QStringLiteral("playlist");
    m_detailId = playlistId;
    m_detailTitle = QStringLiteral("加载歌单…");
    m_detailSubtitle.clear();
    m_detailBio.clear();
    m_detailCoverId.clear();
    m_detailStarred = false;
    m_detailLoading = true;
    m_detailError.clear();
    m_detailTracks.clear();
    m_detailAlbums.clear();
    emit detailChanged();

    QPointer<LibraryController> self(this);
    m_client->getPlaylist(playlistId, [self, sessionGen, detailGen](PlaylistItem pl, QVector<TrackItem> tracks, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || detailGen != self->m_detailGeneration) {
            return;
        }
        self->m_detailLoading = false;
        if (err.isEmpty()) {
            self->m_detailError.clear();
            self->m_detailTitle = pl.name;
            self->m_detailSubtitle = QStringLiteral("%1 首歌曲 · %2").arg(tracks.size()).arg(MediaFormat::formatDuration(pl.durationSec));
            self->m_detailBio = pl.comment;
            self->m_detailCoverId = pl.coverArtId;
            self->m_detailTracks.setItems(std::move(tracks));
        } else {
            self->m_detailTitle = QStringLiteral("歌单加载失败");
            self->m_detailError = err;
        }
        emit self->detailChanged();
    });
}

void LibraryController::setSearchQuery(const QString& query) {
    if (m_searchQuery == query) {
        return;
    }
    m_searchQuery = query;
    m_searchError.clear();
    if (query.trimmed().isEmpty()) {
        m_searchTimer.stop();
        ++m_searchGeneration;
        m_searching = false;
        m_searchPending = false;
        m_searchArtists.clear();
        m_searchAlbums.clear();
        m_searchSongs.clear();
        emit searchChanged();
        return;
    }
    ++m_searchGeneration;
    m_searching = false;
    m_searchPending = true;
    emit searchChanged();
    m_searchTimer.start();
}

void LibraryController::executeSearch() {
    const QString query = m_searchQuery.trimmed();
    m_searchPending = false;
    if (!m_connected || !m_client || query.isEmpty()) {
        emit searchChanged();
        return;
    }
    const quint64 sessionGen = m_sessionGeneration;
    const quint64 searchGen = ++m_searchGeneration;
    m_searching = true;
    m_searchError.clear();
    m_searchArtists.clear();
    m_searchAlbums.clear();
    m_searchSongs.clear();
    emit searchChanged();

    QPointer<LibraryController> self(this);
    m_client->search3(query, 12, 18, 40, [self, sessionGen, searchGen](QVector<ArtistItem> artists, QVector<AlbumItem> albums, QVector<TrackItem> songs, const QString& err) {
        if (!self || sessionGen != self->m_sessionGeneration || searchGen != self->m_searchGeneration) {
            return;
        }
        self->m_searching = false;
        if (err.isEmpty()) {
            self->m_searchError.clear();
            self->m_searchArtists.setItems(std::move(artists));
            self->m_searchAlbums.setItems(std::move(albums));
            self->m_searchSongs.setItems(std::move(songs));
        } else {
            self->m_searchError = err;
        }
        emit self->searchChanged();
    });
}

bool LibraryController::isSongStarred(const QString& songId) const {
    for (const auto& model : {&m_starredSongs, &m_allSongs, &m_randomSongs, &m_detailTracks, &m_searchSongs}) {
        for (const auto& item : model->items()) {
            if (item.id == songId) {
                return item.starred;
            }
        }
    }
    if (m_songStarLookup) {
        if (const auto ext = m_songStarLookup(songId); ext.has_value()) {
            return *ext;
        }
    }
    return false;
}

bool LibraryController::isAlbumStarred(const QString& albumId) const {
    if (m_detailKind == QLatin1String("album") && m_detailId == albumId && !m_detailLoading && m_detailError.isEmpty()) {
        return m_detailStarred;
    }
    for (const auto& model : {&m_starredAlbums, &m_libraryAlbums, &m_frequentAlbums, &m_newestAlbums, &m_randomAlbums, &m_detailAlbums, &m_searchAlbums}) {
        for (const auto& item : model->items()) {
            if (item.id == albumId) {
                return item.starred;
            }
        }
    }
    return false;
}

bool LibraryController::isArtistStarred(const QString& artistId) const {
    if (m_detailKind == QLatin1String("artist") && m_detailId == artistId && !m_detailLoading && m_detailError.isEmpty()) {
        return m_detailStarred;
    }
    for (const auto& model : {&m_starredArtists, &m_artists, &m_searchArtists}) {
        for (const auto& item : model->items()) {
            if (item.id == artistId) {
                return item.starred;
            }
        }
    }
    return false;
}

void LibraryController::propagateSongStar(const QString& songId, bool starred) {
    m_allSongs.setStarred(songId, starred);
    m_randomSongs.setStarred(songId, starred);
    m_detailTracks.setStarred(songId, starred);
    m_searchSongs.setStarred(songId, starred);
    m_starredSongs.setStarred(songId, starred);
    emit songStarredUpdated(songId, starred);
}

void LibraryController::propagateAlbumStar(const QString& albumId, bool starred) {
    m_libraryAlbums.setStarred(albumId, starred);
    m_frequentAlbums.setStarred(albumId, starred);
    m_newestAlbums.setStarred(albumId, starred);
    m_randomAlbums.setStarred(albumId, starred);
    m_detailAlbums.setStarred(albumId, starred);
    m_searchAlbums.setStarred(albumId, starred);
    m_starredAlbums.setStarred(albumId, starred);
    if (m_detailKind == QLatin1String("album") && m_detailId == albumId && m_detailStarred != starred) {
        m_detailStarred = starred;
        emit detailChanged();
    }
}

void LibraryController::propagateArtistStar(const QString& artistId, bool starred) {
    m_artists.setStarred(artistId, starred);
    m_searchArtists.setStarred(artistId, starred);
    m_starredArtists.setStarred(artistId, starred);
    if (m_detailKind == QLatin1String("artist") && m_detailId == artistId && m_detailStarred != starred) {
        m_detailStarred = starred;
        emit detailChanged();
    }
}

void LibraryController::applyStarLocally(const QString& kind, const QString& id, bool starred) {
    if (kind == QLatin1String("song")) {
        propagateSongStar(id, starred);
    } else if (kind == QLatin1String("album")) {
        propagateAlbumStar(id, starred);
    } else if (kind == QLatin1String("artist")) {
        propagateArtistStar(id, starred);
    }
}

void LibraryController::toggleStarItem(const QString& kind, const QString& id, bool currentStarred) {
    if (!m_connected || !m_client || id.isEmpty()) {
        return;
    }
    const QString opKey = kind + QLatin1Char(':') + id;
    const bool next = !currentStarred;
    const quint64 opSeq = m_nextStarOpSeq++;
    auto it = m_pendingStarOps.find(opKey);
    if (it == m_pendingStarOps.end()) {
        PendingStarOp op;
        op.latestSeq = opSeq;
        op.inFlight = 1;
        op.baselineStarred = currentStarred;
        op.desiredStarred = next;
        op.kind = kind;
        op.id = id;
        m_pendingStarOps.insert(opKey, std::move(op));
    } else {
        it->latestSeq = opSeq;
        it->inFlight += 1;
        it->desiredStarred = next;
        it->latestFailed = false;
    }
    applyStarLocally(kind, id, next);
    const quint64 gen = m_sessionGeneration;
    QPointer<LibraryController> self(this);
    m_client->setStarred(kind, id, next, [self, gen, opKey, opSeq](const QString& err) {
        if (!self || gen != self->m_sessionGeneration) {
            return;
        }
        auto it = self->m_pendingStarOps.find(opKey);
        if (it == self->m_pendingStarOps.end()) {
            return;
        }
        it->inFlight -= 1;
        if (err.isEmpty()) {
            it->anySucceeded = true;
        } else if (opSeq == it->latestSeq) {
            it->latestFailed = true;
        }
        if (it->inFlight > 0) {
            return;
        }
        const PendingStarOp finished = std::move(it.value());
        self->m_pendingStarOps.erase(it);
        if (finished.anySucceeded) {
            self->m_starredLoaded = false;
            self->refreshStarred();
        } else if (finished.latestFailed) {
            self->applyStarLocally(finished.kind, finished.id, finished.baselineStarred);
        }
    });
}

void LibraryController::toggleStarSong(const QString& songId) {
    toggleStarItem(QStringLiteral("song"), songId, isSongStarred(songId));
}

void LibraryController::toggleStarAlbum(const QString& albumId) {
    toggleStarItem(QStringLiteral("album"), albumId, isAlbumStarred(albumId));
}

void LibraryController::toggleStarArtist(const QString& artistId) {
    toggleStarItem(QStringLiteral("artist"), artistId, isArtistStarred(artistId));
}
