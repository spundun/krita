/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_RECORDER_H
#define KIS_AUDIO_RECORDER_H

#include <config-qtmultimedia.h>

#ifdef HAVE_QT_MULTIMEDIA

#include <QObject>
#include <QScopedPointer>
#include <QString>

class QMediaCaptureSession;
class QMediaRecorder;
class QAudioInput;

/**
 * @brief Simple audio recorder that captures microphone input to a WAV file.
 *
 * Usage:
 *   recorder->startRecording();  // starts capturing to a temp file
 *   recorder->stopRecording();   // stops and emits sigRecordingFinished
 *   // connect to sigRecordingFinished to get the file path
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
     * @return true if recording started successfully.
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
    /**
     * @brief Emitted when recording finishes with the path to the WAV file.
     */
    void sigRecordingFinished(const QString &filePath);

    /**
     * @brief Emitted if recording fails.
     */
    void sigRecordingError(const QString &errorMessage);

private:
    QScopedPointer<QMediaCaptureSession> m_captureSession;
    QScopedPointer<QMediaRecorder> m_recorder;
    QScopedPointer<QAudioInput> m_audioInput;
    QString m_outputFile;
    bool m_recording {false};
};

#endif // HAVE_QT_MULTIMEDIA
#endif // KIS_AUDIO_RECORDER_H
