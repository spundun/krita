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
        trackWidget->installEventFilter(this);
        connect(trackWidget, &KisAudioTrackWidget::sigTrackChanged,
                this, &KisAudioTrackContainerWidget::sigTracksModified);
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
                m_dragClip = clip;
                m_dragSourceTrack = trackWidget->track();
                m_dragStartPos = me->globalPos();
                m_dragStartFrame = trackWidget->frameAtX(me->pos().x());
                m_dragCurrentFrame = m_dragStartFrame;
                m_dragging = false;
                return true;
            }
        }
    }
    else if (event->type() == QEvent::MouseMove) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (m_dragClip && (me->buttons() & Qt::LeftButton)) {
            if (!m_dragging) {
                if ((me->globalPos() - m_dragStartPos).manhattanLength()
                    >= QApplication::startDragDistance()) {
                    m_dragging = true;
                    setCursor(Qt::ClosedHandCursor);
                }
            }
            if (m_dragging) {
                updateDrag(me->globalPos());
            }
            return true;
        }
    }
    else if (event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton && m_dragClip) {
            if (m_dragging) {
                finishDrag();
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
    setCursor(Qt::ArrowCursor);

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
    setCursor(Qt::ArrowCursor);
}
