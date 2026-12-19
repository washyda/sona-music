#include "CoverColorExtractor.h"
#include "CoverImageProvider.h"

#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <array>
#include <cmath>

CoverColorExtractor::CoverColorExtractor(CoverImageProvider* coverProvider, QObject* parent)
    : QObject(parent)
    , m_coverProvider(coverProvider)
    , m_gate(std::make_shared<AliveGate>()) {
    m_colorPool.setMaxThreadCount(1);
    m_colorPool.setExpiryTimeout(15000);
}

CoverColorExtractor::~CoverColorExtractor() {
    cancelPendingFetch();
    m_generation.fetch_add(1, std::memory_order_acq_rel);
    m_gate->invalidate();
    m_colorPool.clear();
    m_colorPool.waitForDone();
}

void CoverColorExtractor::cancelPendingFetch() {
    if (m_activeRequestId != 0 && m_coverProvider) {
        m_coverProvider->cancelRequest(m_activeRequestId);
    }
    m_activeRequestId = 0;
}

void CoverColorExtractor::reset() {
    cancelPendingFetch();
    m_generation.fetch_add(1, std::memory_order_acq_rel);
    m_currentCoverId.clear();
    applyPalette({
        QColor(0x2D, 0x22, 0x4A),
        QColor(0x18, 0x1A, 0x2B),
        QColor(0x8B, 0x5C, 0xF6),
    });
}

void CoverColorExtractor::refreshCurrentCover() {
    if (m_currentCoverId.isEmpty()) {
        return;
    }
    const QString coverId = m_currentCoverId;
    m_currentCoverId.clear();
    extractForCover(coverId);
}

void CoverColorExtractor::extractForCover(const QString& coverArtId) {
    if (coverArtId.isEmpty()) {
        reset();
        return;
    }
    if (coverArtId == m_currentCoverId) {
        return;
    }
    cancelPendingFetch();
    const quint64 gen = m_generation.fetch_add(1, std::memory_order_acq_rel) + 1;

    if (!m_coverProvider) {
        m_currentCoverId.clear();
        return;
    }
    m_currentCoverId = coverArtId;

    auto gate = m_gate;
    m_activeRequestId = m_coverProvider->fetchCoverAsync(
        coverArtId,
        128,
        this,
        [this, gate, gen](const QImage& image, const QString& err) {
            if (gen != m_generation.load(std::memory_order_acquire)) {
                return;
            }
            m_activeRequestId = 0;
            if (!err.isEmpty() || image.isNull()) {
                m_currentCoverId.clear();
                return;
            }
            (void)QtConcurrent::run(&m_colorPool, [this, gate, gen, image]() {
                if (!gate->isAlive() || gen != m_generation.load(std::memory_order_acquire)) {
                    return;
                }
                const PaletteResult palette = analyzeImage(image);
                if (!gate->isAlive() || gen != m_generation.load(std::memory_order_acquire)) {
                    return;
                }
                gate->postTo(this, [this, gen, palette]() {
                    if (gen == m_generation.load(std::memory_order_acquire)) {
                        applyPalette(palette);
                    }
                });
            });
        });
}

