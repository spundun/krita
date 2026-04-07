/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioClip.h"

#include <QProcess>
#include <QStandardPaths>

KisAudioClip::KisAudioClip(QObject *parent)
    : QObject(parent)
    , m_id(QUuid::createUuid())
{
}

KisAudioClip::KisAudioClip(const QString &sourceFilePath,
                           int timelineStartFrame,
                           qreal inPointSeconds,
                           qreal durationSeconds,
                           QObject *parent)
    : QObject(parent)
    , m_id(QUuid::createUuid())
    , m_sourceFilePath(sourceFilePath)
    , m_timelineStartFrame(timelineStartFrame)
    , m_inPointSeconds(inPointSeconds)
    , m_durationSeconds(durationSeconds)
{
}

KisAudioClip::~KisAudioClip()
{
}

QUuid KisAudioClip::id() const
{
    return m_id;
}

QString KisAudioClip::sourceFilePath() const
{
    return m_sourceFilePath;
}

void KisAudioClip::setSourceFilePath(const QString &path)
{
    if (m_sourceFilePath != path) {
        m_sourceFilePath = path;
        Q_EMIT sigChanged();
    }
}

int KisAudioClip::timelineStartFrame() const
{
    return m_timelineStartFrame;
}

void KisAudioClip::setTimelineStartFrame(int frame)
{
    if (m_timelineStartFrame != frame) {
        m_timelineStartFrame = frame;
        Q_EMIT sigChanged();
    }
}

qreal KisAudioClip::inPointSeconds() const
{
    return m_inPointSeconds;
}

void KisAudioClip::setInPointSeconds(qreal seconds)
{
    if (!qFuzzyCompare(m_inPointSeconds, seconds)) {
        m_inPointSeconds = seconds;
        Q_EMIT sigChanged();
    }
}

qreal KisAudioClip::durationSeconds() const
{
    return m_durationSeconds;
}

void KisAudioClip::setDurationSeconds(qreal seconds)
{
    if (!qFuzzyCompare(m_durationSeconds, seconds)) {
        m_durationSeconds = seconds;
        Q_EMIT sigChanged();
    }
}

qreal KisAudioClip::sourceDurationSeconds() const
{
    return m_sourceDurationSeconds;
}

void KisAudioClip::setSourceDurationSeconds(qreal seconds)
{
    m_sourceDurationSeconds = seconds;
}

bool KisAudioClip::isFullSource() const
{
    return qFuzzyIsNull(m_inPointSeconds) && qFuzzyIsNull(m_durationSeconds);
}

KisAudioClip *KisAudioClip::clone(QObject *parent) const
{
    KisAudioClip *copy = new KisAudioClip(m_sourceFilePath,
                                          m_timelineStartFrame,
                                          m_inPointSeconds,
                                          m_durationSeconds,
                                          parent);
    return copy;
}

void KisAudioClip::setSilent(int timelineStartFrame, qreal inPointSeconds, qreal durationSeconds)
{
    m_timelineStartFrame = timelineStartFrame;
    m_inPointSeconds = inPointSeconds;
    m_durationSeconds = durationSeconds;
}

void KisAudioClip::emitChanged()
{
    Q_EMIT sigChanged();
}

void KisAudioClip::generateWaveform()
{
    if (!m_waveformData.isEmpty()) return;

    QString ffmpegPath = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegPath.isEmpty() || m_sourceFilePath.isEmpty()) return;

    // Decode audio to raw signed 16-bit mono PCM at low sample rate
    QProcess ffmpeg;
    ffmpeg.start(ffmpegPath, {
        "-i", m_sourceFilePath,
        "-f", "s16le",
        "-ac", "1",
        "-ar", QString::number(WAVEFORM_SAMPLE_RATE),
        "-v", "quiet",
        "pipe:1"
    });

    if (!ffmpeg.waitForFinished(10000)) {
        ffmpeg.kill();
        return;
    }

    QByteArray rawData = ffmpeg.readAllStandardOutput();
    if (rawData.isEmpty()) return;

    int sampleCount = rawData.size() / sizeof(qint16);
    const qint16 *samples = reinterpret_cast<const qint16 *>(rawData.constData());

    m_waveformData.resize(sampleCount);
    memcpy(m_waveformData.data(), samples, sampleCount * sizeof(qint16));

    // Derive source duration from decoded samples if not already set
    if (m_sourceDurationSeconds <= 0.0) {
        m_sourceDurationSeconds = static_cast<qreal>(sampleCount) / WAVEFORM_SAMPLE_RATE;
    }

    Q_EMIT sigWaveformReady();
}

bool KisAudioClip::hasWaveform() const
{
    return !m_waveformData.isEmpty();
}

const QVector<qint16> &KisAudioClip::waveformData() const
{
    return m_waveformData;
}

int KisAudioClip::waveformSampleRate() const
{
    return WAVEFORM_SAMPLE_RATE;
}

qreal KisAudioClip::probeFileDuration(const QString &filePath)
{
    QString ffprobePath = QStandardPaths::findExecutable("ffprobe");
    if (ffprobePath.isEmpty()) return 0.0;

    QProcess ffprobe;
    ffprobe.start(ffprobePath, {
        "-v", "quiet",
        "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1",
        filePath
    });

    if (!ffprobe.waitForFinished(5000)) {
        ffprobe.kill();
        return 0.0;
    }

    bool ok = false;
    qreal duration = ffprobe.readAllStandardOutput().trimmed().toDouble(&ok);
    return ok ? duration : 0.0;
}
