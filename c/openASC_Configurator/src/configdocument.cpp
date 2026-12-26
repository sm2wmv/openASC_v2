// SPDX-License-Identifier: GPL-2.0-or-later
#include "configdocument.h"
#include "generic.h"
#include "../../../uC/ext_events.h"
#include "../../../uC/front_panel/radio_interface.h"
#include <QRegularExpression>
#include <QHostAddress>
#include <cmath>

ConfigDocument::ConfigDocument() {
    for(int i=0;i<BAND_MAX;++i) { bandData[i].setIndex(i); bandData[i].setDefaultBandLimits(); }
    sequencerFootswitch.setName("SequencerFootswitch");
    sequencerComputer.setName("SequencerComputer");
    sequencerRadioSense.setName("SequencerRadioSense");
}
quint8 ConfigDocument::requiredLayout() const {
    // Preserve disabled rows, too. A user can reduce the active count and
    // later re-enable S6 without losing its limits, routing or tune flag.
    const int sixth=config_segment_slots(CONFIG_FOLLOWER_VERSION);
    for(const auto &band:bandData)
        if(band.getSegmentCount()>sixth || band.getSegmentLow(sixth) || band.getSegmentHigh(sixth) ||
           !band.getSegmentOutputs(sixth).isEmpty() || band.getSegmentAmpTune(sixth))
            return CONFIG_SIX_SEGMENT_VERSION;
    if(extInput.hasButtonAction(EXT_CTRL_SELECT_SEGMENT_6)) return CONFIG_SIX_SEGMENT_VERSION;
    return settingsClass.getAllowBandFollowers() ? CONFIG_FOLLOWER_VERSION : CONFIG_SEGMENT_TUNE_VERSION;
}
void ConfigDocument::save(QSettings &s) {
    const auto layout=requiredLayout();
    s.setValue("Format/Version",layout>=CONFIG_SIX_SEGMENT_VERSION ? 4 : 3);
    s.setValue("Configurator/SerialPort",preferredPort);
    for(auto &band:bandData) band.writeSettings(s,config_segment_slots(layout));
    rxAntennas.writeSettings(s); sequencerFootswitch.writeSettings(s);
    sequencerComputer.writeSettings(s); sequencerRadioSense.writeSettings(s);
    radioInterface.writeSettings(s); extInput.writeSettings(s);
    settingsClass.writeSettings(s); rotators.writeSettings(s);
    s.setValue("Settings/InhibitActiveHigh",inhibitActiveHigh);
}
bool ConfigDocument::load(QSettings &s,QString &error) {
    if(s.status()!=QSettings::NoError || s.value("Format/Version",0).toInt()>4) {
        error="Unreadable or unsupported configuration file."; return false;
    }
    if(!s.contains("Settings/networkAddress")) { error="This is not an openASC Configurator settings file."; return false; }
    // Validate before conversion to legacy byte fields, which would otherwise
    // silently wrap large/negative values. Array sizes never control C arrays.
    const QRegularExpression byteKeys("(radio(Type|Mode|Baudrate|Stopbits|CIVAddress|PollInterval|SenseInput)|.*(PreDelay|PostDelay)|.*Address.*|.*Addr.*|.*SubAddr.*|.*Count|.*Index|.*Func|buttonFunctionArray|nrOfDevices|PTTInterlockInput|StatusFieldIndex)$");
    for(const auto &key:s.allKeys()) {
        if(key.endsWith("/AmpTune") && !QStringList{"true","false","0","1"}.contains(s.value(key).toString().trimmed().toLower())) {
            error="AMP TUNE must be true or false: "+key; return false;
        }
        if(key=="RadioInterface/PowerEnabled" &&
           !QStringList{"true","false","0","1"}.contains(s.value(key).toString().trimmed().toLower())) {
            error="Radio power control must be true or false."; return false;
        }
        if(key.startsWith("RadioInterface/BandPowerW[") || key=="RadioInterface/FrequencyPopupSeconds" || key=="RadioInterface/SegmentPopupSeconds") {
            bool ok; const int value=s.value(key).toString().toInt(&ok);
            const int maximum=key.contains("BandPowerW[") ? CONFIG_RADIO_POWER_MAX : CONFIG_STATUS_SECONDS_MAX;
            if(!ok || value<0 || value>maximum) { error="Invalid radio power or status duration: "+key; return false; }
        }
        if(key=="RadioInterface/radioRXPreamp") {
            bool ok; const int value=s.value(key).toString().toInt(&ok);
            if(!ok || value<0 || value>static_cast<int>(CONFIG_RX_PREAMP_MAX)) { error="RX preamp must be Disabled, IPO/off, AMP 1 or AMP 2."; return false; }
        }
        if(key=="RadioInterface/radioCATConnection") {
            bool ok=false; const int value=s.value(key).toString().toInt(&ok);
            if(!ok || value<0 || value>1) { error="CAT connection must be the radio connector or USB via a PC bridge."; return false; }
        }
        if((key=="Settings/TXRXEnabled" || key=="Settings/SK3WButtons" || key=="Settings/AllowBandFollowers") &&
            !QStringList{"true","false","0","1"}.contains(s.value(key).toString().trimmed().toLower())) {
            error="Setting must be true or false: "+key; return false;
        }
        if(key.startsWith("Settings/PowerMeterFullScale[")) {
            bool ok; const qlonglong n=s.value(key).toString().toLongLong(&ok);
            if(!ok || n<0 || n>65535) { error="Power-meter full scale must be 0 (from meter) or 1–65535 W: "+key; return false; }
        }
        if(key=="RadioInterface/radioNoPollDuringTX" &&
            !QStringList{"true","false","0","1"}.contains(s.value(key).toString().trimmed().toLower())) {
            error="Don't poll radio during TX must be true or false: "+key; return false;
        }
        if(key=="Settings/PowerMeterBarSamples") {
            bool ok; const qlonglong n=s.value(key).toString().toLongLong(&ok);
            if(!ok || n<1 || n>CONFIG_METER_BAR_SAMPLES_MAX) {
                error="Bar averaging must be a whole number from 1 to 16 samples: "+key; return false;
            }
        }
        if(key=="Settings/PowerMeterTextHoldMs" || key=="Settings/PowerMeterMarkerHoldMs") {
            bool ok; const qlonglong n=s.value(key).toLongLong(&ok);
            if(!ok || n<0 || n>25500 || n%100) {
                error="Peak hold must be 0–25500 ms in steps of 100 ms: "+key; return false;
            }
        }
        if(key.endsWith("/LowKHz") || key.endsWith("/HighKHz") || key.endsWith("/SegmentCount")) {
            bool ok; const int n=s.value(key).toString().toInt(&ok);
            if(!ok || n<0 || n>65535) { error="Invalid frequency segment value: "+key; return false; }
        }
        if(key.endsWith("/size")) {
            bool ok; const int n=s.value(key).toInt(&ok);
            const int limit=key.endsWith("Segments/size") ? BAND_SEGMENT_MAX : key.endsWith("SubMenu/size") ? 4 : key.endsWith("AntennaOutputStr/size") ? 15 : key.endsWith("ButtonFunction/size") ? 21 : 256;
            if(!ok || n<0 || n>limit) { error="Invalid array size: "+key; return false; }
        }
        if(byteKeys.match(key.section('/',-1)).hasMatch() && !key.contains("EthernetIP")) {
            bool ok; const qlonglong n=s.value(key).toLongLong(&ok);
            const bool rotatorId=key.contains("RotatorIndex");
            if(!ok || n<(rotatorId ? -1 : 0) || n>(rotatorId ? 1000000 : 255)) {
                error="Value outside its supported range: "+key; return false;
            }
        }
    }
    ConfigDocument candidate;
    candidate.preferredPort=s.value("Configurator/SerialPort").toString().trimmed();
    for(auto &band:candidate.bandData) band.loadSettings(s);
    candidate.rxAntennas.loadSettings(s); candidate.sequencerFootswitch.loadSettings(s);
    candidate.sequencerComputer.loadSettings(s); candidate.sequencerRadioSense.loadSettings(s);
    candidate.radioInterface.loadSettings(s); candidate.extInput.loadSettings(s);
    candidate.settingsClass.loadSettings(s); candidate.rotators.loadSettings(s);
    candidate.inhibitActiveHigh=s.value("Settings/InhibitActiveHigh",false).toBool();
    // A structurally readable file may contain an old editing mistake. Keep it
    // editable; validation still prevents sending any partial configuration.
    candidate.validate(error);
    *this=candidate; return true;
}
bool ConfigDocument::validate(QString &error) {
    auto fail=[&](const QString &message) { error=message; return false; };
    auto text=[](const QString &s,int size) {
        return s.size()<=size && !s.contains(QChar(0)) && QString::fromLatin1(s.toLatin1())==s;
    };
    QByteArray bytes;
    for(auto &b:bandData) {
        const auto label=b.getBandName()+": ";
        if(b.getDefaultAntenna()!=255 && (b.getDefaultAntenna()<0 || b.getDefaultAntenna()>3)) return fail(label+"invalid default antenna.");
        if(b.getSegmentCount()<1 || b.getSegmentCount()>BAND_SEGMENT_MAX) return fail(label+QString("select 1–%1 frequency segments.").arg(BAND_SEGMENT_MAX));
        if(b.getBandLockConf()<0 || b.getBandLockConf()>((1<<BAND_MAX)-1)) return fail(label+"invalid band lock mask.");
        for(int i=0;i<BAND_SEGMENT_MAX;++i) {
            if(settingsClass.getAmpControlEnabled() && i<b.getSegmentCount() && b.getSegmentAmpTune(i)) {
                if(b.getIndex()>=BAND_LEGACY_COUNT)
                    return fail(label+"AMP TUNE is unavailable on 60 m and 6 m with the installed amplifier band protocol.");
                if(i>=settingsClass.getAmpBandSegmentCount())
                    return fail(label+QString("S%1 AMP TUNE requires at least %1 segments in the amplifier settings.").arg(i+1));
            }
            const int low=b.getSegmentLow(i),high=b.getSegmentHigh(i);
            if(low<0 || high<0 || low>65535 || high>65535 || (i<b.getSegmentCount() && (!low || low>high)))
                return fail(label+QString("segment %1 has invalid frequency limits.").arg(i+1));
            if(!parseOutputRoute(b.getSegmentOutputs(i),bytes,15))
                return fail(label+QString("segment %1 has an invalid output route (maximum 15 encoded bytes).").arg(i+1));
        }
        for(int i=0;i<15;++i) if(!parseOutputRoute(b.getAntennaOutputStr(i),bytes,10)) return fail(label+QString("antenna combination %1 has invalid output route '%2' (outputs start at 1; maximum 10 encoded bytes).").arg(i+1).arg(b.getAntennaOutputStr(i)));
        for(int i=0;i<4;++i) {
            if(!text(b.getAntennaName(i),10)) return fail(label+"antenna names must fit 10 Latin-1 characters.");
            const int type=b.getSubMenuType(i);
            if(type<0 || type>2) return fail(label+"invalid submenu type.");
            if(type==1) {
                if(b.getSubMenu4SQdirectionCount(i)<0 || b.getSubMenu4SQdirectionCount(i)>8) return fail(label+"invalid direction count.");
                for(int j=0;j<8;++j) if(!text(b.getSubMenu4SQdirectionName(i,j),4) || !parseOutputRoute(b.getSubMenu4SQdirectionOutputStr(i,j),bytes,10)) return fail(label+"invalid array name or output route.");
            } else if(type==2) {
                if(b.getSubMenuStackCombinationCount(i)<0 || b.getSubMenuStackCombinationCount(i)>6) return fail(label+"invalid stack count.");
                for(int j=0;j<6;++j) if(!text(b.getSubMenuStackCombinationName(i,j),10) || !parseOutputRoute(b.getSubMenuStackCombinationOutputStr(i,j),bytes,10)) return fail(label+"invalid stack name or output route.");
            }
        }
    }
    for(int i=0;i<12;++i) if(!text(rxAntennas.getAntennaName(i),13) || !parseOutputRoute(rxAntennas.getAntennaOutputStr(i),bytes,10)) return fail("Invalid RX antenna name or output route.");
    for(int i=0;i<RX_BAND_COUNT;++i) if(!parseOutputRoute(rxAntennas.getBandOutputString(i),bytes,10)) return fail("Invalid RX band output route.");
    const int address=settingsClass.getNetworkAddress(), count=settingsClass.getNumberOfDevices();
    if(address<1 || address>254 || count<0 || count>255 || (settingsClass.getDeviceIsMaster() && count<=address)) return fail("The bus address must be 1–254; a master's device count must exceed its address.");
    for(const auto &ip:{settingsClass.getEthernetIPAddr(),settingsClass.getEthernetSubmask(),settingsClass.getEthernetGateway()}) {
        QHostAddress parsed;
        if(!parsed.setAddress(ip) || parsed.protocol()!=QAbstractSocket::IPv4Protocol || ip.count('.')!=3) return fail("Enter complete IPv4 addresses for Ethernet IP, subnet mask and gateway.");
    }
    if(settingsClass.getEthernetPort()>65535 || settingsClass.getPTTInterlockInput()>7 || settingsClass.getStatusFieldIndex()<0 || settingsClass.getStatusFieldIndex()>8) return fail("Invalid device settings.");
    for(int i=0;i<BAND_MAX;++i) if(!std::isfinite(settingsClass.getPowerMeterVSWRAlarm(i)) || settingsClass.getPowerMeterVSWRAlarm(i)<0 || settingsClass.getPowerMeterVSWRAlarm(i)>655.35 || settingsClass.getPowerMeterRefPower(i)>65535) return fail("Invalid power meter alarm limit.");
    if(settingsClass.getPowerMeterUpdateRateText()>65535 || settingsClass.getPowerMeterUpdateRateBargraph()>65535) return fail("Invalid power meter update interval.");
    if(settingsClass.getPowerMeterBarSamples()<1 || settingsClass.getPowerMeterBarSamples()>CONFIG_METER_BAR_SAMPLES_MAX)
        return fail("Bar averaging must be 1–16 samples (1 shows live power).");
    for(int i=0;i<BAND_MAX;++i) if(settingsClass.getPowerMeterFullScale(i)>65535) return fail("Invalid power-meter full scale (0 = from meter, 1–65535 W = custom).");
    for(unsigned int hold:{settingsClass.getPowerMeterTextHold(),settingsClass.getPowerMeterMarkerHold()})
        if(hold>25500 || hold%100) return fail("Peak hold must be 0–25500 ms in steps of 100 ms (0 disables hold).");
    if(radioInterface.getRadioType()>RADIO_MODEL_MAX || radioInterface.getRadioMode()>3 || radioInterface.getBaudrate()>8 || radioInterface.getStopbits()>2 || radioInterface.getSenseInput()>2) return fail("Invalid radio interface settings.");
    if(radioInterface.getRXPreamp()<0 || radioInterface.getRXPreamp()>static_cast<int>(CONFIG_RX_PREAMP_MAX)) return fail("Invalid RX preamp setting.");
    if(radioInterface.getCATConnection()<0 || radioInterface.getCATConnection()>1) return fail("Invalid CAT connection.");
    if(radioInterface.getRXPreamp() && (!radioInterface.getCATEnabled() ||
        (radioInterface.getRadioType()!=RADIO_MODEL_FTDX101 && radioInterface.getRadioType()!=RADIO_MODEL_ELECRAFT_K3)))
        return fail("Automatic RX preamp control requires CAT enabled and the FTDX101D/MP or Elecraft K3 radio profile.");
    if(radioInterface.getFrequencySeconds()<0 || radioInterface.getFrequencySeconds()>60 ||
       radioInterface.getSegmentSeconds()<0 || radioInterface.getSegmentSeconds()>60) return fail("Status popups must be 0–60 seconds (0 disables them).");
    if(radioInterface.getPowerEnabled() && (!radioInterface.getCATEnabled() ||
       (radioInterface.getRadioType()!=RADIO_MODEL_FTDX101 && radioInterface.getRadioType()!=RADIO_MODEL_ELECRAFT_K3)))
        return fail("Radio power control requires CAT enabled and the FTDX101D/MP or Elecraft K3 profile.");
    for(int i=0;i<BAND_MAX;++i) {
        const int power=radioInterface.getBandPower(i);
        if(power<0 || power>200 || (radioInterface.getPowerEnabled() && power &&
           (radioInterface.getRadioType()==RADIO_MODEL_FTDX101 ? power<5 : power>110)))
            return fail("Invalid radio power: use 0 for unchanged, 5–200 W for FTDX101 (D: maximum 100 W), or 1–110 W for K3. The radio must confirm the requested level.");
    }
    error.clear(); return true;
}
void ConfigDocument::send(CommClass &port) {
    QString error; if(!validate(error)) { port.abort(error); return; }
    // Query capabilities before any write: original firmware ignored the create
    // command's payload, so a versioned create alone is not a safe probe.
    port.addTXMessage(CONFIG_READ_INFO,0,nullptr);
    const bool followers=settingsClass.getAllowBandFollowers();
    const unsigned char layout=requiredLayout();
    port.addTXMessage(CTRL_CREATE_EEPROM_TABLE,1,&layout);
    // Send extensions before station records, so older firmware can reject
    // an unsupported option without a partly updated station configuration.
    const unsigned char txrx[]={CTRL_SET_TXRX_POLICY,
        static_cast<unsigned char>(settingsClass.getTXRXEnabled()),
        static_cast<unsigned char>(settingsClass.getSK3WButtons()),
        static_cast<unsigned char>(followers)};
    port.addTXMessage(CTRL_SET_DEVICE_SETTINGS,followers ? sizeof txrx : sizeof txrx-1,txrx);
    unsigned char scales[1+2*CONFIG_METER_SCALE_BANDS]={CTRL_SET_POWERMETER_SCALES};
    for(int i=0;i<BAND_MAX;++i) {
        const auto value=settingsClass.getPowerMeterFullScale(i);
        scales[1+2*i]=value>>8; scales[2+2*i]=value&255;
    }
    port.addTXMessage(CTRL_SET_DEVICE_SETTINGS,sizeof scales,scales);
    const unsigned char policy[]={CTRL_SET_RADIO_POLL_POLICY,
        static_cast<unsigned char>(radioInterface.getNoPollDuringTX())};
    port.addTXMessage(CTRL_SET_RADIO_SETTINGS,sizeof policy,policy);
    const unsigned char preamp[]={CTRL_SET_CAT_OPTIONS,static_cast<unsigned char>(radioInterface.getRXPreamp()),
        static_cast<unsigned char>(radioInterface.getCATConnection())};
    port.addTXMessage(CTRL_SET_RADIO_SETTINGS,sizeof preamp,preamp);
    unsigned char features[4+BAND_MAX]={CTRL_SET_RADIO_FEATURES,static_cast<unsigned char>(radioInterface.getPowerEnabled()),
        static_cast<unsigned char>(radioInterface.getFrequencySeconds()),static_cast<unsigned char>(radioInterface.getSegmentSeconds())};
    for(int i=0;i<BAND_MAX;++i) features[4+i]=radioInterface.getBandPower(i);
    port.addTXMessage(CTRL_SET_RADIO_SETTINGS,sizeof features,features);
    unsigned char segmentTune[1+BAND_MAX]={CTRL_SET_SEGMENT_TUNE};
    for(int band=0;band<BAND_MAX;++band)
        for(int segment=0;segment<BAND_SEGMENT_MAX;++segment)
            if(bandData[band].getSegmentAmpTune(segment)) segmentTune[1+band]|=1u<<segment;
    port.addTXMessage(CTRL_SET_RADIO_SETTINGS,sizeof segmentTune,segmentTune);
    const unsigned char meter[]={CTRL_SET_POWERMETER_DISPLAY,
        static_cast<unsigned char>(settingsClass.getPowerMeterTextHold()/CONFIG_METER_HOLD_STEP_MS),
        static_cast<unsigned char>(settingsClass.getPowerMeterMarkerHold()/CONFIG_METER_HOLD_STEP_MS),
        static_cast<unsigned char>(settingsClass.getPowerMeterBarSamples())};
    port.addTXMessage(CTRL_SET_DEVICE_SETTINGS,sizeof meter,meter);
    for(auto &band:bandData) band.sendSettings(port,config_segment_slots(layout));
    rxAntennas.sendSettings(port); extInput.sendSettings(port);
    settingsClass.sendSettings(port); radioInterface.sendSettings(port);
    sequencerFootswitch.inhibitActiveHigh=inhibitActiveHigh;
    sequencerFootswitch.sendSettings(port); sequencerComputer.sendSettings(port); sequencerRadioSense.sendSettings(port);
    port.addTXMessage(CTRL_SET_SEQUENCER_SETTINGS,CTRL_SET_SEQUENCER_SAVE);
    const unsigned char complete[]={layout,1};
    port.addTXMessage(CTRL_CREATE_EEPROM_TABLE,sizeof complete,complete);
    port.addTXMessage(CTRL_DONE,0,nullptr);
}

