// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef COMMCLASS_H
#define COMMCLASS_H
#include <QObject>
#include <QIODevice>
#include <QSerialPort>
#include <QQueue>
#include <QTimer>
#include <QPointer>

//! The serial acknowledge of the computer communication protocol
#define COMPUTER_COMM_ACK				0xFA
//! The serial NOT acknowledge of the computer communication protocol
#define COMPUTER_COMM_NACK			0xFB

//! Command to force the openASC box into bootloader mode
#define COMPUTER_COMM_ENTER_BOOTLOADER		0x01
#define CTRL_REBOOT												0x02
#define CTRL_GET_FIRMWARE_REV							0x03
//! This function just replies with the same command, this is so we can see when something has been finished
#define CTRL_DONE													0x04

#define CTRL_SET_TIME  										0x10
#define CTRL_SET_ANT_DATA									0x11
#define CTRL_CREATE_EEPROM_TABLE					0x12
#define CTRL_SET_RX_ANT_DATA							0x13
#define CTRL_SET_RADIO_SETTINGS						0x14
#define CTRL_SET_DEVICE_SETTINGS					0x15
#define CTRL_SET_BAND_DATA								0x16
#define CTRL_SET_EXT_INPUT								0x17
#define CTRL_SET_SEQUENCER_SETTINGS				0x18

/* Defines for the radio settings */
#define CTRL_SET_RADIO_SETTINGS_SAVE		0x01
#define CTRL_SET_RADIO_SETTINGS_ALL			0x02

/* Defines for the antenna data */
#define CTRL_SET_ANT_DATA_SAVE						0x01
#define CTRL_SET_ANT_DATA_TEXT						0x02
#define CTRL_SET_ANT_DATA_SUB_MENU_TYPE		0x03
#define CTRL_SET_ANT_DATA_ANT_FLAGS				0x04
#define CTRL_SET_ANT_DATA_COMB_ALLOWED		0x05
#define CTRL_SET_ANT_DATA_ANT_OUT_STR			0x06
#define CTRL_SET_ANT_ROTATOR_DATA					0x07
#define CTRL_SET_ANT_DEFAULT_INDEX				0x08
#define CTRL_SET_ANT_SUB_MENU_DATA				0x09
#define CTRL_SET_ANT_SUB_MENU_TEXT				0x0A
#define CTRL_SET_ANT_SUB_MENU_OUTPUT_STR  0x0B


/* Defines for the band data */
#define CTRL_SET_BAND_DATA_LIMITS			0x01
#define CTRL_SET_BAND_DATA_LOW_OUT_STR		0x02
#define CTRL_SET_BAND_DATA_HIGH_OUT_STR		0x03
#define CTRL_SET_BAND_LOCK_CONF             0x04
#define CTRL_SET_BAND_DATA_SAVE				0x07

/* Defines for the rx antenna data */
#define CTRL_SET_RX_ANT_DATA_TEXT						0x01
#define CTRL_SET_RX_ANT_DATA_ANT_OUT_STR		0x02
#define CTRL_SET_RX_ANT_DATA_BAND_OUT_STR		0x03
#define CTRL_SET_RX_ANT_DATA_SAVE						0x07

/* Defines for the device settings */
#define CTRL_SET_DEVICE_SETTINGS_NETWORK      0x01
#define CTRL_SET_POWERMETER_SETTINGS          0x02
#define CTRL_SET_DEVICE_SETTINGS_OTHER        0x03
#define CTRL_SET_DEVICE_SETTINGS_EXT_INPUTS   0x04
#define CTRL_SET_DEVICE_SETTINGS_ETHERNET     0x05
#define CTRL_SET_POWERMETER_DISPLAY           0x06
#define CTRL_SET_RADIO_POLL_POLICY            0x03
#define CTRL_SET_CAT_OPTIONS                    0x04
#define CTRL_SET_RADIO_FEATURES                 0x05
#define CTRL_SET_SEGMENT_TUNE                   0x06
#define CTRL_SET_DEVICE_SETTINGS_SAVE         0x07
#define CTRL_SET_POWERMETER_SCALES             0x08
#define CTRL_SET_TXRX_POLICY                  0x09

/* Defines for the sequencer settings */
#define CTRL_SET_SEQUENCER_SAVE					0x01
#define CTRL_SET_SEQUENCER_FOOTSWITCH		0x02
#define CTRL_SET_SEQUENCER_COMPUTER			0x03
#define CTRL_SET_SEQUENCER_RADIO_SENSE	0x04

#define OUTPUT_ADDR_DELIMITER			0xFF

#define EVENT_TYPE_REV_INFO             0
#define EVENT_TYPE_TRANSMISSION_DONE    1

// One event-loop owner, one outstanding request. No shared worker queues.
class CommClass : public QObject {
    Q_OBJECT
public:
    explicit CommClass(QIODevice *transport=nullptr, QObject *parent=nullptr);
    ~CommClass() override;
    int openPort(const QString &name);
    int closePort();
    bool isOpen() const;
    bool isBusy() const { return waking || waiting || notifying || !queue.isEmpty(); }
    void requestSetup();
    QString errorString() const { return error; }
    void addTXMessage(unsigned char cmd, unsigned char length, const unsigned char *data);
    void addTXMessage(unsigned char cmd, unsigned char data);
    QList<QByteArray> pendingFrames() const { return queue; }
    void cancel();
    void abort(const QString &message) { fail(message); }
signals:
    void eventReceieved(char,QString);
    void responseReceived(quint8 command, QByteArray payload);
    void setupReady();
    void failed(QString message);
    void stateChanged();
    void progress(int completed,int total);
private:
    QSerialPort port;
    QPointer<QIODevice> device;
    QQueue<QByteArray> queue;
    QByteArray received;
    QTimer timeout;
    QString error;
    bool waiting=false,notifying=false;
    bool waking=false;
    void pulseDtr(unsigned epoch,int index);
    unsigned generation=0;
    int completed=0, total=0;
    void receive();
    void pump();
    void fail(const QString &message);
};
#endif
