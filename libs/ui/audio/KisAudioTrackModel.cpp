/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioTrackModel.h"
#include "KisAudioTrack.h"
#include "KisAudioClip.h"

KisAudioTrackModel::KisAudioTrackModel(QObject *parent)
    : QObject(parent)
{
}

KisAudioTrackModel::~KisAudioTrackModel()
{
    qDeleteAll(m_tracks);
}

int KisAudioTrackModel::trackCount() const
{
    return m_tracks.size();
}

KisAudioTrack *KisAudioTrackModel::track(int index) const
{
    if (index >= 0 && index < m_tracks.size()) {
        return m_tracks[index];
    }
    return nullptr;
}

QVector<KisAudioTrack *> KisAudioTrackModel::tracks() const
{
    return m_tracks;
}

bool KisAudioTrackModel::isEmpty() const
{
    return m_tracks.isEmpty();
}

void KisAudioTrackModel::addTrack(KisAudioTrack *track)
{
    if (!track) return;

    track->setParent(this);
    connectTrack(track);
    m_tracks.append(track);
    Q_EMIT sigTrackAdded(m_tracks.size() - 1);
    Q_EMIT sigTracksChanged();
}

bool KisAudioTrackModel::removeTrack(int index)
{
    if (index < 0 || index >= m_tracks.size()) return false;

    KisAudioTrack *track = m_tracks.takeAt(index);
    Q_EMIT sigTrackRemoved(index);
    Q_EMIT sigTracksChanged();
    delete track;
    return true;
}

KisAudioTrack *KisAudioTrackModel::takeTrack(int index)
{
    if (index < 0 || index >= m_tracks.size()) return nullptr;

    KisAudioTrack *track = m_tracks.takeAt(index);
    track->setParent(nullptr);
    Q_EMIT sigTrackRemoved(index);
    Q_EMIT sigTracksChanged();
    return track;
}

void KisAudioTrackModel::insertTrack(int index, KisAudioTrack *track)
{
    if (!track) return;

    index = qBound(0, index, m_tracks.size());
    track->setParent(this);
    connectTrack(track);
    m_tracks.insert(index, track);
    Q_EMIT sigTrackAdded(index);
    Q_EMIT sigTracksChanged();
}

bool KisAudioTrackModel::moveTrack(int from, int to)
{
    if (from < 0 || from >= m_tracks.size()) return false;
    if (to < 0 || to >= m_tracks.size()) return false;
    if (from == to) return false;

    m_tracks.move(from, to);
    Q_EMIT sigTracksChanged();
    return true;
}

bool KisAudioTrackModel::hasSoloedTrack() const
{
    for (const KisAudioTrack *track : m_tracks) {
        if (track->isSolo()) {
            return true;
        }
    }
    return false;
}

bool KisAudioTrackModel::isTrackAudible(int index) const
{
    const KisAudioTrack *t = track(index);
    if (!t) return false;
    if (t->isMuted()) return false;

    if (hasSoloedTrack()) {
        return t->isSolo();
    }
    return true;
}

void KisAudioTrackModel::clear()
{
    if (m_tracks.isEmpty()) return;

    qDeleteAll(m_tracks);
    m_tracks.clear();
    Q_EMIT sigTracksChanged();
}

KisAudioTrackModel *KisAudioTrackModel::clone(QObject *parent) const
{
    KisAudioTrackModel *copy = new KisAudioTrackModel(parent);
    for (const KisAudioTrack *track : m_tracks) {
        copy->addTrack(track->clone(copy));
    }
    return copy;
}

void KisAudioTrackModel::connectTrack(KisAudioTrack *track)
{
    connect(track, &KisAudioTrack::sigTrackPropertyChanged, this, &KisAudioTrackModel::sigTracksChanged);
    connect(track, &KisAudioTrack::sigClipAdded, this, &KisAudioTrackModel::sigTracksChanged);
    connect(track, &KisAudioTrack::sigClipRemoved, this, &KisAudioTrackModel::sigTracksChanged);
    connect(track, &KisAudioTrack::sigClipChanged, this, &KisAudioTrackModel::sigTracksChanged);
}
