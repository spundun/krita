/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioMixer.h"

#include <QDebug>

#ifndef Q_OS_ANDROID

namespace KisAudioMixer {

// Desktop uses the ffmpeg(1) CLI pre-mix in KisPlaybackEngineMLT. This stub
// is never called there; it exists so the symbol is defined on all platforms.
bool mixClipsToWav(const QVector<ClipInfo> &, const QString &, int)
{
    qWarning() << "KisAudioMixer: in-process mix not enabled on this platform";
    return false;
}

}

#else // Q_OS_ANDROID

#include "KisAndroidFileProxy.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
}

namespace {

constexpr int OUTPUT_SAMPLE_RATE = 44100;
constexpr int OUTPUT_CHANNELS = 2;
constexpr AVSampleFormat OUTPUT_SAMPLE_FMT = AV_SAMPLE_FMT_S16;

struct Input {
    AVFormatContext *fmtCtx = nullptr;
    AVCodecContext *decCtx = nullptr;
    AVFilterContext *bufferSrc = nullptr;
    int streamIdx = -1;
    bool eof = false;
};

QString resolveContentUri(const QString &path)
{
    if (path.startsWith(QStringLiteral("content://"))) {
        return KisAndroidFileProxy::getFileFromContentUri(path);
    }
    return path;
}

bool openDecoder(const QString &path, Input &in)
{
    if (avformat_open_input(&in.fmtCtx, path.toUtf8().constData(), nullptr, nullptr) < 0) {
        qWarning() << "KisAudioMixer: avformat_open_input failed for" << path;
        return false;
    }
    if (avformat_find_stream_info(in.fmtCtx, nullptr) < 0) return false;

    in.streamIdx = av_find_best_stream(in.fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (in.streamIdx < 0) return false;

    AVCodecParameters *cp = in.fmtCtx->streams[in.streamIdx]->codecpar;
    const AVCodec *codec = avcodec_find_decoder(cp->codec_id);
    if (!codec) return false;

    in.decCtx = avcodec_alloc_context3(codec);
    if (!in.decCtx) return false;
    if (avcodec_parameters_to_context(in.decCtx, cp) < 0) return false;
    in.decCtx->pkt_timebase = in.fmtCtx->streams[in.streamIdx]->time_base;
    if (avcodec_open2(in.decCtx, codec, nullptr) < 0) return false;
    return true;
}

QString buildFilterGraphString(const QVector<KisAudioMixer::ClipInfo> &clips, int framerate)
{
    QString filterGraph;
    QStringList mixInputs;
    for (int i = 0; i < clips.size(); ++i) {
        const KisAudioMixer::ClipInfo &ci = clips[i];
        int delayMs = qRound(ci.startFrame * 1000.0 / framerate);
        QString label = QStringLiteral("a%1").arg(i);
        QString filters;

        if (ci.inPoint > 0.0 || ci.duration > 0.0) {
            filters += QStringLiteral("atrim=");
            if (ci.inPoint > 0.0) {
                filters += QStringLiteral("start=%1").arg(ci.inPoint);
            }
            if (ci.duration > 0.0) {
                qreal endTime = ci.inPoint + ci.duration;
                filters += QStringLiteral("%1end=%2").arg(ci.inPoint > 0.0 ? ":" : "").arg(endTime);
            }
            filters += QStringLiteral(",asetpts=PTS-STARTPTS");
        }
        if (delayMs > 0) {
            if (!filters.isEmpty()) filters += QStringLiteral(",");
            filters += QStringLiteral("adelay=%1|%1").arg(delayMs);
        }
        if (!qFuzzyCompare(ci.volume, 1.0)) {
            if (!filters.isEmpty()) filters += QStringLiteral(",");
            filters += QStringLiteral("volume=%1").arg(ci.volume);
        }

        if (!filters.isEmpty()) {
            filterGraph += QStringLiteral("[in%1]%2[%3]; ").arg(i).arg(filters).arg(label);
            mixInputs << QStringLiteral("[%1]").arg(label);
        } else {
            // No per-clip filters — rename input to label for uniform mix
            filterGraph += QStringLiteral("[in%1]anull[%2]; ").arg(i).arg(label);
            mixInputs << QStringLiteral("[%1]").arg(label);
        }
    }
    filterGraph += mixInputs.join(QString())
        + QStringLiteral("amix=inputs=%1:duration=longest:normalize=0[out]")
              .arg(clips.size());
    return filterGraph;
}

// Allocate an abuffer filter matching the decoder's PCM parameters.
AVFilterContext *createBufferSource(AVFilterGraph *graph, const Input &in, int index)
{
    char args[512];
    char chLayoutBuf[64];
    av_channel_layout_describe(&in.decCtx->ch_layout, chLayoutBuf, sizeof(chLayoutBuf));
    snprintf(args, sizeof(args),
             "time_base=%d/%d:sample_rate=%d:sample_fmt=%s:channel_layout=%s",
             in.fmtCtx->streams[in.streamIdx]->time_base.num,
             in.fmtCtx->streams[in.streamIdx]->time_base.den,
             in.decCtx->sample_rate,
             av_get_sample_fmt_name(in.decCtx->sample_fmt),
             chLayoutBuf);

    AVFilterContext *src = nullptr;
    const AVFilter *abuffer = avfilter_get_by_name("abuffer");
    QByteArray name = QStringLiteral("in%1").arg(index).toUtf8();
    if (avfilter_graph_create_filter(&src, abuffer, name.constData(), args, nullptr, graph) < 0) {
        return nullptr;
    }
    return src;
}

AVFilterContext *createBufferSink(AVFilterGraph *graph)
{
    const AVFilter *abuffersink = avfilter_get_by_name("abuffersink");
    AVFilterContext *sink = nullptr;
    if (avfilter_graph_create_filter(&sink, abuffersink, "out", nullptr, nullptr, graph) < 0) {
        return nullptr;
    }
    const AVSampleFormat out_sample_fmts[] = { OUTPUT_SAMPLE_FMT, AV_SAMPLE_FMT_NONE };
    const int out_sample_rates[] = { OUTPUT_SAMPLE_RATE, -1 };
    av_opt_set_int_list(sink, "sample_fmts", out_sample_fmts, AV_SAMPLE_FMT_NONE, AV_OPT_SEARCH_CHILDREN);
    av_opt_set(sink, "ch_layouts", "stereo", AV_OPT_SEARCH_CHILDREN);
    av_opt_set_int_list(sink, "sample_rates", out_sample_rates, -1, AV_OPT_SEARCH_CHILDREN);
    return sink;
}

bool openOutputWav(const QString &outputPath,
                   AVFormatContext *&fmtCtx,
                   AVCodecContext *&encCtx,
                   AVStream *&stream)
{
    if (avformat_alloc_output_context2(&fmtCtx, nullptr, "wav",
                                        outputPath.toUtf8().constData()) < 0 || !fmtCtx) {
        return false;
    }

    const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_PCM_S16LE);
    if (!codec) return false;

    stream = avformat_new_stream(fmtCtx, nullptr);
    if (!stream) return false;

    encCtx = avcodec_alloc_context3(codec);
    if (!encCtx) return false;
    encCtx->sample_fmt = OUTPUT_SAMPLE_FMT;
    encCtx->sample_rate = OUTPUT_SAMPLE_RATE;
    av_channel_layout_from_string(&encCtx->ch_layout, "stereo");
    encCtx->time_base = AVRational{1, OUTPUT_SAMPLE_RATE};
    if (fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
        encCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }
    if (avcodec_open2(encCtx, codec, nullptr) < 0) return false;
    if (avcodec_parameters_from_context(stream->codecpar, encCtx) < 0) return false;
    stream->time_base = encCtx->time_base;

    if (avio_open(&fmtCtx->pb, outputPath.toUtf8().constData(), AVIO_FLAG_WRITE) < 0) return false;
    if (avformat_write_header(fmtCtx, nullptr) < 0) return false;
    return true;
}

bool encodeAndWrite(AVFormatContext *fmtCtx, AVCodecContext *encCtx, AVStream *stream, AVFrame *frame)
{
    if (avcodec_send_frame(encCtx, frame) < 0) return false;
    AVPacket *pkt = av_packet_alloc();
    bool ok = true;
    while (ok) {
        int ret = avcodec_receive_packet(encCtx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
        if (ret < 0) { ok = false; break; }
        pkt->stream_index = stream->index;
        av_packet_rescale_ts(pkt, encCtx->time_base, stream->time_base);
        if (av_interleaved_write_frame(fmtCtx, pkt) < 0) { ok = false; break; }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    return ok;
}

} // namespace

namespace KisAudioMixer {

bool mixClipsToWav(const QVector<ClipInfo> &clips, const QString &outputPath, int framerate)
{
    if (clips.isEmpty()) return false;

    for (int i = 0; i < clips.size(); ++i) {
        qDebug() << "KisAudioMixer[" << i << "]" << clips[i].filePath
                 << "start=" << clips[i].startFrame << "@" << framerate << "fps"
                 << "in=" << clips[i].inPoint << "dur=" << clips[i].duration
                 << "vol=" << clips[i].volume;
    }

    // 1) Resolve content URIs and open a decoder per clip.
    QVector<Input> inputs(clips.size());
    auto cleanup = [&inputs]() {
        for (auto &in : inputs) {
            if (in.decCtx) avcodec_free_context(&in.decCtx);
            if (in.fmtCtx) avformat_close_input(&in.fmtCtx);
        }
    };

    for (int i = 0; i < clips.size(); ++i) {
        const QString real = resolveContentUri(clips[i].filePath);
        if (real.isEmpty() || !openDecoder(real, inputs[i])) {
            qWarning() << "KisAudioMixer: failed to open clip" << clips[i].filePath;
            cleanup();
            return false;
        }
    }

    // 2) Build the filter graph from the same string the desktop CLI uses.
    AVFilterGraph *graph = avfilter_graph_alloc();
    if (!graph) { cleanup(); return false; }

    const QString graphStr = buildFilterGraphString(clips, framerate);
    AVFilterInOut *gInputs = nullptr;
    AVFilterInOut *gOutputs = nullptr;
    if (avfilter_graph_parse2(graph, graphStr.toUtf8().constData(), &gInputs, &gOutputs) < 0) {
        qWarning() << "KisAudioMixer: avfilter_graph_parse2 failed for" << graphStr;
        avfilter_graph_free(&graph);
        cleanup();
        return false;
    }

    // Link an abuffer source per input to the parsed graph's [inN] ports.
    for (int i = 0; i < clips.size(); ++i) {
        inputs[i].bufferSrc = createBufferSource(graph, inputs[i], i);
        if (!inputs[i].bufferSrc) {
            qWarning() << "KisAudioMixer: failed to create abuffer" << i;
            avfilter_inout_free(&gInputs);
            avfilter_inout_free(&gOutputs);
            avfilter_graph_free(&graph);
            cleanup();
            return false;
        }
    }
    // gInputs is a linked list of the [inN] labels the graph needs filled.
    for (AVFilterInOut *it = gInputs; it; it = it->next) {
        // Match by name -> which abuffer to wire.
        int idx = -1;
        if (sscanf(it->name, "in%d", &idx) == 1 && idx >= 0 && idx < inputs.size()) {
            if (avfilter_link(inputs[idx].bufferSrc, 0, it->filter_ctx, it->pad_idx) < 0) {
                qWarning() << "KisAudioMixer: avfilter_link input" << idx << "failed";
                avfilter_inout_free(&gInputs);
                avfilter_inout_free(&gOutputs);
                avfilter_graph_free(&graph);
                cleanup();
                return false;
            }
        }
    }

    AVFilterContext *sink = createBufferSink(graph);
    if (!sink || !gOutputs
        || avfilter_link(gOutputs->filter_ctx, gOutputs->pad_idx, sink, 0) < 0) {
        qWarning() << "KisAudioMixer: failed to wire buffersink";
        avfilter_inout_free(&gInputs);
        avfilter_inout_free(&gOutputs);
        avfilter_graph_free(&graph);
        cleanup();
        return false;
    }

    avfilter_inout_free(&gInputs);
    avfilter_inout_free(&gOutputs);

    if (avfilter_graph_config(graph, nullptr) < 0) {
        qWarning() << "KisAudioMixer: avfilter_graph_config failed";
        avfilter_graph_free(&graph);
        cleanup();
        return false;
    }

    // 3) Open WAV output and its encoder.
    AVFormatContext *outFmt = nullptr;
    AVCodecContext *encCtx = nullptr;
    AVStream *outStream = nullptr;
    if (!openOutputWav(outputPath, outFmt, encCtx, outStream)) {
        qWarning() << "KisAudioMixer: failed to open output" << outputPath;
        if (outFmt) { if (outFmt->pb) avio_closep(&outFmt->pb); avformat_free_context(outFmt); }
        if (encCtx) avcodec_free_context(&encCtx);
        avfilter_graph_free(&graph);
        cleanup();
        return false;
    }

    // 4) Pump packets from inputs through decoders + filter graph, then encode.
    AVPacket *pkt = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    AVFrame *filteredFrame = av_frame_alloc();
    bool ok = true;

    auto pumpInput = [&](int i) {
        Input &in = inputs[i];
        if (in.eof) return true;
        int ret = av_read_frame(in.fmtCtx, pkt);
        if (ret == AVERROR_EOF || ret < 0) {
            // Flush decoder, then signal EOF to buffer source.
            avcodec_send_packet(in.decCtx, nullptr);
            while (avcodec_receive_frame(in.decCtx, frame) == 0) {
                av_buffersrc_add_frame_flags(in.bufferSrc, frame, AV_BUFFERSRC_FLAG_KEEP_REF);
                av_frame_unref(frame);
            }
            av_buffersrc_add_frame_flags(in.bufferSrc, nullptr, 0);
            in.eof = true;
            return true;
        }
        if (pkt->stream_index == in.streamIdx) {
            if (avcodec_send_packet(in.decCtx, pkt) == 0) {
                while (avcodec_receive_frame(in.decCtx, frame) == 0) {
                    int bret = av_buffersrc_add_frame_flags(in.bufferSrc, frame, AV_BUFFERSRC_FLAG_KEEP_REF);
                    av_frame_unref(frame);
                    if (bret == AVERROR_EOF) {
                        // Downstream (e.g. atrim) has finished; stop feeding this input.
                        in.eof = true;
                        break;
                    }
                    if (bret < 0) return false;
                }
            }
        }
        av_packet_unref(pkt);
        return true;
    };

    // Feed a few packets from each input, then drain the sink; repeat until all EOF.
    int allEof = 0;
    while (ok && allEof < inputs.size()) {
        allEof = 0;
        for (int i = 0; i < inputs.size(); ++i) {
            if (inputs[i].eof) { allEof++; continue; }
            if (!pumpInput(i)) { ok = false; break; }
        }
        // Drain any available filtered frames.
        while (ok) {
            int ret = av_buffersink_get_frame(sink, filteredFrame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) { ok = false; break; }
            if (!encodeAndWrite(outFmt, encCtx, outStream, filteredFrame)) { ok = false; }
            av_frame_unref(filteredFrame);
        }
    }

    // Final drain
    if (ok) {
        while (true) {
            int ret = av_buffersink_get_frame(sink, filteredFrame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
            if (ret < 0) { ok = false; break; }
            if (!encodeAndWrite(outFmt, encCtx, outStream, filteredFrame)) { ok = false; }
            av_frame_unref(filteredFrame);
        }
    }
    // Flush encoder
    if (ok) encodeAndWrite(outFmt, encCtx, outStream, nullptr);
    av_write_trailer(outFmt);

    // Cleanup
    av_frame_free(&filteredFrame);
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avio_closep(&outFmt->pb);
    avformat_free_context(outFmt);
    avcodec_free_context(&encCtx);
    avfilter_graph_free(&graph);
    cleanup();

    if (!ok) {
        qWarning() << "KisAudioMixer: mix failed during pump/encode";
        return false;
    }
    qDebug() << "KisAudioMixer: wrote" << outputPath;
    return true;
}

}

#endif // Q_OS_ANDROID
