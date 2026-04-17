/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioClip.h"

#include <QProcess>
#include <QStandardPaths>
#include <QDebug>

#ifdef Q_OS_ANDROID
#include "KisAndroidFileProxy.h"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace {
// libav can't read Android content:// URIs directly (ChromeOS file picker gives these).
// Resolve to a cached real path via QFile copy; returns empty string on failure.
QString resolveAndroidPath(const QString &path)
{
    if (path.startsWith(QStringLiteral("content://"))) {
        return KisAndroidFileProxy::getFileFromContentUri(path);
    }
    return path;
}
}
#endif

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
    if (!m_waveformData.isEmpty() || m_waveformAttempted || m_sourceFilePath.isEmpty()) return;
    m_waveformAttempted = true;

#ifdef Q_OS_ANDROID
    // Android APKs don't ship the ffmpeg CLI, so decode via libavformat/libswresample
    // directly. Produces the same mono s16le at WAVEFORM_SAMPLE_RATE as the desktop path.
    const QString realPath = resolveAndroidPath(m_sourceFilePath);
    if (realPath.isEmpty()) {
        qWarning() << "KisAudioClip: failed to resolve content URI" << m_sourceFilePath;
        return;
    }

    AVFormatContext *fmtCtx = nullptr;
    if (avformat_open_input(&fmtCtx, realPath.toUtf8().constData(), nullptr, nullptr) < 0) {
        qWarning() << "KisAudioClip: avformat_open_input failed for" << realPath;
        return;
    }
    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) {
        avformat_close_input(&fmtCtx);
        return;
    }

    int streamIdx = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (streamIdx < 0) {
        avformat_close_input(&fmtCtx);
        return;
    }

    AVCodecParameters *codecpar = fmtCtx->streams[streamIdx]->codecpar;
    const AVCodec *codec = avcodec_find_decoder(codecpar->codec_id);
    AVCodecContext *codecCtx = codec ? avcodec_alloc_context3(codec) : nullptr;
    if (!codecCtx || avcodec_parameters_to_context(codecCtx, codecpar) < 0
        || avcodec_open2(codecCtx, codec, nullptr) < 0) {
        if (codecCtx) avcodec_free_context(&codecCtx);
        avformat_close_input(&fmtCtx);
        return;
    }

    SwrContext *swr = swr_alloc();
    AVChannelLayout outLayout = AV_CHANNEL_LAYOUT_MONO;
    av_opt_set_chlayout(swr, "in_chlayout", &codecCtx->ch_layout, 0);
    av_opt_set_chlayout(swr, "out_chlayout", &outLayout, 0);
    av_opt_set_int(swr, "in_sample_rate", codecCtx->sample_rate, 0);
    av_opt_set_int(swr, "out_sample_rate", WAVEFORM_SAMPLE_RATE, 0);
    av_opt_set_sample_fmt(swr, "in_sample_fmt", codecCtx->sample_fmt, 0);
    av_opt_set_sample_fmt(swr, "out_sample_fmt", AV_SAMPLE_FMT_S16, 0);
    if (swr_init(swr) < 0) {
        swr_free(&swr);
        avcodec_free_context(&codecCtx);
        avformat_close_input(&fmtCtx);
        return;
    }

    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();

    auto convertAndAppend = [&](AVFrame *fr) {
        int estimate = av_rescale_rnd(
            swr_get_delay(swr, codecCtx->sample_rate) + fr->nb_samples,
            WAVEFORM_SAMPLE_RATE, codecCtx->sample_rate, AV_ROUND_UP);
        if (estimate <= 0) return;
        QVector<qint16> buf(estimate);
        uint8_t *out[1] = { reinterpret_cast<uint8_t *>(buf.data()) };
        int converted = swr_convert(swr, out, estimate,
                                    const_cast<const uint8_t **>(fr->extended_data),
                                    fr->nb_samples);
        if (converted > 0) {
            buf.resize(converted);
            m_waveformData.append(buf);
        }
    };

    while (av_read_frame(fmtCtx, pkt) >= 0) {
        if (pkt->stream_index == streamIdx && avcodec_send_packet(codecCtx, pkt) == 0) {
            while (avcodec_receive_frame(codecCtx, frame) == 0) {
                convertAndAppend(frame);
            }
        }
        av_packet_unref(pkt);
    }
    // Flush decoder
    avcodec_send_packet(codecCtx, nullptr);
    while (avcodec_receive_frame(codecCtx, frame) == 0) {
        convertAndAppend(frame);
    }
    // Flush resampler
    int remaining = swr_get_out_samples(swr, 0);
    if (remaining > 0) {
        QVector<qint16> buf(remaining);
        uint8_t *out[1] = { reinterpret_cast<uint8_t *>(buf.data()) };
        int converted = swr_convert(swr, out, remaining, nullptr, 0);
        if (converted > 0) {
            buf.resize(converted);
            m_waveformData.append(buf);
        }
    }

    qDebug() << "KisAudioClip::generateWaveform:" << realPath
             << "input:" << codecCtx->sample_rate << "Hz"
             << codecCtx->ch_layout.nb_channels << "ch"
             << "sampleFmt:" << codecCtx->sample_fmt
             << "-> output samples:" << m_waveformData.size()
             << "(implies" << (static_cast<qreal>(m_waveformData.size()) / WAVEFORM_SAMPLE_RATE) << "s at 8kHz)";

    av_frame_free(&frame);
    av_packet_free(&pkt);
    swr_free(&swr);
    avcodec_free_context(&codecCtx);
    avformat_close_input(&fmtCtx);
#else
    QString ffmpegPath = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegPath.isEmpty()) return;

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
#endif

    if (m_sourceDurationSeconds <= 0.0 && !m_waveformData.isEmpty()) {
        m_sourceDurationSeconds = static_cast<qreal>(m_waveformData.size()) / WAVEFORM_SAMPLE_RATE;
    }

    if (!m_waveformData.isEmpty()) {
        Q_EMIT sigWaveformReady();
    }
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
#ifdef Q_OS_ANDROID
    const QString realPath = resolveAndroidPath(filePath);
    if (realPath.isEmpty()) {
        qWarning() << "KisAudioClip::probeFileDuration: failed to resolve" << filePath;
        return 0.0;
    }

    AVFormatContext *fmtCtx = nullptr;
    if (avformat_open_input(&fmtCtx, realPath.toUtf8().constData(), nullptr, nullptr) < 0) {
        qWarning() << "KisAudioClip::probeFileDuration: avformat_open_input failed for" << realPath;
        return 0.0;
    }
    avformat_find_stream_info(fmtCtx, nullptr);

    qreal duration = 0.0;
    if (fmtCtx->duration > 0) {
        duration = static_cast<qreal>(fmtCtx->duration) / AV_TIME_BASE;
    } else {
        // Fallback: some containers (e.g., OGG/Vorbis) don't expose duration at
        // the format level. Check the audio stream itself.
        int streamIdx = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (streamIdx >= 0) {
            AVStream *stream = fmtCtx->streams[streamIdx];
            if (stream->duration > 0 && stream->time_base.num > 0) {
                duration = static_cast<qreal>(stream->duration) * stream->time_base.num / stream->time_base.den;
            }
        }
    }
    qDebug() << "KisAudioClip::probeFileDuration:" << filePath << "->" << duration << "s";
    avformat_close_input(&fmtCtx);
    return duration;
#else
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
#endif
}
