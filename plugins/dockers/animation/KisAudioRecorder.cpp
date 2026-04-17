/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioRecorder.h"

#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QFileInfo>
#include <QDebug>

#include <klocalizedstring.h>

#ifdef Q_OS_ANDROID
#include <QtAndroid>
#include <QAndroidJniEnvironment>

namespace {
// android.media.MediaRecorder constants. These are stable public API values;
// inlining them avoids pulling them over JNI at runtime.
constexpr jint AUDIO_SOURCE_MIC = 1;
constexpr jint OUTPUT_FORMAT_MPEG_4 = 2;
constexpr jint AUDIO_ENCODER_AAC = 3;
}
#else
#include <QProcess>
#endif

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

#ifdef Q_OS_ANDROID

bool KisAudioRecorder::startRecording()
{
    if (m_recording) return false;

    const QString permission = QStringLiteral("android.permission.RECORD_AUDIO");
    if (QtAndroid::checkPermission(permission) == QtAndroid::PermissionResult::Denied) {
        const auto result = QtAndroid::requestPermissionsSync({permission});
        if (result[permission] == QtAndroid::PermissionResult::Denied) {
            Q_EMIT sigRecordingError(i18nc("Error message",
                "Microphone permission denied. Please grant it in system settings."));
            return false;
        }
    }

    const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QDir().mkpath(tempDir);
    const QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    m_outputFile = QDir(tempDir).filePath(QStringLiteral("krita_recording_%1.m4a").arg(timestamp));

    QAndroidJniEnvironment env;
    m_mediaRecorder = QAndroidJniObject("android/media/MediaRecorder");
    if (!m_mediaRecorder.isValid()) {
        Q_EMIT sigRecordingError(i18nc("Error message", "Failed to create Android MediaRecorder."));
        return false;
    }

    const auto checkException = [&env, this](const char *step) {
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            Q_EMIT sigRecordingError(i18nc("Error message",
                "Audio recording setup failed at %1.", QString::fromLatin1(step)));
            m_mediaRecorder = QAndroidJniObject();
            return true;
        }
        return false;
    };

    m_mediaRecorder.callMethod<void>("setAudioSource", "(I)V", AUDIO_SOURCE_MIC);
    if (checkException("setAudioSource")) return false;

    m_mediaRecorder.callMethod<void>("setOutputFormat", "(I)V", OUTPUT_FORMAT_MPEG_4);
    if (checkException("setOutputFormat")) return false;

    m_mediaRecorder.callMethod<void>("setAudioEncoder", "(I)V", AUDIO_ENCODER_AAC);
    if (checkException("setAudioEncoder")) return false;

    m_mediaRecorder.callMethod<void>("setAudioSamplingRate", "(I)V", 44100);
    if (checkException("setAudioSamplingRate")) return false;

    m_mediaRecorder.callMethod<void>("setAudioChannels", "(I)V", 1);
    if (checkException("setAudioChannels")) return false;

    m_mediaRecorder.callMethod<void>("setOutputFile",
                                     "(Ljava/lang/String;)V",
                                     QAndroidJniObject::fromString(m_outputFile).object<jstring>());
    if (checkException("setOutputFile")) return false;

    m_mediaRecorder.callMethod<void>("prepare", "()V");
    if (checkException("prepare")) return false;

    m_mediaRecorder.callMethod<void>("start", "()V");
    if (checkException("start")) return false;

    m_recording = true;
    qDebug() << "Audio recording started:" << m_outputFile;
    return true;
}

void KisAudioRecorder::stopRecording()
{
    if (!m_recording || !m_mediaRecorder.isValid()) return;

    QAndroidJniEnvironment env;

    m_mediaRecorder.callMethod<void>("stop", "()V");
    if (env->ExceptionCheck()) {
        // stop() throws if the recording was too short (<1 sec). Clear and
        // treat as an error rather than crashing.
        env->ExceptionClear();
        m_mediaRecorder.callMethod<void>("release", "()V");
        if (env->ExceptionCheck()) env->ExceptionClear();
        m_mediaRecorder = QAndroidJniObject();
        m_recording = false;
        Q_EMIT sigRecordingError(i18nc("Error message",
            "Recording too short or no audio captured."));
        return;
    }

    m_mediaRecorder.callMethod<void>("release", "()V");
    if (env->ExceptionCheck()) env->ExceptionClear();
    m_mediaRecorder = QAndroidJniObject();
    m_recording = false;

    qDebug() << "Audio recording stopped:" << m_outputFile;

    const QFileInfo fi(m_outputFile);
    if (fi.exists() && fi.size() > 0) {
        Q_EMIT sigRecordingFinished(m_outputFile);
    } else {
        Q_EMIT sigRecordingError(i18nc("Error message", "Recording produced no audio data."));
    }
}

#else // desktop: ffmpeg via QProcess

bool KisAudioRecorder::startRecording()
{
    if (m_recording) return false;

    QString ffmpegPath = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegPath.isEmpty()) {
        Q_EMIT sigRecordingError(i18nc("Error message",
            "FFmpeg not found. Please install FFmpeg to enable audio recording."));
        return false;
    }

    QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    m_outputFile = QDir(tempDir).filePath(QString("krita_recording_%1.wav").arg(timestamp));

    // Using ALSA directly is more reliable than PulseAudio in virtualized environments
    m_ffmpegProcess.reset(new QProcess(this));

    QStringList args;
    args << "-f" << "alsa"
         << "-i" << "default"
         << "-ac" << "1"
         << "-ar" << "44100"
         << "-y"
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

#endif // Q_OS_ANDROID

QString KisAudioRecorder::lastRecordedFile() const
{
    return m_outputFile;
}
