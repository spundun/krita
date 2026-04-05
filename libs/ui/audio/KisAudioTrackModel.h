/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_TRACK_MODEL_H
#define KIS_AUDIO_TRACK_MODEL_H

#include <QObject>
#include <QVector>

#include <kritaui_export.h>

class KisAudioTrack;
class KisAudioClip;

/**
 * @brief KisAudioTrackModel manages the collection of audio tracks for a document.
 *
 * This is the top-level container for multi-track audio data. It owns the tracks
 * and provides solo logic: when any track is soloed, only soloed tracks are
 * considered audible.
 */
class KRITAUI_EXPORT KisAudioTrackModel : public QObject
{
    Q_OBJECT

public:
    explicit KisAudioTrackModel(QObject *parent = nullptr);
    ~KisAudioTrackModel() override;

    int trackCount() const;
    KisAudioTrack *track(int index) const;
    QVector<KisAudioTrack *> tracks() const;

    bool isEmpty() const;

    /**
     * @brief Add a track. Takes ownership.
     */
    void addTrack(KisAudioTrack *track);

    /**
     * @brief Remove and delete the track at the given index.
     * @return true if the index was valid.
     */
    bool removeTrack(int index);

    /**
     * @brief Remove the track at the given index without deleting it.
     * Caller takes ownership. Used by undo commands.
     */
    KisAudioTrack *takeTrack(int index);

    /**
     * @brief Insert a track at a specific index. Takes ownership.
     */
    void insertTrack(int index, KisAudioTrack *track);

    /**
     * @brief Move a track from one index to another.
     */
    bool moveTrack(int from, int to);

    /**
     * @brief Returns true if any track has solo enabled.
     */
    bool hasSoloedTrack() const;

    /**
     * @brief Returns whether a track should be audible, considering mute and solo state.
     *
     * A track is audible if:
     * - It is not muted, AND
     * - Either no track is soloed, or this track is soloed.
     */
    bool isTrackAudible(int index) const;

    /**
     * @brief Remove all tracks.
     */
    void clear();

    /**
     * @brief Create a deep copy of this model with new UUIDs.
     */
    KisAudioTrackModel *clone(QObject *parent = nullptr) const;

Q_SIGNALS:
    void sigTrackAdded(int index);
    void sigTrackRemoved(int index);
    void sigTracksChanged();

private:
    void connectTrack(KisAudioTrack *track);

    QVector<KisAudioTrack *> m_tracks;
};

#endif // KIS_AUDIO_TRACK_MODEL_H
