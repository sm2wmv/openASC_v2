#include "submenuimpl.h"
#include "bandclass.h"
#include "generic.h"
#include "appearance.h"
#include <QMessageBox>
#include <QTabBar>
//



void SubMenuImpl::setAntenna(BandClass &bandClass, int antIndex) {
    currBandClass = &bandClass;
    currAntIndex = antIndex;
    labelBandAntenna->setText(bandClass.getBandName() + " - " + bandClass.getAntennaName(antIndex));
    const bool stack = bandClass.getSubMenuType(antIndex) == SUBMENU_STACK;
    radioButtonStack->setChecked(stack); radioButton4SQ->setChecked(!stack);
    tabWidgetType->setCurrentIndex(stack ? 1 : 0);
    spinBoxDirCount->setValue(bandClass.getSubMenu4SQdirectionCount(antIndex));
    spinBoxStackPositions->setValue(bandClass.getSubMenuStackCombinationCount(antIndex));
    lineEditStackName->setText(bandClass.getSubMenuStackName(antIndex));
    // Keep configured inactive entries when the direction count is reduced.
    for(int i=0;i<8;++i) {
        findChild<QLineEdit*>(QString("lineEditDirection%1").arg(i+1))->setText(bandClass.getSubMenu4SQdirectionName(antIndex,i));
        findChild<QLineEdit*>(QString("lineEditOutputStr%1").arg(i+1))->setText(bandClass.getSubMenu4SQdirectionOutputStr(antIndex,i));
    }
    for(int i=0;i<6;++i) {
        findChild<QLineEdit*>(QString("lineEditStackCombo%1").arg(i+1))->setText(bandClass.getSubMenuStackCombinationName(antIndex,i));
        findChild<QLineEdit*>(QString("lineEditStackOutputStr%1").arg(i+1))->setText(bandClass.getSubMenuStackCombinationOutputStr(antIndex,i));
    }
    spinBoxDirCountChanged(spinBoxDirCount->value());
    spinBoxStackPositionsValueChanged(spinBoxStackPositions->value());
}

void SubMenuImpl::radioButton4SQClicked(bool state) {
	if (state == true) {
		tabWidgetType->setCurrentIndex(0);
	}
}

void SubMenuImpl::radioButtonStackClicked(bool state) {
	if (state == true) {
		tabWidgetType->setCurrentIndex(1);
	}
}

void SubMenuImpl::pushButtonSavePressed() {
    QByteArray bytes;
    for(auto *field:findChildren<QLineEdit*>()) {
        if(field->objectName().startsWith(radioButton4SQ->isChecked() ? "lineEditOutputStr" : "lineEditStackOutputStr") && !parseOutputRoute(field->text(),bytes,10)) {
            QMessageBox::warning(this,tr("Invalid output route"),tr("Use outputs@address, with at most 10 encoded bytes per route.")); return;
        }
    }
	if (radioButton4SQ->isChecked()) {
		currBandClass->setSubMenuType(currAntIndex,SUBMENU_VERT_ARRAY);
		
		currBandClass->setSubMenu4SQdirectionCount(currAntIndex,spinBoxDirCount->value());
		
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,0,lineEditDirection1->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,1,lineEditDirection2->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,2,lineEditDirection3->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,3,lineEditDirection4->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,4,lineEditDirection5->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,5,lineEditDirection6->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,6,lineEditDirection7->text());
		currBandClass->setSubMenu4SQdirectionName(currAntIndex,7,lineEditDirection8->text());

		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,0,lineEditOutputStr1->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,1,lineEditOutputStr2->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,2,lineEditOutputStr3->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,3,lineEditOutputStr4->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,4,lineEditOutputStr5->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,5,lineEditOutputStr6->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,6,lineEditOutputStr7->text());
		currBandClass->setSubMenu4SQdirectionOutputStr(currAntIndex,7,lineEditOutputStr8->text());
	}
	else if (radioButtonStack->isChecked()) {
		currBandClass->setSubMenuType(currAntIndex,SUBMENU_STACK);
		
		currBandClass->setSubMenuStackName(currAntIndex,lineEditStackName->text());
		currBandClass->setSubMenuStackCombinationCount(currAntIndex,spinBoxStackPositions->value());
		
		currBandClass->setSubMenuStackCombinationName(currAntIndex,0,lineEditStackCombo1->text());
		currBandClass->setSubMenuStackCombinationName(currAntIndex,1,lineEditStackCombo2->text());
		currBandClass->setSubMenuStackCombinationName(currAntIndex,2,lineEditStackCombo3->text());
		currBandClass->setSubMenuStackCombinationName(currAntIndex,3,lineEditStackCombo4->text());
		currBandClass->setSubMenuStackCombinationName(currAntIndex,4,lineEditStackCombo5->text());
		currBandClass->setSubMenuStackCombinationName(currAntIndex,5,lineEditStackCombo6->text());
		
		currBandClass->setSubMenuStackCombinationOutputStr(currAntIndex,0,lineEditStackOutputStr1->text());
		currBandClass->setSubMenuStackCombinationOutputStr(currAntIndex,1,lineEditStackOutputStr2->text());
		currBandClass->setSubMenuStackCombinationOutputStr(currAntIndex,2,lineEditStackOutputStr3->text());
		currBandClass->setSubMenuStackCombinationOutputStr(currAntIndex,3,lineEditStackOutputStr4->text());
		currBandClass->setSubMenuStackCombinationOutputStr(currAntIndex,4,lineEditStackOutputStr5->text());
		currBandClass->setSubMenuStackCombinationOutputStr(currAntIndex,5,lineEditStackOutputStr6->text());
	}
	
	this->accept();
}

