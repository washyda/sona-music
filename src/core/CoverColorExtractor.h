#pragma once

#include "AsyncGate.h"

#include <QColor>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QThreadPool>

#include <atomic>
#include <memory>

class CoverImageProvider;

class CoverColorExtractor : public QObject {
    Q_OBJECT

    Q_PROPERTY(QColor primaryColor READ primaryColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor secondaryColor READ secondaryColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor ambientTint READ ambientTint NOTIFY colorsChanged)

public:
    explicit CoverColorExtractor(CoverImageProvider* coverProvider, QObject* parent = nullptr);
    ~CoverColorExtractor() override;

    QColor primaryColor() const { return m_primaryColor; }
    QColor secondaryColor() const { return m_secondaryColor; }
    QColor ambientTint() const { return m_ambientTint; }

    Q_INVOKABLE void extractForCover(const QString& coverArtId);
    Q_INVOKABLE void refreshCurrentCover();
    Q_INVOKABLE void reset();

signals:
    void colorsChanged();

private:
    struct PaletteResult {
        QColor primary;
        QColor secondary;
        QColor ambient;
    };

    static PaletteResult analyzeImage(const QImage& image);
    void applyPalette(const PaletteResult& result);
    void cancelPendingFetch();

    QPointer<CoverImageProvider> m_coverProvider;
    std::shared_ptr<AliveGate> m_gate;
    QString m_currentCoverId;
    quint64 m_activeRequestId = 0;
    std::atomic<quint64> m_generation{0};

    QColor m_primaryColor = QColor(0x2D, 0x22, 0x4A);
    QColor m_secondaryColor = QColor(0x18, 0x1A, 0x2B);
    QColor m_ambientTint = QColor(0x8B, 0x5C, 0xF6);

    // Must remain last so the color worker finishes before any other member tears down.
    QThreadPool m_colorPool;
};
