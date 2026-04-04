/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioRecorder.h"

#ifdef HAVE_QT_MULTIMEDIA

#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QAudioInput>
#include <QMediaFormat>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QUrl>

#include <klocalizedstring.h>
#include "kis_debug.h"

KisAudioRecorder::KisAudioRecorder(QObject *parent)
    : QObject(parent)
{
    m_audioInput.reset(new QAudioInput(this));
    m_captureSession.reset(new QMediaCaptureSession(this));
    m_recorder.reset(new QMediaRecorder(this));

    m_captureSession->setAudioInput(m_audioInput.data());
    m_captureSession->setRecorder(m_recorder.data());

    // Configure for WAV output (uncompressed, maximum compatibility)
    QMediaFormat format;
    format.setFileFormat(QMediaFormat::Wave);
    format.setAudioCodec(QMediaFormat::AudioCodec::Wave);
    m_recorder->setMediaFormat(format);
    m_recorder->setQuality(QMediaRecorder::HighQuality);

    connect(m_recorder.data(), &QMediaRecorder::recorderStateChanged, this,
            [this](QMediaRecorder::RecorderState state) {
                if (state == QMediaRecorder::StoppedState && m_recording) {
                    m_recording = false;
                    Q_EMIT sigRecordingFinished(m_outputFile);
                }
            });

    connect(m_recorder.data(), &QMediaRecorder::errorOccurred, this,
            [this](QMediaRecorder::Error error, const QString &errorString) {
                Q_UNUSED(error);
                m_recording = false;
                Q_EMIT sigRecordingError(errorString);
            });
}

KisAudioRecorder::~KisAudioRecorder()
{
    if (m_recording) {
        m_recorder->stop();
    }
}

bool KisAudioRecorder::isRecording() const
{
    return m_recording;
}

bool KisAudioRecorder::startRecording()
{
    if (m_recording) return false;

    // Generate output path in temp directory
    QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    m_outputFile = QDir(tempDir).filePath(QString("krita_recording_%1.wav").arg(timestamp));

    m_recorder->setOutputLocation(QUrl::fromLocalFile(m_outputFile));
    m_recorder->record();

    if (m_recorder->recorderState() == QMediaRecorder::RecordingState) {
        m_recording = true;
        dbgKrita << "Audio recording started:" << m_outputFile;
        return true;
    } else {
        dbgKrita << "Audio recording failed to start";
        Q_EMIT sigRecordingError(i18nc("Error message", "Failed to start audio recording. Check microphone permissions."));
        return false;
    }
}

void KisAudioRecorder::stopRecording()
{
    if (!m_recording) return;

    m_recorder->stop();
    dbgKrita << "Audio recording stopped:" << m_outputFile;
}

QString KisAudioRecorder::lastRecordedFile() const
{
    return m_outputFile;
}

#endif // HAVE_QT_MULTIMEDIA
