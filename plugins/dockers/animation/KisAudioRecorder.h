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

#ifdef Q_OS_ANDROID
#include <QAndroidJniObject>
#else
class QProcess;
#endif

/**
 * @brief Simple audio recorder that captures microphone input to a file.
 *
 * Desktop (Linux/macOS/Windows): shells out to FFmpeg, producing a WAV file.
 * Android: wraps android.media.MediaRecorder via JNI, producing an M4A/AAC file.
 * Both backends expose the same API; downstream consumers only see the file path.
 *
 * Usage:
 *   recorder->startRecording();   // begins capture to a temp file
 *   recorder->stopRecording();    // stops and emits sigRecordingFinished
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
     * @return true if capture started successfully. On Android, returns false
     *   if the RECORD_AUDIO permission was denied; the caller may try again.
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
#ifdef Q_OS_ANDROID
    QAndroidJniObject m_mediaRecorder;
#else
    QScopedPointer<QProcess> m_ffmpegProcess;
#endif
    QString m_outputFile;
    bool m_recording {false};
};

#endif // KIS_AUDIO_RECORDER_H
