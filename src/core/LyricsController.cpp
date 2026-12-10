#include "LyricsController.h"
#include "SubsonicClient.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QStringView>

#include <algorithm>
#include <cmath>

namespace {
constexpr int kMaxLyricsCacheEntries = 8;

bool isInvisibleOrSpace(QChar ch) {
    const auto cat = ch.category();
    return ch.isSpace() || cat == QChar::Other_Format || cat == QChar::Other_Control;
}

QString normalizeLineBreaks(QString text) {
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.replace(QLatin1Char('\v'), QLatin1Char('\n'));
    text.replace(QLatin1Char('\f'), QLatin1Char('\n'));
    text.replace(QChar(0x2028), QLatin1Char('\n'));
    text.replace(QChar(0x2029), QLatin1Char('\n'));
    return text;
}

QString sanitizeLyricText(const QString& raw) {
    const QString normalized = normalizeLineBreaks(raw);
    const QStringList parts = normalized.split(QLatin1Char('\n'));
    QStringList kept;
    kept.reserve(parts.size());

    for (const QString& part : parts) {
        QString cleaned;
        cleaned.reserve(part.size());
        for (const QChar ch : part) {
            if (ch.category() != QChar::Other_Control) {
                cleaned.append(ch);
            }
        }
        int left = 0;
        while (left < cleaned.size() && isInvisibleOrSpace(cleaned.at(left))) {
            ++left;
        }
        int right = cleaned.size();
        while (right > left && isInvisibleOrSpace(cleaned.at(right - 1))) {
            --right;
        }
        if (right > left) {
            kept.append(cleaned.mid(left, right - left));
        }
    }
    return kept.join(QLatin1Char('\n'));
}

QString sanitizeWordCueText(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw) {
        const ushort code = ch.unicode();
        if (code == '\r' || code == '\n' || code == '\v' || code == '\f' || code == 0x2028 || code == 0x2029) {
            if (out.isEmpty() || out.back() != QLatin1Char(' ')) {
                out.append(QLatin1Char(' '));
            }
            continue;
        }
        const auto cat = ch.category();
        if (cat == QChar::Other_Control) {
            continue;
        }
        if (cat == QChar::Other_Format && code != 0x200D) {
            continue;
        }
        out.append(ch);
    }
    return out;
}

void appendTranslationLine(QString& target, const QString& primaryText, const QString& candidate) {
    if (candidate.isEmpty() || candidate == primaryText) {
        return;
    }
    if (target.isEmpty()) {
        target = candidate;
        return;
    }
    const auto existing = QStringView{target}.split(QLatin1Char('\n'));
    for (const QStringView part : existing) {
        if (part == candidate) {
            return;
        }
    }
    target += QLatin1Char('\n') + candidate;
}

bool isBlankWordText(const QString& s) {
    for (const QChar ch : s) {
        if (!isInvisibleOrSpace(ch)) {
            return false;
        }
    }
    return true;
}

qint64 parseTagTimestampMs(const QRegularExpressionMatch& match) {
    const qint64 mins = match.captured(1).toLongLong();
    const qint64 secs = match.captured(2).toLongLong();
    qint64 ms = 0;
    const QString frac = match.captured(3);
    if (frac.length() == 1) {
        ms = frac.toLongLong() * 100;
    } else if (frac.length() == 2) {
        ms = frac.toLongLong() * 10;
    } else if (frac.length() == 3) {
        ms = frac.toLongLong();
    }
    return (mins * 60 + secs) * 1000 + ms;
}

