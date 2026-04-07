/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioUndoCommands.h"
#include "KisAudioTrackModel.h"
#include "KisAudioTrack.h"
#include "KisAudioClip.h"

#include <klocalizedstring.h>
#include "kis_command_ids.h"

// --- KisAddAudioTrackCommand ---

KisAddAudioTrackCommand::KisAddAudioTrackCommand(KisAudioTrackModel *model,
                                                 KisAudioTrack *track,
                                                 KUndo2Command *parent)
    : KUndo2Command(kundo2_i18n("Add Audio Track"), parent)
    , m_model(model)
    , m_track(track)
{
}

KisAddAudioTrackCommand::~KisAddAudioTrackCommand()
{
    if (m_ownsTrack) {
        delete m_track;
    }
}

void KisAddAudioTrackCommand::redo()
{
    KUndo2Command::redo();
    m_model->addTrack(m_track);
    m_ownsTrack = false;
}

void KisAddAudioTrackCommand::undo()
{
    KUndo2Command::undo();
    // Find and take the track without deleting it
    for (int i = 0; i < m_model->trackCount(); ++i) {
        if (m_model->track(i) == m_track) {
            m_model->takeTrack(i);
            break;
        }
    }
    m_ownsTrack = true;
}

// --- KisRemoveAudioTrackCommand ---

KisRemoveAudioTrackCommand::KisRemoveAudioTrackCommand(KisAudioTrackModel *model,
                                                       int trackIndex,
                                                       KUndo2Command *parent)
    : KUndo2Command(kundo2_i18n("Remove Audio Track"), parent)
    , m_model(model)
    , m_trackIndex(trackIndex)
{
}

KisRemoveAudioTrackCommand::~KisRemoveAudioTrackCommand()
{
    if (m_ownsTrack) {
        delete m_track;
    }
}

void KisRemoveAudioTrackCommand::redo()
{
    KUndo2Command::redo();
    m_track = m_model->takeTrack(m_trackIndex);
    m_ownsTrack = true;
}

void KisRemoveAudioTrackCommand::undo()
{
    KUndo2Command::undo();
    m_model->insertTrack(m_trackIndex, m_track);
    m_ownsTrack = false;
}

// --- KisMuteAudioTrackCommand ---

KisMuteAudioTrackCommand::KisMuteAudioTrackCommand(KisAudioTrack *track,
                                                   bool muted,
                                                   KUndo2Command *parent)
    : KUndo2Command(kundo2_i18n("Toggle Audio Track Mute"), parent)
    , m_track(track)
    , m_before(track->isMuted())
    , m_after(muted)
{
}

void KisMuteAudioTrackCommand::redo()
{
    KUndo2Command::redo();
    m_track->setMuted(m_after);
}

void KisMuteAudioTrackCommand::undo()
{
    KUndo2Command::undo();
    m_track->setMuted(m_before);
}

// --- KisAudioTrackVolumeCommand ---

KisAudioTrackVolumeCommand::KisAudioTrackVolumeCommand(KisAudioTrack *track,
                                                       qreal volume,
                                                       KUndo2Command *parent)
    : KUndo2Command(kundo2_i18n("Change Audio Track Volume"), parent)
    , m_track(track)
    , m_before(track->volume())
    , m_after(volume)
{
}

void KisAudioTrackVolumeCommand::redo()
{
    KUndo2Command::redo();
    m_track->setVolume(m_after);
}

void KisAudioTrackVolumeCommand::undo()
{
    KUndo2Command::undo();
    m_track->setVolume(m_before);
}

int KisAudioTrackVolumeCommand::id() const
{
    return KisCommandUtils::AudioTrackVolumeCommandId;
}

bool KisAudioTrackVolumeCommand::mergeWith(const KUndo2Command *other)
{
    const KisAudioTrackVolumeCommand *cmd = dynamic_cast<const KisAudioTrackVolumeCommand*>(other);
    if (!cmd || cmd->m_track != m_track) return false;

    m_after = cmd->m_after;
    return true;
}

// --- KisTrimAudioClipCommand ---

KisTrimAudioClipCommand::KisTrimAudioClipCommand(KisAudioClip *clip,
                                                 int oldStartFrame, int newStartFrame,
                                                 qreal oldInPoint, qreal newInPoint,
                                                 qreal oldDuration, qreal newDuration,
                                                 KUndo2Command *parent)
    : KUndo2Command(kundo2_i18n("Trim Audio Clip"), parent)
    , m_clip(clip)
    , m_oldStartFrame(oldStartFrame), m_newStartFrame(newStartFrame)
    , m_oldInPoint(oldInPoint), m_newInPoint(newInPoint)
    , m_oldDuration(oldDuration), m_newDuration(newDuration)
{
}

void KisTrimAudioClipCommand::redo()
{
    KUndo2Command::redo();
    m_clip->setTimelineStartFrame(m_newStartFrame);
    m_clip->setInPointSeconds(m_newInPoint);
    m_clip->setDurationSeconds(m_newDuration);
}

void KisTrimAudioClipCommand::undo()
{
    KUndo2Command::undo();
    m_clip->setTimelineStartFrame(m_oldStartFrame);
    m_clip->setInPointSeconds(m_oldInPoint);
    m_clip->setDurationSeconds(m_oldDuration);
}

// --- KisMoveAudioClipCommand ---

KisMoveAudioClipCommand::KisMoveAudioClipCommand(KisAudioTrack *sourceTrack,
                                                 KisAudioTrack *targetTrack,
                                                 const QUuid &clipId,
                                                 int oldFrame,
                                                 int newFrame,
                                                 KUndo2Command *parent)
    : KUndo2Command(kundo2_i18n("Move Audio Clip"), parent)
    , m_sourceTrack(sourceTrack)
    , m_targetTrack(targetTrack)
    , m_clipId(clipId)
    , m_oldFrame(oldFrame)
    , m_newFrame(newFrame)
{
}

void KisMoveAudioClipCommand::redo()
{
    KUndo2Command::redo();
    moveClip(m_sourceTrack, m_targetTrack, m_newFrame);
}

void KisMoveAudioClipCommand::undo()
{
    KUndo2Command::undo();
    moveClip(m_targetTrack, m_sourceTrack, m_oldFrame);
}

void KisMoveAudioClipCommand::moveClip(KisAudioTrack *from, KisAudioTrack *to, int frame)
{
    if (from == to) {
        from->moveClip(m_clipId, frame);
    } else {
        KisAudioClip *clip = from->takeClip(m_clipId);
        if (clip) {
            clip->setTimelineStartFrame(frame);
            to->addClip(clip);
        }
    }
}
