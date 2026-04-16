/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioRecorder.h"

#include <QProcess>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QDebug>

#include <klocalizedstring.h>

KisAudioRecorder::KisAudioRecorder(QObject *parent)
    : QObject(parent)
{
}

KisAudioRecorder::~KisAudioRecorder()
{
    if (m_recording) {
        stopRecording();
    }
}

bool KisAudioRecorder::isRecording() const
{
    return m_recording;
}

bool KisAudioRecorder::startRecording()
{
    if (m_recording) return false;

    // Find ffmpeg
    QString ffmpegPath = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegPath.isEmpty()) {
        Q_EMIT sigRecordingError(i18nc("Error message", "FFmpeg not found. Please install FFmpeg to enable audio recording."));
        return false;
    }

    // Generate output path
    QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    m_outputFile = QDir(tempDir).filePath(QString("krita_recording_%1.wav").arg(timestamp));

    // Start ffmpeg: capture from ALSA default device, write WAV
    // Using ALSA directly is more reliable than PulseAudio in virtualized environments
    m_ffmpegProcess.reset(new QProcess(this));

    QStringList args;
    args << "-f" << "alsa"          // ALSA input
         << "-i" << "default"       // default capture device
         << "-ac" << "1"            // mono (sufficient for voice)
         << "-ar" << "44100"        // 44.1kHz sample rate
         << "-y"                    // overwrite output
         << m_outputFile;

    connect(m_ffmpegProcess.data(), &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
                Q_UNUSED(error);
                m_recording = false;
                Q_EMIT sigRecordingError(
                    i18nc("Error message", "Audio recording failed: %1", m_ffmpegProcess->errorString()));
            });

    m_ffmpegProcess->start(ffmpegPath, args);

    if (!m_ffmpegProcess->waitForStarted(3000)) {
        Q_EMIT sigRecordingError(i18nc("Error message", "Failed to start FFmpeg for audio recording."));
        return false;
    }

    m_recording = true;
    qWarning() << "Audio recording started:" << m_outputFile;
    return true;
}

void KisAudioRecorder::stopRecording()
{
    if (!m_recording || !m_ffmpegProcess) return;

    // Send 'q' to FFmpeg's stdin for graceful shutdown (finalizes WAV header)
    m_ffmpegProcess->write("q");
    m_ffmpegProcess->closeWriteChannel();

    if (!m_ffmpegProcess->waitForFinished(5000)) {
        // If graceful shutdown fails, terminate
        m_ffmpegProcess->terminate();
        m_ffmpegProcess->waitForFinished(2000);
    }

    m_recording = false;
    qWarning() << "Audio recording stopped:" << m_outputFile;

    QFileInfo fi(m_outputFile);
    if (fi.exists() && fi.size() > 44) { // WAV header is 44 bytes
        Q_EMIT sigRecordingFinished(m_outputFile);
    } else {
        Q_EMIT sigRecordingError(i18nc("Error message", "Recording produced no audio data."));
    }
}

QString KisAudioRecorder::lastRecordedFile() const
{
    return m_outputFile;
}
