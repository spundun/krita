/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioTrackContainerWidget.h"
#include "KisAudioTrackWidget.h"
#include "audio/KisAudioTrackModel.h"
#include "audio/KisAudioTrack.h"
#include "audio/KisAudioClip.h"

#include <QVBoxLayout>
#include <QToolButton>
#include <QLabel>
#include <QScrollArea>
#include <QMouseEvent>
#include <QApplication>

#include <KoIcon.h>
#include <klocalizedstring.h>

KisAudioTrackContainerWidget::KisAudioTrackContainerWidget(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setFrameShape(QFrame::NoFrame);

    m_tracksContainer = new QWidget();
    m_tracksLayout = new QVBoxLayout(m_tracksContainer);
    m_tracksLayout->setContentsMargins(0, 0, 0, 0);
    m_tracksLayout->setSpacing(0);
    m_tracksLayout->addStretch();

    m_scrollArea->setWidget(m_tracksContainer);
    mainLayout->addWidget(m_scrollArea);
}

KisAudioTrackContainerWidget::~KisAudioTrackContainerWidget()
{
}

void KisAudioTrackContainerWidget::setTrackModel(KisAudioTrackModel *model)
{
    if (m_model) {
        disconnect(m_model, nullptr, this, nullptr);
    }

    m_model = model;

    if (m_model) {
        // Only rebuild on structural changes (add/remove), not property changes
        // (mute/solo/volume). Property changes are handled by individual track widgets.
        connect(m_model, &KisAudioTrackModel::sigTrackAdded,
                this, &KisAudioTrackContainerWidget::rebuildTrackWidgets);
        connect(m_model, &KisAudioTrackModel::sigTrackRemoved,
                this, &KisAudioTrackContainerWidget::rebuildTrackWidgets);
    }

    rebuildTrackWidgets();
}

void KisAudioTrackContainerWidget::setFramerate(int fps)
{
    m_framerate = fps;
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        w->setFramerate(fps);
    }
}

void KisAudioTrackContainerWidget::setFrameOffset(int offset)
{
    m_frameOffset = offset;
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        w->setFrameOffset(offset);
    }
}

void KisAudioTrackContainerWidget::setFrameWidth(qreal pixelsPerFrame)
{
    m_pixelsPerFrame = pixelsPerFrame;
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        w->setFrameWidth(pixelsPerFrame);
    }
}

void KisAudioTrackContainerWidget::setDocumentEndFrame(int endFrame)
{
    m_documentEndFrame = endFrame;
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        w->setDocumentEndFrame(endFrame);
    }
}

void KisAudioTrackContainerWidget::setCurrentFrame(int frame)
{
    m_currentFrame = frame;
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        w->setCurrentFrame(frame);
    }
}

void KisAudioTrackContainerWidget::rebuildTrackWidgets()
{
    // Remove old widgets
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        m_tracksLayout->removeWidget(w);
        delete w;
    }
    m_trackWidgets.clear();

    if (!m_model) return;

    // Create one widget per track (inserted before the stretch)
    for (int i = 0; i < m_model->trackCount(); ++i) {
        KisAudioTrackWidget *trackWidget = new KisAudioTrackWidget(m_model->track(i), m_tracksContainer);
        trackWidget->setFramerate(m_framerate);
        trackWidget->setDocumentEndFrame(m_documentEndFrame);
        trackWidget->setFrameOffset(m_frameOffset);
        trackWidget->setFrameWidth(m_pixelsPerFrame);
        trackWidget->setCurrentFrame(m_currentFrame);
        trackWidget->installEventFilter(this);
        connect(trackWidget, &KisAudioTrackWidget::sigTrackChanged,
                this, &KisAudioTrackContainerWidget::sigTracksModified);
        connect(trackWidget, &KisAudioTrackWidget::sigRemoveTrackRequested,
                this, &KisAudioTrackContainerWidget::sigRemoveTrackRequested);
        connect(trackWidget, &KisAudioTrackWidget::sigMuteToggled,
                this, &KisAudioTrackContainerWidget::sigMuteToggled);
        connect(trackWidget, &KisAudioTrackWidget::sigVolumeChanged,
                this, &KisAudioTrackContainerWidget::sigVolumeChanged);
        m_tracksLayout->insertWidget(m_trackWidgets.size(), trackWidget);
        m_trackWidgets.append(trackWidget);
    }

    // Show/hide based on whether we have tracks
    setVisible(m_model->trackCount() > 0);

    // Cap max height — tracks scroll vertically when they overflow
    setMaximumHeight(150);
}

