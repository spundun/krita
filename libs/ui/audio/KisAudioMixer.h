/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_MIXER_H
#define KIS_AUDIO_MIXER_H

#include <QString>
#include <QVector>

#include <kritaui_export.h>

namespace KisAudioMixer {

struct ClipInfo {
    QString filePath;
    qreal volume;
    int startFrame;
    qreal inPoint;
    qreal duration;
};

/**
 * @brief Decode, trim, delay, volume-scale, and mix clips into a single WAV file.
 *
 * On Android the ffmpeg(1) CLI isn't in the APK, so KisPlaybackEngineMLT's
 * ffmpeg pre-mix path fails. This reimplements the same filter graph
 * in-process via libavformat/libavcodec/libavfilter. The graph is equivalent to:
 *
 *   [0]atrim=start=X:end=Y,asetpts=PTS-STARTPTS,adelay=MS|MS,volume=V[a0];
 *   [1]...[a1]; ...
 *   [a0][a1]...amix=inputs=N:duration=longest:normalize=0
 *
 * Output is 44.1 kHz stereo s16le WAV, matching the CLI invocation.
 *
 * @returns true if the mix WAV was produced, false on any error.
 */
KRITAUI_EXPORT bool mixClipsToWav(const QVector<ClipInfo> &clips,
                                  const QString &outputPath,
                                  int framerate);

}

#endif // KIS_AUDIO_MIXER_H