QString parseInlineWordCues(
    const QString& raw,
    qint64 lineStartMs,
    QVector<LyricWordItem>* outWords) {
    static const QRegularExpression kInlineWordTag(
        QStringLiteral(R"(<(\d{1,3}):(\d{2})(?:[.:](\d{1,3}))?>)"));
    if (outWords) {
        outWords->clear();
    }

    auto it = kInlineWordTag.globalMatch(raw);
    if (!it.hasNext()) {
        return sanitizeLyricText(raw);
    }

    QString cleaned;
    cleaned.reserve(raw.size());

    auto first = it.next();
    if (first.capturedStart() > 0) {
        const QString leading = sanitizeWordCueText(raw.left(first.capturedStart()));
        if (!isBlankWordText(leading)) {
            cleaned += leading;
            if (outWords) {
                const qint64 firstTagMs = parseTagTimestampMs(first);
                const qint64 startMs = lineStartMs >= 0 ? lineStartMs : firstTagMs;
                outWords->append(LyricWordItem{startMs, firstTagMs, leading});
            }
        }
    }

    auto cur = first;
    while (true) {
        const qint64 tagMs = parseTagTimestampMs(cur);
        const bool hasNext = it.hasNext();
        QRegularExpressionMatch nextMatch;
        int endPos = raw.size();
        if (hasNext) {
            nextMatch = it.next();
            endPos = nextMatch.capturedStart();
        }
        const QString slice = sanitizeWordCueText(raw.mid(cur.capturedEnd(), endPos - cur.capturedEnd()));
        if (slice.isEmpty()) {
            if (outWords && !outWords->isEmpty() && outWords->last().endMs < 0) {
                outWords->last().endMs = tagMs;
            }
        } else {
            cleaned += slice;
            if (outWords) {
                if (!isBlankWordText(slice)) {
                    outWords->append(LyricWordItem{tagMs, -1, slice});
                } else if (!outWords->isEmpty()) {
                    outWords->last().text += slice;
                    if (outWords->last().endMs < 0) {
                        outWords->last().endMs = tagMs;
                    }
                }
            }
        }
        if (!hasNext) {
            break;
        }
        cur = nextMatch;
    }

    if (outWords && !outWords->isEmpty()) {
        while (!outWords->isEmpty() && isBlankWordText(outWords->first().text)) {
            outWords->removeFirst();
        }
        if (!outWords->isEmpty()) {
            QString& firstText = outWords->first().text;
            while (!firstText.isEmpty() && isInvisibleOrSpace(firstText.front())) {
                firstText.remove(0, 1);
            }
            QString& lastText = outWords->last().text;
            while (!lastText.isEmpty() && isInvisibleOrSpace(lastText.back())) {
                lastText.chop(1);
            }
        }
        if (outWords->size() < 2) {
            outWords->clear();
        }
    }

    return sanitizeLyricText(cleaned);
}
}  // namespace

LyricsController::LyricsController(SubsonicClient* client, QObject* parent)
    : QObject(parent)
    , m_client(client) {}

bool LyricsController::detectWordTiming(const QVector<LyricLineItem>& lines) {
    return std::any_of(lines.cbegin(), lines.cend(), [](const LyricLineItem& item) {
        return item.hasWordTiming && item.words.size() >= 2;
    });
}

void LyricsController::clear() {
    ++m_generation;
    m_currentSongId.clear();
    m_model.clear();
    m_loading = false;
    m_synced = false;
    m_hasWordTiming = false;
    m_lastPositionMs = 0;
    if (m_activeIndex != -1) {
        m_activeIndex = -1;
        emit activeIndexChanged();
    }
    if (m_interludeActive || m_introActive) {
        m_interludeActive = false;
        m_introActive = false;
        emit interludeActiveChanged();
    }
    emit stateChanged();
}

void LyricsController::clearCache() {
    ++m_cacheGeneration;
    m_lyricsCache.clear();
    m_cacheOrder.clear();
    m_prefetchingIds.clear();
}

void LyricsController::storeLyricsCache(
    const QString& songId,
    const QVector<LyricLineItem>& lines,
    bool synced,
    bool hasWordTiming) {
    if (songId.isEmpty() || lines.isEmpty()) {
        return;
    }
    m_cacheOrder.removeOne(songId);
    while (m_cacheOrder.size() >= kMaxLyricsCacheEntries) {
        const QString oldest = m_cacheOrder.takeFirst();
        m_lyricsCache.remove(oldest);
    }
    m_cacheOrder.append(songId);
    m_lyricsCache.insert(songId, CachedLyrics{lines, synced, hasWordTiming});
}