bool KisAudioTrackContainerWidget::eventFilter(QObject *watched, QEvent *event)
{
    KisAudioTrackWidget *trackWidget = qobject_cast<KisAudioTrackWidget *>(watched);
    if (!trackWidget) return QWidget::eventFilter(watched, event);

    if (event->type() == QEvent::MouseButtonPress) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && me->pos().x() >= KisAudioTrackWidget::HEADER_WIDTH) {
            KisAudioClip *clip = trackWidget->clipAtPosition(me->pos());
            if (clip) {
                HandleZone zone = handleZoneAt(trackWidget, clip, me->pos());
                m_dragClip = clip;
                m_dragSourceTrack = trackWidget->track();
                m_dragStartPos = me->globalPos();
                m_dragStartFrame = trackWidget->frameAtX(me->pos().x());
                m_dragCurrentFrame = m_dragStartFrame;
                m_dragging = false;

                if (zone == LeftHandle) {
                    m_dragMode = DragTrimLeft;
                    m_trimOrigStartFrame = clip->timelineStartFrame();
                    m_trimOrigInPoint = clip->inPointSeconds();
                    m_trimOrigDuration = clip->durationSeconds();
                } else if (zone == RightHandle) {
                    m_dragMode = DragTrimRight;
                    m_trimOrigStartFrame = clip->timelineStartFrame();
                    m_trimOrigInPoint = clip->inPointSeconds();
                    m_trimOrigDuration = clip->durationSeconds();
                } else {
                    m_dragMode = DragMove;
                }
                return true;
            }
        }
    }
    else if (event->type() == QEvent::MouseMove) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);

        // Update cursor based on handle zone (when not dragging)
        if (!m_dragClip) {
            if (me->pos().x() >= KisAudioTrackWidget::HEADER_WIDTH) {
                KisAudioClip *clip = trackWidget->clipAtPosition(me->pos());
                if (clip) {
                    HandleZone zone = handleZoneAt(trackWidget, clip, me->pos());
                    if (zone == LeftHandle || zone == RightHandle) {
                        trackWidget->setCursor(Qt::SizeHorCursor);
                    } else {
                        trackWidget->unsetCursor();
                    }
                } else {
                    trackWidget->unsetCursor();
                }
            } else {
                trackWidget->unsetCursor();
            }
        }

        if (m_dragClip && (me->buttons() & Qt::LeftButton)) {
            if (!m_dragging) {
                if ((me->globalPos() - m_dragStartPos).manhattanLength()
                    >= QApplication::startDragDistance()) {
                    m_dragging = true;
                    if (m_dragMode == DragMove) {
                        trackWidget->setCursor(Qt::ClosedHandCursor);
                    }
                    // Trim modes: cursor already set by hover
                }
            }
            if (m_dragging) {
                if (m_dragMode == DragMove) {
                    updateDrag(me->globalPos());
                } else {
                    updateTrim(me->globalPos());
                }
            }
            return true;
        }
    }
    else if (event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && m_dragClip) {
            if (m_dragging) {
                if (m_dragMode == DragMove) {
                    finishDrag();
                } else {
                    finishTrim();
                }
            } else {
                cancelDrag();
            }
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}

KisAudioTrackWidget *KisAudioTrackContainerWidget::trackWidgetAt(const QPoint &containerPos) const
{
    for (KisAudioTrackWidget *w : m_trackWidgets) {
        QPoint local = w->mapFrom(m_tracksContainer, containerPos);
        if (w->rect().contains(local)) {
            return w;
        }
    }
    return nullptr;
}

void KisAudioTrackContainerWidget::startDrag(KisAudioTrackWidget *widget, KisAudioClip *clip, const QPoint &pos)
{
    Q_UNUSED(widget);
    Q_UNUSED(clip);
    Q_UNUSED(pos);
}

