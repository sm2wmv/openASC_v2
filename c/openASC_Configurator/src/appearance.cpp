// SPDX-License-Identifier: GPL-2.0-or-later
#include "appearance.h"
#include "mainwindowimpl.h"
#include <QApplication>
#include <QAbstractItemView>
#include <QFormLayout>
#include <QHeaderView>
#include <QStyleFactory>
#include <QTabBar>

static void initializeAppearanceResources() { Q_INIT_RESOURCE(appearance); }

namespace ConfiguratorAppearance {
static void sizeCombo(QComboBox *combo)
{
    int textWidth = 0;
    for (int i = 0; i < combo->count(); ++i)
        textWidth = qMax(textWidth, combo->fontMetrics().horizontalAdvance(combo->itemText(i)));
    if (combo->objectName() == "comboBoxDevicePort")
        textWidth = combo->fontMetrics().horizontalAdvance(QString(18, QLatin1Char('0')));
    else if (combo->objectName().startsWith("comboBoxAntennaRotator"))
        textWidth = qMax(textWidth, combo->fontMetrics().horizontalAdvance("Rotator 254:4"));
    combo->setFixedWidth(textWidth + 40); // Text padding and the dropdown arrow.
}

void applyTheme()
{
    initializeAppearanceResources();
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    auto font = QApplication::font();
    font.setPointSizeF(10);
    QApplication::setFont(font);
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#151e29"));
    palette.setColor(QPalette::WindowText, QColor("#e1e8f0"));
    palette.setColor(QPalette::Base, QColor("#101923"));
    palette.setColor(QPalette::AlternateBase, QColor("#1b2735"));
    palette.setColor(QPalette::Text, QColor("#e1e8f0"));
    palette.setColor(QPalette::Button, QColor("#29394a"));
    palette.setColor(QPalette::ButtonText, QColor("#e1e8f0"));
    palette.setColor(QPalette::Highlight, QColor("#347ca5"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, QColor("#82c8ed"));
    palette.setColor(QPalette::Light, QColor("#405268"));
    palette.setColor(QPalette::Midlight, QColor("#354557"));
    palette.setColor(QPalette::Mid, QColor("#283746"));
    palette.setColor(QPalette::Dark, QColor("#101923"));
    palette.setColor(QPalette::Shadow, QColor("#0a1119"));
    palette.setColor(QPalette::PlaceholderText, QColor("#a0afbf"));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, QColor("#8d9bac"));
    QApplication::setPalette(palette);
    qApp->setStyleSheet(QStringLiteral(R"(
        QMainWindow, QDialog, QScrollArea { background: #151e29; }
        QMenuBar { background: #111922; padding: 3px; }
        QMenuBar::item { padding: 5px 10px; background: transparent; }
        QMenuBar::item:selected, QMenu::item:selected { background: #30475c; }
        QMenu { background: #1b2735; border: 1px solid #405268; padding: 5px; }
        QMenu::item { padding: 6px 24px; }
        QTabWidget::pane { border: 0; }
        QTabBar::tab { background: #151e29; color: #aab9ca; padding: 9px 10px;
            border-bottom: 2px solid transparent; }
        QTabBar::tab:selected { background: #203042; color: #f0f6fc;
            border-bottom: 2px solid #67badf; }
        QTabBar::tab:hover:!selected { background: #1c2a39; color: #e1e8f0; }
        QGroupBox { background: #1b2735; border: 1px solid #354557;
            border-radius: 6px; margin-top: 12px; padding: 12px 10px 10px; }
        QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;
            left: 10px; padding: 0 5px; color: #c5deef; }
        QGroupBox:disabled { color: #8d9bac; }
        QLineEdit, QComboBox, QAbstractSpinBox { background: #101923;
            border: 1px solid #405268; border-radius: 4px; padding: 4px 6px;
            selection-background-color: #347ca5; }
        QLineEdit:focus, QComboBox:focus, QAbstractSpinBox:focus { border-color: #70c4ed; }
        QLineEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled {
            background: #202c3a; color: #8d9bac; border-color: #354250; }
        QComboBox QAbstractItemView { background: #1b2735; color: #e1e8f0;
            selection-background-color: #347ca5; selection-color: white; }
        QComboBox::drop-down { width: 24px; border: 0; }
        QComboBox::down-arrow { image: url(:/appearance/down.xpm); width: 8px; height: 5px; }
        QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
            subcontrol-origin: border; width: 20px; border: 0;
            border-left: 1px solid #405268; background: #29394a; }
        QAbstractSpinBox::up-button { subcontrol-position: top right; }
        QAbstractSpinBox::down-button { subcontrol-position: bottom right; }
        QAbstractSpinBox::up-arrow { image: url(:/appearance/up.xpm); width: 8px; height: 5px; }
        QAbstractSpinBox::down-arrow { image: url(:/appearance/down.xpm); width: 8px; height: 5px; }
        QPushButton { background: #29394a; border: 1px solid #4a6074;
            border-radius: 4px; padding: 5px 12px; }
        QPushButton:hover { background: #344c63; border-color: #70c4ed; }
        QPushButton:pressed, QPushButton:checked { background: #245c7b; }
        QPushButton:focus { border-color: #70c4ed; }
        QPushButton:disabled { color: #8d9bac; background: #202c3a; border-color: #354250; }
        QCheckBox, QRadioButton { spacing: 6px; }
        QCheckBox::indicator, QGroupBox::indicator { width: 13px; height: 13px;
            border: 1px solid #6b8196; border-radius: 3px; background: #101923; }
        QCheckBox::indicator:checked, QGroupBox::indicator:checked {
            background: #347ca5; image: url(:/appearance/check.xpm); }
        QCheckBox::indicator:disabled, QGroupBox::indicator:disabled { border-color: #455667; }
        QRadioButton::indicator { width: 14px; height: 14px; border-radius: 8px;
            border: 1px solid #6b8196; background: #101923; }
        QRadioButton::indicator:checked {
            background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5,
                stop:0 #ffffff, stop:0.43 #ffffff, stop:0.52 #347ca5, stop:1 #347ca5); }
        QRadioButton::indicator:hover, QRadioButton::indicator:focus { border-color: #70c4ed; }
        QRadioButton::indicator:disabled { border-color: #455667; background: #202c3a; }
        QRadioButton::indicator:checked:disabled {
            background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5,
                stop:0 #8d9bac, stop:0.43 #8d9bac, stop:0.52 #29394a, stop:1 #29394a); }
        QHeaderView::section { background: #253649; color: #d3e2ef;
            border: 0; border-right: 1px solid #354557; padding: 5px 7px; }
        QTableWidget { background: #101923; alternate-background-color: #1b2735;
            border: 1px solid #354557; gridline-color: #354557; }
        QTableWidget QLineEdit, QTableWidget QAbstractSpinBox {
            border-radius: 0; padding: 3px 6px; }
        QTextEdit, QPlainTextEdit { background: #101923; border: 1px solid #354557; }
        QStatusBar { background: #111922; color: #aab9ca; }
        QToolTip { color: #e1e8f0; background: #29394a; border: 1px solid #678099; padding: 6px; }
    )"));
}

// Let Qt measure the maximum, special-value text, suffix and arrow controls.
// Fixed size policies keep those measured widths even in a maximized window.
void sizeFields(QWidget *root)
{
    for (auto *spin : root->findChildren<QAbstractSpinBox *>()) {
        spin->ensurePolished();
        spin->setMinimumSize(0, 0);
        spin->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        spin->setFixedWidth(spin->sizeHint().width() + 8);
    }
    for (auto *combo : root->findChildren<QComboBox *>()) {
        combo->ensurePolished();
        combo->setMinimumSize(0, 0);
        combo->setMinimumContentsLength(0);
        combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        combo->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        sizeCombo(combo);
        // Rotator lists and serial ports can change after loading a file.
        QObject::connect(combo->model(), &QAbstractItemModel::rowsInserted, combo, [combo] { sizeCombo(combo); });
        QObject::connect(combo->model(), &QAbstractItemModel::rowsRemoved, combo, [combo] { sizeCombo(combo); });
        QObject::connect(combo->model(), &QAbstractItemModel::dataChanged, combo, [combo] { sizeCombo(combo); });
        QObject::connect(combo->model(), &QAbstractItemModel::modelReset, combo, [combo] { sizeCombo(combo); });
    }
    for (auto *form : root->findChildren<QFormLayout *>()) {
        form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
        form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
        form->setHorizontalSpacing(12);
        form->setVerticalSpacing(8);
    }
    for (auto *layout : root->findChildren<QLayout *>()) {
        layout->setSpacing(8);
        for (int i = 0; i < layout->count(); ++i) {
            auto *widget = layout->itemAt(i)->widget();
            if (qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QComboBox *>(widget))
                layout->setAlignment(widget, Qt::AlignLeft | Qt::AlignVCenter);
        }
    }
    for (auto *field : root->findChildren<QLineEdit *>()) {
        // The editors inside spin boxes / editable combos are sized by their owner.
        if (qobject_cast<QAbstractSpinBox *>(field->parentWidget()) ||
            qobject_cast<QComboBox *>(field->parentWidget())) continue;
        const auto name = field->objectName();
        const bool boundedName = field->maxLength() < 32;
        int characters = boundedName ? field->maxLength() : 26;
        if (name.startsWith("lineEditEthernet")) characters = 15;
        field->setFixedWidth(field->fontMetrics().horizontalAdvance(QString(characters,
            QLatin1Char(boundedName && !name.startsWith("lineEditEthernet") ? 'W' : '0'))) + 24);
    }
    for (auto *frame : root->findChildren<QFrame *>())
        if (frame->frameShape() == QFrame::StyledPanel && !qobject_cast<QAbstractScrollArea *>(frame))
            frame->setFrameShape(QFrame::NoFrame);
}

static QVBoxLayout *column(QWidget *parent, std::initializer_list<QWidget *> widgets)
{
    auto *layout = new QVBoxLayout(parent);
    for (auto *widget : widgets) layout->addWidget(widget, 0, Qt::AlignLeft);
    if (qobject_cast<QGroupBox *>(parent)) layout->setAlignment(Qt::AlignTop);
    else layout->addStretch();
    return layout;
}

void arrange(MainWindowImpl &w)
{
    // Replace the remaining absolute-position pages with layouts. These groups
    // previously clipped when fonts, field heights or display scaling changed.
    for (auto *group : {w.groupBoxSequencerPTTRadio, w.groupBoxSequencerPTTAmp,
                        w.groupBoxSequencerInhibitEnabled, w.groupBoxSequencerAntenna,
                        w.groupBoxSequencer_2}) {
        auto *layout = new QVBoxLayout(group);
        layout->addWidget(group->findChild<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    }
    column(w.groupBoxSequencer_3, {w.radioButtonInhibitPolarityActiveLow, w.radioButtonInhibitPolarityActiveHigh});
    auto *sequence = new QGridLayout(w.frameSequencer);
    sequence->addWidget(w.comboBoxSequencerSelect, 0, 0, 1, 2, Qt::AlignLeft);
    sequence->addWidget(w.groupBoxSequencer, 1, 0, 3, 1, Qt::AlignTop);
    sequence->addWidget(w.groupBoxSequencer_2, 1, 1, Qt::AlignTop);
    sequence->addWidget(w.groupBoxSequencer_3, 2, 1, Qt::AlignTop);
    sequence->addWidget(w.groupBoxPTTInterlock, 3, 1, Qt::AlignTop);
    column(w.tabSequencer, {w.frameSequencer});
    column(w.groupBoxRotators, {w.comboBoxRotators, w.layoutWidget5});
    column(w.frameRotators, {w.groupBoxRotators, w.groupBoxRotatorAzimuth, w.layoutWidget6});
    column(w.tabRotators, {w.frameRotators});
    auto *external = new QGridLayout(w.tabExternalInput);
    external->addWidget(w.groupBoxExternalKeypad, 0, 0, 2, 1, Qt::AlignTop);
    external->addWidget(w.groupBoxAmplifierControl, 0, 1, Qt::AlignTop);
    external->addWidget(w.groupBoxEthernet, 1, 1, Qt::AlignTop);
    external->setColumnStretch(2, 1);
    external->setRowStretch(2, 1);
    column(w.groupBoxAUX, {w.labelButtonsAUX, w.layoutWidget_2});
    column(w.tab, {w.groupBoxAUX, w.groupBoxStatusField});

    // Keep all twelve RX antenna rows visible; the band outputs belong beside
    // the list, below the preamp options, rather than below the twelve rows.
    for (int i = w.gridLayout_19->count()-1; i >= 0; --i)
        if (w.gridLayout_19->itemAt(i)->spacerItem()) delete w.gridLayout_19->takeAt(i);
    w.gridLayout_19->addWidget(w.frameRXAntennaConfiguration, 0, 0, 2, 1, Qt::AlignTop);
    w.gridLayout_19->addWidget(w.groupBoxRXPreamp, 0, 1, Qt::AlignTop);
    w.gridLayout_19->addWidget(w.frameRXAntennaBandOutputs, 1, 1, Qt::AlignTop);
    w.gridLayout_19->setColumnStretch(2, 1);
    w.gridLayout_19->setRowStretch(2, 1);
    w.groupBoxRXPreamp->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);

    for (int i = w.gridLayout_20->count()-1; i >= 0; --i)
        if (w.gridLayout_20->itemAt(i)->spacerItem()) delete w.gridLayout_20->takeAt(i);
    w.gridLayout_20->addWidget(w.checkBoxTXRXEnabled, 0, 1);
    w.gridLayout_20->addWidget(w.checkBoxSK3WButtons, 0, 2);
    w.gridLayout_20->setColumnStretch(3, 1);

    sizeFields(&w);
    // Port names are concise on Windows, but editable paths also support Linux.
    w.comboBoxDevicePort->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    w.comboBoxDevicePort->setMinimumContentsLength(18);
    w.comboBoxDevicePort->setToolTip(QObject::tr("Select a serial port or enter its path. Hover over a port in the list for device details."));
    w.pushButtonRefreshPorts->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    w.connectionPorts->addStretch();
    for (auto *combo : {w.comboBoxAntennaRotator1, w.comboBoxAntennaRotator2,
                       w.comboBoxAntennaRotator3, w.comboBoxAntennaRotator4})
        combo->setMinimumContentsLength(12);
    w.overviewColumns->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    w.overviewColumns->setSpacing(18);
    w.overviewColumns->addStretch();
    w.sliderPollInterval->setMaximumWidth(w.comboBoxRadioType->sizeHint().width());
    for (auto *group : {w.frameRadioInterface, w.frameNetworkConfiguration,
                       w.frameDeviceConfiguration, w.framePowerMeter})
        group->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Maximum);
    w.labelPowerMeterFullScaleHint->hide(); // The field already says "From power meter".
    for (auto *grid : {w.gridLayout_12, w.gridLayout_14, w.gridLayoutAntennaName}) {
        for (int col = 0; col < grid->columnCount(); ++col) grid->setColumnStretch(col, 0);
        grid->setColumnStretch(grid->columnCount(), 1);
    }
    w.gridLayoutAntennaName->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    w.frame_2->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
    if (w.verticalLayout_3->itemAt(w.verticalLayout_3->count()-1)->spacerItem())
        delete w.verticalLayout_3->takeAt(w.verticalLayout_3->count()-1);

    w.tableBandSegments->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    w.tableBandSegments->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    w.tableBandSegments->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Fixed);
    w.tableBandSegments->setColumnWidth(3, w.tableBandSegments->fontMetrics().horizontalAdvance("AMP TUNE")+18);
    const int frequencyWidth = qMax(w.tableBandSegments->cellWidget(0,0)->sizeHint().width(),
        w.fontMetrics().horizontalAdvance(QObject::tr("From kHz")) + 24);
    w.tableBandSegments->setColumnWidth(0, frequencyWidth);
    w.tableBandSegments->setColumnWidth(1, frequencyWidth);
    // Routes need room for several outputs; numeric frequency fields do not.
    for (int row = 0; row < w.tableBandSegments->rowCount(); ++row) {
        auto *route = w.tableBandSegments->cellWidget(row, 2);
        route->setMaximumWidth(QWIDGETSIZE_MAX);
        route->setMinimumWidth(0);
        route->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        w.tableBandSegments->setRowHeight(row, route->sizeHint().height() + 2);
    }
    w.tableBandSegments->setMinimumHeight(w.tableBandSegments->horizontalHeader()->sizeHint().height()
        + w.tableBandSegments->rowHeight(0) * BAND_SEGMENT_MAX + 4);
    w.tableBandSegments->setMaximumHeight(w.tableBandSegments->minimumHeight());

    if (auto *power = w.findChild<QTableWidget *>("tableRadioPower")) {
        power->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        power->setColumnWidth(0, w.fontMetrics().horizontalAdvance("160m") + 28);
        power->setColumnWidth(1, power->cellWidget(0,1)->sizeHint().width() + 16);
        const int rowHeight = power->cellWidget(0,1)->sizeHint().height() + 2;
        power->verticalHeader()->setDefaultSectionSize(rowHeight);
        power->setFixedSize(power->columnWidth(0) + power->columnWidth(1) + 2,
            power->horizontalHeader()->sizeHint().height() + rowHeight * power->rowCount() + 2);
        power->parentWidget()->layout()->setAlignment(power, Qt::AlignLeft);
        if (auto *layout = qobject_cast<QVBoxLayout *>(power->parentWidget()->layout())) {
            layout->setStretch(layout->indexOf(power), 0);
            layout->addStretch(1);
        }
    }

    // Let the window minimum follow its content. Every tab fits without page
    // scrollbars; labels and edit controls remain at their natural widths.
    for (int index = 0; index < w.tabWidgetSettings->count(); ++index) {
        auto *page = w.tabWidgetSettings->widget(index);
        if (page->layout()) {
            page->layout()->setContentsMargins(14, 14, 14, 14);
            page->layout()->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        }
    }
    w.tabWidgetSettings->setCurrentIndex(0);
    w.tabWidgetSettings->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    w.tabWidgetSettings->tabBar()->setExpanding(false);
    w.setMinimumSize(0, 0);
    w.resize(860, 740);
}
}