void LyricsController::loadForTrack(const QString& songId, const QString& artist, const QString& title) {
    if (songId.isEmpty()) {
        clear();
        return;
    }
    if (songId == m_currentSongId && (m_model.count() > 0 || m_loading)) {
        return;
    }

    auto cacheIt = m_lyricsCache.find(songId);
    if (cacheIt != m_lyricsCache.end()) {
        ++m_generation;
        m_currentSongId = songId;
        m_loading = false;
        m_synced = cacheIt->synced;
        m_hasWordTiming = cacheIt->hasWordTiming;
        m_lastPositionMs = 0;
        m_activeIndex = -1;
        m_interludeActive = false;
        m_introActive = false;
        m_model.setItems(cacheIt->lines);
        m_cacheOrder.removeOne(songId);
        m_cacheOrder.append(songId);
        emit activeIndexChanged();
        emit interludeActiveChanged();
        updatePosition(m_lastPositionMs);
        emit stateChanged();
        return;
    }

    m_currentSongId = songId;
    const quint64 gen = ++m_generation;
    const quint64 cacheGen = m_cacheGeneration;
    m_model.clear();
    m_loading = true;
    m_synced = false;
    m_hasWordTiming = false;
    m_lastPositionMs = 0;
    m_activeIndex = -1;
    m_interludeActive = false;
    m_introActive = false;
    emit activeIndexChanged();
    emit interludeActiveChanged();
    emit stateChanged();

    if (!m_client || !m_client->hasCredentials()) {
        m_loading = false;
        emit stateChanged();
        return;
    }

    if (m_prefetchingIds.contains(songId)) {
        // Reuse the in-flight prefetch; finishPrefetch() will attach it if songId stays current.
        return;
    }

    QPointer<LyricsController> self(this);
    m_client->getLyricsBySongId(songId, [self, gen, cacheGen, songId, artist, title](const QJsonObject& payload, const QString& err) {
        if (!self) {
            return;
        }
        bool synced = false;
        QVector<LyricLineItem> parsed = err.isEmpty() ? parseStructuredLyrics(payload, &synced) : QVector<LyricLineItem>{};
        const bool wordTimed = detectWordTiming(parsed);
        if (cacheGen == self->m_cacheGeneration && !parsed.isEmpty()) {
            self->storeLyricsCache(songId, parsed, synced, wordTimed);
        }
        if (gen != self->m_generation) {
            return;
        }
        if (!parsed.isEmpty()) {
            self->m_loading = false;
            self->m_synced = synced;
            self->m_hasWordTiming = wordTimed;
            self->m_model.setItems(std::move(parsed));
            self->updatePosition(self->m_lastPositionMs);
            emit self->stateChanged();
            return;
        }
        if (!self->m_client) {
            self->m_loading = false;
            emit self->stateChanged();
            return;
        }

        self->m_client->getLyricsFallback(artist, title, [self, gen, cacheGen, songId](const QString& plain, const QString& fallbackErr) {
            if (!self) {
                return;
            }
            QVector<LyricLineItem> lines;
            bool fallbackSynced = false;
            bool wordTimedFallback = false;
            if (fallbackErr.isEmpty() && !plain.trimmed().isEmpty()) {
                lines = parseLrcText(plain, &fallbackSynced);
                wordTimedFallback = detectWordTiming(lines);
                if (cacheGen == self->m_cacheGeneration && !lines.isEmpty()) {
                    self->storeLyricsCache(songId, lines, fallbackSynced, wordTimedFallback);
                }
            }
            if (gen != self->m_generation) {
                return;
            }
            self->m_loading = false;
            if (!lines.isEmpty()) {
                self->m_synced = fallbackSynced;
                self->m_hasWordTiming = wordTimedFallback;
                self->m_model.setItems(std::move(lines));
                self->updatePosition(self->m_lastPositionMs);
            }
            emit self->stateChanged();
        });
    });
}

void LyricsController::finishPrefetch(const QString& songId, QVector<LyricLineItem> lines, bool synced, bool hasWordTiming) {
    m_prefetchingIds.remove(songId);
    if (!lines.isEmpty()) {
        storeLyricsCache(songId, lines, synced, hasWordTiming);
    }
    if (songId == m_currentSongId && m_loading) {
        m_loading = false;
        if (!lines.isEmpty()) {
            m_synced = synced;
            m_hasWordTiming = hasWordTiming;
            m_model.setItems(std::move(lines));
            updatePosition(m_lastPositionMs);
        }
        emit stateChanged();
    }
}