CoverColorExtractor::PaletteResult CoverColorExtractor::analyzeImage(const QImage& source) {
    const QImage scaled = source.scaled(48, 48, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                              .convertToFormat(QImage::Format_RGB32);

    struct Bin {
        double weight = 0.0;
        double r = 0.0;
        double g = 0.0;
        double b = 0.0;
    };
    constexpr int kHueBins = 24;
    std::array<Bin, kHueBins> bins{};
    Bin neutralFallback{};

    for (int y = 0; y < scaled.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(scaled.constScanLine(y));
        for (int x = 0; x < scaled.width(); ++x) {
            const QColor c = QColor::fromRgb(row[x]);
            float h = 0.0f;
            float s = 0.0f;
            float v = 0.0f;
            c.getHsvF(&h, &s, &v);

            neutralFallback.weight += 1.0;
            neutralFallback.r += c.redF();
            neutralFallback.g += c.greenF();
            neutralFallback.b += c.blueF();

            if (v < 0.14f || v > 0.96f || s < 0.14f || h < 0.0f) {
                continue;
            }
            const double w = 0.35 + 1.65 * static_cast<double>(s) * (1.0 - std::abs(v - 0.55));
            const int idx = std::clamp(static_cast<int>(h * kHueBins), 0, kHueBins - 1);
            bins[idx].weight += w;
            bins[idx].r += c.redF() * w;
            bins[idx].g += c.greenF() * w;
            bins[idx].b += c.blueF() * w;
        }
    }

    auto binColor = [](const Bin& bin) -> QColor {
        if (bin.weight <= 0.0) {
            return {};
        }
        return QColor::fromRgbF(
            static_cast<float>(bin.r / bin.weight),
            static_cast<float>(bin.g / bin.weight),
            static_cast<float>(bin.b / bin.weight));
    };

    int bestIdx = -1;
    int secondIdx = -1;
    for (int i = 0; i < kHueBins; ++i) {
        if (bins[i].weight > 0.0 && (bestIdx < 0 || bins[i].weight > bins[bestIdx].weight)) {
            bestIdx = i;
        }
    }
    for (int i = 0; i < kHueBins; ++i) {
        if (bins[i].weight <= 0.0 || i == bestIdx) {
            continue;
        }
        const int dist = std::min(std::abs(i - bestIdx), kHueBins - std::abs(i - bestIdx));
        if (dist >= 3 && (secondIdx < 0 || bins[i].weight > bins[secondIdx].weight)) {
            secondIdx = i;
        }
    }

    QColor rawPrimary = (bestIdx >= 0) ? binColor(bins[bestIdx]) : binColor(neutralFallback);
    if (!rawPrimary.isValid()) {
        rawPrimary = QColor(0x45, 0x35, 0x70);
    }

    float ph = 0.0f;
    float ps = 0.0f;
    float pv = 0.0f;
    rawPrimary.getHsvF(&ph, &ps, &pv);
    const bool achromatic = (bestIdx < 0) || ph < 0.0f || ps < 0.08f;
    if (achromatic) {
        const float vAmb = std::clamp(pv, 0.42f, 0.72f);
        const float vPri = std::clamp(pv * 0.55f, 0.20f, 0.36f);
        return {
            QColor::fromHsvF(0.0f, 0.0f, vPri),
            QColor::fromHsvF(0.0f, 0.0f, 0.16f),
            QColor::fromHsvF(0.0f, 0.0f, vAmb),
        };
    }
    const QColor ambient = QColor::fromHsvF(
        std::max(0.0f, ph),
        std::clamp(ps * 1.05f, 0.35f, 0.85f),
        std::clamp(pv, 0.55f, 0.88f));
    const QColor primary = QColor::fromHsvF(
        std::max(0.0f, ph),
        std::clamp(ps, 0.32f, 0.78f),
        std::clamp(pv * 0.68f, 0.24f, 0.46f));

    QColor secondary;
    if (secondIdx >= 0) {
        float sh = 0.0f;
        float ss = 0.0f;
        float sv = 0.0f;
        binColor(bins[secondIdx]).getHsvF(&sh, &ss, &sv);
        secondary = QColor::fromHsvF(
            std::max(0.0f, sh),
            std::clamp(ss, 0.28f, 0.72f),
            std::clamp(sv * 0.52f, 0.14f, 0.32f));
    } else {
        const float shiftedHue = std::fmod(std::max(0.0f, ph) + 0.11f, 1.0f);
        secondary = QColor::fromHsvF(shiftedHue, std::clamp(ps * 0.85f, 0.22f, 0.65f), 0.18f);
    }

    return {primary, secondary, ambient};
}

void CoverColorExtractor::applyPalette(const PaletteResult& result) {
    if (m_primaryColor == result.primary
        && m_secondaryColor == result.secondary
        && m_ambientTint == result.ambient) {
        return;
    }
    m_primaryColor = result.primary;
    m_secondaryColor = result.secondary;
    m_ambientTint = result.ambient;
    emit colorsChanged();
}
