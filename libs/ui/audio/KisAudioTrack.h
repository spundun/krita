/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_TRACK_H
#define KIS_AUDIO_TRACK_H

#include <QObject>
#include <QString>
#include <QVector>
#include <QUuid>

#include <kritaui_export.h>

class KisAudioClip;

/**
 * @brief KisAudioTrack represents a single audio track in the animation timeline.
 *
 * A track has a name, volume, mute/solo state, and contains an ordered list
 * of audio clips. The track owns its clips.
 */
class KRITAUI_EXPORT KisAudioTrack : public QObject
{
    Q_OBJECT

public:
    explicit KisAudioTrack(const QString &name = QString(), QObject *parent = nullptr);
    ~KisAudioTrack() override;

    QString name() const;
    void setName(const QString &name);

    qreal volume() const;
    void setVolume(qreal volume);

    bool isMuted() const;
    void setMuted(bool muted);

    bool isSolo() const;
    void setSolo(bool solo);

    int clipCount() const;
    KisAudioClip *clip(int index) const;
    QVector<KisAudioClip *> clips() const;

    /**
     * @brief Find a clip by its UUID.
     * @return The clip, or nullptr if not found.
     */
    KisAudioClip *clipById(const QUuid &id) const;

    /**
     * @brief Add a clip to this track. Takes ownership.
     */
    void addClip(KisAudioClip *clip);

    /**
     * @brief Remove a clip by UUID. The clip is deleted.
     * @return true if the clip was found and removed.
     */
    bool removeClip(const QUuid &id);

    /**
     * @brief Remove a clip by UUID without deleting it. Caller takes ownership.
     * @return The clip, or nullptr if not found.
     */
    KisAudioClip *takeClip(const QUuid &id);

    /**
     * @brief Move a clip to a new timeline start frame.
     * @return true if the clip was found.
     */
    bool moveClip(const QUuid &id, int newStartFrame);

    /**
     * @brief Split a clip at the given frame, creating two clips.
     *
     * The original clip is shortened to end at splitFrame, and a new clip
     * is created starting at splitFrame with the remaining duration.
     *
     * @param id The clip to split.
     * @param splitFrame The frame at which to split.
     * @param framerate The document framerate (needed to convert frames to seconds).
     * @return The newly created clip, or nullptr if the split is invalid.
     */
    KisAudioClip *splitClipAtFrame(const QUuid &id, int splitFrame, int framerate);

    /**
     * @brief Create a deep copy of this track with new UUIDs for all clips.
     */
    KisAudioTrack *clone(QObject *parent = nullptr) const;

Q_SIGNALS:
    void sigClipAdded(KisAudioClip *clip);
    void sigClipRemoved(const QUuid &clipId);
    void sigClipChanged();
    void sigTrackPropertyChanged();

private:
    void connectClip(KisAudioClip *clip);

    QString m_name;
    qreal m_volume {1.0};
    bool m_muted {false};
    bool m_solo {false};
    QVector<KisAudioClip *> m_clips;
};

#endif // KIS_AUDIO_TRACK_H
