#pragma once

#include "Models.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVector>

#include <functional>

class SubsonicClient;

class LyricsController : public QObject {
    Q_OBJECT

    Q_PROPERTY(LyricsListModel* model READ model CONSTANT)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool synced READ synced NOTIFY stateChanged)
    Q_PROPERTY(bool hasLyrics READ hasLyrics NOTIFY stateChanged)
    Q_PROPERTY(bool hasWordTiming READ hasWordTiming NOTIFY stateChanged)
    Q_PROPERTY(int activeIndex READ activeIndex NOTIFY activeIndexChanged)
    Q_PROPERTY(bool interludeActive READ interludeActive NOTIFY interludeActiveChanged)
    Q_PROPERTY(bool introActive READ introActive NOTIFY interludeActiveChanged)

public:
    explicit LyricsController(SubsonicClient* client, QObject* parent = nullptr);

    LyricsListModel* model() { return &m_model; }
    bool loading() const { return m_loading; }
    bool synced() const { return m_synced; }
    bool hasLyrics() const { return m_model.count() > 0; }
    bool hasWordTiming() const { return m_hasWordTiming; }
    int activeIndex() const { return m_activeIndex; }
    bool interludeActive() const { return m_interludeActive; }
    bool introActive() const { return m_introActive; }

    void loadForTrack(const QString& songId, const QString& artist, const QString& title);
    void prefetchForTrack(const QString& songId, const QString& artist, const QString& title);
    void clear();
    void clearCache();
    void updatePosition(qint64 positionMs);

    static QVector<LyricLineItem> parseStructuredLyrics(const QJsonObject& payload, bool* outSynced);
    static QVector<LyricLineItem> parseLrcText(const QString& lrcText, bool* outSynced);
    static void computeEndTimes(QVector<LyricLineItem>& lines);

signals:
    void stateChanged();
    void activeIndexChanged();
    void interludeActiveChanged();

private:
    struct CachedLyrics {
        QVector<LyricLineItem> lines;
        bool synced = false;
        bool hasWordTiming = false;
    };

    void storeLyricsCache(const QString& songId, const QVector<LyricLineItem>& lines, bool synced, bool hasWordTiming);
    void applyLoadedLyrics(QVector<LyricLineItem> lines, bool synced, bool hasWordTiming);
    void fetchLyricsFromServer(
        const QString& songId,
        const QString& artist,
        const QString& title,
        std::function<bool()> shouldContinueFallback,
        std::function<void(QVector<LyricLineItem>, bool, bool)> onDone);
    void finishPrefetch(const QString& songId, QVector<LyricLineItem> lines, bool synced, bool hasWordTiming);
    static bool detectWordTiming(const QVector<LyricLineItem>& lines);

    QPointer<SubsonicClient> m_client;
    LyricsListModel m_model;
    QString m_currentSongId;
    quint64 m_generation = 0;
    quint64 m_cacheGeneration = 0;

    QHash<QString, CachedLyrics> m_lyricsCache;
    QVector<QString> m_cacheOrder;
    QSet<QString> m_prefetchingIds;

    bool m_loading = false;
    bool m_synced = false;
    bool m_hasWordTiming = false;
    int m_activeIndex = -1;
    bool m_interludeActive = false;
    bool m_introActive = false;
    qint64 m_lastPositionMs = 0;
};
