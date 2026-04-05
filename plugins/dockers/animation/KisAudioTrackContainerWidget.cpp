/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioTrackContainerWidget.h"
#include "KisAudioTrackWidget.h"
#include "audio/KisAudioTrackModel.h"
#include "audio/KisAudioTrack.h"

#include <QVBoxLayout>
#include <QToolButton>
#include <QLabel>
#include <QScrollArea>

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
        connect(trackWidget, &KisAudioTrackWidget::sigTrackChanged,
                this, &KisAudioTrackContainerWidget::sigTracksModified);
        m_tracksLayout->insertWidget(m_trackWidgets.size(), trackWidget);
        m_trackWidgets.append(trackWidget);
    }

    // Show/hide based on whether we have tracks
    setVisible(m_model->trackCount() > 0);

    // Cap max height — tracks scroll vertically when they overflow
    setMaximumHeight(150);
}
