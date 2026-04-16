/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioTrackWidget.h"
#include "audio/KisAudioTrack.h"
#include "audio/KisAudioClip.h"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QHBoxLayout>
#include <QToolButton>
#include <QLabel>
#include <QMenu>
#include <QContextMenuEvent>

#include <KoIcon.h>
#include <klocalizedstring.h>
#include "kis_slider_spin_box.h"
#include <KisSpinBoxI18nHelper.h>

KisAudioTrackWidget::KisAudioTrackWidget(KisAudioTrack *track, QWidget *parent)
    : QWidget(parent)
    , m_track(track)
{
    setFixedHeight(TRACK_HEIGHT);
    setMinimumWidth(HEADER_WIDTH + 100);
    setMouseTracking(true);

    // Header controls overlay (positioned absolutely in the left area)
    QWidget *header = new QWidget(this);
    header->setFixedWidth(HEADER_WIDTH);
    header->setFixedHeight(TRACK_HEIGHT);

    QHBoxLayout *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(4, 0, 4, 0);
    headerLayout->setSpacing(2);

    QLabel *nameLabel = new QLabel(track->name().isEmpty()
        ? i18nc("Default audio track name", "Audio")
        : track->name(), header);
    nameLabel->setFixedWidth(60);
    nameLabel->setToolTip(track->name());
    headerLayout->addWidget(nameLabel);

    m_btnMute = new QToolButton(header);
    m_btnMute->setText(i18nc("Mute button label", "M"));
    m_btnMute->setCheckable(true);
    m_btnMute->setChecked(track->isMuted());
    m_btnMute->setToolTip(i18n("Mute track"));
    m_btnMute->setFixedSize(18, 18);
    m_btnMute->setAutoRaise(true);
    headerLayout->addWidget(m_btnMute);

    m_volumeSlider = new KisSliderSpinBox(header);
    m_volumeSlider->setRange(0, 100);
    m_volumeSlider->setValue(qRound(track->volume() * 100));
    m_volumeSlider->setToolTip(i18n("Track volume"));
    m_volumeSlider->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    headerLayout->addWidget(m_volumeSlider);

    connect(m_btnMute, &QToolButton::toggled, this, &KisAudioTrackWidget::slotMuteToggled);
    connect(m_volumeSlider, SIGNAL(valueChanged(int)), this, SLOT(slotVolumeChanged(int)));

    connect(track, &KisAudioTrack::sigTrackPropertyChanged, this, &KisAudioTrackWidget::updateControls);
    connect(track, &KisAudioTrack::sigClipAdded, this, [this](KisAudioClip *clip){
        connect(clip, &KisAudioClip::sigWaveformReady, this, [this](){ update(); });
        update();
    });
    connect(track, &KisAudioTrack::sigClipRemoved, this, [this](){ update(); });
    connect(track, &KisAudioTrack::sigClipChanged, this, [this](){ update(); });

    // Connect existing clips' waveform signals and trigger generation
    for (int c = 0; c < track->clipCount(); ++c) {
        KisAudioClip *clip = track->clip(c);
        connect(clip, &KisAudioClip::sigWaveformReady, this, [this](){ update(); });
        if (!clip->hasWaveform()) {
            clip->generateWaveform();
        }
    }
}

KisAudioTrackWidget::~KisAudioTrackWidget()
{
}

KisAudioTrack *KisAudioTrackWidget::track() const
{
    return m_track;
}

void KisAudioTrackWidget::setFrameOffset(int offset)
{
    if (m_frameOffset != offset) {
        m_frameOffset = offset;
        update();
    }
}

void KisAudioTrackWidget::setFrameWidth(qreal pixelsPerFrame)
{
    if (!qFuzzyCompare(m_pixelsPerFrame, pixelsPerFrame)) {
        m_pixelsPerFrame = pixelsPerFrame;
        update();
    }
}

void KisAudioTrackWidget::setFramerate(int fps)
{
    if (m_framerate != fps && fps > 0) {
        m_framerate = fps;
        update();
    }
}

void KisAudioTrackWidget::setDocumentEndFrame(int endFrame)
{
    if (m_documentEndFrame != endFrame) {
        m_documentEndFrame = endFrame;
        update();
    }
}