void LyricsController::prefetchForTrack(const QString& songId, const QString& artist, const QString& title) {
    if (songId.isEmpty() || songId == m_currentSongId || m_lyricsCache.contains(songId)
        || m_prefetchingIds.contains(songId) || !m_client || !m_client->hasCredentials()) {
        return;
    }
    m_prefetchingIds.insert(songId);
    const quint64 cacheGen = m_cacheGeneration;
    QPointer<LyricsController> self(this);

    m_client->getLyricsBySongId(songId, [self, cacheGen, songId, artist, title](const QJsonObject& payload, const QString& err) {
        if (!self || cacheGen != self->m_cacheGeneration) {
            return;
        }
        bool synced = false;
        QVector<LyricLineItem> parsed = err.isEmpty() ? parseStructuredLyrics(payload, &synced) : QVector<LyricLineItem>{};
        if (!parsed.isEmpty()) {
            const bool wordTimed = detectWordTiming(parsed);
            self->finishPrefetch(songId, std::move(parsed), synced, wordTimed);
            return;
        }
        if (!self->m_client) {
            self->finishPrefetch(songId, {}, false, false);
            return;
        }
        self->m_client->getLyricsFallback(artist, title, [self, cacheGen, songId](const QString& plain, const QString& fallbackErr) {
            if (!self || cacheGen != self->m_cacheGeneration) {
                return;
            }
            QVector<LyricLineItem> lines;
            bool fallbackSynced = false;
            bool wordTimed = false;
            if (fallbackErr.isEmpty() && !plain.trimmed().isEmpty()) {
                lines = parseLrcText(plain, &fallbackSynced);
                wordTimed = detectWordTiming(lines);
            }
            self->finishPrefetch(songId, std::move(lines), fallbackSynced, wordTimed);
        });
    });
}

void LyricsController::updatePosition(qint64 positionMs) {
    m_lastPositionMs = positionMs;
    if (!m_synced || m_model.count() == 0) {
        return;
    }

    const auto& items = m_model.items();
    int found = -2;
    if (m_activeIndex < 0 && positionMs < items.first().startMs) {
        found = -1;
    } else if (m_activeIndex >= 0 && m_activeIndex < items.size() && items.at(m_activeIndex).startMs <= positionMs) {
        if (m_activeIndex + 1 == items.size() || positionMs < items.at(m_activeIndex + 1).startMs) {
            found = m_activeIndex;
        } else if (m_activeIndex + 2 == items.size() || positionMs < items.at(m_activeIndex + 2).startMs) {
            found = m_activeIndex + 1;
        }
    }
    if (found == -2) {
        found = -1;
        auto it = std::upper_bound(
            items.begin(),
            items.end(),
            positionMs,
            [](qint64 pos, const LyricLineItem& item) { return pos < item.startMs; });
        if (it != items.begin()) {
            found = static_cast<int>(std::distance(items.begin(), it)) - 1;
        }
    }

    if (found != m_activeIndex) {
        m_activeIndex = found;
        emit activeIndexChanged();
    }

    constexpr qint64 kMinIntroMs = 5000;
    constexpr qint64 kIntroHideLeadMs = 550;
    constexpr qint64 kMinKnownEndSilenceMs = 6000;
    constexpr qint64 kKnownEndShowDelayMs = 600;
    constexpr qint64 kMinLineGapMs = 10000;
    constexpr qint64 kLineGapShowDelayMs = 4200;
    constexpr qint64 kInterludeHideLeadMs = 800;

    const bool intro = (found < 0 && !items.isEmpty() && items.first().startMs >= kMinIntroMs
                        && positionMs < items.first().startMs - kIntroHideLeadMs);
    bool interlude = false;
    if (found >= 0 && found + 1 < items.size()) {
        const auto& current = items.at(found);
        const auto& next = items.at(found + 1);
        const bool hasExplicitLineEnd = current.hasExplicitEnd && current.endMs >= current.startMs;
        const bool hasWordEnd = !hasExplicitLineEnd && current.hasWordTiming
            && !current.words.isEmpty() && current.words.last().endMs >= current.startMs;
        if (hasExplicitLineEnd || hasWordEnd) {
            const qint64 lineEndMs = hasExplicitLineEnd ? current.endMs : current.words.last().endMs;
            const qint64 silenceMs = next.startMs - lineEndMs;
            if (silenceMs >= kMinKnownEndSilenceMs
                && positionMs >= lineEndMs + kKnownEndShowDelayMs
                && positionMs < next.startMs - kInterludeHideLeadMs) {
                interlude = true;
            }
        } else {
            const qint64 gap = next.startMs - current.startMs;
            if (gap >= kMinLineGapMs
                && positionMs >= current.startMs + kLineGapShowDelayMs
                && positionMs < next.startMs - kInterludeHideLeadMs) {
                interlude = true;
            }
        }
    }
    if (interlude != m_interludeActive || intro != m_introActive) {
        m_interludeActive = interlude;
        m_introActive = intro;
        emit interludeActiveChanged();
    }
}

