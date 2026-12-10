#include "IconImageProvider.h"

#include <QFile>
#include <QRegularExpression>
#include <QPainter>
#include <QSvgRenderer>
#include <QUrl>

#include <algorithm>

namespace {
constexpr int kIconCacheMaxBytes = 8 * 1024 * 1024;

bool isValidHexColor(const QString& s) {
    if (s.size() != 6 && s.size() != 8) {
        return false;
    }
    for (const QChar ch : s) {
        const ushort u = ch.unicode();
        const bool ok = (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool isValidIconName(const QString& name) {
    static const QRegularExpression kSafeName(QStringLiteral(R"(^[a-zA-Z0-9_-]+$)"));
    return kSafeName.match(name).hasMatch();
}
}

IconImageProvider::IconImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading)
    , m_cache(kIconCacheMaxBytes) {}

QImage IconImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString name = id;
    QString hexColor = QStringLiteral("ffffff");
    int pxSize = 36;

    const int qIdx = name.indexOf(QLatin1Char('?'));
    if (qIdx >= 0) {
        const QString query = name.mid(qIdx + 1);
        name = name.left(qIdx);
        for (const QString& pair : query.split(QLatin1Char('&'), Qt::SkipEmptyParts)) {
            if (pair.startsWith(QLatin1String("color="))) {
                const QString raw = pair.mid(6).trimmed();
                if (isValidHexColor(raw)) {
                    hexColor = raw.right(6).toLower();
                }
            } else if (pair.startsWith(QLatin1String("size="))) {
                bool ok = false;
                const int parsed = pair.mid(5).toInt(&ok);
                if (ok) {
                    pxSize = std::clamp(parsed, 16, 256);
                }
            }
        }
    }
    const int reqMax = std::max(requestedSize.width(), requestedSize.height());
    if (reqMax > 0) {
        pxSize = std::clamp(reqMax, 16, 256);
    }

    name = QUrl::fromPercentEncoding(name.toUtf8());
    if (!isValidIconName(name)) {
        return {};
    }
    const QString key = QStringLiteral("%1_%2_%3").arg(name, hexColor).arg(pxSize);

    {
        QMutexLocker locker(&m_mutex);
        if (const QImage* hit = m_cache.object(key)) {
            if (size) {
                *size = hit->size();
            }
            return *hit;
        }
    }

    const QString resPath = QStringLiteral(":/qt/qml/YesPlayMusic/assets/icons/%1.svg").arg(name);
    QFile file(resPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    QByteArray svgBytes = file.readAll();
    const QByteArray targetHex = QByteArrayLiteral("#") + hexColor.toLatin1();
    svgBytes.replace(QByteArrayLiteral("#ffffff"), targetHex);
    svgBytes.replace(QByteArrayLiteral("#FFFFFF"), targetHex);

    QSvgRenderer renderer(svgBytes);
    if (!renderer.isValid()) {
        return {};
    }

    QImage img(pxSize, pxSize, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter);
    painter.end();

    if (size) {
        *size = img.size();
    }

    {
        QMutexLocker locker(&m_mutex);
        const int cost = static_cast<int>(std::clamp<qsizetype>(img.sizeInBytes(), 1, kIconCacheMaxBytes / 2));
        m_cache.insert(key, new QImage(img), cost);
    }
    return img;
}