void KisAudioTrackWidget::setCurrentFrame(int frame)
{
    if (m_currentFrame != frame) {
        m_currentFrame = frame;
        update();
    }
}

void KisAudioTrackWidget::setDragGhost(KisAudioClip *clip, int frame)
{
    m_ghostClip = clip;
    m_ghostFrame = frame;
    update();
}

void KisAudioTrackWidget::clearDragGhost()
{
    if (m_ghostClip) {
        m_ghostClip = nullptr;
        update();
    }
}

void KisAudioTrackWidget::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Background
    painter.fillRect(rect(), palette().base());

    // Header separator
    painter.setPen(palette().mid().color());
    painter.drawLine(HEADER_WIDTH, 0, HEADER_WIDTH, height());

    // Draw clips in the track area (right of header)
    painter.setClipRect(HEADER_WIDTH, 0, width() - HEADER_WIDTH, height());

    const QColor clipColor = m_track->isMuted()
        ? palette().mid().color()
        : QColor(55, 115, 175);
    const QColor clipBorder = clipColor.darker(130);

    for (int i = 0; i < m_track->clipCount(); ++i) {
        KisAudioClip *clip = m_track->clip(i);
        QRect r = clipRect(clip);
        if (!r.isValid() || !r.intersects(rect())) continue;

        painter.fillRect(r, clipColor);

        // Draw waveform if available
        if (clip->hasWaveform()) {
            paintWaveform(painter, clip, r);
        } else {
            // Trigger async generation (will repaint when ready)
            clip->generateWaveform();
        }

        painter.setPen(clipBorder);
        painter.drawRect(r);
    }

    // Draw drag ghost if present
    if (m_ghostClip) {
        QRect r = clipRectAtFrame(m_ghostClip, m_ghostFrame);
        if (r.isValid() && r.intersects(rect())) {
            QColor ghostColor(100, 160, 220, 100);
            painter.fillRect(r, ghostColor);
            painter.setPen(QPen(QColor(100, 160, 220).darker(130), 1, Qt::DashLine));
            painter.drawRect(r);
        }
    }

    if (m_currentFrame >= 0) {
        int x = HEADER_WIDTH + qRound((m_currentFrame - m_frameOffset) * m_pixelsPerFrame);
        painter.setPen(QPen(QColor(220, 70, 70), 1));
        painter.drawLine(x, 0, x, height());
    }

    // Bottom border
    painter.setClipping(false);
    painter.setPen(palette().mid().color());
    painter.drawLine(0, height() - 1, width(), height() - 1);
}

void KisAudioTrackWidget::contextMenuEvent(QContextMenuEvent *event)
{
    // Only show context menu in the clip area
    if (event->pos().x() < HEADER_WIDTH) {
        QWidget::contextMenuEvent(event);
        return;
    }

    QMenu menu(this);
    QAction *removeTrack = menu.addAction(i18n("Remove Track"));

    QAction *result = menu.exec(event->globalPos());
    if (result == removeTrack) {
        Q_EMIT sigRemoveTrackRequested(m_track);
    }
}

void KisAudioTrackWidget::slotMuteToggled(bool checked)
{
    Q_EMIT sigMuteToggled(m_track, checked);
}

void KisAudioTrackWidget::slotVolumeChanged(int value)
{
    Q_EMIT sigVolumeChanged(m_track, value / 100.0);
}

void KisAudioTrackWidget::updateControls()
{
    m_btnMute->blockSignals(true);
    m_btnMute->setChecked(m_track->isMuted());
    m_btnMute->blockSignals(false);

    m_volumeSlider->blockSignals(true);
    m_volumeSlider->setValue(qRound(m_track->volume() * 100));
    m_volumeSlider->blockSignals(false);

    update();
}

