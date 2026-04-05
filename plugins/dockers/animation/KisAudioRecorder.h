/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_RECORDER_H
#define KIS_AUDIO_RECORDER_H

#include <QObject>
#include <QScopedPointer>
#include <QString>

class QProcess;

/**
 * @brief Simple audio recorder that captures microphone input to a WAV file
 * using FFmpeg as a subprocess.
 *
 * Uses `ffmpeg -f alsa -i default` for recording, which is more reliable
 * than Qt Multimedia in virtualized environments (e.g., ChromeOS containers).
 *
 * Usage:
 *   recorder->startRecording();  // starts FFmpeg capture to a temp file
 *   recorder->stopRecording();   // stops FFmpeg and emits sigRecordingFinished
 */
class KisAudioRecorder : public QObject
{
    Q_OBJECT

public:
    explicit KisAudioRecorder(QObject *parent = nullptr);
    ~KisAudioRecorder() override;

    bool isRecording() const;

    /**
     * @brief Start recording audio from the default microphone.
     * @return true if the FFmpeg process started successfully.
     */
    bool startRecording();

    /**
     * @brief Stop recording and finalize the output file.
     */
    void stopRecording();

    /**
     * @brief Returns the path of the last recorded file.
     */
    QString lastRecordedFile() const;

Q_SIGNALS:
    void sigRecordingFinished(const QString &filePath);
    void sigRecordingError(const QString &errorMessage);

private:
    QScopedPointer<QProcess> m_ffmpegProcess;
    QString m_outputFile;
    bool m_recording {false};
};

#endif // KIS_AUDIO_RECORDER_H
