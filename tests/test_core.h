#pragma once

#include <QObject>

class SonaCoreTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void pagedModelReleasesStorage();
    void playlistGetAndArtistInitial();
    void subsonicEncodingSanitizationAndEditorial();
    void subsonicAsyncNoCredsAndMidParseDestroy();
    void completedReplyTeardown();
    void pendingCoverTeardown();
    void lyricsInterludeAndStructuredEdgeCases();
    void lyricsAsyncFallbackAndTrackSwitch();
    void coverCancelContractAndShutdownSafety();
    void settingsStorePrivateStorageAndDebounce();
    void playbackStatePersistenceAndValidation();
    void playerControllerSaveAndRestoreSession();
    void playerControllerAudioSwitchAndErrorResilience();
    void cacheManagementLyricsCoverAndLibrary();
};