int KisAudioTrackContainerWidget::clipDurationFrames(KisAudioClip *clip) const
{
    if (clip->durationSeconds() > 0.0) {
        return qRound(clip->durationSeconds() * m_framerate);
    } else if (clip->sourceDurationSeconds() > 0.0) {
        return qRound((clip->sourceDurationSeconds() - clip->inPointSeconds()) * m_framerate);
    }
    return 1;
}

int KisAudioTrackContainerWidget::clampFrameToTrack(KisAudioTrack *track, KisAudioClip *clip, int proposedFrame) const
{
    int clipFrames = clipDurationFrames(clip);
    int proposedEnd = proposedFrame + clipFrames;

    for (int i = 0; i < track->clipCount(); ++i) {
        KisAudioClip *other = track->clip(i);
        if (other == clip) continue;

        int otherStart = other->timelineStartFrame();
        int otherEnd = otherStart + clipDurationFrames(other);

        // Check if proposed position overlaps with this clip
        if (proposedFrame < otherEnd && proposedEnd > otherStart) {
            // Overlap — snap to whichever side is closer
            int snapLeft = otherStart - clipFrames; // place just before other
            int snapRight = otherEnd;               // place just after other

            int distLeft = qAbs(proposedFrame - snapLeft);
            int distRight = qAbs(proposedFrame - snapRight);

            proposedFrame = (distLeft <= distRight) ? snapLeft : snapRight;
            proposedEnd = proposedFrame + clipFrames;
        }
    }

    return qMax(0, proposedFrame);
}

void KisAudioTrackContainerWidget::updateDrag(const QPoint &globalPos)
{
    // Find which track widget the mouse is over
    QPoint containerPos = m_tracksContainer->mapFromGlobal(globalPos);
    KisAudioTrackWidget *targetWidget = trackWidgetAt(containerPos);

    // Calculate frame from X position (use any track widget for conversion — they share params)
    if (!m_trackWidgets.isEmpty()) {
        QPoint localPos = m_trackWidgets.first()->mapFromGlobal(globalPos);
        m_dragCurrentFrame = m_trackWidgets.first()->frameAtX(localPos.x());
    }

    int dragOffset = m_dragCurrentFrame - m_dragStartFrame;
    int ghostFrame = qMax(0, m_dragClip->timelineStartFrame() + dragOffset);

    // Clamp to avoid overlapping with other clips on the target track
    KisAudioTrack *targetTrack = targetWidget ? targetWidget->track() : m_dragSourceTrack;
    ghostFrame = clampFrameToTrack(targetTrack, m_dragClip, ghostFrame);

    // Clear previous ghost
    if (m_dragTargetWidget && m_dragTargetWidget != targetWidget) {
        m_dragTargetWidget->clearDragGhost();
    }

    // Set new ghost
    m_dragTargetWidget = targetWidget;
    if (m_dragTargetWidget) {
        m_dragTargetWidget->setDragGhost(m_dragClip, ghostFrame);
    }
}

void KisAudioTrackContainerWidget::finishDrag()
{
    if (!m_dragClip || !m_dragSourceTrack) {
        cancelDrag();
        return;
    }

    int dragOffset = m_dragCurrentFrame - m_dragStartFrame;
    int newFrame = qMax(0, m_dragClip->timelineStartFrame() + dragOffset);
    int oldFrame = m_dragClip->timelineStartFrame();

    KisAudioTrack *targetTrack = m_dragTargetWidget
        ? m_dragTargetWidget->track()
        : m_dragSourceTrack;

    // Clamp to avoid overlapping with other clips on the target track
    newFrame = clampFrameToTrack(targetTrack, m_dragClip, newFrame);

    // Don't emit if nothing changed
    bool changed = (newFrame != oldFrame) || (targetTrack != m_dragSourceTrack);

    // Clear ghost and drag state before emitting signal
    // (signal handler will apply the move via undo command)
    KisAudioClip *clip = m_dragClip;
    KisAudioTrack *sourceTrack = m_dragSourceTrack;

    if (m_dragTargetWidget) {
        m_dragTargetWidget->clearDragGhost();
    }
    m_dragClip = nullptr;
    m_dragSourceTrack = nullptr;
    m_dragTargetWidget = nullptr;
    m_dragging = false;
    m_dragMode = DragNone;
    for (KisAudioTrackWidget *w : m_trackWidgets) w->unsetCursor();

    if (changed) {
        Q_EMIT sigClipDragged(sourceTrack, targetTrack, clip, oldFrame, newFrame);
    }
}

