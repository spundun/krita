/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_AUDIO_RECORDING_DIALOG_H
#define KIS_AUDIO_RECORDING_DIALOG_H

#include <QDialog>

class KisAudioRecorder;
class QLabel;
class QPushButton;
class QProcess;
class QTimer;
class QElapsedTimer;

/**
 * @brief Modal dialog for recording audio with preview before accepting.
 *
 * States:
 *   Ready    — Record button visible, waiting for user to start
 *   Recording — Stop button visible, elapsed time shown, visual feedback
 *   Review   — Play/Pause + Rewind + Use This + Discard buttons
 */
class KisAudioRecordingDialog : public QDialog
{
    Q_OBJECT

public:
    explicit KisAudioRecordingDialog(QWidget *parent = nullptr);
    ~KisAudioRecordingDialog() override;

    /**
     * @brief Returns the path of the accepted recording, or empty if discarded/cancelled.
     */
    QString acceptedFilePath() const;

private Q_SLOTS:
    void slotRecord();
    void slotStop();
    void slotPlayPause();
    void slotRewind();
    void slotUseThis();
    void slotDiscard();
    void slotUpdateTimer();

private:
    enum State { Ready, Recording, Review };
    void setState(State state);
    void stopPlayback();

    KisAudioRecorder *m_recorder;
    QProcess *m_playbackProcess {nullptr};

    // UI
    QLabel *m_statusLabel;
    QLabel *m_timerLabel;
    QPushButton *m_btnRecord;
    QPushButton *m_btnStop;
    QPushButton *m_btnPlayPause;
    QPushButton *m_btnRewind;
    QPushButton *m_btnUseThis;
    QPushButton *m_btnDiscard;

    QTimer *m_timer;
    QElapsedTimer *m_elapsed;

    State m_state {Ready};
    QString m_acceptedFile;
    bool m_playing {false};
};

#endif // KIS_AUDIO_RECORDING_DIALOG_H
