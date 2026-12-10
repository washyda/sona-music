#pragma once

#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>

#include <utility>

// Synchronizes background worker callbacks with QObject destruction on the owning thread.
// Call invalidate() as the first step in the owner's destructor before waiting on its pool.
struct AliveGate {
    QMutex mutex;
    bool alive = true;

    void invalidate() {
        QMutexLocker locker(&mutex);
        alive = false;
    }

    bool isAlive() {
        QMutexLocker locker(&mutex);
        return alive;
    }

    template <typename Obj, typename Fn>
    bool postTo(Obj* target, Fn&& fn) {
        QMutexLocker locker(&mutex);
        if (!alive || !target) {
            return false;
        }
        QMetaObject::invokeMethod(target, std::forward<Fn>(fn), Qt::QueuedConnection);
        return true;
    }
};
