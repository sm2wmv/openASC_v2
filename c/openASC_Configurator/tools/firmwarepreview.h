// SPDX-License-Identifier: GPL-2.0-or-later
// Offline preview only. Read the actual image size, simulate the station and
// page acknowledgements. This target never opens the serial port.
#pragma once
#include <QFile>
#include <QFileInfo>
#include "busprogress.h"
#include <QCoreApplication>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QtEndian>

static bool previewBusUpdate(QWidget &window, const QString &path, const QString &output)
{
    QFile file(path);
    if (!file.open(QFile::ReadOnly)) return false;
    const auto header = file.read(16);
    if (header.size()!=16 || !header.startsWith("OASC\x01\x11")) return false;
    const auto size = qFromLittleEndian<quint32>(header.constData()+8);
    if (!size || size>0x1df00 || file.size()!=size+16) return false;
    const int pages=(size+255)/256, done=2*pages/3;
    window.show();
    QCoreApplication::processEvents();

    QWidget shade(&window);
    shade.setGeometry(window.rect());
    shade.setAttribute(Qt::WA_StyledBackground);
    shade.setStyleSheet("background:rgba(4,10,18,168);");
    BusProgress dialog(&shade);
    dialog.setBoard(FW_GENIO_PA,12,QFileInfo(file).fileName(),true);
    dialog.setProgress(GW_WRITE,5,5,done,pages);
    shade.show();
    dialog.adjustSize();
    const auto center=window.rect().center()-dialog.rect().center();
    if (center.x()<0 || center.y()<0) return false;
    dialog.move(center);
    QCoreApplication::processEvents();
    return window.grab().save(output);
}