void KisAudioTrackContainerWidget::cancelDrag()
{
    if (m_dragTargetWidget) {
        m_dragTargetWidget->clearDragGhost();
    }
    m_dragClip = nullptr;
    m_dragSourceTrack = nullptr;
    m_dragTargetWidget = nullptr;
    m_dragging = false;
    m_dragMode = DragNone;
    for (KisAudioTrackWidget *w : m_trackWidgets) w->unsetCursor();
}

void KisAudioTrackContainerWidget::clipNeighborBounds(KisAudioTrack *track, KisAudioClip *clip,
                                                      int &leftLimit, int &rightLimit) const
{
    // Find the nearest clip edges on the same track that constrain this clip.
    // leftLimit: rightmost frame of any clip that ends before this clip starts (or 0)
    // rightLimit: leftmost frame of any clip that starts after this clip ends (or INT_MAX)
    leftLimit = 0;
    rightLimit = INT_MAX;

    int clipStart = clip->timelineStartFrame();
    int clipEnd = clipStart; // approximate center for neighbor detection
    if (clip->durationSeconds() > 0.0) {
        clipEnd += qRound(clip->durationSeconds() * m_framerate);
    }

    for (int i = 0; i < track->clipCount(); ++i) {
        KisAudioClip *other = track->clip(i);
        if (other == clip) continue;

        int otherStart = other->timelineStartFrame();
        int otherEnd = otherStart;
        if (other->durationSeconds() > 0.0) {
            otherEnd += qRound(other->durationSeconds() * m_framerate);
        } else if (other->sourceDurationSeconds() > 0.0) {
            otherEnd += qRound((other->sourceDurationSeconds() - other->inPointSeconds()) * m_framerate);
        } else {
            otherEnd += 1; // minimal
        }

        if (otherEnd <= clipStart) {
            // Clip is to the left
            leftLimit = qMax(leftLimit, otherEnd);
        } else if (otherStart >= clipEnd) {
            // Clip is to the right
            rightLimit = qMin(rightLimit, otherStart);
        }
    }
}

KisAudioTrackContainerWidget::HandleZone
KisAudioTrackContainerWidget::handleZoneAt(KisAudioTrackWidget *widget, KisAudioClip *clip, const QPoint &localPos) const
{
    QRect r = widget->clipRect(clip);
    if (!r.contains(localPos)) return NoHandle;

    if (localPos.x() <= r.left() + HANDLE_WIDTH) return LeftHandle;
    if (localPos.x() >= r.right() - HANDLE_WIDTH) return RightHandle;
    return ClipBody;
}

