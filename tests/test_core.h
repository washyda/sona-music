#pragma once

#include <QObject>

class SonaCoreTests : public QObject {
    Q_OBJECT

private slots:
    void playlistGetAndArtistInitial();
    void subsonicEncodingSanitizationAndEditorial();
    void subsonicAsyncNoCredsAndMidParseDestroy();
    void lyricsInterludeAndStructuredEdgeCases();
    void coverCancelContractAndShutdownSafety();
    void settingsStorePrivateStorageAndDebounce();
    void playbackStatePersistenceAndValidation();
    void playerControllerSaveAndRestoreSession();
};