void KisAudioTrackWidget::paintWaveform(QPainter &painter, KisAudioClip *clip, const QRect &rect) const
{
    const QVector<qint16> &data = clip->waveformData();
    if (data.isEmpty()) return;

    int sampleRate = clip->waveformSampleRate();
    qreal sourceDuration = static_cast<qreal>(data.size()) / sampleRate;
    qreal inPoint = clip->inPointSeconds();
    qreal clipDuration = clip->durationSeconds();
    if (clipDuration <= 0.0) {
        clipDuration = sourceDuration - inPoint;
    }

    int totalSamples = data.size();
    int rectWidth = rect.width();
    int rectHeight = rect.height();
    if (rectWidth <= 0 || rectHeight <= 0 || clipDuration <= 0.0) return;

    qreal centerY = rect.top() + rectHeight / 2.0;
    qreal halfHeight = rectHeight / 2.0;

    // Waveform color: lighter than clip background
    QColor waveColor = m_track->isMuted()
        ? palette().mid().color().lighter(130)
        : QColor(170, 210, 245);

    // Build a filled path: top half + mirrored bottom half
    QPainterPath topPath;
    QPainterPath bottomPath;
    topPath.moveTo(rect.left(), centerY);
    bottomPath.moveTo(rect.left(), centerY);

    for (int px = 0; px < rectWidth; ++px) {
        // Map pixel to time in source audio (offset by inPoint)
        qreal t0 = inPoint + static_cast<qreal>(px) / rectWidth * clipDuration;
        qreal t1 = inPoint + static_cast<qreal>(px + 1) / rectWidth * clipDuration;

        int s0 = qBound(0, static_cast<int>(t0 * sampleRate), totalSamples - 1);
        int s1 = qBound(s0 + 1, static_cast<int>(t1 * sampleRate), totalSamples);

        // Find peak amplitude in this range
        qint16 peak = 0;
        for (int s = s0; s < s1; ++s) {
            qint16 val = qAbs(data[s]);
            if (val > peak) peak = val;
        }

        qreal normalized = static_cast<qreal>(peak) / 32768.0;
        qreal y = qMin(normalized * 3.0, 1.0) * halfHeight;

        topPath.lineTo(rect.left() + px, centerY - y);
        bottomPath.lineTo(rect.left() + px, centerY + y);
    }

    topPath.lineTo(rect.right(), centerY);
    bottomPath.lineTo(rect.right(), centerY);
    topPath.closeSubpath();
    bottomPath.closeSubpath();

    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(waveColor);
    painter.setOpacity(0.7);
    painter.drawPath(topPath);
    painter.drawPath(bottomPath);
    painter.restore();
}

KisAudioClip *KisAudioTrackWidget::clipAtPosition(const QPoint &pos) const
{
    for (int i = m_track->clipCount() - 1; i >= 0; --i) {
        KisAudioClip *clip = m_track->clip(i);
        if (clipRect(clip).contains(pos)) {
            return clip;
        }
    }
    return nullptr;
}

int KisAudioTrackWidget::frameAtX(int x) const
{
    return qRound((x - HEADER_WIDTH) / m_pixelsPerFrame) + m_frameOffset;
}

QRect KisAudioTrackWidget::clipRectAtFrame(const KisAudioClip *clip, int startFrame) const
{
    int startPixel = HEADER_WIDTH + qRound((startFrame - m_frameOffset) * m_pixelsPerFrame);

    int widthPixels;
    if (clip->durationSeconds() > 0.0) {
        int durationFrames = qRound(clip->durationSeconds() * m_framerate);
        widthPixels = qMax(4, qRound(durationFrames * m_pixelsPerFrame));
    } else {
        int endFrame = qMax(m_documentEndFrame, startFrame + 10);
        int durationFrames = endFrame - startFrame;
        widthPixels = qMax(20, qRound(durationFrames * m_pixelsPerFrame));
    }

    return QRect(startPixel, 2, widthPixels, height() - 4);
}

QRect KisAudioTrackWidget::clipRect(const KisAudioClip *clip) const
{
    int startPixel = HEADER_WIDTH + qRound((clip->timelineStartFrame() - m_frameOffset) * m_pixelsPerFrame);

    int widthPixels;
    if (clip->durationSeconds() > 0.0) {
        // Known duration: convert to frames using document framerate
        int durationFrames = qRound(clip->durationSeconds() * m_framerate);
        widthPixels = qMax(4, qRound(durationFrames * m_pixelsPerFrame));
    } else {
        // Full source with unknown duration: span to end of document range
        // TODO: Probe actual audio file duration at import time
        int endFrame = qMax(m_documentEndFrame, clip->timelineStartFrame() + 10);
        int durationFrames = endFrame - clip->timelineStartFrame();
        widthPixels = qMax(20, qRound(durationFrames * m_pixelsPerFrame));
    }

    return QRect(startPixel, 2, widthPixels, height() - 4);
}
