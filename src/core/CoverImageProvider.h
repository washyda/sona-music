#pragma once

#include "AsyncGate.h"

#include <QCache>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QQuickAsyncImageProvider>
#include <QSet>
#include <QString>
#include <QThreadPool>
#include <QVector>

#include <atomic>
#include <functional>
#include <memory>

class QNetworkReply;
class SubsonicClient;

class CoverImageProvider : public QQuickAsyncImageProvider {
    Q_OBJECT

public:
    using CoverCallback = std::function<void(const QImage&, const QString& error)>;
    using RequestId = quint64;

    explicit CoverImageProvider(SubsonicClient* client, const QString& cacheDirOverride = {});
    ~CoverImageProvider() override;

    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

    // Always invokes callback asynchronously on receiver's thread (if receiver is still alive).
    RequestId fetchCoverAsync(const QString& coverId, int size, QObject* receiver, CoverCallback callback);
    // Fire-and-forget warmup into RAM/disk cache with no callback dispatch.
    RequestId prefetchCover(const QString& coverId, int size);
    void cancelRequest(RequestId requestId);

    void setServerNamespace(const QString& serverUrl);
    QImage cachedMemoryImage(const QString& coverId, int size);
    void trimMemoryCache();
    void clearCache();
    void refreshCacheStatsAsync();
    qint64 cacheBytes() const;
    int cacheFileCount() const;
    qint64 memoryCacheBytes() const;
    QString cacheDir() const { return m_cacheDir; }

    static QString buildCacheKeyForNamespace(const QString& serverNs, const QString& coverId, int bucket);

signals:
    void cacheStatsChanged();

private:
    friend class CoverImageResponse;

    struct Subscriber {
        RequestId id = 0;
        CoverCallback callback;
        quint64 epoch = 0;
    };

    struct PendingJob {
        QString coverId;
        int bucket = 320;
        QString key;
        quint64 epoch = 0;
        QVector<Subscriber> subscribers;
    };

    struct ActiveDownload {
        QPointer<QNetworkReply> reply;
        QVector<Subscriber> subscribers;
        quint64 epoch = 0;
        quint64 token = 0;
        bool decoding = false;
    };

    // Internal callback may fire on caller, worker, or provider thread; only use with thread-safe state.
    RequestId fetchCoverInternal(const QString& coverId, int size, CoverCallback callback);
    QString currentCacheKey(const QString& coverId, int bucket) const;
    QImage cachedMemoryImageByKey(const QString& key);
    void enqueueDownloadBatchOnMainThread(
        const QString& coverId,
        int bucket,
        const QString& key,
        quint64 epoch,
        QVector<Subscriber> subscribers);
    template <typename Fn>
    void runOnOwnerThread(Fn&& fn);
    void attachSubscribers(const QString& key, QVector<Subscriber>& target, QVector<Subscriber>&& incoming);
    void finishSubscribers(const QVector<Subscriber>& subscribers, const QImage& image, const QString& err);
    void resetPendingBeforeEpoch(quint64 minEpoch, const QString& reason);
    void pumpDownloadQueue();
    void cancelOnMainThread(RequestId requestId);
    void scheduleDiskPrune();
    QString diskPathFor(const QString& key) const;
    void storeImage(const QString& key, const QImage& image);
    static void deliverToSubscribers(const QVector<Subscriber>& subscribers, const QImage& image, const QString& err);

    QPointer<SubsonicClient> m_client;
    QNetworkAccessManager m_nam;
    QString m_cacheDir;
    std::shared_ptr<AliveGate> m_gate;

    mutable QMutex m_mutex;
    QString m_serverNamespace;
    QCache<QString, QImage> m_memoryCache;
    QSet<RequestId> m_cancelledIds;
    QHash<QPair<quint64, QString>, QVector<Subscriber>> m_inflightDiskReads;

    std::atomic<RequestId> m_nextRequestId{1};
    std::atomic<quint64> m_cacheEpoch{1};
    std::atomic<qint64> m_cachedBytes{0};
    std::atomic<int> m_cachedFileCount{0};
    std::atomic<qint64> m_bytesWrittenSincePrune{0};
    std::atomic_bool m_pruneScheduled{false};
    std::atomic_bool m_statsScanScheduled{false};

    QHash<QString, PendingJob> m_queuedJobs;
    QVector<QString> m_lifoOrder;
    QHash<QString, ActiveDownload> m_activeDownloads;
    QHash<RequestId, QString> m_requestToKey;
    quint64 m_nextDownloadToken = 1;

    // Must remain last so worker threads finish before any other member is destroyed.
    QThreadPool m_workerPool;
};

class CoverCacheController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString cacheSizeText READ cacheSizeText NOTIFY cacheSizeChanged)
    Q_PROPERTY(int cachedFileCount READ cachedFileCount NOTIFY cacheSizeChanged)
    Q_PROPERTY(QString memoryCacheSizeText READ memoryCacheSizeText NOTIFY cacheSizeChanged)
    Q_PROPERTY(QString cacheSummaryText READ cacheSummaryText NOTIFY cacheSizeChanged)
    Q_PROPERTY(QString cacheDirPath READ cacheDirPath CONSTANT)
    Q_PROPERTY(int cacheGeneration READ cacheGeneration NOTIFY cacheGenerationChanged)

public:
    explicit CoverCacheController(CoverImageProvider* provider, QObject* parent = nullptr);

    QString cacheSizeText() const;
    int cachedFileCount() const;
    QString memoryCacheSizeText() const;
    QString cacheSummaryText() const;
    QString cacheDirPath() const;
    int cacheGeneration() const { return m_cacheGeneration; }
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void clearMemoryCache();
    Q_INVOKABLE void trimMemory();
    Q_INVOKABLE void refresh();

signals:
    void cacheSizeChanged();
    void cacheGenerationChanged();
    void trimMemoryRequested();

private:
    QPointer<CoverImageProvider> m_provider;
    int m_cacheGeneration = 0;
};
