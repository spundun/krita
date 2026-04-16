/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_TRACK_CONTAINER_WIDGET_H
#define KIS_AUDIO_TRACK_CONTAINER_WIDGET_H

#include <QWidget>
#include <QVector>

class KisAudioTrackModel;
class KisAudioTrack;
class KisAudioClip;
class KisAudioTrackWidget;
class QVBoxLayout;
class QScrollArea;
class QToolButton;

/**
 * @brief Container widget that holds audio track rows and an "Add Track" button.
 *
 * Placed below the animation timeline frames view in a QSplitter.
 */
class KisAudioTrackContainerWidget : public QWidget
{
    Q_OBJECT

public:
    explicit KisAudioTrackContainerWidget(QWidget *parent = nullptr);
    ~KisAudioTrackContainerWidget() override;

    void setTrackModel(KisAudioTrackModel *model);
    void setFramerate(int fps);
    void setDocumentEndFrame(int endFrame);
    void setFrameOffset(int offset);
    void setFrameWidth(qreal pixelsPerFrame);
    void setCurrentFrame(int frame);

Q_SIGNALS:
    void sigTracksModified();
    void sigClipDragged(KisAudioTrack *sourceTrack,
                        KisAudioTrack *targetTrack,
                        KisAudioClip *clip,
                        int oldFrame,
                        int newFrame);
    void sigRemoveTrackRequested(KisAudioTrack *track);
    void sigMuteToggled(KisAudioTrack *track, bool muted);
    void sigVolumeChanged(KisAudioTrack *track, qreal volume);
    void sigClipTrimmed(KisAudioClip *clip,
                        int oldStartFrame, int newStartFrame,
                        qreal oldInPoint, qreal newInPoint,
                        qreal oldDuration, qreal newDuration);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private Q_SLOTS:
    void rebuildTrackWidgets();

private:
    KisAudioTrackWidget *trackWidgetAt(const QPoint &containerPos) const;
    void startDrag(KisAudioTrackWidget *widget, KisAudioClip *clip, const QPoint &pos);
    void updateDrag(const QPoint &globalPos);
    void finishDrag();
    void cancelDrag();

    KisAudioTrackModel *m_model {nullptr};
    QScrollArea *m_scrollArea;
    QWidget *m_tracksContainer;
    QVBoxLayout *m_tracksLayout;
    QVector<KisAudioTrackWidget *> m_trackWidgets;
    int m_framerate {24};
    int m_documentEndFrame {100};
    int m_frameOffset {0};
    qreal m_pixelsPerFrame {10.0};
    int m_currentFrame {-1};

    enum DragMode { DragNone, DragMove, DragTrimLeft, DragTrimRight };
    enum HandleZone { NoHandle, LeftHandle, RightHandle, ClipBody };
    HandleZone handleZoneAt(KisAudioTrackWidget *widget, KisAudioClip *clip, const QPoint &localPos) const;
    void clipNeighborBounds(KisAudioTrack *track, KisAudioClip *clip, int &leftLimit, int &rightLimit) const;
    int clipDurationFrames(KisAudioClip *clip) const;
    int clampFrameToTrack(KisAudioTrack *track, KisAudioClip *clip, int proposedFrame) const;
    void updateTrim(const QPoint &globalPos);
    void finishTrim();

    // Drag/trim state
    DragMode m_dragMode {DragNone};
    bool m_dragging {false};
    KisAudioClip *m_dragClip {nullptr};
    KisAudioTrack *m_dragSourceTrack {nullptr};
    KisAudioTrackWidget *m_dragTargetWidget {nullptr};
    int m_dragStartFrame {0};
    int m_dragCurrentFrame {0};
    QPoint m_dragStartPos;

    // Trim state (original values for undo)
    int m_trimOrigStartFrame {0};
    qreal m_trimOrigInPoint {0.0};
    qreal m_trimOrigDuration {0.0};

    static const int HANDLE_WIDTH = 6;
};

#endif // KIS_AUDIO_TRACK_CONTAINER_WIDGET_H