void SubMenuImpl::pushButtonCancelPressed() {
		this->close();
}

void SubMenuImpl::spinBoxDirCountChanged(int count) {
    for(int i=0;i<8;++i) {
        findChild<QLineEdit*>(QString("lineEditDirection%1").arg(i+1))->setEnabled(i<count);
        findChild<QLineEdit*>(QString("lineEditOutputStr%1").arg(i+1))->setEnabled(i<count);
    }
}

void SubMenuImpl::spinBoxStackPositionsValueChanged(int count) {
    for(int i=0;i<6;++i) {
        findChild<QLineEdit*>(QString("lineEditStackCombo%1").arg(i+1))->setEnabled(i<count);
        findChild<QLineEdit*>(QString("lineEditStackOutputStr%1").arg(i+1))->setEnabled(i<count);
    }
}

void SubMenuImpl::setupConnections() {
	connect(radioButton4SQ, SIGNAL(clicked(bool)), this, SLOT(radioButton4SQClicked(bool)));
	connect(radioButtonStack, SIGNAL(clicked(bool)), this, SLOT(radioButtonStackClicked(bool)));
	
	connect(spinBoxDirCount, SIGNAL(valueChanged(int)), this, SLOT(spinBoxDirCountChanged(int)));
	connect(spinBoxStackPositions, SIGNAL(valueChanged(int)), this, SLOT(spinBoxStackPositionsValueChanged(int)));
	
	connect(pushButtonSave, SIGNAL(pressed()), this, SLOT(pushButtonSavePressed()));
	connect(pushButtonCancel, SIGNAL(pressed()), this, SLOT(pushButtonCancelPressed()));
}

SubMenuImpl::SubMenuImpl( QWidget * parent, Qt::WindowFlags f)
	: QDialog(parent, f)
{
	setupUi(this);

    auto *stackLayout = new QVBoxLayout(frameStackSettings);
    stackLayout->setContentsMargins(0,0,0,0);
    stackLayout->addWidget(layoutWidget);
    frameStackSettings->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Maximum);
    verticalLayout_3->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    verticalLayout_5->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    gridLayout_2->setColumnStretch(2,1);
    gridLayout_3->setColumnStretch(2,1);
    // The radio buttons select the saved submenu type. A second tab selector
    // could previously show a different editor without changing that type.
    tabWidgetType->tabBar()->hide();
	
    for(auto *field:findChildren<QLineEdit*>()) {
        if(field->objectName().startsWith("lineEditDirection")) field->setMaxLength(4);
        if(field->objectName().startsWith("lineEditStackCombo")) field->setMaxLength(10);
    }
    spinBoxDirCount->setMinimum(0); spinBoxStackPositions->setMinimum(0);
    setupConnections();
    ConfiguratorAppearance::sizeFields(this);
}
//

