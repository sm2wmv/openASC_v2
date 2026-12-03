// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef PANELDISPLAY_H
#define PANELDISPLAY_H
#include <QFrame>
#include <QImage>
#include <QByteArray>

// The LCD owns its paint coordinates; resizing another widget cannot distort it.
class PanelDisplay : public QFrame {
    Q_OBJECT
public:
    explicit PanelDisplay(QWidget *parent = nullptr);
    bool setFrame(const QByteArray &pages);
    void clear();
    QSize sizeHint() const override { return QSize(401, 94); }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QImage pixels;
};
#endif
