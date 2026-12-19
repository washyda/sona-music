#include "CoverImageProvider.h"
#include "SubsonicClient.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMetaObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QQuickTextureFactory>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <atomic>
#include <memory>
#include <utility>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#endif

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace {

constexpr int kMemoryCacheMaxBytes = 16 * 1024 * 1024;
constexpr qint64 kDiskCacheMaxBytes = 64LL * 1024 * 1024;
constexpr qint64 kMaxCoverResponseBytes = 16LL * 1024 * 1024;
constexpr qint64 kPruneTriggerBytes = 4LL * 1024 * 1024;
constexpr int kDefaultCoverSize = 320;
constexpr int kRequestTimeoutMs = 15000;
constexpr int kMaxConcurrentDownloads = 6;
constexpr int kMaxCancelledTombstones = 2048;

int canonicalBucketSize(int requested) {
    if (requested <= 140) {
        return 128;
    }
    if (requested <= 340) {
        return 320;
    }
    return 512;
}

int normalizeCoverSize(const QString& idPart, const QSize& requestedSize, QString* outCoverId) {
    QString coverId = idPart;
    int size = kDefaultCoverSize;
    const int queryIdx = coverId.indexOf(QLatin1Char('?'));
    if (queryIdx >= 0) {
        const QString query = coverId.mid(queryIdx + 1);
        coverId = coverId.left(queryIdx);
        for (const QString& pair : query.split(QLatin1Char('&'), Qt::SkipEmptyParts)) {
            if (pair.startsWith(QLatin1String("size="))) {
                bool ok = false;
                const int parsed = pair.mid(5).toInt(&ok);
                if (ok && parsed > 0) {
                    size = std::clamp(parsed, 64, 1024);
                }
            }
        }
    }
    coverId = QUrl::fromPercentEncoding(coverId.toUtf8());
    const int reqMax = std::max(requestedSize.width(), requestedSize.height());
    if (reqMax > 0) {
        size = std::max(size, std::clamp(reqMax, 64, 1024));
    }
    *outCoverId = coverId;
    return canonicalBucketSize(size);
}

QString hashNamespace(const QString& serverUrl) {
    const QString trimmed = serverUrl.trimmed();
    if (trimmed.isEmpty()) {
        return QStringLiteral("default");
    }
    const QByteArray digest = QCryptographicHash::hash(trimmed.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QString::fromLatin1(digest.left(16));
}

QImage decodeFromReader(QImageReader* reader, int targetSize) {
    reader->setAutoTransform(true);
    const int maxDim = canonicalBucketSize(targetSize);
    const QSize nativeSize = reader->size();
    if (nativeSize.isValid() && (nativeSize.width() > maxDim || nativeSize.height() > maxDim)) {
        reader->setScaledSize(nativeSize.scaled(maxDim, maxDim, Qt::KeepAspectRatio));
    }
    QImage img = reader->read();
    if (img.isNull()) {
        return {};
    }
    if (img.width() > maxDim || img.height() > maxDim) {
        img = img.scaled(maxDim, maxDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    const QImage::Format desired = img.hasAlphaChannel()
        ? QImage::Format_ARGB32_Premultiplied
        : QImage::Format_RGB32;
    if (img.format() != desired) {
        img = img.convertToFormat(desired);
    }
    return img;
}

QImage decodeAndScaleImage(const QByteArray& bytes, int targetSize) {
    if (bytes.isEmpty() || bytes.size() > kMaxCoverResponseBytes) {
        return {};
    }
    QByteArray copy = bytes;
    QBuffer buffer(&copy);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return {};
    }
    QImageReader reader(&buffer);
    return decodeFromReader(&reader, targetSize);
}

QImage loadAndScaleFile(const QString& path, int targetSize) {
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || info.size() <= 0 || info.size() > kMaxCoverResponseBytes) {
        return {};
    }
    QImageReader reader(path);
    return decodeFromReader(&reader, targetSize);
}

void touchFileMtime(const QString& path) {
#ifdef Q_OS_UNIX
    const QByteArray encoded = QFile::encodeName(path);
    ::utimensat(AT_FDCWD, encoded.constData(), nullptr, AT_SYMLINK_NOFOLLOW);
#else
    Q_UNUSED(path);
#endif
}

bool writeFileAtomically(const QString& path, const QByteArray& bytes) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

void addCachedBytesClamped(std::atomic<qint64>& target, qint64 delta) {
    qint64 cur = target.load(std::memory_order_relaxed);
    while (!target.compare_exchange_weak(
        cur,
        std::max<qint64>(0, cur + delta),
        std::memory_order_release,
        std::memory_order_relaxed)) {
    }
}

QString formatByteSize(qint64 bytes) {
    if (bytes <= 0) {
        return QStringLiteral("0 B");
    }
    if (bytes < 1024) {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
}

void sweepStaleTrashDirs(const QString& cacheDir) {
    const QFileInfo fi(cacheDir);
    QDir parent(fi.absolutePath());
    const QString prefix = fi.fileName() + QStringLiteral(".trash-");
    const QFileInfoList entries = parent.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : entries) {
        if (entry.fileName().startsWith(prefix)) {
            QDir(entry.absoluteFilePath()).removeRecursively();
        }
    }
}

}  // namespace

class CoverImageResponse : public QQuickImageResponse {
public:
    struct SharedState {
        QMutex mutex;
        QImage image;
        QString error;
        bool finished = false;
        CoverImageResponse* response = nullptr;
    };

    static void complete(const std::shared_ptr<SharedState>& state, QImage image, QString err, bool cancelled) {
        QMutexLocker locker(&state->mutex);
        if (state->finished) {
            return;
        }
        state->finished = true;
        if (!cancelled) {
            state->image = std::move(image);
            state->error = std::move(err);
        }
        if (state->response) {
            QMetaObject::invokeMethod(state->response, &QQuickImageResponse::finished, Qt::QueuedConnection);
        }
    }

    CoverImageResponse(CoverImageProvider* provider, const QString& coverId, int size)
        : m_rawProvider(provider)
        , m_providerGate(provider ? provider->m_gate : nullptr)
        , m_state(std::make_shared<SharedState>()) {
        m_state->response = this;
        if (coverId.isEmpty() || !provider) {
            complete(m_state, {}, QStringLiteral("Empty cover ID"), false);
            return;
        }

        auto state = m_state;
        // Qt Quick retains a response until finished(), including when the
        // provider drops its queued work during engine shutdown.
        connect(provider, &QObject::destroyed, this, [state]() {
            complete(state, {}, {}, true);
        });
        const CoverImageProvider::RequestId reqId =
            provider->fetchCoverInternal(coverId, size, [state](const QImage& image, const QString& err) {
                complete(state, image, err, false);
            });
        m_requestId.store(reqId, std::memory_order_release);
        if (m_cancelled.load(std::memory_order_acquire) && reqId != 0) {
            if (m_requestId.exchange(0, std::memory_order_acq_rel) != 0) {
                cancelOnProvider(reqId);
            }
        }
    }

    ~CoverImageResponse() override {
        const CoverImageProvider::RequestId reqId = m_requestId.exchange(0, std::memory_order_acq_rel);
        bool wasFinished = false;
        {
            QMutexLocker locker(&m_state->mutex);
            wasFinished = m_state->finished;
            m_state->response = nullptr;
        }
        if (!wasFinished && reqId != 0) {
            cancelOnProvider(reqId);
        }
    }

    QQuickTextureFactory* textureFactory() const override {
        QMutexLocker locker(&m_state->mutex);
        return m_state->image.isNull() ? nullptr : QQuickTextureFactory::textureFactoryForImage(m_state->image);
    }

    QString errorString() const override {
        QMutexLocker locker(&m_state->mutex);
        return m_state->error;
    }

    void cancel() override {
        m_cancelled.store(true, std::memory_order_release);
        const CoverImageProvider::RequestId reqId = m_requestId.exchange(0, std::memory_order_acq_rel);
        // Qt Quick contract: cancelled responses must still emit finished().
        complete(m_state, {}, {}, true);
        if (reqId != 0) {
            cancelOnProvider(reqId);
        }
    }

private:
    void cancelOnProvider(CoverImageProvider::RequestId reqId) {
        if (!m_providerGate) {
            return;
        }
        auto gate = m_providerGate;
        CoverImageProvider* rawProvider = m_rawProvider;
        gate->postTo(rawProvider, [rawProvider, reqId]() {
            rawProvider->cancelRequest(reqId);
        });
    }

    CoverImageProvider* m_rawProvider = nullptr;
    std::shared_ptr<AliveGate> m_providerGate;
    std::shared_ptr<SharedState> m_state;
    std::atomic_bool m_cancelled{false};
    std::atomic<CoverImageProvider::RequestId> m_requestId{0};
};

CoverImageProvider::CoverImageProvider(SubsonicClient* client, const QString& cacheDirOverride)
    : m_client(client)
    , m_gate(std::make_shared<AliveGate>())
    , m_serverNamespace(client ? hashNamespace(client->serverUrl()) : QStringLiteral("default"))
    , m_memoryCache(kMemoryCacheMaxBytes) {
    m_workerPool.setMaxThreadCount(2);
    m_workerPool.setExpiryTimeout(15000);

    if (!cacheDirOverride.isEmpty()) {
        m_cacheDir = cacheDirOverride;
    } else {
        const QString baseCache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        m_cacheDir = QDir(baseCache).filePath(QStringLiteral("covers"));
    }
    QDir().mkpath(m_cacheDir);

    if (m_client) {
        connect(m_client, &SubsonicClient::credentialsChanged, this, [this]() {
            setServerNamespace(m_client ? m_client->serverUrl() : QString());
        });
    }

    scheduleDiskPrune();
}

CoverImageProvider::~CoverImageProvider() {
    m_gate->invalidate();

    for (auto it = m_activeDownloads.begin(); it != m_activeDownloads.end(); ++it) {
        if (it->reply) {
            it->reply->disconnect(this);
            it->reply->abort();
            it->reply->deleteLater();
        }
    }
    m_activeDownloads.clear();
    m_queuedJobs.clear();
    m_lifoOrder.clear();
    m_requestToKey.clear();

    m_workerPool.clear();
    m_workerPool.waitForDone();

    QMutexLocker locker(&m_mutex);
    m_inflightDiskReads.clear();
    m_cancelledIds.clear();
    m_memoryCache.clear();
}

QQuickImageResponse* CoverImageProvider::requestImageResponse(const QString& id, const QSize& requestedSize) {
    QString coverId;
    const int size = normalizeCoverSize(id, requestedSize, &coverId);
    return new CoverImageResponse(this, coverId, size);
}

QString CoverImageProvider::buildCacheKeyForNamespace(const QString& serverNs, const QString& coverId, int bucket) {
    return QStringLiteral("%1:%2_%3").arg(serverNs, coverId, QString::number(bucket));
}

QString CoverImageProvider::currentCacheKey(const QString& coverId, int bucket) const {
    QMutexLocker locker(&m_mutex);
    return buildCacheKeyForNamespace(m_serverNamespace, coverId, bucket);
}

template <typename Fn>
void CoverImageProvider::runOnOwnerThread(Fn&& fn) {
    if (QThread::currentThread() == thread()) {
        fn();
    } else {
        m_gate->postTo(this, std::forward<Fn>(fn));
    }
}

void CoverImageProvider::attachSubscribers(
    const QString& key,
    QVector<Subscriber>& target,
    QVector<Subscriber>&& incoming) {
    for (auto& sub : incoming) {
        m_requestToKey.insert(sub.id, key);
        target.append(std::move(sub));
    }
}

void CoverImageProvider::finishSubscribers(
    const QVector<Subscriber>& subscribers,
    const QImage& image,
    const QString& err) {
    for (const auto& sub : subscribers) {
        m_requestToKey.remove(sub.id);
    }
    deliverToSubscribers(subscribers, image, err);
}

void CoverImageProvider::setServerNamespace(const QString& serverUrl) {
    const QString nextNs = hashNamespace(serverUrl);
    quint64 nextEpoch = 0;
    {
        QMutexLocker locker(&m_mutex);
        if (m_serverNamespace == nextNs) {
            return;
        }
        m_serverNamespace = nextNs;
        m_memoryCache.clear();
        nextEpoch = m_cacheEpoch.fetch_add(1, std::memory_order_acq_rel) + 1;
    }
    runOnOwnerThread([this, nextEpoch]() {
        resetPendingBeforeEpoch(nextEpoch, QStringLiteral("Server changed"));
        emit cacheStatsChanged();
    });
}

void CoverImageProvider::resetPendingBeforeEpoch(quint64 minEpoch, const QString& reason) {
    QVector<Subscriber> cancelledSubs;
    for (auto it = m_queuedJobs.begin(); it != m_queuedJobs.end();) {
        if (it->epoch < minEpoch) {
            m_lifoOrder.removeOne(it.key());
            for (auto& sub : it->subscribers) {
                m_requestToKey.remove(sub.id);
                cancelledSubs.append(std::move(sub));
            }
            it = m_queuedJobs.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = m_activeDownloads.begin(); it != m_activeDownloads.end();) {
        if (it->epoch < minEpoch) {
            QPointer<QNetworkReply> reply = it->reply;
            for (auto& sub : it->subscribers) {
                m_requestToKey.remove(sub.id);
                cancelledSubs.append(std::move(sub));
            }
            it = m_activeDownloads.erase(it);
            if (reply) {
                reply->disconnect(this);
                reply->abort();
                reply->deleteLater();
            }
        } else {
            ++it;
        }
    }
    deliverToSubscribers(cancelledSubs, {}, reason);
    pumpDownloadQueue();
}

QImage CoverImageProvider::cachedMemoryImageByKey(const QString& key) {
    QMutexLocker locker(&m_mutex);
    if (const QImage* cached = m_memoryCache.object(key)) {
        return *cached;
    }
    return {};
}

QImage CoverImageProvider::cachedMemoryImage(const QString& coverId, int size) {
    const int bucket = canonicalBucketSize(size);
    return cachedMemoryImageByKey(currentCacheKey(coverId, bucket));
}

CoverImageProvider::RequestId CoverImageProvider::fetchCoverAsync(
    const QString& coverId,
    int size,
    QObject* receiver,
    CoverCallback callback) {
    if (!receiver || !callback) {
        return 0;
    }
    QPointer<QObject> guard(receiver);
    auto gate = m_gate;
    // Route delivery through CoverImageProvider's owning (main) thread first when receiver lives there,
    // avoiding unsafe cross-thread dereferencing of receiver's QPointer.
    return fetchCoverInternal(coverId, size, [this, gate, guard, cb = std::move(callback)](const QImage& image, const QString& err) mutable {
        if (QThread::currentThread() == thread()) {
            if (guard) {
                QMetaObject::invokeMethod(
                    guard.data(),
                    [guard, image, err, cb = std::move(cb)]() mutable {
                        if (guard && cb) {
                            cb(image, err);
                        }
                    },
                    Qt::QueuedConnection);
            }
            return;
        }
        gate->postTo(this, [guard, image, err, cb = std::move(cb)]() mutable {
            if (guard && cb) {
                if (QThread::currentThread() == guard->thread()) {
                    cb(image, err);
                } else {
                    QMetaObject::invokeMethod(
                        guard.data(),
                        [guard, image, err, cb = std::move(cb)]() mutable {
                            if (guard && cb) {
                                cb(image, err);
                            }
                        },
                        Qt::QueuedConnection);
                }
            }
        });
    });
}

CoverImageProvider::RequestId CoverImageProvider::prefetchCover(const QString& coverId, int size) {
    return fetchCoverInternal(coverId, size, {});
}

CoverImageProvider::RequestId CoverImageProvider::fetchCoverInternal(
    const QString& coverId,
    int size,
    CoverCallback callback) {
    if (coverId.isEmpty()) {
        if (callback) {
            callback({}, QStringLiteral("Empty cover ID"));
        }
        return 0;
    }

    const int bucket = canonicalBucketSize(size);
    const RequestId reqId = m_nextRequestId.fetch_add(1, std::memory_order_relaxed);
    QString key;
    quint64 epoch = 0;
    QImage memHit;
    bool launchWorker = false;
    {
        // Snapshot namespace key, RAM probe, and cache epoch atomically under m_mutex.
        QMutexLocker locker(&m_mutex);
        epoch = m_cacheEpoch.load(std::memory_order_acquire);
        key = buildCacheKeyForNamespace(m_serverNamespace, coverId, bucket);
        if (const QImage* cached = m_memoryCache.object(key)) {
            memHit = *cached;
        } else {
            Subscriber sub{reqId, std::move(callback), epoch};
            const QPair<quint64, QString> inflightKey{epoch, key};
            auto it = m_inflightDiskReads.find(inflightKey);
            if (it != m_inflightDiskReads.end()) {
                it->append(std::move(sub));
            } else {
                QVector<Subscriber> list;
                list.append(std::move(sub));
                m_inflightDiskReads.insert(inflightKey, std::move(list));
                launchWorker = true;
            }
        }
    }
    if (!memHit.isNull()) {
        if (callback) {
            callback(memHit, {});
        }
        return 0;
    }

    if (!launchWorker) {
        return reqId;
    }

    const QString path = diskPathFor(key);
    const QPair<quint64, QString> inflightKey{epoch, key};
    auto gate = m_gate;
    (void)QtConcurrent::run(&m_workerPool, [gate, this, coverId, bucket, key, inflightKey, path, epoch]() {
        if (!gate->isAlive()) {
            return;
        }

        auto filterUncancelledLocked = [this](QVector<Subscriber>&& subs) {
            QVector<Subscriber> alive;
            alive.reserve(subs.size());
            for (auto& s : subs) {
                if (!m_cancelledIds.remove(s.id)) {
                    alive.append(std::move(s));
                }
            }
            return alive;
        };

        QImage hitFromRam;
        QVector<Subscriber> immediateSubs;
        bool epochStale = false;
        {
            QMutexLocker locker(&m_mutex);
            auto it = m_inflightDiskReads.find(inflightKey);
            if (it == m_inflightDiskReads.end()) {
                return;
            }
            it.value() = filterUncancelledLocked(std::move(it.value()));
            if (it->isEmpty()) {
                m_inflightDiskReads.erase(it);
                return;
            }
            if (epoch != m_cacheEpoch.load(std::memory_order_acquire)) {
                epochStale = true;
                immediateSubs = std::move(it.value());
                m_inflightDiskReads.erase(it);
            } else if (const QImage* cached = m_memoryCache.object(key)) {
                hitFromRam = *cached;
                immediateSubs = std::move(it.value());
                m_inflightDiskReads.erase(it);
            }
        }
        if (epochStale) {
            deliverToSubscribers(immediateSubs, {}, QStringLiteral("Cache invalidated"));
            return;
        }
        if (!hitFromRam.isNull()) {
            deliverToSubscribers(immediateSubs, hitFromRam, {});
            return;
        }

        QImage diskImg;
        if (QFileInfo::exists(path)) {
            diskImg = loadAndScaleFile(path, bucket);
            if (!diskImg.isNull()) {
                touchFileMtime(path);
                if (epoch == m_cacheEpoch.load(std::memory_order_acquire)) {
                    storeImage(key, diskImg);
                }
            }
        }

        QVector<Subscriber> subs;
        bool staleAfterRead = false;
        {
            QMutexLocker locker(&m_mutex);
            staleAfterRead = (epoch != m_cacheEpoch.load(std::memory_order_acquire));
            auto it = m_inflightDiskReads.find(inflightKey);
            if (it != m_inflightDiskReads.end()) {
                subs = filterUncancelledLocked(std::move(it.value()));
                m_inflightDiskReads.erase(it);
            }
        }
        if (subs.isEmpty()) {
            return;
        }
        if (staleAfterRead) {
            deliverToSubscribers(subs, {}, QStringLiteral("Cache invalidated"));
            return;
        }

        if (!diskImg.isNull()) {
            deliverToSubscribers(subs, diskImg, {});
            return;
        }

        gate->postTo(this, [this, coverId, bucket, key, epoch, subs = std::move(subs)]() mutable {
            enqueueDownloadBatchOnMainThread(coverId, bucket, key, epoch, std::move(subs));
        });
    });

    return reqId;
}

void CoverImageProvider::cancelRequest(RequestId requestId) {
    if (requestId == 0) {
        return;
    }
    {
        QMutexLocker locker(&m_mutex);
        m_cancelledIds.insert(requestId);
        if (m_cancelledIds.size() > kMaxCancelledTombstones) {
            const RequestId cur = m_nextRequestId.load(std::memory_order_relaxed);
            const RequestId cutoff = cur > kMaxCancelledTombstones ? (cur - kMaxCancelledTombstones) : 0;
            for (auto it = m_cancelledIds.begin(); it != m_cancelledIds.end();) {
                if (*it < cutoff) {
                    it = m_cancelledIds.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }
    runOnOwnerThread([this, requestId]() {
        cancelOnMainThread(requestId);
    });
}

void CoverImageProvider::enqueueDownloadBatchOnMainThread(
    const QString& coverId,
    int bucket,
    const QString& key,
    quint64 epoch,
    QVector<Subscriber> subscribers) {
    QVector<Subscriber> live;
    live.reserve(subscribers.size());
    {
        QMutexLocker locker(&m_mutex);
        for (auto& s : subscribers) {
            if (!m_cancelledIds.remove(s.id)) {
                live.append(std::move(s));
            }
        }
    }
    if (live.isEmpty()) {
        return;
    }
    if (epoch != m_cacheEpoch.load(std::memory_order_acquire)) {
        deliverToSubscribers(live, {}, QStringLiteral("Cache invalidated"));
        return;
    }

    const QImage memHit = cachedMemoryImageByKey(key);
    if (!memHit.isNull()) {
        deliverToSubscribers(live, memHit, {});
        return;
    }

    if (!m_client || !m_client->hasCredentials()) {
        deliverToSubscribers(live, {}, QStringLiteral("Not connected"));
        return;
    }

    const auto staleActive = m_activeDownloads.constFind(key);
    const auto staleQueued = m_queuedJobs.constFind(key);
    if ((staleActive != m_activeDownloads.cend() && staleActive->epoch < epoch)
        || (staleQueued != m_queuedJobs.cend() && staleQueued->epoch < epoch)) {
        resetPendingBeforeEpoch(epoch, QStringLiteral("Cache invalidated"));
        if (epoch != m_cacheEpoch.load(std::memory_order_acquire)) {
            deliverToSubscribers(live, {}, QStringLiteral("Cache invalidated"));
            return;
        }
    }

    auto activeIt = m_activeDownloads.find(key);
    if (activeIt != m_activeDownloads.end() && activeIt->epoch == epoch) {
        attachSubscribers(key, activeIt->subscribers, std::move(live));
        return;
    }

    auto queuedIt = m_queuedJobs.find(key);
    if (queuedIt != m_queuedJobs.end() && queuedIt->epoch == epoch) {
        attachSubscribers(key, queuedIt->subscribers, std::move(live));
        m_lifoOrder.removeOne(key);
        m_lifoOrder.append(key);
        pumpDownloadQueue();
        return;
    }

    PendingJob job;
    job.coverId = coverId;
    job.bucket = bucket;
    job.key = key;
    job.epoch = epoch;
    attachSubscribers(key, job.subscribers, std::move(live));
    m_queuedJobs.insert(key, std::move(job));
    m_lifoOrder.append(key);

    pumpDownloadQueue();
}

void CoverImageProvider::pumpDownloadQueue() {
    // Keep each slot until decoding finishes. Otherwise fast responses can
    // queue unbounded compressed buffers behind the two image workers.
    while (m_activeDownloads.size() < kMaxConcurrentDownloads && !m_lifoOrder.isEmpty()) {
        const QString key = m_lifoOrder.takeLast();
        auto jobIt = m_queuedJobs.find(key);
        if (jobIt == m_queuedJobs.end()) {
            continue;
        }
        PendingJob job = std::move(jobIt.value());
        m_queuedJobs.erase(jobIt);

        if (job.subscribers.isEmpty()) {
            continue;
        }
        if (job.epoch != m_cacheEpoch.load(std::memory_order_acquire)) {
            finishSubscribers(job.subscribers, {}, QStringLiteral("Cache invalidated"));
            continue;
        }

        if (!m_client || !m_client->hasCredentials()) {
            finishSubscribers(job.subscribers, {}, QStringLiteral("Not connected"));
            continue;
        }

        const QImage memHit = cachedMemoryImageByKey(job.key);
        if (!memHit.isNull()) {
            finishSubscribers(job.subscribers, memHit, {});
            continue;
        }

        const QUrl url = m_client->buildCoverArtUrl(job.coverId, job.bucket);
        QNetworkRequest req(url);
        req.setTransferTimeout(kRequestTimeoutMs);
        QNetworkReply* reply = m_nam.get(req);

        connect(reply, &QNetworkReply::metaDataChanged, reply, [reply]() {
            const QVariant lenVar = reply->header(QNetworkRequest::ContentLengthHeader);
            if (lenVar.isValid() && lenVar.toLongLong() > kMaxCoverResponseBytes) {
                reply->abort();
            }
        });
        connect(reply, &QNetworkReply::readyRead, reply, [reply]() {
            if (reply->bytesAvailable() > kMaxCoverResponseBytes) {
                reply->abort();
            }
        });

        const quint64 downloadToken = m_nextDownloadToken++;
        ActiveDownload active;
        active.reply = reply;
        active.subscribers = std::move(job.subscribers);
        active.epoch = job.epoch;
        active.token = downloadToken;
        active.decoding = false;
        m_activeDownloads.insert(key, std::move(active));

        const int bucket = job.bucket;
        const quint64 epoch = job.epoch;
        auto gate = m_gate;

        connect(reply, &QNetworkReply::finished, this, [gate, this, reply, key, bucket, epoch, downloadToken]() {
            reply->deleteLater();
            if (!gate->isAlive()) {
                return;
            }

            auto it = m_activeDownloads.find(key);
            if (it == m_activeDownloads.end() || it->token != downloadToken || it->reply != reply) {
                pumpDownloadQueue();
                return;
            }

            if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > kMaxCoverResponseBytes) {
                const ActiveDownload done = std::move(it.value());
                m_activeDownloads.erase(it);
                finishSubscribers(done.subscribers, {}, QStringLiteral("Cover fetch failed"));
                pumpDownloadQueue();
                return;
            }

            const QByteArray bytes = reply->readAll();
            it->decoding = true;
            it->reply.clear();

            const QString path = diskPathFor(key);
            (void)QtConcurrent::run(&m_workerPool, [gate, this, bytes, key, path, bucket, epoch, downloadToken]() {
                if (!gate->isAlive()) {
                    return;
                }
                const QImage img = decodeAndScaleImage(bytes, bucket);
                if (!gate->isAlive()) {
                    return;
                }

                if (!img.isNull() && epoch == m_cacheEpoch.load(std::memory_order_acquire)) {
                    storeImage(key, img);
                    const QFileInfo prevInfo(path);
                    const bool existedBefore = prevInfo.exists();
                    const qint64 prevSize = existedBefore ? prevInfo.size() : 0;
                    if (writeFileAtomically(path, bytes)) {
                        const qint64 delta = bytes.size() - prevSize;
                        addCachedBytesClamped(m_cachedBytes, delta);
                        if (!existedBefore) {
                            m_cachedFileCount.fetch_add(1, std::memory_order_release);
                        }
                        gate->postTo(this, [this]() { emit cacheStatsChanged(); });
                        if (m_bytesWrittenSincePrune.fetch_add(bytes.size(), std::memory_order_relaxed) + bytes.size()
                            >= kPruneTriggerBytes) {
                            m_bytesWrittenSincePrune.store(0, std::memory_order_relaxed);
                            scheduleDiskPrune();
                        }
                    }
                }

                gate->postTo(this, [this, key, img, epoch, downloadToken]() {
                    auto it = m_activeDownloads.find(key);
                    if (it == m_activeDownloads.end() || it->token != downloadToken) {
                        return;
                    }
                    const ActiveDownload done = std::move(it.value());
                    m_activeDownloads.erase(it);
                    pumpDownloadQueue();
                    if (epoch != m_cacheEpoch.load(std::memory_order_acquire)) {
                        finishSubscribers(done.subscribers, {}, QStringLiteral("Cache invalidated"));
                        return;
                    }
                    const QString err = img.isNull() ? QStringLiteral("Invalid cover image data") : QString();
                    finishSubscribers(done.subscribers, img, err);
                });
            });
        });
    }
}

void CoverImageProvider::cancelOnMainThread(RequestId requestId) {
    const auto keyIt = m_requestToKey.find(requestId);
    if (keyIt == m_requestToKey.end()) {
        return;
    }
    {
        QMutexLocker locker(&m_mutex);
        m_cancelledIds.remove(requestId);
    }

    const QString key = keyIt.value();
    m_requestToKey.erase(keyIt);

    auto qIt = m_queuedJobs.find(key);
    if (qIt != m_queuedJobs.end()) {
        auto& subs = qIt->subscribers;
        subs.erase(
            std::remove_if(subs.begin(), subs.end(), [requestId](const Subscriber& s) { return s.id == requestId; }),
            subs.end());
        if (subs.isEmpty()) {
            m_queuedJobs.erase(qIt);
            m_lifoOrder.removeOne(key);
        }
        return;
    }

    auto aIt = m_activeDownloads.find(key);
    if (aIt != m_activeDownloads.end()) {
        auto& subs = aIt->subscribers;
        subs.erase(
            std::remove_if(subs.begin(), subs.end(), [requestId](const Subscriber& s) { return s.id == requestId; }),
            subs.end());
        if (subs.isEmpty() && !aIt->decoding) {
            QPointer<QNetworkReply> reply = aIt->reply;
            m_activeDownloads.erase(aIt);
            if (reply) {
                reply->abort();
            }
            pumpDownloadQueue();
        }
    }
}

void CoverImageProvider::scheduleDiskPrune() {
    if (m_pruneScheduled.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    const QString cacheDir = m_cacheDir;
    const quint64 scanEpoch = m_cacheEpoch.load(std::memory_order_acquire);
    auto gate = m_gate;
    (void)QtConcurrent::run(&m_workerPool, [gate, this, cacheDir, scanEpoch]() {
        sweepStaleTrashDirs(cacheDir);
        qint64 survivingBytes = 0;
        int survivingFiles = 0;
        QDir dir(cacheDir);
        if (dir.exists()) {
            const QFileInfoList entries = dir.entryInfoList(
                QStringList{QStringLiteral("*.img")}, QDir::Files, QDir::Time);  // newest first
            qint64 totalBytes = 0;
            for (const QFileInfo& info : entries) {
                if (scanEpoch != m_cacheEpoch.load(std::memory_order_acquire)) {
                    m_pruneScheduled.store(false, std::memory_order_release);
                    return;
                }
                const qint64 sz = info.size();
                totalBytes += sz;
                if (totalBytes > kDiskCacheMaxBytes) {
                    if (!QFile::remove(info.absoluteFilePath()) && QFileInfo::exists(info.absoluteFilePath())) {
                        survivingBytes += sz;
                        ++survivingFiles;
                    }
                } else {
                    survivingBytes += sz;
                    ++survivingFiles;
                }
            }
        }
        if (scanEpoch == m_cacheEpoch.load(std::memory_order_acquire)) {
            m_cachedBytes.store(survivingBytes, std::memory_order_release);
            m_cachedFileCount.store(survivingFiles, std::memory_order_release);
            gate->postTo(this, [this]() { emit cacheStatsChanged(); });
        }
        m_pruneScheduled.store(false, std::memory_order_release);
    });
}

void CoverImageProvider::refreshCacheStatsAsync() {
    if (m_statsScanScheduled.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    const QString cacheDir = m_cacheDir;
    const quint64 scanEpoch = m_cacheEpoch.load(std::memory_order_acquire);
    auto gate = m_gate;
    (void)QtConcurrent::run(&m_workerPool, [gate, this, cacheDir, scanEpoch]() {
        qint64 total = 0;
        int fileCount = 0;
        QDirIterator it(cacheDir, QStringList{QStringLiteral("*.img")}, QDir::Files);
        while (it.hasNext()) {
            if (!gate->isAlive() || scanEpoch != m_cacheEpoch.load(std::memory_order_acquire)) {
                m_statsScanScheduled.store(false, std::memory_order_release);
                return;
            }
            it.next();
            total += it.fileInfo().size();
            ++fileCount;
        }
        if (scanEpoch == m_cacheEpoch.load(std::memory_order_acquire)) {
            m_cachedBytes.store(total, std::memory_order_release);
            m_cachedFileCount.store(fileCount, std::memory_order_release);
            gate->postTo(this, [this]() { emit cacheStatsChanged(); });
        }
        m_statsScanScheduled.store(false, std::memory_order_release);
    });
}

void CoverImageProvider::trimMemoryCache() {
    {
        QMutexLocker locker(&m_mutex);
        m_memoryCache.clear();
    }
#ifdef __GLIBC__
    malloc_trim(0);
#endif
    runOnOwnerThread([this]() { emit cacheStatsChanged(); });
}

QString CoverImageProvider::diskPathFor(const QString& key) const {
    const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(m_cacheDir).filePath(QString::fromLatin1(hash) + QStringLiteral(".img"));
}

void CoverImageProvider::storeImage(const QString& key, const QImage& image) {
    QMutexLocker locker(&m_mutex);
    const int cost = static_cast<int>(std::clamp<qsizetype>(image.sizeInBytes(), 1, kMemoryCacheMaxBytes / 2));
    m_memoryCache.insert(key, new QImage(image), cost);
}

void CoverImageProvider::clearCache() {
    m_bytesWrittenSincePrune.store(0, std::memory_order_relaxed);
    const QString trashDir = QStringLiteral("%1.trash-%2")
        .arg(m_cacheDir)
        .arg(QRandomGenerator::system()->generate64(), 16, 16, QLatin1Char('0'));
    quint64 nextEpoch = 0;
    bool movedToTrash = false;
    {
        // Advance epoch and swap the cache directory atomically so post-clear reads/writes never
        // collide with asynchronous deletion of pre-clear files.
        QMutexLocker locker(&m_mutex);
        nextEpoch = m_cacheEpoch.fetch_add(1, std::memory_order_acq_rel) + 1;
        m_memoryCache.clear();
        if (QDir(m_cacheDir).exists() && QDir().rename(m_cacheDir, trashDir)) {
            movedToTrash = true;
            QDir().mkpath(m_cacheDir);
        }
    }
    m_cachedBytes.store(0, std::memory_order_release);
    m_cachedFileCount.store(0, std::memory_order_release);
    emit cacheStatsChanged();

    runOnOwnerThread([this, nextEpoch]() {
        resetPendingBeforeEpoch(nextEpoch, QStringLiteral("Cache cleared"));
    });

    const QString cacheDir = m_cacheDir;
    auto gate = m_gate;
    (void)QtConcurrent::run(&m_workerPool, [gate, this, movedToTrash, trashDir, cacheDir, nextEpoch]() {
        if (movedToTrash) {
            QDir(trashDir).removeRecursively();
            return;
        }
        qint64 remaining = 0;
        int remainingFiles = 0;
        QDir dir(cacheDir);
        if (dir.exists()) {
            const QFileInfoList entries = dir.entryInfoList(QStringList{QStringLiteral("*.img")}, QDir::Files);
            for (const QFileInfo& info : entries) {
                if (!gate->isAlive() || nextEpoch != m_cacheEpoch.load(std::memory_order_acquire)) {
                    return;
                }
                if (!QFile::remove(info.absoluteFilePath()) && QFileInfo::exists(info.absoluteFilePath())) {
                    remaining += info.size();
                    ++remainingFiles;
                }
            }
        }
        if (nextEpoch == m_cacheEpoch.load(std::memory_order_acquire)) {
            m_cachedBytes.store(remaining, std::memory_order_release);
            m_cachedFileCount.store(remainingFiles, std::memory_order_release);
            gate->postTo(this, [this]() { emit cacheStatsChanged(); });
        }
    });
}

qint64 CoverImageProvider::cacheBytes() const {
    return m_cachedBytes.load(std::memory_order_acquire);
}

int CoverImageProvider::cacheFileCount() const {
    return m_cachedFileCount.load(std::memory_order_acquire);
}

qint64 CoverImageProvider::memoryCacheBytes() const {
    QMutexLocker locker(&m_mutex);
    return static_cast<qint64>(m_memoryCache.totalCost());
}

void CoverImageProvider::deliverToSubscribers(
    const QVector<Subscriber>& subscribers,
    const QImage& image,
    const QString& err) {
    for (const auto& sub : subscribers) {
        if (sub.callback) {
            sub.callback(image, err);
        }
    }
}

CoverCacheController::CoverCacheController(CoverImageProvider* provider, QObject* parent)
    : QObject(parent)
    , m_provider(provider) {
    if (m_provider) {
        connect(m_provider, &CoverImageProvider::cacheStatsChanged, this, &CoverCacheController::cacheSizeChanged);
    }
}

QString CoverCacheController::cacheSizeText() const {
    if (!m_provider) {
        return QStringLiteral("0 B");
    }
    return formatByteSize(m_provider->cacheBytes());
}

int CoverCacheController::cachedFileCount() const {
    return m_provider ? m_provider->cacheFileCount() : 0;
}

QString CoverCacheController::memoryCacheSizeText() const {
    if (!m_provider) {
        return QStringLiteral("0 B");
    }
    return formatByteSize(m_provider->memoryCacheBytes());
}

QString CoverCacheController::cacheSummaryText() const {
    const int files = cachedFileCount();
    const QString diskPart = files > 0
        ? QStringLiteral("磁盘 %1（%2 张）").arg(cacheSizeText()).arg(files)
        : QStringLiteral("磁盘 %1").arg(cacheSizeText());
    return QStringLiteral("%1 · 内存 %2").arg(diskPart, memoryCacheSizeText());
}

QString CoverCacheController::cacheDirPath() const {
    return m_provider ? m_provider->cacheDir() : QString();
}

void CoverCacheController::clearCache() {
    if (m_provider) {
        m_provider->clearCache();
    }
    ++m_cacheGeneration;
    emit cacheGenerationChanged();
}

void CoverCacheController::clearMemoryCache() {
    trimMemory();
}

void CoverCacheController::trimMemory() {
    if (m_provider) {
        m_provider->trimMemoryCache();
    }
    emit trimMemoryRequested();
}

void CoverCacheController::refresh() {
    if (m_provider) {
        m_provider->refreshCacheStatsAsync();
    }
}