namespace {
// Every field access follows an exact record-size check. No host struct casts.
int byte(const QByteArray &b,int i) { return quint8(b.at(i)); }
int word(const QByteArray &b,int i) { return byte(b,i)|(byte(b,i+1)<<8); }
QString ip(const QByteArray &b,int i) { return QString("%1.%2.%3.%4").arg(byte(b,i)).arg(byte(b,i+1)).arg(byte(b,i+2)).arg(byte(b,i+3)); }
}
bool ConfigDocument::decode(const ConfigRecords &records,ConfigDocument &result,QString &error,int version) {
    ConfigDocument d;
    const int segmentSlots=config_segment_slots(version);
    const int bands=version<6 ? BAND_LEGACY_COUNT : BAND_MAX, shift=5*(bands-BAND_LEGACY_COUNT);
    bool valid=true;
    auto record=[&](int kind,int index=0) {
        QByteArray b=records.value((kind<<8)|index);
        if(b.size()!=config_read_size_version(kind,version) || word(b,0)!=b.size()) { valid=false; b=QByteArray(config_read_size_version(kind,version),0); }
        return b;
    };
    auto name=[&](const QByteArray &b,int pos,int length,int capacity) {
        if(length>capacity) { valid=false; return QString(); }
        return QString::fromLatin1(b.mid(pos,length));
    };
    auto route=[&](const QByteArray &b,int pos,int length,int capacity) {
        if(length>capacity) { valid=false; return QString(); }
        bool ok; const auto s=outputRouteText(b.mid(pos,length),&ok); valid=valid && ok; return s;
    };
    const auto settings=record(CONFIG_RECORD_SETTINGS);
    auto &s=d.settingsClass;
    if(records.contains(CONFIG_RECORD_SEGMENT_TUNE<<8)) {
        const auto tune=record(CONFIG_RECORD_SEGMENT_TUNE);
        if(!config_segment_tune_valid(reinterpret_cast<const uint8_t*>(tune.constData()))) valid=false;
        for(int band=0;band<BAND_MAX;++band) {
            if(byte(tune,3+band)>>segmentSlots) valid=false;
            for(int segment=0;segment<segmentSlots;++segment)
                d.bandData[band].setSegmentAmpTune(segment,byte(tune,3+band)&(1u<<segment));
        }
    }
    if(records.contains(CONFIG_RECORD_TXRX_POLICY<<8)) {
        const auto policy=record(CONFIG_RECORD_TXRX_POLICY);
        if(!config_txrx_policy_valid(reinterpret_cast<const uint8_t*>(policy.constData()))) valid=false;
        s.setTXRXEnabled((byte(policy,3)&1)!=0);
        s.setSK3WButtons((byte(policy,3)&2)!=0);
        s.setAllowBandFollowers((byte(policy,3)&4)!=0);
    } // Older boxes always allowed TX/RX mode; keep that default.
    s.setNetworkAddress(byte(settings,2)); s.setNumberOfDevices(byte(settings,3)); s.setDeviceIsMaster(byte(settings,4)!=0);
    for(int i=0;i<21;++i) { d.extInput.setCurrSelectedButton(i); d.extInput.setButtonFunction(byte(settings,5+i)); }
    d.extInput.setCurrSelectedButton(10);
    for(int i=0;i<bands;++i) {
        s.setPowerMeterAddress(i,byte(settings,26+i)); s.setPowerMeterVSWRAlarm(i,word(settings,26+bands+2*i)/100.0f);
        s.setPowerMeterRefPower(i,word(settings,26+3*bands+2*i));
    }
    s.setPowerMeterUpdateRateText(word(settings,71+shift)); s.setPowerMeterUpdateRateBargraph(word(settings,73+shift));
    if(records.contains(CONFIG_RECORD_METER_SCALES<<8)) {
        const auto scales=record(CONFIG_RECORD_METER_SCALES);
        const auto data=reinterpret_cast<const uint8_t*>(scales.constData());
        if(!config_meter_scales_valid(data)) valid=false;
        for(int i=0;i<bands;++i) s.setPowerMeterFullScale(i,config_meter_scale_value(data,i));
    }
    if(records.contains(CONFIG_RECORD_METER<<8)) {
        const auto meter=record(CONFIG_RECORD_METER);
        if(!config_meter_valid(reinterpret_cast<const uint8_t*>(meter.constData()))) valid=false;
        s.setPowerMeterTextHold(byte(meter,3)*CONFIG_METER_HOLD_STEP_MS);
        s.setPowerMeterMarkerHold(byte(meter,4)*CONFIG_METER_HOLD_STEP_MS);
        s.setPowerMeterBarSamples(config_meter_samples(reinterpret_cast<const uint8_t*>(meter.constData())));
    } else {
        // V1 firmware has no peak hold. Do not invent enabled settings on readout.
        s.setPowerMeterTextHold(0); s.setPowerMeterMarkerHold(0);
    }
    s.setPTTInterlockInput(byte(settings,76+shift));
    for(int i=1;i<=3;++i) d.extInput.setAUXFunc(i,byte(settings,76+shift+i));
    s.setAmpControlEnabled(byte(settings,80+shift)!=0); s.setAmpAddr(byte(settings,81+shift)); s.setAmpSubAddr(byte(settings,82+shift));
    for(int i=0;i<16;++i) s.setAmpFuncStatus(i,word(settings,83+shift)&(1<<i));
    s.setAmpBandSegmentCount(byte(settings,85+shift));
    s.setEthernetIPAddr(ip(settings,86+shift)); s.setEthernetSubmask(ip(settings,90+shift)); s.setEthernetGateway(ip(settings,94+shift));
    s.setEthernetPort(word(settings,98+shift)); s.setEthernetLocalMode(byte(settings,100+shift)!=0); s.setStatusFieldIndex(byte(settings,101+shift));
    // The old checkbox was never sent to firmware. Ethernet has no enable bit.
    s.setEthernetEnabled(true);
    const auto radio=record(CONFIG_RECORD_RADIO);
    auto &r=d.radioInterface;
    if(records.contains(CONFIG_RECORD_RADIO_FEATURES<<8)) {
        const auto features=record(CONFIG_RECORD_RADIO_FEATURES);
        if(!config_radio_features_valid(reinterpret_cast<const uint8_t*>(features.constData()))) valid=false;
        r.setPowerEnabled(byte(features,3)!=0); r.setFrequencySeconds(byte(features,4)); r.setSegmentSeconds(byte(features,5));
        for(int i=0;i<BAND_MAX;++i) r.setBandPower(i,byte(features,6+i));
    }
    if(records.contains(CONFIG_RECORD_CAT_OPTIONS<<8)) {
        const auto preamp=record(CONFIG_RECORD_CAT_OPTIONS);
        if(!config_cat_options_valid(reinterpret_cast<const uint8_t*>(preamp.constData()))) valid=false;
        r.setRXPreamp(byte(preamp,3)&3);
        r.setCATConnection((byte(preamp,3)>>2)&1);
    }
    r.setRadioType(byte(radio,2)); r.setRadioMode(byte(radio,3)); r.setBaudrate(byte(radio,4));
    r.setStopbits(byte(radio,5)==0 ? 1 : byte(radio,5)); r.setCIVAddress(byte(radio,6)); r.setSenseInput(byte(radio,8));
    r.setPollInterval(byte(radio,9)); r.setCATEnable(byte(radio,10)!=0);
    if(records.contains(CONFIG_RECORD_RADIO_POLICY<<8)) {
        const auto policy=record(CONFIG_RECORD_RADIO_POLICY);
        if(!config_radio_policy_valid(reinterpret_cast<const uint8_t*>(policy.constData()))) valid=false;
        r.setNoPollDuringTX(byte(policy,3)!=0);
    } // Older firmware always suppressed polls during TX; the default is true.
    const auto ptt=record(CONFIG_RECORD_PTT); const int flags=byte(ptt,26);
    d.inhibitActiveHigh=flags&64;
    SequencerClass *seq[]={&d.sequencerComputer,&d.sequencerFootswitch,&d.sequencerRadioSense};
    for(int i=0;i<3;++i) {
        const int offset=2+8*i;
        seq[i]->setRadioPreDelay(10*byte(ptt,offset)); seq[i]->setRadioPostDelay(10*byte(ptt,offset+1));
        seq[i]->setAmpPreDelay(10*byte(ptt,offset+2)); seq[i]->setAmpPostDelay(10*byte(ptt,offset+3));
        seq[i]->setInhibitPreDelay(10*byte(ptt,offset+4)); seq[i]->setInhibitPostDelay(10*byte(ptt,offset+5));
        seq[i]->setAntennaPostDelay(10*byte(ptt,offset+6));
        seq[i]->setRadioPTTEnabled(byte(ptt,offset+7)&1); seq[i]->setAmpPTTEnabled(byte(ptt,offset+7)&2); seq[i]->setInhibitEnabled(byte(ptt,offset+7)&4);
        seq[i]->setInputEnabled(flags&(i==0 ? 8 : i==1 ? 1 : 2));
        seq[i]->setInputInverted(flags&(i==0 ? 32 : i==2 ? 16 : 0));
    }
    const auto rx=record(CONFIG_RECORD_RX);
    for(int i=0;i<12;++i) {
        d.rxAntennas.setAntennaName(i,name(rx,14+13*i,byte(rx,2+i),13));
        d.rxAntennas.setAntennaOutputStr(i,route(rx,182+10*i,byte(rx,170+i),10));
    }
    for(int i=0;i<(version<6 ? 4 : RX_BAND_COUNT);++i) d.rxAntennas.setBandOutputString(i,route(rx,(version<6 ? 306 : 307)+10*i,byte(rx,302+i),10));
    for(int i=0;i<bands;++i) {
        auto &b=d.bandData[i]; const auto band=record(CONFIG_RECORD_BAND,i), ant=record(CONFIG_RECORD_ANTENNA,i);
        if(version<6) {
            b.setSegmentCount(2);
        b.setBandLimitLowSegLowLimit(word(band,2)); b.setBandLimitLowSegHighLimit(word(band,4));
        b.setBandLimitHighSegLowLimit(word(band,6)); b.setBandLimitHighSegHighLimit(word(band,8));
        b.setBandOutputStrHigh(route(band,12,byte(band,10),15)); b.setBandOutputStrLow(route(band,27,byte(band,11),15)); b.setBandLockConf(word(band,42));
        } else {
            b.setBandLockConf(word(band,2)); b.setSegmentCount(byte(band,4));
            if(b.getSegmentCount()>segmentSlots) valid=false;
            for(int j=0;j<segmentSlots;++j) {
                const int offset=5+20*j;
                b.setSegmentLow(j,word(band,offset)); b.setSegmentHigh(j,word(band,offset+2));
                b.setSegmentOutputs(j,route(band,offset+5,byte(band,offset+4),15));
            }
        }
        b.setDefaultAntenna(byte(ant,257));
        for(int j=0;j<16;++j) b.setCombinationAllowed(j,word(ant,62)&(1<<j));
        for(int j=0;j<15;++j) b.setAntennaOutputStr(j,route(ant,79+10*j,byte(ant,64+j),10));
        for(int j=0;j<4;++j) {
            b.setAntennaName(j,name(ant,10+10*j,byte(ant,6+j),10)); b.setAntennaMultiband(j,byte(ant,50+j)&4);
            const int type=byte(ant,2+j); b.setSubMenuType(j,type);
            if(byte(ant,50+j)&2) {
                const int address=byte(ant,229+j), sub=byte(ant,233+j), degrees=word(ant,237+2*j), heading=word(ant,245+2*j);
                int rot=-1;
                for(int k=0;k<d.rotators.getRotatorCount();++k) if(d.rotators.getRotatorAddress(k)==address && d.rotators.getRotatorSubAddress(k)==sub && d.rotators.getRotatorDegrees(k)==unsigned(degrees) && d.rotators.getRotatorStartHeading(k)==unsigned(heading)) { rot=k; break; }
                if(rot<0) { rot=d.rotators.getRotatorCount(); d.rotators.addRotator(QString("Rotator %1:%2").arg(address).arg(sub),address,sub,heading,degrees); }
                b.setRotatorProperties(j,d.rotators.getRotatorIndex(rot),address,sub,heading,degrees); b.setHasRotator(j,true);
            }
            if(type==1 || type==2) {
                const auto sub=record(type==1 ? CONFIG_RECORD_ARRAY : CONFIG_RECORD_STACK,i*4+j);
                const int entryCount=type==1 ? 8 : 6, width=type==1 ? 4 : 10;
                if(type==1) b.setSubMenu4SQdirectionCount(j,byte(sub,2)); else b.setSubMenuStackCombinationCount(j,byte(sub,2));
                for(int k=0;k<entryCount;++k) {
                    QByteArray raw=sub.mid(3+width*k,width); const int zero=raw.indexOf('\0'); if(zero>=0) raw.truncate(zero);
                    const QString label=QString::fromLatin1(raw), output=route(sub,3+entryCount*(width+1)+10*k,byte(sub,3+entryCount*width+k),10);
                    if(type==1) { b.setSubMenu4SQdirectionName(j,k,label); b.setSubMenu4SQdirectionOutputStr(j,k,output); }
                    else { b.setSubMenuStackCombinationName(j,k,label); b.setSubMenuStackCombinationOutputStr(j,k,output); }
                }
            }
        }
    }
    if(!valid) { error="Stored settings contain an invalid record, name length or output route."; return false; }
    if(!d.validate(error)) return false;
    result=d; return true;
}
