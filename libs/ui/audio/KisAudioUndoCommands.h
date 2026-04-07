/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_UNDO_COMMANDS_H
#define KIS_AUDIO_UNDO_COMMANDS_H

#include "kundo2command.h"
#include <QUuid>
#include <kritaui_export.h>

class KisAudioTrackModel;
class KisAudioTrack;
class KisAudioClip;

/**
 * @brief Undo command for adding an audio track.
 * Redo adds the track; undo removes it.
 */
class KRITAUI_EXPORT KisAddAudioTrackCommand : public KUndo2Command
{
public:
    KisAddAudioTrackCommand(KisAudioTrackModel *model,
                            KisAudioTrack *track,
                            KUndo2Command *parent = nullptr);
    ~KisAddAudioTrackCommand() override;

    void redo() override;
    void undo() override;

private:
    KisAudioTrackModel *m_model;
    KisAudioTrack *m_track;
    bool m_ownsTrack {false};
};

/**
 * @brief Undo command for removing an audio track.
 * Redo removes the track; undo re-adds it at the original index.
 */
class KRITAUI_EXPORT KisRemoveAudioTrackCommand : public KUndo2Command
{
public:
    KisRemoveAudioTrackCommand(KisAudioTrackModel *model,
                               int trackIndex,
                               KUndo2Command *parent = nullptr);
    ~KisRemoveAudioTrackCommand() override;

    void redo() override;
    void undo() override;

private:
    KisAudioTrackModel *m_model;
    KisAudioTrack *m_track {nullptr};
    int m_trackIndex;
    bool m_ownsTrack {false};
};

/**
 * @brief Undo command for toggling track mute state.
 */
class KRITAUI_EXPORT KisMuteAudioTrackCommand : public KUndo2Command
{
public:
    KisMuteAudioTrackCommand(KisAudioTrack *track,
                             bool muted,
                             KUndo2Command *parent = nullptr);

    void redo() override;
    void undo() override;

private:
    KisAudioTrack *m_track;
    bool m_before;
    bool m_after;
};

/**
 * @brief Undo command for changing track volume.
 */
class KRITAUI_EXPORT KisAudioTrackVolumeCommand : public KUndo2Command
{
public:
    KisAudioTrackVolumeCommand(KisAudioTrack *track,
                               qreal volume,
                               KUndo2Command *parent = nullptr);

    void redo() override;
    void undo() override;

    int id() const override;
    bool mergeWith(const KUndo2Command *other) override;

private:
    KisAudioTrack *m_track;
    qreal m_before;
    qreal m_after;
};

/**
 * @brief Undo command for trimming an audio clip (adjusting in/out points).
 */
class KRITAUI_EXPORT KisTrimAudioClipCommand : public KUndo2Command
{
public:
    KisTrimAudioClipCommand(KisAudioClip *clip,
                            int oldStartFrame, int newStartFrame,
                            qreal oldInPoint, qreal newInPoint,
                            qreal oldDuration, qreal newDuration,
                            KUndo2Command *parent = nullptr);

    void redo() override;
    void undo() override;

private:
    KisAudioClip *m_clip;
    int m_oldStartFrame, m_newStartFrame;
    qreal m_oldInPoint, m_newInPoint;
    qreal m_oldDuration, m_newDuration;
};

/**
 * @brief Undo command for moving an audio clip (same-track or cross-track).
 */
class KRITAUI_EXPORT KisMoveAudioClipCommand : public KUndo2Command
{
public:
    KisMoveAudioClipCommand(KisAudioTrack *sourceTrack,
                            KisAudioTrack *targetTrack,
                            const QUuid &clipId,
                            int oldFrame,
                            int newFrame,
                            KUndo2Command *parent = nullptr);

    void redo() override;
    void undo() override;

private:
    void moveClip(KisAudioTrack *from, KisAudioTrack *to, int frame);

    KisAudioTrack *m_sourceTrack;
    KisAudioTrack *m_targetTrack;
    QUuid m_clipId;
    int m_oldFrame;
    int m_newFrame;
};

#endif // KIS_AUDIO_UNDO_COMMANDS_H