QVector<LyricLineItem> LyricsController::parseStructuredLyrics(const QJsonObject& payload, bool* outSynced) {
    if (outSynced) {
        *outSynced = false;
    }
    const QJsonArray sets = payload.value(QStringLiteral("lyricsList")).toObject().value(QStringLiteral("structuredLyrics")).toArray();
    if (sets.isEmpty()) {
        return {};
    }

    auto parseSingleSet = [](const QJsonObject& setObj, bool* setIsSynced) -> QVector<LyricLineItem> {
        const bool declaredSynced = setObj.value(QStringLiteral("synced")).toBool(false);
        const qint64 offsetMs = setObj.value(QStringLiteral("offset")).toInteger(0);

        auto readTimestampMs = [offsetMs](const QJsonObject& obj, const QString& key) -> qint64 {
            const QJsonValue val = obj.value(key);
            if (!val.isDouble()) {
                return -1;
            }
            const double rawDouble = val.toDouble(-1.0);
            if (!std::isfinite(rawDouble) || rawDouble < 0.0) {
                return -1;
            }
            const qint64 raw = static_cast<qint64>(std::llround(rawDouble));
            return std::max<qint64>(0, raw + offsetMs);
        };

        QVector<LyricLineItem> lines;
        const QJsonArray cueLines = setObj.value(QStringLiteral("cueLine")).toArray();
        if (!cueLines.isEmpty()) {
            for (const QJsonValue& val : cueLines) {
                const QJsonObject cue = val.toObject();
                const qint64 lineStartMs = readTimestampMs(cue, QStringLiteral("start"));
                const qint64 lineEndMs = readTimestampMs(cue, QStringLiteral("end"));

                QVector<LyricWordItem> words;
                const QJsonArray rawCues = cue.value(QStringLiteral("cues")).toArray();
                for (const QJsonValue& wordVal : rawCues) {
                    const QJsonObject wObj = wordVal.toObject();
                    const QString wText = sanitizeWordCueText(wObj.value(QStringLiteral("value")).toString());
                    if (isBlankWordText(wText)) {
                        continue;
                    }
                    LyricWordItem w;
                    w.startMs = readTimestampMs(wObj, QStringLiteral("start"));
                    w.endMs = readTimestampMs(wObj, QStringLiteral("end"));
                    w.text = wText;
                    if (w.startMs >= 0) {
                        words.append(std::move(w));
                    }
                }

                QString text;
                const QString rawValue = cue.value(QStringLiteral("value")).toString();
                if (words.size() < 2) {
                    words.clear();
                    text = parseInlineWordCues(rawValue, lineStartMs, &words);
                } else {
                    const QString rawLineClean = sanitizeWordCueText(rawValue);
                    if (!rawLineClean.isEmpty()) {
                        int cursor = 0;
                        for (int i = 0; i < words.size(); ++i) {
                            const int pos = rawLineClean.indexOf(words[i].text, cursor);
                            if (pos < 0) {
                                break;
                            }
                            const int after = pos + words[i].text.size();
                            if (i + 1 < words.size()) {
                                int spaceEnd = after;
                                while (spaceEnd < rawLineClean.size() && rawLineClean.at(spaceEnd) == QLatin1Char(' ')) {
                                    ++spaceEnd;
                                }
                                if (spaceEnd > after
                                    && !words[i].text.endsWith(QLatin1Char(' '))
                                    && !words[i + 1].text.startsWith(QLatin1Char(' '))) {
                                    words[i].text.append(QLatin1Char(' '));
                                }
                                cursor = spaceEnd;
                            }
                        }
                    }
                    text = parseInlineWordCues(rawValue, lineStartMs, nullptr);
                    if (text.isEmpty()) {
                        for (const auto& w : std::as_const(words)) {
                            text += w.text;
                        }
                        text = sanitizeLyricText(text);
                    }
                }
                if (text.isEmpty()) {
                    continue;
                }

                LyricLineItem item;
                item.text = text;
                item.startMs = lineStartMs;
                item.endMs = lineEndMs;
                item.hasExplicitEnd = (lineEndMs >= 0);
                item.words = std::move(words);
                item.hasWordTiming = item.words.size() >= 2;
                lines.append(std::move(item));
            }
        } else {
            const QJsonArray rawLines = setObj.value(QStringLiteral("line")).toArray();
            for (const QJsonValue& val : rawLines) {
                const QJsonObject lineObj = val.toObject();
                const qint64 startMs = readTimestampMs(lineObj, QStringLiteral("start"));
                QVector<LyricWordItem> words;
                const QString text = parseInlineWordCues(lineObj.value(QStringLiteral("value")).toString(), startMs, &words);
                if (text.isEmpty()) {
                    continue;
                }
                LyricLineItem item;
                item.startMs = startMs;
                item.text = text;
                item.words = std::move(words);
                item.hasWordTiming = item.words.size() >= 2;
                lines.append(std::move(item));
            }
        }

        if (!declaredSynced) {
            *setIsSynced = false;
            return lines;
        }
        const bool anyTimed = std::any_of(lines.cbegin(), lines.cend(), [](const LyricLineItem& l) {
            return l.startMs >= 0;
        });
        if (!anyTimed) {
            *setIsSynced = false;
            return lines;
        }
        lines.erase(
            std::remove_if(lines.begin(), lines.end(), [](const LyricLineItem& l) { return l.startMs < 0; }),
            lines.end());
        std::stable_sort(lines.begin(), lines.end(), [](const LyricLineItem& a, const LyricLineItem& b) {
            return a.startMs < b.startMs;
        });
        QVector<LyricLineItem> merged;
        merged.reserve(lines.size());
        for (auto& line : lines) {
            if (!merged.isEmpty() && line.startMs >= 0 && merged.last().startMs >= 0
                && std::abs(merged.last().startMs - line.startMs) <= 20
                && !line.hasWordTiming) {
                appendTranslationLine(merged.last().translation, merged.last().text, line.text);
            } else {
                merged.append(std::move(line));
            }
        }
        *setIsSynced = !merged.isEmpty();
        return merged;
    };

    QVector<QVector<LyricLineItem>> syncedSets;
    QVector<LyricLineItem> plainFallbackLines;
    for (const QJsonValue& val : sets) {
        bool setSynced = false;
        QVector<LyricLineItem> parsed = parseSingleSet(val.toObject(), &setSynced);
        if (parsed.isEmpty()) {
            continue;
        }
        if (setSynced) {
            syncedSets.append(std::move(parsed));
        } else if (plainFallbackLines.isEmpty()) {
            plainFallbackLines = std::move(parsed);
        }
    }

    if (!syncedSets.isEmpty()) {
        QVector<LyricLineItem> primary = std::move(syncedSets.first());
        for (int s = 1; s < syncedSets.size(); ++s) {
            for (const LyricLineItem& secLine : std::as_const(syncedSets[s])) {
                if (secLine.startMs < 0 || secLine.text.isEmpty()) {
                    continue;
                }
                auto it = std::lower_bound(
                    primary.begin(),
                    primary.end(),
                    secLine.startMs,
                    [](const LyricLineItem& item, qint64 ms) { return item.startMs < ms; });
                int bestIdx = -1;
                qint64 bestDiff = 41;
                if (it != primary.end()) {
                    const qint64 d = std::abs(it->startMs - secLine.startMs);
                    if (d < bestDiff) {
                        bestDiff = d;
                        bestIdx = static_cast<int>(std::distance(primary.begin(), it));
                    }
                }
                if (it != primary.begin()) {
                    const auto prevIt = std::prev(it);
                    const qint64 d = std::abs(prevIt->startMs - secLine.startMs);
                    if (d < 41 && d <= bestDiff) {
                        bestDiff = d;
                        bestIdx = static_cast<int>(std::distance(primary.begin(), prevIt));
                    }
                }
                if (bestIdx >= 0) {
                    appendTranslationLine(primary[bestIdx].translation, primary[bestIdx].text, secLine.text);
                }
            }
        }
        computeEndTimes(primary);
        if (outSynced) {
            *outSynced = true;
        }
        return primary;
    }

    if (outSynced) {
        *outSynced = false;
    }
    return plainFallbackLines;
}

