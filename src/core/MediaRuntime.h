#pragma once

#include <QByteArray>
#include <QtGlobal>

#include <initializer_list>

// Set before Qt Multimedia initializes. This audio-only player has no video
// pipeline, so skip FFmpeg's encoder and decoder device probes (VA-API, CUDA).
inline void configureAudioOnlyMediaRuntime() {
#ifdef Q_OS_LINUX
    for (const char* key : {"QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "QT_FFMPEG_ENCODING_HW_DEVICE_TYPES"}) {
        if (!qEnvironmentVariableIsSet(key)) {
            // A comma gives Qt an explicit empty list. An unset value means auto-detect.
            qputenv(key, ",");
        }
    }
#endif
}
