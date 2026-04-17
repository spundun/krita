/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_CLIP_H
#define KIS_AUDIO_CLIP_H

#include <QObject>
#include <QString>
#include <QUuid>
#include <QVector>

#include <kritaui_export.h>

/**
 * @brief KisAudioClip represents a single audio clip on a track.
 *
 * A clip references a source audio file and defines a temporal region:
 * where it appears on the timeline (timelineStartFrame), which portion
 * of the source file to play (inPointSeconds), and how long (durationSeconds).
 *
 * Duration of 0.0 means "play entire source from inPoint to end."
 */
class KRITAUI_EXPORT KisAudioClip : public QObject
{
    Q_OBJECT

public:
    explicit KisAudioClip(QObject *parent = nullptr);
    KisAudioClip(const QString &sourceFilePath,
                 int timelineStartFrame,
                 qreal inPointSeconds = 0.0,
                 qreal durationSeconds = 0.0,
                 QObject *parent = nullptr);
    ~KisAudioClip() override;

    QUuid id() const;

    QString sourceFilePath() const;
    void setSourceFilePath(const QString &path);

    int timelineStartFrame() const;
    void setTimelineStartFrame(int frame);

    qreal inPointSeconds() const;
    void setInPointSeconds(qreal seconds);

    qreal durationSeconds() const;
    void setDurationSeconds(qreal seconds);

    /**
     * @brief Total duration of the source audio file in seconds.
     * Set at import/probe time. Used to enforce trim limits.
     */
    qreal sourceDurationSeconds() const;
    void setSourceDurationSeconds(qreal seconds);

    /**
     * @brief Returns true if this clip uses the entire source file
     * (inPoint == 0 and duration == 0).
     */
    bool isFullSource() const;

    /**
     * @brief Create a deep copy of this clip with a new UUID.
     */
    KisAudioClip *clone(QObject *parent = nullptr) const;

    /**
     * @brief Probe the duration of an audio file using ffprobe.
     * @return Duration in seconds, or 0.0 if probing fails.
     */
    static qreal probeFileDuration(const QString &filePath);

    /**
     * @brief Generate waveform peak data for visualization.
     * Decodes audio to raw PCM via ffmpeg and computes peaks.
     */
    void generateWaveform();

    /**
     * @brief Returns true if waveform data has been generated.
     */
    bool hasWaveform() const;

    /**
     * @brief Returns the waveform peak data (signed 16-bit samples).
     */
    const QVector<qint16> &waveformData() const;

    /**
     * @brief Sample rate of the waveform data.
     */
    int waveformSampleRate() const;

    /**
     * @brief Set properties without emitting sigChanged.
     * Used during interactive drag to avoid triggering MLT rebuild on every mouse move.
     * Call emitChanged() when done.
     */
    void setSilent(int timelineStartFrame, qreal inPointSeconds, qreal durationSeconds);
    void emitChanged();

Q_SIGNALS:
    void sigChanged();
    void sigWaveformReady();

private:
    QUuid m_id;
    QString m_sourceFilePath;
    int m_timelineStartFrame {0};
    qreal m_inPointSeconds {0.0};
    qreal m_durationSeconds {0.0};
    qreal m_sourceDurationSeconds {0.0};

    QVector<qint16> m_waveformData;
    bool m_waveformAttempted {false};
    static const int WAVEFORM_SAMPLE_RATE = 8000;
};

#endif // KIS_AUDIO_CLIP_H
