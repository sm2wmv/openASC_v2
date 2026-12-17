// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "busupdate.h"
#include <QFrame>
#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>

// The offline preview and the live USB gateway share these widgets.
class BusProgress : public QFrame {
    QLabel *board,*file,*mode,*address,*lock,*detail,*phase,*percent,*verified,*sync,*next;
    QProgressBar *progress;
    quint8 profile=0;
public:
    explicit BusProgress(QWidget *parent) : QFrame(parent) {
    setObjectName("dialog");
    setMinimumWidth(648);
    setStyleSheet(R"(
        #dialog {background:#192635; border:1px solid #496178; border-radius:12px;}
        #dialog QLabel {background:transparent; color:#d5e0ed; font-size:15px; border:none;}
        #dialog #title {font-size:26px; font-weight:600; color:white;}
        #dialog #preview {font-size:13px; font-weight:600; color:#b5cce2;
            background:#293e54; border-radius:5px; padding:4px 10px;}
        #dialog #name {font-size:18px; font-weight:600; color:#f0f5fc;}
        #dialog #muted {color:#b0c1d4; font-size:14px;}
        #dialog #phase {color:#87d4ff; font-weight:600; font-size:16px;}
        #dialog #percent {font-size:24px; color:#87d4ff; font-weight:600;}
        #dialog #hold {background:#302c25; border:1px solid #735a36; border-radius:7px;}
        #dialog #lock {color:#ffd58b; font-weight:600;}
        #dialog #signal {color:#78dab5; font-weight:600; font-size:14px;}
        #dialog QProgressBar {background:#33475d; border:none; border-radius:6px;}
        #dialog QProgressBar::chunk {background:#6ac7f8; border-radius:6px;}
        #dialog #rule {background:#354a60;}
    )");

    auto *stack = new QVBoxLayout(this);
    stack->setContentsMargins(30,24,30,26);
    stack->setSpacing(0);
    auto label=[](const QString &text,const char *style) {
        auto *l=new QLabel(text);
        l->setObjectName(style);
        l->setTextFormat(Qt::PlainText);
        return l;
    };
    auto row=[stack](QLabel *left,QLabel *right) {
        auto *line=new QHBoxLayout;
        line->addWidget(left);
        line->addStretch();
        line->addWidget(right,0,Qt::AlignVCenter);
        stack->addLayout(line);
    };
    auto rule=[stack] {
        auto *line=new QFrame;
        line->setFixedHeight(1);
        line->setObjectName("rule");
        stack->addSpacing(18);
        stack->addWidget(line);
        stack->addSpacing(18);
    };

    row(label(tr("Updating firmware"),"title"),mode=label({},"preview"));
    stack->addSpacing(19);
    row(board=label({},"name"),address=label({},"muted"));
    stack->addSpacing(4);
    stack->addWidget(file=label({},"muted"));
    stack->addSpacing(18);
    auto *hold=new QFrame;
    hold->setObjectName("hold");
    auto *checks=new QVBoxLayout(hold);
    checks->setContentsMargins(15,11,15,12);
    checks->setSpacing(4);

    checks->addWidget(lock=label({},"lock"));
    checks->addWidget(detail=label({},"detail"));
    stack->addWidget(hold);
    stack->addSpacing(18);
    row(phase=label({},"phase"),percent=label({},"percent"));
    stack->addSpacing(9);
    progress=new QProgressBar;
    progress->setTextVisible(false);
    progress->setFixedHeight(12);
    stack->addWidget(progress);
    stack->addSpacing(9);
    row(verified=label({},"muted"),sync=label({},"signal"));
    rule();
    stack->addWidget(next=label({},"detail"));
    stack->addSpacing(5);
    stack->addWidget(label(tr("The gateway waits for all listed units before releasing controls."),"muted"));
    stack->addSpacing(18);
    stack->addWidget(label(tr("Keep USB and power connected."),"name"));
    }
    void setBoard(quint8 type,int target,const QString &filename,bool example=false) {
        profile=type;
        mode->setText(example ? tr("Simulation") : tr("openASC bus"));
        board->setText(BusUpdate::boardName(type));
        file->setText(file->fontMetrics().elidedText(filename,Qt::ElideMiddle,540));
        address->setText(tr("Bus address %1").arg(target));
    }
    void setProgress(int step,int confirmed,int count,int pages,int total) {
        const bool preflight=step<=GW_HOLD;
        const bool recovery=step>=GW_RESTORE;
        const auto confirmations=tr("%1 of %2 units").arg(confirmed).arg(count);
        lock->setText(preflight ? tr("Requesting station hold  ·  %1").arg(confirmations) :
            step==GW_CANCEL ? tr("Cancelling preflight") :
            step==GW_RELEASE ? tr("Confirming release  ·  %1").arg(confirmations) :
            step==GW_RESTORE ? tr("Checking restored state  ·  %1").arg(confirmations) :
            tr("Station controls locked  ·  PTT inhibited"));
        detail->setText(preflight ? tr("Waiting for idle inputs and stopped motion.") :
            recovery ? tr("Check station operation before transmitting.") :
            profile==FW_DRIVER_V2 ? tr("The driver will check its saved relay state before release.") :
            profile==FW_GENIO_PA ? tr("The amplifier must stay powered off throughout the update.") :
            tr("The rotator must stay stopped throughout the update."));
        QString action;
        switch(step) {
        case GW_IDLE: action=tr("Contacting the gateway"); break;
        case GW_HOLD: action=tr("Checking the station"); break;
        case GW_IDENTIFY: action=tr("Checking board type"); break;
        case GW_ENTER: action=tr("Waiting for the bootloader"); break;
        case GW_BEGIN: action=tr("Preparing flash"); break;
        case GW_WRITE: case GW_COMMIT: action=tr("Writing and checking flash pages"); break;
        case GW_FINISH: action=tr("Verifying the complete image"); break;
        case GW_RUN: action=tr("Waiting for the new firmware"); break;
        case GW_RESTORE: action=tr("Checking the station after restart"); break;
        case GW_RELEASE: action=tr("Releasing station controls"); break;
        default: action=tr("Stopping the update"); break;
        }
        phase->setText(action);
        progress->setRange(0,total);
        progress->setValue(pages);
        percent->setText(total ? tr("%1%").arg(pages==total ? 100 : qMin(99,qRound(100.0*pages/total))) : QString());
        verified->setText(tr("%1 of %2 pages verified").arg(pages).arg(total));
        sync->setText(step>=GW_ENTER && step<=GW_FINISH ? tr("SYNC active  ·  Update every 2nd round") : QString());
        next->setText(recovery ? tr("Wait for the gateway to finish.") :
                      tr("The controller will verify the full image and restart."));
    }
};