QVector<LyricLineItem> LyricsController::parseLrcText(const QString& lrcText, bool* outSynced) {
    static const QRegularExpression kLineTag(QStringLiteral(R"(^(\[\d{1,3}:\d{2}(?:[.:]\d{1,3})?\])+)"));
    static const QRegularExpression kSingleTag(QStringLiteral(R"(\[(\d{1,3}):(\d{2})(?:[.:](\d{1,3}))?\])"));

    QVector<LyricLineItem> timed;
    QVector<LyricLineItem> plain;

    const QStringList rawLines = normalizeLineBreaks(lrcText).split(QLatin1Char('\n'));
    for (const QString& raw : rawLines) {
        const QString line = raw.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const auto prefixMatch = kLineTag.match(line);
        if (!prefixMatch.hasMatch()) {
            if (!line.startsWith(QLatin1Char('['))) {
                const QString cleanedPlain = sanitizeLyricText(line);
                if (!cleanedPlain.isEmpty()) {
                    LyricLineItem item;
                    item.text = cleanedPlain;
                    plain.append(std::move(item));
                }
            }
            continue;
        }

        const QString rawBody = line.mid(prefixMatch.capturedLength());
        auto it = kSingleTag.globalMatch(prefixMatch.captured(0));
        while (it.hasNext()) {
            const auto match = it.next();
            const qint64 mins = match.captured(1).toLongLong();
            const qint64 secs = match.captured(2).toLongLong();
            qint64 ms = 0;
            const QString frac = match.captured(3);
            if (frac.length() == 1) {
                ms = frac.toLongLong() * 100;
            } else if (frac.length() == 2) {
                ms = frac.toLongLong() * 10;
            } else if (frac.length() == 3) {
                ms = frac.toLongLong();
            }
            const qint64 lineStartMs = (mins * 60 + secs) * 1000 + ms;
            QVector<LyricWordItem> words;
            const QString lyricBody = parseInlineWordCues(rawBody, lineStartMs, &words);
            if (lyricBody.isEmpty()) {
                continue;
            }
            LyricLineItem item;
            item.startMs = lineStartMs;
            item.text = lyricBody;
            item.words = std::move(words);
            item.hasWordTiming = item.words.size() >= 2;
            timed.append(std::move(item));
        }
    }

    if (!timed.isEmpty()) {
        std::stable_sort(timed.begin(), timed.end(), [](const LyricLineItem& a, const LyricLineItem& b) {
            return a.startMs < b.startMs;
        });

        QVector<LyricLineItem> merged;
        merged.reserve(timed.size());
        for (const auto& line : timed) {
            if (!merged.isEmpty() && merged.last().startMs == line.startMs && !line.hasWordTiming) {
                appendTranslationLine(merged.last().translation, merged.last().text, line.text);
            } else {
                merged.append(line);
            }
        }
        computeEndTimes(merged);
        if (outSynced) {
            *outSynced = true;
        }
        return merged;
    }

    if (outSynced) {
        *outSynced = false;
    }
    return plain;
}

void LyricsController::computeEndTimes(QVector<LyricLineItem>& lines) {
    for (int i = 0; i + 1 < lines.size(); ++i) {
        if (lines[i].endMs < 0 && lines[i + 1].startMs > lines[i].startMs) {
            lines[i].endMs = lines[i + 1].startMs;
        }
    }
    for (auto& line : lines) {
        if (line.words.isEmpty()) {
            continue;
        }
        for (int j = 0; j < line.words.size(); ++j) {
            auto& w = line.words[j];
            if (w.startMs < 0) {
                continue;
            }
            if (w.endMs < 0) {
                if (j + 1 < line.words.size() && line.words[j + 1].startMs > w.startMs) {
                    w.endMs = line.words[j + 1].startMs;
                } else if (line.endMs > w.startMs) {
                    w.endMs = std::min<qint64>(line.endMs, w.startMs + 2200);
                } else {
                    w.endMs = w.startMs + 450;
                }
            }
            if (w.endMs < w.startMs + 60) {
                w.endMs = w.startMs + 60;
            }
        }
    }
}
