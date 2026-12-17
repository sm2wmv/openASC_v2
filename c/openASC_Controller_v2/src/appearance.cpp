// SPDX-License-Identifier: GPL-3.0-or-later
#include "appearance.h"
#include <QtWidgets>
#include <array>
static void initializeAppearanceResources() { Q_INIT_RESOURCE(appearance); }
namespace {
class ButtonShadow final : public QGraphicsDropShadowEffect {
public:
    explicit ButtonShadow(QPushButton *button) : QGraphicsDropShadowEffect(button), button(button) {
        setColor(QColor(3,8,15,60));
        connect(button,&QPushButton::pressed,this,[this] { refresh(); });
        connect(button,&QPushButton::released,this,[this] { refresh(); });
        connect(button,&QPushButton::toggled,this,[this] { refresh(); });
        button->installEventFilter(this);
        refresh();
    }
protected:
    bool eventFilter(QObject *,QEvent *event) override {
        // Rotation cancellation also resets setDown() without emitting released.
        if(event->type()==QEvent::EnabledChange || event->type()==QEvent::Paint) refresh();
        return false;
    }
private:
    void refresh() {
        const bool inset=button->isDown() || button->isChecked();
        const int next=(button->isEnabled() ? 1 : 0) | (inset ? 2 : 0);
        if(next==state) return;
        state=next;
        setBlurRadius(inset ? 1 : 3);
        setOffset(0,inset ? 0 : 1);
        setEnabled(button->isEnabled());
    }
    QPushButton *button;
    int state=-1;
};
class ControllerStyle final : public QProxyStyle {
public:
    ControllerStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
    void polish(QWidget *widget) override {
        QProxyStyle::polish(widget);
        // Polish covers dialogs and RX buttons created after the connection.
        if(auto *button=qobject_cast<QPushButton*>(widget))
            if(!button->graphicsEffect()) button->setGraphicsEffect(new ButtonShadow(button));
    }
};
}
namespace ControllerAppearance {
void applyTheme() {
    initializeAppearanceResources();
    QFont font = QApplication::font();
#ifdef Q_OS_WIN
    font.setFamily("Segoe UI");
#endif
    font.setPointSizeF(10);
    QApplication::setFont(font);
    QApplication::setStyle(new ControllerStyle);
    QPalette p;
    p.setColor(QPalette::AlternateBase,QColor("#1b2735"));
    p.setColor(QPalette::ToolTipBase,QColor("#1b2735"));
    p.setColor(QPalette::ToolTipText,QColor("#e1e8f0"));
    p.setColor(QPalette::Window,QColor("#151e29")); p.setColor(QPalette::WindowText,QColor("#e1e8f0"));
    p.setColor(QPalette::Base,QColor("#101923")); p.setColor(QPalette::Text,QColor("#e1e8f0"));
    p.setColor(QPalette::Button,QColor("#29394a")); p.setColor(QPalette::ButtonText,QColor("#e1e8f0"));
    p.setColor(QPalette::Highlight,QColor("#347ca5")); p.setColor(QPalette::HighlightedText,Qt::white);
    p.setColor(QPalette::Light,QColor("#405268")); p.setColor(QPalette::Midlight,QColor("#354557"));
    p.setColor(QPalette::Dark,QColor("#101923")); p.setColor(QPalette::Mid,QColor("#283746"));
    p.setColor(QPalette::Shadow,QColor("#0a1119")); p.setColor(QPalette::Link,QColor("#82c8ed"));
    for (auto role : {QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        p.setColor(QPalette::Disabled,role,QColor("#8d9bac"));
    QApplication::setPalette(p);
    qApp->setStyleSheet(R"(
        QAbstractButton, QLabel, QGroupBox { font-weight: bold; }
        QFrame#frameMisc QPushButton, QFrame#frameTXRXAntButtons QPushButton { font-size: 12pt; }
        QFrame#frameRXAntennas QPushButton { font-size: 11pt; }
        QFrame#frameMenu QPushButton { font-size: 10pt; font-weight: normal; }
        QFrame#frameStatus QLabel { font-size: 8pt; }
        QFrame#frameRadioInfo QLabel { font-size: 10pt; }
        QComboBox#comboBoxBand { font-size: 10pt; font-weight: bold; }
        QToolTip { color: #e1e8f0; background: #1b2735; border: 1px solid #405268; }
        RotatorDialog QFrame#frameMain, RotatorDialog QFrame#frameLeft, RotatorDialog QFrame#frameRight {
            border: 1px solid transparent; background: transparent; }
        QFrame#mapControlsDivider { background: #405268; border: none; }
        QMainWindow, QDialog { background: #151e29; }
        QMenuBar { background: #111922; }
        QMenuBar::item { padding: 3px 6px; background: transparent; }
        QMenuBar::item:selected, QMenu::item:selected { background: #30475c; }
        QMenu { background: #1b2735; border: 1px solid #405268; padding: 5px; }
        QMenu::item { padding: 6px 24px; }
        QFrame#frameMain { border: 0; }
        QFrame#frameRXAntennas, QFrame#frameMisc, QFrame#frameTXRXAntButtons,
        QFrame#frameBandInfo, QFrame#frameStatus, QFrame#frameMenu, QFrame#frameRadioInfo {
            background: #1b2735; border: 1px solid #354557; border-radius: 4px; }
        PanelDisplay { background: #101923; border: 1px solid #354557; }
        QPushButton {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #394e62, stop:1 #314457);
            color: #ecf2f8;
            border-top: 1px solid #566b7e;
            border-left: 1px solid #42586d;
            border-right: 1px solid #42586d;
            border-bottom: 1px solid #293e52;
            border-radius: 4px; padding: 0px 3px;
        }
        QPushButton:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #435a70, stop:1 #3b5369);
            border-top-color: #7095b0; border-left-color: #587d99;
            border-right-color: #587d99; border-bottom-color: #36546d;
        }
        QPushButton:pressed, QPushButton:checked {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #285875, stop:1 #2a5d7b);
            border-top: 1px solid #244258; border-left: 1px solid #3c6682;
            border-right: 1px solid #3c6682; border-bottom: 1px solid #50809c;
            color: #f0f8ff;
        }
        QPushButton[rxAntenna="true"]:checked, QPushButton#pushButtonRX:checked {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #2a5847, stop:1 #2e5e4d);
            border-top: 1px solid #2b493a; border-left: 1px solid #48705b;
            border-right: 1px solid #48705b; border-bottom: 1px solid #5b8b73;
            color: #e8fff3;
        }
        QPushButton:disabled {
            background: #263341; color: #8d9bac;
            border-top: 1px solid #3c4a59; border-left: 1px solid #354454;
            border-right: 1px solid #354454; border-bottom: 1px solid #24313f;
        }
        QPushButton#pushButtonSTOP {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
                stop:0 #68414d, stop:1 #5c3642);
            border-top: 1px solid #8e6874; border-left: 1px solid #795261;
            border-right: 1px solid #795261; border-bottom: 1px solid #442b36;
            color: #ffdae2;
        }
        QPushButton#pushButtonSTOP:hover {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #7b505d, stop:1 #6f4552);
            border-top-color: #ae7f8e;
        }
        QPushButton#pushButtonSTOP:pressed {
            background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #57323f, stop:1 #603c48);
            border-top: 1px solid #442b36; border-bottom: 1px solid #8e6874;
        }

        QFrame#frameAnt1, QFrame#frameAnt2, QFrame#frameAnt3, QFrame#frameAnt4 {
            background: #1b2735; border: 1px solid #354557; border-radius: 4px; }
        QFrame#frameAnt1 QLabel { color: #e1e8f0; }
        QFrame#frameAnt2 QLabel { color: #79b8ff; }
        QFrame#frameAnt3 QLabel { color: #8bdb9b; }
        QFrame#frameAnt4 QLabel { color: #f391a8; }
        QLabel#labelMapNameAnt1, QLabel#labelMapNameRX { color: #111922; }
        QLabel#labelMapNameAnt2 { color: blue; }
        QLabel#labelMapNameAnt3 { color: darkGreen; }
        QLabel#labelMapNameAnt4 { color: darkRed; }
        QGroupBox { background: #1b2735; border: 1px solid #354557;
            border-radius: 5px; margin-top: 12px; padding: 8px 8px 6px; }
        QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; color: #c5deef; }
        QTabWidget::pane { border: 0; }
        QTabBar::tab { background: #151e29; color: #aab9ca; padding: 7px 10px;
            border-bottom: 2px solid transparent; }
        QTabBar::tab:selected { background: #203042; color: #f0f6fc; border-bottom-color: #67badf; }
        QLineEdit, QComboBox, QAbstractSpinBox { background: #101923; color: #e1e8f0;
            border: 1px solid #405268; border-radius: 3px; padding: 2px 5px; }
        QLineEdit:focus, QComboBox:focus, QAbstractSpinBox:focus { border-color: #70c4ed; }
        QLineEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled { color: #8d9bac; background: #202c3a; }
        QAbstractSpinBox QLineEdit, QComboBox QLineEdit {
            background: transparent; border: 0; border-radius: 0; padding: 0; }
        QComboBox::drop-down { width: 18px; border: 0; }
        QComboBox::down-arrow { image: url(:/appearance/down.xpm); width: 8px; height: 5px; }
        QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
            subcontrol-origin: border; width: 18px; border: 0; background: #29394a; }
        QAbstractSpinBox::up-button { subcontrol-position: top right; }
        QAbstractSpinBox::down-button { subcontrol-position: bottom right; }
        QAbstractSpinBox::up-arrow { image: url(:/appearance/up.xpm); width: 8px; height: 5px; }
        QAbstractSpinBox::down-arrow { image: url(:/appearance/down.xpm); width: 8px; height: 5px; }
        QCheckBox, QRadioButton { spacing: 6px; }
        QCheckBox::indicator, QGroupBox::indicator { width: 13px; height: 13px;
            border: 1px solid #6b8196; border-radius: 3px; background: #101923; }
        QCheckBox::indicator:checked, QGroupBox::indicator:checked { background: #347ca5; image: url(:/appearance/check.xpm); }
        QTextEdit { background: #101923; border: 1px solid #354557; }
        QProgressBar { background: #101923; border: 1px solid #405268; color: #e1e8f0; text-align: center; }
        QProgressBar::chunk { background: #347ca5; }
    )");
}

const QPixmap &indicator(IndicatorColor color, bool active)
{
    // Generate once at 3x resolution, retaining the original 15x15 logical size.
    // Updates reuse these implicitly shared pixmaps without disk access or painting.
    static const std::array<QPixmap, 8> images = [] {
        std::array<QPixmap, 8> result;
        const QColor colors[]{QColor("#4ed68a"), QColor("#ff6b72"), QColor("#f1ce55"), QColor("#aebccc")};
        for (int c=0; c<4; ++c) for (int state=0; state<2; ++state) {
            auto &pixmap = result[c*2+state];
            pixmap = QPixmap(45,45); pixmap.setDevicePixelRatio(3); pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap); painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(state ? colors[c] : colors[c].darker(170),1.4));
            painter.setBrush(state ? QBrush(colors[c]) : Qt::NoBrush);
            painter.drawEllipse(QRectF(2,2,11,11));
        }
        return result;
    }();
    return images[static_cast<int>(color)*2+(active ? 1 : 0)];
}

QImage mapSurface(const QImage &source,const QColor &background) {
    // Theme the map's surrounding matte once on load, preserving the artwork.
    if(source.isNull()) return source;
    // Only adapt the shipped artwork. User-supplied maps retain their own colours.
    static const QImage bundled = QImage(":/appearance/map2.png").convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (source != bundled) return source;
    QImage result=source;
    const QColor matte=source.pixelColor(0,0);
    const double centerX=source.width()/2.0,centerY=source.height()/2.0;
    const double radius=qMin(source.width(),source.height())*0.47;
    for(int y=0;y<source.height();++y) for(int x=0;x<source.width();++x) {
        const double dx=x-centerX,dy=y-centerY;
        if(dx*dx+dy*dy<=radius*radius) continue;
        const QColor pixel=source.pixelColor(x,y);
        if(pixel==matte) result.setPixelColor(x,y,background);
        else if(pixel.red()==pixel.green() && pixel.green()==pixel.blue() && pixel.red()>matte.red()) {
            // Recompose antialiasing of the white compass text over the new matte.
            const double ink=(pixel.red()-matte.red())/double(255-matte.red());
            result.setPixelColor(x,y,QColor(qRound(background.red()*(1-ink)+255*ink),
                qRound(background.green()*(1-ink)+255*ink),qRound(background.blue()*(1-ink)+255*ink)));
        }
    }
    return result;
}


void arrangeRadioStatus(QFrame &frame) {
    delete frame.layout();
    auto *grid = new QGridLayout(&frame);
    grid->setContentsMargins(8,4,8,4);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(2);
    grid->setRowStretch(0,1); grid->setRowStretch(1,1);
    grid->setColumnMinimumWidth(2,10); grid->setColumnMinimumWidth(5,10);
    grid->setColumnStretch(8,1);
    frame.setFixedHeight(56);
    // Shared columns align each pair of radio names and band values across rows.
    for (int i=0; i<6; ++i) {
        const QString prefix = QString("labelBox%1").arg(QChar('A'+i));
        auto *name = frame.findChild<QLabel*>(prefix+"Name");
        auto *band = frame.findChild<QLabel*>(prefix+"Band");
        for (auto *label : {name,band}) {
            label->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
            label->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);
            label->ensurePolished();
        }
        const QFontMetrics metrics(band->font());
        int width=0;
        for (const auto &text : {QStringLiteral("160m"),QStringLiteral("None"),QStringLiteral("N/A")})
            width=qMax(width,metrics.horizontalAdvance(text));
        grid->setColumnMinimumWidth((i/2)*3+1,width+2*band->margin());
        grid->addWidget(name,i%2,(i/2)*3);
        grid->addWidget(band,i%2,(i/2)*3+1);
    }
    for(int row=0;row<2;++row) {
        auto *label=new QLabel(&frame); label->setObjectName(row ? "labelAmplifierStatus" : "labelCurrentSegment");
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter); label->setFixedWidth(135);
        label->setStyleSheet(row ? "color:#aab9ca;font-size:12px;" : "color:#82c8ed;font-size:12px;");
        grid->addWidget(label,row,8,Qt::AlignRight);
    }
}

void arrangeSettings(QDialog &dialog) {
    const auto item=[&dialog](const char *name) { return dialog.findChild<QWidget*>(name); };
    const auto row=[](std::initializer_list<QWidget*> controls) {
        auto *layout=new QHBoxLayout; layout->setContentsMargins(0,0,0,0); layout->setSpacing(8);
        for(auto *control:controls) layout->addWidget(control);
        layout->addStretch(); return layout;
    };
    for(auto *edit:dialog.findChildren<QLineEdit*>()) {
        // Embedded editors use their spin box/combo's content rectangle.
        // Forcing the outer control's height on them clips and lowers the text.
        if(qobject_cast<QAbstractSpinBox*>(edit->parentWidget()) || qobject_cast<QComboBox*>(edit->parentWidget())) continue;
        edit->setFixedSize(220,28); edit->setCursorPosition(0);
    }
    for(auto *spin:dialog.findChildren<QSpinBox*>()) spin->setFixedSize(82,28);
    for(auto *combo:dialog.findChildren<QComboBox*>()) combo->setFixedSize(100,28);
    for(auto *label:dialog.findChildren<QLabel*>()) label->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    for(auto *button:dialog.findChildren<QPushButton*>()) button->setFixedSize(96,30);
    auto *tabs=dialog.findChild<QTabWidget*>("tabWidget"); tabs->setTabText(1,"Power meter");
    for(int page=0;page<2;++page) {
        auto *container=tabs->widget(page);
        delete container->layout();
        auto *stack=new QVBoxLayout(container); stack->setContentsMargins(0,8,0,0); stack->setSpacing(12);
        auto *network=dialog.findChild<QGroupBox*>(page ? "groupBoxPowerMeterNetwork" : "groupBoxNetwork");
        delete network->layout();
        auto *form=new QFormLayout(network); form->setSpacing(8); form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
        if(page) {
            network->setTitle("Power source");
            auto *source=dialog.findChild<QComboBox*>("powerMeterSource"); source->setFixedWidth(220);
            form->addRow("Source:",source);
            auto *urlLabel=new QLabel("Analyzer URL:",network);
            form->addRow(urlLabel,item("powerMeterAnalyzerUrl"));
            form->addRow(item("labelPowerMeterIP"),item("lineEditPowerMeterIP"));
            form->addRow(item("labelPowerMeterPort"),item("spinBoxPowerMeterPort"));
            const auto updateSource=[form,source,url=item("powerMeterAnalyzerUrl"),host=item("lineEditPowerMeterIP"),port=item("spinBoxPowerMeterPort")] {
                const auto visible=[form](QWidget *field,bool shown) {
                    field->setVisible(shown);
                    if(auto *label=form->labelForField(field)) label->setVisible(shown);
                };
                visible(url,source->currentIndex()==0);
                visible(host,source->currentIndex()==1);
                visible(port,source->currentIndex()==1);
            };
            QObject::connect(source,&QComboBox::currentIndexChanged,network,updateSource); updateSource();
        } else {
            form->addRow(item("labelIP"),item("lineEditIP"));
            form->addRow(item("labelPort"),item("spinBoxPort"));
            form->addRow(item("checkBoxConnectOnStartup"));
            form->addRow(item("checkBoxActivityTimer"));
        }
        stack->addWidget(network);
        if(page) {
            auto *options=new QGroupBox("Display",container); stack->addWidget(options);
            auto *display=new QFormLayout(options); display->setSpacing(8);
            display->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
            display->addRow(item("labelPowerMeterBand"),row({item("comboBoxPowerMeterBand"),item("checkBoxPowerMeterAllBands")}));
            display->addRow(item("labelPowerMeterAddress"),row({item("spinBoxPowerMeterAddress"),item("labelPowerMeterAddressDec")}));
            display->addRow(item("labelPowerMeterScaling"),item("comboBoxPowerMeterScaling"));
            for(const char *name:{"labelPowerMeterUpdateRateText","labelPowerMeterUpdateRateBargraph","labelPowerMeterUpdateRateTextDec","labelPowerMeterUpdateRateBargraphDec"}) item(name)->hide();
            display->addRow("Update (ms):",row({new QLabel("Text",options),item("spinBoxPowerMeterUpdateRateText"),new QLabel("Bar",options),item("spinBoxPowerMeterUpdateRateBargraph")}));
            display->addRow("Peak hold:",row({item("powerMeterPeakHold"),new QLabel("ms",options)}));
            display->addRow("Averaging:",row({item("powerMeterAveraging"),new QLabel("samples",options)}));
        }
        stack->addStretch();
    }
    auto *windows=new QWidget(tabs); windows->setObjectName("windowsPage"); tabs->addTab(windows,"Windows");
    auto *windowLayout=new QVBoxLayout(windows); windowLayout->setContentsMargins(0,8,0,0); windowLayout->setSpacing(12);
    auto *frames=new QGroupBox("Show window borders",windows); windowLayout->addWidget(frames);
    auto *frameLayout=new QGridLayout(frames); frameLayout->setSpacing(12);
    const char *names[]{"frameMainWindow","frameRotatorWindow","framePowerMeterWindow","frameKeypadWindow","frameTerminalWindow","frameSettingsWindow"};
    for(int i=0;i<6;++i) frameLayout->addWidget(item(names[i]),i/2,i%2);
    auto *options=new QGroupBox("Rotator",windows); windowLayout->addWidget(options);
    auto *checks=new QVBoxLayout(options); checks->setSpacing(10);
    for(const char *name:{"checkBoxRotatorWindowStartOnStop","checkBoxRotatorShowMousePointer"}) checks->addWidget(item(name));
    windowLayout->addStretch();
    auto *buttons=dialog.findChild<QGridLayout*>("gridLayout4");
    auto *ok=item("pushButtonOK"); auto *cancel=item("pushButtonCancel");
    buttons->removeWidget(ok); buttons->removeWidget(cancel);
    buttons->addWidget(ok,0,1); buttons->addWidget(cancel,0,2); buttons->setColumnStretch(0,1);
    dialog.setMaximumSize(QWIDGETSIZE_MAX,QWIDGETSIZE_MAX);
    dialog.resize(420,420); dialog.layout()->activate();
}
}