void KisAudioTrackContainerWidget::updateTrim(const QPoint &globalPos)
{
    if (!m_dragClip || !m_trackWidgets.isEmpty()) {
        QPoint localPos = m_trackWidgets.first()->mapFromGlobal(globalPos);
        m_dragCurrentFrame = m_trackWidgets.first()->frameAtX(localPos.x());
    }

    int frameDelta = m_dragCurrentFrame - m_dragStartFrame;
    qreal secondsDelta = static_cast<qreal>(frameDelta) / m_framerate;
    qreal srcDuration = m_dragClip->sourceDurationSeconds();

    // Find neighbor clip boundaries on the same track
    int leftLimit, rightLimit;
    clipNeighborBounds(m_dragSourceTrack, m_dragClip, leftLimit, rightLimit);

    if (m_dragMode == DragTrimLeft) {
        // Left trim: adjust inPoint and timelineStartFrame together
        qreal newInPoint = m_trimOrigInPoint + secondsDelta;

        // Snap to 0 (start of source)
        if (newInPoint < 0.5 / m_framerate) newInPoint = 0.0;

        // Can't trim past the right edge
        qreal maxInPoint = srcDuration > 0.0
            ? srcDuration - 0.5 / m_framerate
            : m_trimOrigInPoint + m_trimOrigDuration - 0.5 / m_framerate;
        newInPoint = qBound(0.0, newInPoint, maxInPoint);

        qreal inPointDelta = newInPoint - m_trimOrigInPoint;
        int frameShift = qRound(inPointDelta * m_framerate);
        int newStartFrame = qMax(leftLimit, m_trimOrigStartFrame + frameShift);

        // If clamped by neighbor, recalculate inPoint from the clamped start frame
        if (newStartFrame != m_trimOrigStartFrame + frameShift) {
            int clampedShift = newStartFrame - m_trimOrigStartFrame;
            inPointDelta = static_cast<qreal>(clampedShift) / m_framerate;
            newInPoint = m_trimOrigInPoint + inPointDelta;
        }

        // Adjust duration to keep right edge fixed
        qreal newDuration;
        if (m_trimOrigDuration > 0.0) {
            newDuration = m_trimOrigDuration - inPointDelta;
        } else {
            newDuration = srcDuration > 0.0 ? srcDuration - newInPoint : 0.0;
        }
        if (newDuration < 0.5 / m_framerate) return;

        m_dragClip->setSilent(newStartFrame, newInPoint, newDuration);
        // Repaint the source track widget only (no MLT rebuild)
        for (KisAudioTrackWidget *w : m_trackWidgets) {
            if (w->track() == m_dragSourceTrack) { w->update(); break; }
        }
    }
    else if (m_dragMode == DragTrimRight) {
        // Right trim: adjust duration only
        qreal currentInPoint = m_dragClip->inPointSeconds();
        qreal origEndSeconds = m_trimOrigInPoint +
            (m_trimOrigDuration > 0.0 ? m_trimOrigDuration : (srcDuration > 0.0 ? srcDuration - m_trimOrigInPoint : 10.0));
        qreal newEndSeconds = origEndSeconds + secondsDelta;

        // Snap to source end
        if (srcDuration > 0.0 && qAbs(newEndSeconds - srcDuration) < 0.5 / m_framerate) {
            newEndSeconds = srcDuration;
        }

        qreal newDuration = newEndSeconds - currentInPoint;
        if (newDuration < 0.5 / m_framerate) return;

        // Can't extend past source duration
        if (srcDuration > 0.0 && currentInPoint + newDuration > srcDuration) {
            newDuration = srcDuration - currentInPoint;
        }

        // Can't overlap with neighboring clip on the same track
        int endFrame = m_dragClip->timelineStartFrame() + qRound(newDuration * m_framerate);
        if (endFrame > rightLimit) {
            newDuration = static_cast<qreal>(rightLimit - m_dragClip->timelineStartFrame()) / m_framerate;
            if (newDuration < 0.5 / m_framerate) return;
        }

        m_dragClip->setSilent(m_dragClip->timelineStartFrame(),
                              m_dragClip->inPointSeconds(), newDuration);
        for (KisAudioTrackWidget *w : m_trackWidgets) {
            if (w->track() == m_dragSourceTrack) { w->update(); break; }
        }
    }
}

void KisAudioTrackContainerWidget::finishTrim()
{
    if (!m_dragClip) {
        cancelDrag();
        return;
    }

    int newStartFrame = m_dragClip->timelineStartFrame();
    qreal newInPoint = m_dragClip->inPointSeconds();
    qreal newDuration = m_dragClip->durationSeconds();

    bool changed = (newStartFrame != m_trimOrigStartFrame) ||
                   !qFuzzyCompare(newInPoint, m_trimOrigInPoint) ||
                   !qFuzzyCompare(newDuration, m_trimOrigDuration);

    KisAudioClip *clip = m_dragClip;
    int oldStartFrame = m_trimOrigStartFrame;
    qreal oldInPoint = m_trimOrigInPoint;
    qreal oldDuration = m_trimOrigDuration;

    // Revert to original so the undo command's redo() applies the change
    clip->setTimelineStartFrame(oldStartFrame);
    clip->setInPointSeconds(oldInPoint);
    clip->setDurationSeconds(oldDuration);

    m_dragClip = nullptr;
    m_dragSourceTrack = nullptr;
    m_dragging = false;
    m_dragMode = DragNone;
    for (KisAudioTrackWidget *w : m_trackWidgets) w->unsetCursor();

    if (changed) {
        Q_EMIT sigClipTrimmed(clip, oldStartFrame, newStartFrame,
                              oldInPoint, newInPoint, oldDuration, newDuration);
    }
}
