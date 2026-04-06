/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioTrack.h"
#include "KisAudioClip.h"

#include <QtMath>

KisAudioTrack::KisAudioTrack(const QString &name, QObject *parent)
    : QObject(parent)
    , m_name(name)
{
}

KisAudioTrack::~KisAudioTrack()
{
    qDeleteAll(m_clips);
}

QString KisAudioTrack::name() const
{
    return m_name;
}

void KisAudioTrack::setName(const QString &name)
{
    if (m_name != name) {
        m_name = name;
        Q_EMIT sigTrackPropertyChanged();
    }
}

qreal KisAudioTrack::volume() const
{
    return m_volume;
}

void KisAudioTrack::setVolume(qreal volume)
{
    volume = qBound(0.0, volume, 1.0);
    if (!qFuzzyCompare(m_volume, volume)) {
        m_volume = volume;
        Q_EMIT sigTrackPropertyChanged();
    }
}

bool KisAudioTrack::isMuted() const
{
    return m_muted;
}

void KisAudioTrack::setMuted(bool muted)
{
    if (m_muted != muted) {
        m_muted = muted;
        Q_EMIT sigTrackPropertyChanged();
    }
}

bool KisAudioTrack::isSolo() const
{
    return m_solo;
}

void KisAudioTrack::setSolo(bool solo)
{
    if (m_solo != solo) {
        m_solo = solo;
        Q_EMIT sigTrackPropertyChanged();
    }
}

int KisAudioTrack::clipCount() const
{
    return m_clips.size();
}

KisAudioClip *KisAudioTrack::clip(int index) const
{
    if (index >= 0 && index < m_clips.size()) {
        return m_clips[index];
    }
    return nullptr;
}

QVector<KisAudioClip *> KisAudioTrack::clips() const
{
    return m_clips;
}

KisAudioClip *KisAudioTrack::clipById(const QUuid &id) const
{
    for (KisAudioClip *clip : m_clips) {
        if (clip->id() == id) {
            return clip;
        }
    }
    return nullptr;
}

void KisAudioTrack::addClip(KisAudioClip *clip)
{
    if (!clip) return;

    clip->setParent(this);
    connectClip(clip);
    m_clips.append(clip);
    Q_EMIT sigClipAdded(clip);
}

bool KisAudioTrack::removeClip(const QUuid &id)
{
    for (int i = 0; i < m_clips.size(); ++i) {
        if (m_clips[i]->id() == id) {
            KisAudioClip *clip = m_clips.takeAt(i);
            Q_EMIT sigClipRemoved(id);
            delete clip;
            return true;
        }
    }
    return false;
}

KisAudioClip *KisAudioTrack::takeClip(const QUuid &id)
{
    for (int i = 0; i < m_clips.size(); ++i) {
        if (m_clips[i]->id() == id) {
            KisAudioClip *clip = m_clips.takeAt(i);
            clip->setParent(nullptr);
            Q_EMIT sigClipRemoved(id);
            return clip;
        }
    }
    return nullptr;
}

bool KisAudioTrack::moveClip(const QUuid &id, int newStartFrame)
{
    KisAudioClip *c = clipById(id);
    if (!c) return false;

    c->setTimelineStartFrame(newStartFrame);
    return true;
}

KisAudioClip *KisAudioTrack::splitClipAtFrame(const QUuid &id, int splitFrame, int framerate)
{
    KisAudioClip *original = clipById(id);
    if (!original || framerate <= 0) return nullptr;

    const int clipStart = original->timelineStartFrame();
    if (splitFrame <= clipStart) return nullptr;

    const qreal clipDuration = original->durationSeconds();
    const qreal splitOffsetSeconds = static_cast<qreal>(splitFrame - clipStart) / framerate;

    // If clip has a finite duration, the split must be within it
    if (clipDuration > 0.0 && splitOffsetSeconds >= clipDuration) return nullptr;

    // Create the second half
    const qreal newInPoint = original->inPointSeconds() + splitOffsetSeconds;
    const qreal newDuration = (clipDuration > 0.0) ? (clipDuration - splitOffsetSeconds) : 0.0;

    KisAudioClip *secondHalf = new KisAudioClip(
        original->sourceFilePath(),
        splitFrame,
        newInPoint,
        newDuration,
        this);

    // Shorten the original
    original->setDurationSeconds(splitOffsetSeconds);

    connectClip(secondHalf);
    m_clips.append(secondHalf);
    Q_EMIT sigClipAdded(secondHalf);

    return secondHalf;
}

KisAudioTrack *KisAudioTrack::clone(QObject *parent) const
{
    KisAudioTrack *copy = new KisAudioTrack(m_name, parent);
    copy->m_volume = m_volume;
    copy->m_muted = m_muted;
    copy->m_solo = m_solo;

    for (const KisAudioClip *clip : m_clips) {
        copy->addClip(clip->clone(copy));
    }
    return copy;
}

void KisAudioTrack::connectClip(KisAudioClip *clip)
{
    connect(clip, &KisAudioClip::sigChanged, this, &KisAudioTrack::sigClipChanged);
}
