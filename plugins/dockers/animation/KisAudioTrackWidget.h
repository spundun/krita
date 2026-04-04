/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_TRACK_WIDGET_H
#define KIS_AUDIO_TRACK_WIDGET_H

#include <QWidget>

class KisAudioTrack;
class KisAudioClip;
class QToolButton;
class KisSliderSpinBox;

/**
 * @brief Widget representing a single audio track row in the timeline.
 *
 * Displays a header area (track name, mute/solo/volume) on the left
 * and clip rectangles on the right, positioned by timeline frame.
 */
class KisAudioTrackWidget : public QWidget
{
    Q_OBJECT

public:
    explicit KisAudioTrackWidget(KisAudioTrack *track, QWidget *parent = nullptr);
    ~KisAudioTrackWidget() override;

    KisAudioTrack *track() const;

    void setFrameOffset(int offset);
    void setFrameWidth(qreal pixelsPerFrame);
    void setFramerate(int fps);
    void setDocumentEndFrame(int endFrame);

Q_SIGNALS:
    void sigTrackChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private Q_SLOTS:
    void slotMuteToggled(bool checked);
    void slotSoloToggled(bool checked);
    void slotVolumeChanged(int value);

private:
    void updateControls();
    QRect clipRect(const KisAudioClip *clip) const;

    KisAudioTrack *m_track;
    int m_frameOffset {0};
    qreal m_pixelsPerFrame {10.0};
    int m_framerate {24};
    int m_documentEndFrame {100};

    // Header controls
    QToolButton *m_btnMute;
    QToolButton *m_btnSolo;
    KisSliderSpinBox *m_volumeSlider;

    static const int HEADER_WIDTH = 200;
    static const int TRACK_HEIGHT = 32;
};

#endif // KIS_AUDIO_TRACK_WIDGET_H
