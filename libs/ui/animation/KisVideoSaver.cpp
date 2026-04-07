/*
 *  SPDX-FileCopyrightText: 2016 Dmitry Kazakov <dimula73@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisVideoSaver.h"

#include <QDebug>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QProgressDialog>
#include <QEventLoop>
#include <QTemporaryFile>
#include <QTemporaryDir>
#include <QTime>

#include <KisDocument.h>
#include <kis_image.h>
#include <kis_image_animation_interface.h>
#include <kis_time_span.h>
#include <KoColorSpace.h>
#include <KoColorSpaceRegistry.h>
#include <KoColorModelStandardIds.h>
#include <KoResourcePaths.h>
#include "kis_config.h"
#include "KisAnimationRenderingOptions.h"
#include "animation/KisFFMpegWrapper.h"
#include "audio/KisAudioTrackModel.h"
#include "audio/KisAudioTrack.h"
#include "audio/KisAudioClip.h"

#include <QStandardPaths>
#include <QDir>

#include "KisPart.h"

KisAnimationVideoSaver::KisAnimationVideoSaver(KisDocument *doc, bool batchMode)
    : m_image(doc->image())
    , m_doc(doc)
    , m_batchMode(batchMode)
{
}

KisAnimationVideoSaver::~KisAnimationVideoSaver()
{
}

KisImageSP KisAnimationVideoSaver::image()
{
    return m_image;
}

KisImportExportErrorCode KisAnimationVideoSaver::encode(const QString &savedFilesMask, const KisAnimationRenderingOptions &options)
{
    if (!QFileInfo(options.ffmpegPath).exists()) {
        m_doc->setErrorMessage(i18n("ffmpeg could not be found at %1", options.ffmpegPath));
        return ImportExportCodes::Failure;
    }

    KisImportExportErrorCode resultOuter = ImportExportCodes::OK;

    KisImageAnimationInterface *animation = m_image->animationInterface();

    const int sequenceStart = options.sequenceStart;
    const KisTimeSpan clipRange = KisTimeSpan::fromTimeToTime(options.firstFrame,
                                                              options.lastFrame);

     // export dimensions could be off a little bit, so the last force option tweaks the pixels for the export to work
    const QString exportDimensions =
        QString("scale=w=")
            .append(QString::number(options.width))
            .append(":h=")
            .append(QString::number(options.height))
            .append(":flags=")
            .append(options.scaleFilter);
            //.append(":force_original_aspect_ratio=decrease"); HOTFIX for even:odd dimension images.

    const QString resultFile = options.resolveAbsoluteVideoFilePath();
    const QFileInfo resultFileInfo(resultFile);  
    const QDir videoDir(resultFileInfo.absolutePath());

    const QString suffix = resultFileInfo.suffix().toLower();
    const QString palettePath = videoDir.filePath("KritaTempPalettegen_\%06d.png");

    QStringList additionalOptionsList = options.customFFMpegOptions.split(' ', Qt::SkipEmptyParts);

    QScopedPointer<KisFFMpegWrapper> ffmpegWrapper(new KisFFMpegWrapper(this));
    
    {
        QStringList paletteArgs;
        QStringList simpleFilterArgs;
        QStringList complexFilterArgs;
        QStringList args;
        
        args << "-y" // Auto Confirm...
             << "-r" << QString::number(options.frameRate) // Frame rate for video...
             << "-start_number" << QString::number(sequenceStart) << "-start_number_range" << "1"
             << "-i" << savedFilesMask; // Input frame(s) file mask..

        const int lavfiOptionsIndex = additionalOptionsList.indexOf("-lavfi");

        if ( lavfiOptionsIndex != -1 ) {
            complexFilterArgs << additionalOptionsList.takeAt(lavfiOptionsIndex + 1);

            additionalOptionsList.removeAt( lavfiOptionsIndex );
        }                  
      
        if ( options.videoMimeType == "image/gif" ) {
            paletteArgs << "-r" << QString::number(options.frameRate)
                        << "-start_number" << QString::number(sequenceStart) << "-start_number_range" << "1"
                        << "-i" << savedFilesMask;
            
            const int paletteOptionsIndex = additionalOptionsList.indexOf("-palettegen");
            QString palettegenString = "palettegen";
            
            if ( paletteOptionsIndex != -1 ) {
                palettegenString = additionalOptionsList.takeAt(paletteOptionsIndex + 1);

                additionalOptionsList.removeAt( paletteOptionsIndex );
            }
                        
            if (m_image->width() != options.width || m_image->height() != options.height) {
                paletteArgs << "-vf" << (exportDimensions + "," + palettegenString );
            } else {
                paletteArgs << "-vf" << palettegenString;
            }
                 
            paletteArgs << "-y" << palettePath;

            QStringList ffmpegArgs;
            ffmpegArgs << "-v" << "debug"
                         << paletteArgs;

            KisFFMpegWrapperSettings ffmpegSettings;
            ffmpegSettings.args = ffmpegArgs;
            ffmpegSettings.processPath = options.ffmpegPath;

            ffmpegSettings.progressIndeterminate = true;
            ffmpegSettings.progressMessage = i18nc("Animation export dialog for palette exporting. arg1: file-suffix",
                                               "Creating palette for %1 file format.", "[suffix]");
            ffmpegSettings.logPath = QDir::tempPath() + QDir::separator() + "krita" + QDir::separator() + "ffmpeg.log";
            
            KisImportExportErrorCode result = ffmpegWrapper->start(ffmpegSettings);

            if (!result.isOk()) {
                return result;
            }
            
            if (lavfiOptionsIndex == -1) {
                complexFilterArgs << "[0:v][1:v] paletteuse";
            }
            
            args << "-i" << palettePath;

            // We need to kill the process so we can reuse it later down the chain. BUG:446320
            ffmpegWrapper->reset();
        }
        
        // Collect audible audio clips with timing info from the track model
        struct ExportClipInfo {
            QString filePath;
            qreal volume;
            int startFrame;
            qreal inPoint;
            qreal duration;
        };
        QVector<ExportClipInfo> audibleClips;
        KisAudioTrackModel *audioModel = m_doc->audioTrackModel();
        for (int t = 0; t < audioModel->trackCount(); ++t) {
            if (!audioModel->isTrackAudible(t)) continue;
            KisAudioTrack *track = audioModel->track(t);
            for (int c = 0; c < track->clipCount(); ++c) {
                KisAudioClip *clip = track->clip(c);
                QFileInfo fi(clip->sourceFilePath());
                if (fi.exists()) {
                    audibleClips.append({fi.absoluteFilePath(), track->volume(),
                                         clip->timelineStartFrame(),
                                         clip->inPointSeconds(), clip->durationSeconds()});
                }
            }
        }

        if (options.includeAudio && !audibleClips.isEmpty()) {
            // Mix all clips into a single temp WAV using FFmpeg,
            // applying per-clip delay (timelineStartFrame) and volume.
            QFileInfo audioFileInfo(audibleClips.first().filePath);
            QString ffmpegPath = QStandardPaths::findExecutable("ffmpeg");
            if (!ffmpegPath.isEmpty()) {
                QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
                QString mixFile = QDir(tempDir).filePath("krita_export_audio_mix.wav");
                int fps = animation->framerate();

                QStringList mixArgs;
                for (const ExportClipInfo &ci : audibleClips) {
                    mixArgs << "-i" << ci.filePath;
                }

                QString filterGraph;
                QStringList mixInputs;
                for (int i = 0; i < audibleClips.size(); ++i) {
                    const ExportClipInfo &ci = audibleClips[i];
                    int delayMs = qRound(ci.startFrame * 1000.0 / fps);
                    QString label = QString("a%1").arg(i);

                    QString filters;
                    if (ci.inPoint > 0.0 || ci.duration > 0.0) {
                        filters += "atrim=";
                        if (ci.inPoint > 0.0) {
                            filters += QString("start=%1").arg(ci.inPoint);
                        }
                        if (ci.duration > 0.0) {
                            qreal endTime = ci.inPoint + ci.duration;
                            filters += QString("%1end=%2").arg(ci.inPoint > 0.0 ? ":" : "").arg(endTime);
                        }
                        filters += ",asetpts=PTS-STARTPTS";
                    }
                    if (delayMs > 0) {
                        if (!filters.isEmpty()) filters += ",";
                        filters += QString("adelay=%1|%1").arg(delayMs);
                    }
                    if (!qFuzzyCompare(ci.volume, 1.0)) {
                        if (!filters.isEmpty()) filters += ",";
                        filters += QString("volume=%1").arg(ci.volume);
                    }

                    if (!filters.isEmpty()) {
                        filterGraph += QString("[%1]%2[%3]; ").arg(i).arg(filters).arg(label);
                        mixInputs << QString("[%1]").arg(label);
                    } else {
                        mixInputs << QString("[%1]").arg(i);
                    }
                }
                filterGraph += mixInputs.join("")
                    + QString("amix=inputs=%1:duration=longest:normalize=0").arg(audibleClips.size());

                mixArgs << "-filter_complex" << filterGraph
                        << "-ac" << "2" << "-y" << mixFile;

                QProcess ffmpegMix;
                ffmpegMix.start(ffmpegPath, mixArgs);
                if (ffmpegMix.waitForFinished(30000)) {
                    QFileInfo mixInfo(mixFile);
                    if (mixInfo.exists() && mixInfo.size() > 44) {
                        audioFileInfo = mixInfo;
                    }
                } else {
                    ffmpegMix.kill();
                }
            }

            const int msecPerFrame = (1000 / animation->framerate());
            const int msecStart = msecPerFrame * clipRange.start();
            const int msecDuration = msecPerFrame * clipRange.duration();

            const QTime startTime = QTime::fromMSecsSinceStartOfDay(msecStart);
            const QTime durationTime = QTime::fromMSecsSinceStartOfDay(msecDuration);
            const QString ffmpegTimeFormat = QStringLiteral("H:m:s.zzz");

            args << "-ss" << QLocale::c().toString(startTime, ffmpegTimeFormat);
            args << "-t" << QLocale::c().toString(durationTime, ffmpegTimeFormat);
            args << "-i" << audioFileInfo.absoluteFilePath();
        }
      
        // if we are exporting out at a different image size, we apply scaling filter
        // export options HAVE to go after input options, so make sure this is after the audio import
        if (m_image->width() != options.width || m_image->height() != options.height) {
            simpleFilterArgs << exportDimensions;
        }

        if ( !complexFilterArgs.isEmpty() ) { 
            args << "-lavfi" << (!simpleFilterArgs.isEmpty() ? simpleFilterArgs.join(",").append("[0:v];"):"") + complexFilterArgs.join(";");
        } else if ( !simpleFilterArgs.isEmpty() ) {
            args << "-vf" << simpleFilterArgs.join(",");
        }
        
        args << additionalOptionsList;

        dbgFile << "savedFilesMask" << savedFilesMask
                << "save files offset" << sequenceStart
                << "start" << QString::number(clipRange.start()) 
                << "duration" << clipRange.duration();


        KisFFMpegWrapperSettings ffmpegSettings;
        ffmpegSettings.processPath = options.ffmpegPath;
        ffmpegSettings.args = args;
        ffmpegSettings.outputFile = resultFile;
        ffmpegSettings.totalFrames = clipRange.duration();
        ffmpegSettings.logPath = QDir::tempPath() + QDir::separator() + "krita" + QDir::separator() + "ffmpeg.log";
        ffmpegSettings.progressMessage = i18nc("Animation export dialog for tracking ffmpeg progress. arg1: file-suffix, arg2: progress frame number, arg3: totalFrameCount.",
                                               "Creating desired %1 file: %2/%3 frames.", "[suffix]", "[progress]", "[framecount]");

        resultOuter = ffmpegWrapper->start(ffmpegSettings);
    }
     

    return resultOuter;
}

KisImportExportErrorCode KisAnimationVideoSaver::convert(KisDocument *document, const QString &savedFilesMask, const KisAnimationRenderingOptions &options, bool batchMode)
{
    KisAnimationVideoSaver videoSaver(document, batchMode);
    KisImportExportErrorCode res = videoSaver.encode(savedFilesMask, options);
    return res;
}
