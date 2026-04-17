/*
 *  SPDX-FileCopyrightText: 2026 Krita developers
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "KisAudioRecordingDialog.h"
#include "KisAudioRecorder.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStyle>
#include <KoIcon.h>

#include <klocalizedstring.h>

KisAudioRecordingDialog::KisAudioRecordingDialog(QWidget *parent)
    : QDialog(parent)
    , m_recorder(new KisAudioRecorder(this))
    , m_timer(new QTimer(this))
    , m_elapsed(new QElapsedTimer())
{
    setWindowTitle(i18nc("@title:window", "Record Audio"));
    setMinimumWidth(320);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(12);

    // Status area
    m_statusLabel = new QLabel(i18nc("Recording dialog status", "Ready to record"), this);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    QFont statusFont = m_statusLabel->font();
    statusFont.setPointSize(statusFont.pointSize() + 2);
    m_statusLabel->setFont(statusFont);
    mainLayout->addWidget(m_statusLabel);

    m_timerLabel = new QLabel("0:00", this);
    m_timerLabel->setAlignment(Qt::AlignCenter);
    QFont timerFont = m_timerLabel->font();
    // Use QFontInfo to get the resolved point size: on Android the system
    // font is often specified in pixels, so QFont::pointSize() returns -1
    // and "+6" ends up at ~5pt.
    timerFont.setPointSize(QFontInfo(timerFont).pointSize() + 6);
    timerFont.setBold(true);
    m_timerLabel->setFont(timerFont);
    mainLayout->addWidget(m_timerLabel);

    // Record/Stop row
    QHBoxLayout *recordRow = new QHBoxLayout();
    recordRow->setAlignment(Qt::AlignCenter);

    m_btnRecord = new QPushButton(i18nc("@action:button", "Record"), this);
    m_btnRecord->setIcon(koIcon("media-record"));
    m_btnRecord->setMinimumHeight(40);
    m_btnRecord->setMinimumWidth(120);
    recordRow->addWidget(m_btnRecord);

    m_btnStop = new QPushButton(i18nc("@action:button", "Stop"), this);
    m_btnStop->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    m_btnStop->setMinimumHeight(40);
    m_btnStop->setMinimumWidth(120);
    recordRow->addWidget(m_btnStop);

    mainLayout->addLayout(recordRow);

    // Review row
    QHBoxLayout *reviewRow = new QHBoxLayout();
    reviewRow->setAlignment(Qt::AlignCenter);

    m_btnRewind = new QPushButton(this);
    m_btnRewind->setIcon(style()->standardIcon(QStyle::SP_MediaSkipBackward));
    m_btnRewind->setToolTip(i18nc("@info:tooltip", "Rewind to beginning"));
    reviewRow->addWidget(m_btnRewind);

    m_btnPlayPause = new QPushButton(i18nc("@action:button", "Play"), this);
    m_btnPlayPause->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    m_btnPlayPause->setMinimumWidth(80);
    reviewRow->addWidget(m_btnPlayPause);

    reviewRow->addSpacing(20);

    m_btnDiscard = new QPushButton(i18nc("@action:button", "Discard"), this);
    reviewRow->addWidget(m_btnDiscard);

    m_btnUseThis = new QPushButton(i18nc("@action:button", "Use This"), this);
    m_btnUseThis->setDefault(true);
    reviewRow->addWidget(m_btnUseThis);

    mainLayout->addLayout(reviewRow);

    // Connections
    connect(m_btnRecord, &QPushButton::clicked, this, &KisAudioRecordingDialog::slotRecord);
    connect(m_btnStop, &QPushButton::clicked, this, &KisAudioRecordingDialog::slotStop);
    connect(m_btnPlayPause, &QPushButton::clicked, this, &KisAudioRecordingDialog::slotPlayPause);
    connect(m_btnRewind, &QPushButton::clicked, this, &KisAudioRecordingDialog::slotRewind);
    connect(m_btnUseThis, &QPushButton::clicked, this, &KisAudioRecordingDialog::slotUseThis);
    connect(m_btnDiscard, &QPushButton::clicked, this, &KisAudioRecordingDialog::slotDiscard);

    connect(m_timer, &QTimer::timeout, this, &KisAudioRecordingDialog::slotUpdateTimer);

    connect(m_recorder, &KisAudioRecorder::sigRecordingError, this, [this](const QString &error) {
        m_statusLabel->setText(error);
        setState(Ready);
    });

    setState(Ready);
}

KisAudioRecordingDialog::~KisAudioRecordingDialog()
{
    stopPlayback();
    if (m_recorder->isRecording()) {
        m_recorder->stopRecording();
    }
    delete m_elapsed;
}

QString KisAudioRecordingDialog::acceptedFilePath() const
{
    return m_acceptedFile;
}

void KisAudioRecordingDialog::slotRecord()
{
    if (m_recorder->startRecording()) {
        m_elapsed->start();
        m_timer->start(100);
        setState(Recording);
    }
}

void KisAudioRecordingDialog::slotStop()
{
    m_timer->stop();
    m_recorder->stopRecording();
    setState(Review);
}

void KisAudioRecordingDialog::slotPlayPause()
{
    if (m_playing) {
        stopPlayback();
        m_btnPlayPause->setText(i18nc("@action:button", "Play"));
        m_btnPlayPause->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
        m_playing = false;
        return;
    }

    QString ffplayPath = QStandardPaths::findExecutable("ffplay");
    if (ffplayPath.isEmpty()) {
        m_statusLabel->setText(i18nc("Error message", "ffplay not found"));
        return;
    }

    stopPlayback();
    m_playbackProcess = new QProcess(this);
    connect(m_playbackProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this]() {
        m_playing = false;
        m_btnPlayPause->setText(i18nc("@action:button", "Play"));
        m_btnPlayPause->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    });

    m_playbackProcess->start(ffplayPath, {
        "-nodisp", "-autoexit", "-loglevel", "quiet",
        m_recorder->lastRecordedFile()
    });
    m_playing = true;
    m_btnPlayPause->setText(i18nc("@action:button", "Stop"));
    m_btnPlayPause->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
}

void KisAudioRecordingDialog::slotRewind()
{
    stopPlayback();
    m_playing = false;
    m_btnPlayPause->setText(i18nc("@action:button", "Play"));
    m_btnPlayPause->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
}

void KisAudioRecordingDialog::slotUseThis()
{
    stopPlayback();
    m_acceptedFile = m_recorder->lastRecordedFile();
    accept();
}

void KisAudioRecordingDialog::slotDiscard()
{
    stopPlayback();
    // Delete the recorded file
    QString filePath = m_recorder->lastRecordedFile();
    if (!filePath.isEmpty()) {
        QFile::remove(filePath);
    }
    setState(Ready);
}

void KisAudioRecordingDialog::slotUpdateTimer()
{
    qint64 ms = m_elapsed->elapsed();
    int secs = ms / 1000;
    int mins = secs / 60;
    secs = secs % 60;
    m_timerLabel->setText(QString("%1:%2").arg(mins).arg(secs, 2, 10, QChar('0')));
}

void KisAudioRecordingDialog::setState(State state)
{
    m_state = state;

    switch (state) {
    case Ready:
        m_statusLabel->setText(i18nc("Recording dialog status", "Ready to record"));
        m_timerLabel->setText("0:00");
        m_btnRecord->setVisible(true);
        m_btnStop->setVisible(false);
        m_btnPlayPause->setVisible(false);
        m_btnRewind->setVisible(false);
        m_btnUseThis->setVisible(false);
        m_btnDiscard->setVisible(false);
        break;

    case Recording:
        m_statusLabel->setText(i18nc("Recording dialog status", "Recording..."));
        m_statusLabel->setStyleSheet("color: red; font-weight: bold;");
        m_btnRecord->setVisible(false);
        m_btnStop->setVisible(true);
        m_btnPlayPause->setVisible(false);
        m_btnRewind->setVisible(false);
        m_btnUseThis->setVisible(false);
        m_btnDiscard->setVisible(false);
        break;

    case Review:
        m_statusLabel->setText(i18nc("Recording dialog status", "Review your recording"));
        m_statusLabel->setStyleSheet("");
        m_btnRecord->setVisible(false);
        m_btnStop->setVisible(false);
        m_btnPlayPause->setVisible(true);
        m_btnRewind->setVisible(true);
        m_btnUseThis->setVisible(true);
        m_btnDiscard->setVisible(true);
        m_btnPlayPause->setText(i18nc("@action:button", "Play"));
        m_btnPlayPause->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
        break;
    }
}

void KisAudioRecordingDialog::stopPlayback()
{
    if (m_playbackProcess) {
        m_playbackProcess->terminate();
        m_playbackProcess->waitForFinished(2000);
        delete m_playbackProcess;
        m_playbackProcess = nullptr;
    }
}
