"""Native tests of satellite slots, the actual loop and bounded radio retries."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def extract(path, signature):
    source = (ROOT / path).read_text()
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


radio = re.sub(r'^#.*\n', '', (ROOT / 'src/Frisquet/FrisquetRadio.h').read_text(), flags=re.M)
satellite_fields = (ROOT / 'src/Frisquet/Satellite.h').read_text().split(
    '        RadioSchedule _consigneSchedule;')[1].split('        MODE decodeModeFromRaw')[0]
code = r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <vector>
using byte=uint8_t;
uint32_t tick=0,wallOffset=0;
bool synced=true;
uint32_t millis(){return tick;}
void delay(uint32_t ms){tick+=ms;}
enum {timeNotSet,timeSet};
int timeStatus(){return synced ? timeSet : timeNotSet;}
uint32_t now(){return wallOffset+tick/1000;}
void info(const char*,...){}
void error(const char*,...){}
void logRadio(bool,const byte*,size_t,float=0){}
constexpr int RADIOLIB_ERR_NONE=0,RADIOLIB_ERR_RX_TIMEOUT=-6;
constexpr int RADIOLIB_ERR_TX_TIMEOUT=-5,RADIOLIB_ERR_ADDRESS_NOT_FOUND=-7;
constexpr size_t RADIOLIB_SX126X_MAX_PACKET_LENGTH=255;
struct NetworkID {byte bytes[4];};
''' + extract('src/Frisquet/Utils.h', 'struct fword') + r''';
#include "Frisquet/RadioSchedule.h"
struct Radio {
    bool success=true;
    unsigned rearms=0;
    std::vector<uint32_t> sent;
    std::vector<std::vector<byte>> frames;
    byte reply[7]={};
    int transmit(byte* data,size_t n){
        assert(n>=6);sent.push_back(tick);frames.emplace_back(data,data+n);
        memcpy(reply,data,6);reply[0]=data[1];reply[1]=data[0];reply[4]|=0x80;
        delay(12);return 0;
    }
    int startReceive(){++rearms;return 0;}
    bool hasReceivedPacket(){return success;}
    int readData(byte* out,size_t){memcpy(out,reply,7);return 0;}
    int receive(byte* out,size_t n){
        if(success)return readData(out,n);
        delay(408);return RADIOLIB_ERR_RX_TIMEOUT;
    }
    size_t getPacketLength(){return 7;}
    float getLastPacketRSSI(){return -100;}
};
''' + radio + r'''
volatile bool FrisquetRadio::receivedFlag=false;
volatile bool FrisquetRadio::interruptReceive=false;
bool FrisquetRadio::bufferUnexpectedPacket(const byte*,size_t){return false;}
''' + '\n'.join(extract('src/Frisquet/FrisquetRadio.cpp', method) for method in (
    'int16_t FrisquetRadio::sendAsk(', 'int16_t FrisquetRadio::sendInit(',
    'int16_t FrisquetRadio::selectPacket(', 'int16_t FrisquetRadio::receiveExpected(')) + r'''
constexpr byte ID_ZONE_1=8;
struct Zone {
    enum class MODE_ZONE {INCONNU,CONFORT};
    float ambient=20,setpoint=19;
    MODE_ZONE mode=MODE_ZONE::CONFORT;
    unsigned confirmations=0;
    uint32_t lastChange=0,lastEnvoi=0;
    float getTemperatureAmbiante(){return ambient;}
    float getTemperatureConsigne(){return setpoint;}
    MODE_ZONE getMode(){return mode;}
    uint32_t getLastChange(){return lastChange;}
    uint32_t getLastEnvoi(){return lastEnvoi;}
    void refreshLastEnvoi(){++confirmations;lastEnvoi=millis();}
    void publishMqtt(){}
};
struct Config {
    bool connect=true,known=true;
    bool useConnect(){return connect;}
    bool boilerIdKnown(){return known;}
};
struct Boiler {bool pac=false;void publishMqtt(){}bool estPac(){return pac;}};
struct Satellite {
    Zone _zone;Config cfg;Boiler _chaudiere;FrisquetRadio radioMock;
    byte zone;
    bool associated=true;
    unsigned dates=0,infos=0,consignes=0,ambiance=0;
    Satellite(byte n):zone(n){_modeVirtuel=true;}
    byte getId(){return 7+zone;}
    byte getNumeroZone(){return zone;}
    bool estAssocie(){return associated;}
    Config& getConfig(){return cfg;}
    FrisquetRadio& radio(){return radioMock;}
    void publishMqtt(){}
    void incrementIdMessage(byte){}
    bool exchange(bool write){
        byte response[255]={};size_t length=sizeof(response);byte payload[8]={};
        if(write)return radio().sendInit(getId(),0x80,1,4,1,0xA029,21,
            0xA02F+5*(zone-1),4,payload,8,response,length)==0;
        return radio().sendAsk(getId(),0x80,1,4,1,0xA029,21,response,length)==0;
    }
    bool recupererDate(){++dates;return cfg.known=exchange(false);}
    bool recupererInfosChaudiere(bool initialisation=false){
        ++infos;
        byte response[255]={};size_t length=sizeof(response);
        return radio().sendAsk(getId(),0x80,1,4,1,0xA029,21,response,length,initialisation?1:5)==0;
    }
    bool envoyerTemperatureAmbiante(){
        ++ambiance;
        byte response[255]={};size_t length=sizeof(response);byte payload[2]={0,209};
        return radio().sendInit(getId(),0x80,1,4,1,0xA029,21,
            0xA02F+5*(zone-1),1,payload,2,response,length,true)==0;
    }
    bool envoyerConsigne(){++consignes;return exchange(true);}
    unsigned cdc=0;
    bool recupererTemperatureCDC(){++cdc;return true;}
    void loop();
    RadioSchedule _consigneSchedule;
''' + satellite_fields + '\n};\n' + '\n'.join(extract('src/Frisquet/Satellite.cpp', signature) for signature in (
    'bool Satellite::initialiserEchange(', 'void Satellite::loop(')) + r'''
int main(){
    // Exact boundaries in each ten-minute cycle. Z1 ends when Z2 starts.
    const uint32_t starts[] = {14, 36, 72};
    const uint32_t ends[] = {36, 60, 96};
    for(byte zone=1;zone<=3;++zone){
        const uint32_t begin=starts[zone-1],end=ends[zone-1];
        assert(RadioSchedule::satelliteWindowEnd(zone)==end);
        for(uint32_t sec=0;sec<1200;++sec){
            const bool expected=sec%600>=begin && sec%600<end;
            assert(RadioSchedule::satelliteWindow(sec,zone)==expected);
        }
        RadioSchedule schedule;
        assert(!schedule.dueSatelliteAt(begin-1,1000,zone));
        assert(schedule.dueSatelliteAt(begin,2000,zone));
        assert(!schedule.dueSatelliteAt(begin+1,3000,zone));
        assert(!schedule.dueSatelliteAt(end,26000,zone));
        assert(schedule.dueSatelliteAt(begin+600,602000,zone));
        assert(!schedule.dueSatelliteAt(begin+1200,603000,zone)); // clock jump
        RadioSchedule wrap;
        assert(wrap.dueSatelliteAt(begin,UINT32_MAX-1000,zone));
        assert(wrap.dueSatelliteAt(begin+600,598999,zone));
    }
    assert(!RadioSchedule::satelliteWindow(30,0));
    assert(!RadioSchedule::satelliteWindow(30,4));
    RadioSchedule invalid;
    assert(!invalid.dueSatelliteAt(0,0,0));
    assert(!invalid.dueSatelliteAt(0,0,4));
    RadioSchedule readings;
    assert(!readings.dueAt(30,0,600,30)); // protected slots remain silent
    assert(readings.dueAt(180,1000,600,180));
    assert(!readings.dueAt(181,2000,600,180));
    assert(readings.dueAt(780,601000,600,180));

    for(uint32_t center: {134U, 278U, 422U, 566U}){
        for(uint32_t cycle: {0U,600U}){
            assert(!RadioSchedule::physicalWakeReserved(cycle+center-23));
            assert(RadioSchedule::physicalWakeReserved(cycle+center-22));
            assert(RadioSchedule::physicalWakeReserved(cycle+center+9));
            assert(!RadioSchedule::physicalWakeReserved(cycle+center+10));
        }
    }

    // Outdoor probe: a dedicated slot inside the readings' quiet window.
    for(uint32_t sec=0;sec<1200;++sec){
        RadioSchedule probe;
        assert(probe.dueOutdoorTemperatureAt(sec,0)==
            (sec%600>=589 && sec%600<599));
    }
    RadioSchedule probe,blockedRead;
    assert(!blockedRead.dueAt(589,589000,600,589));
    assert(probe.dueOutdoorTemperatureAt(589,589000));
    assert(!probe.dueOutdoorTemperatureAt(590,590000));
    assert(!probe.dueOutdoorTemperatureAt(599,599000));
    assert(probe.dueOutdoorTemperatureAt(1189,1189000));
    assert(!probe.dueOutdoorTemperatureAt(1789,1190000)); // clock jump
    RadioSchedule missed;
    assert(!missed.dueOutdoorTemperatureAt(600,600000));
    assert(missed.dueOutdoorTemperatureAt(1189,1189000));
    RadioSchedule probeWrap;
    assert(probeWrap.dueOutdoorTemperatureAt(589,UINT32_MAX-1000));
    assert(probeWrap.dueOutdoorTemperatureAt(1189,598999));
    synced=false;tick=589000;wallOffset=123;
    RadioSchedule unsyncedProbe;
    assert(unsyncedProbe.dueOutdoorTemperature());
    synced=true;tick=0;wallOffset=0;

    // Actual radio retries stop at the deadline, including ACK waits.
    for(bool write: {false,true})for(uint32_t start: {0U,UINT32_MAX-100U}){
        tick=start;FrisquetRadio radio;radio.success=false;
        byte payload[8]={},response[255]={};size_t length=255;
        {
            FrisquetRadio::TransmitWindow window(radio,1000);
            const int result=write
                ? radio.sendInit(8,0x80,1,4,1,0xA029,21,0xA02F,4,payload,8,response,length)
                : radio.sendAsk(8,0x80,1,4,1,0xA029,21,response,length);
            assert(result!=0 && !radio.sent.empty());
            for(uint32_t at:radio.sent)assert(uint32_t(at-start)<900);
            assert(uint32_t(tick-start)<=1030);
            const auto count=radio.sent.size();
            delay(1100);assert(radio.transmit(payload,8)!=0);
            assert(radio.sent.size()==count);
        }
        assert(radio.transmit(payload,8)==0); // scope restored for other devices
    }

    // A synchronized virtual satellite starts sending at its slot opening.
    for(byte zone=1;zone<=3;++zone){
        Satellite satellite(zone);satellite._initialReadPending=false;
        tick=starts[zone-1]*1000-1;
        satellite.loop();assert(satellite.consignes==0);
        ++tick;
        satellite.loop();assert(satellite.consignes==1);
    }

    // Both cold and synchronized boots start with exactly one ambient write.
    for(bool clockKnown: {false,true})for(byte zone=1;zone<=3;++zone){
        tick=2000;wallOffset=0;synced=clockKnown;
        Satellite s(zone);s.loop();s.loop();
        assert(s.ambiance==1 && s.consignes==0 && s.dates==0 && !s._initialReadPending);
        const auto& frame=s.radioMock.frames.at(0);
        assert(s.radioMock.frames.size()==1 && frame.size()==17);
        assert(frame[6]==0xA0 && frame[7]==0x29 && frame[9]==21);
        assert(frame[10]==0xA0 && frame[11]==0x2F+5*(zone-1) && frame[13]==1);
        assert(frame[14]==2 && frame[15]==0 && frame[16]==209);
    }
    synced=true;tick=2000;Satellite unknown(3);unknown.cfg.known=false;
    unknown.loop();assert(unknown.dates==1 && unknown.ambiance==1);
    // After the immediate exchange, scheduled retries stay inside each slot.
    for(byte zone=1;zone<=3;++zone)for(bool success: {false,true}){
        tick=0;wallOffset=0;Satellite s(zone);s.radioMock.success=success;
        for(uint32_t step=0;step<13000;++step){
            s.loop();delay(100);
            if(tick>=1300000)break;
        }
        assert(!s.radioMock.sent.empty());
        assert(s.radioMock.sent[0]==0);
        for(size_t i=1;i<s.radioMock.sent.size();++i)
            assert(RadioSchedule::satelliteWindow(s.radioMock.sent[i]/1000,zone));
        if(success)assert(s._zone.confirmations==3 && s.ambiance==1);
        else assert(s._zone.confirmations==0 && s.ambiance>3);
    }
    synced=false;tick=2000;Satellite noReply(1);noReply.radioMock.success=false;
    noReply.loop();noReply.loop();assert(noReply.radioMock.sent.size()==1);
    tick=14000;noReply.loop();noReply.loop();assert(noReply.radioMock.sent.size()==2);
    tick=614000;noReply.loop();assert(noReply.radioMock.sent.size()==3);
    synced=true;tick=2000;Satellite incomplete(2);incomplete._zone.ambient=NAN;
    incomplete.loop();incomplete.loop();
    assert(incomplete.dates==0 && incomplete.infos==1 && incomplete.consignes==0);
    tick=36000;incomplete.loop();assert(incomplete.infos==2);
    tick=14000;Satellite bootInSlot(1);bootInSlot.loop();bootInSlot.loop();
    assert(bootInSlot.ambiance==1 && bootInSlot.consignes==0);
    // A setpoint failure is retried on the next loop in the same window.
    tick=14000;Satellite retrying(1);retrying._initialReadPending=false;
    retrying.radioMock.success=false;retrying.loop();
    assert(retrying.consignes==1 && retrying._zone.confirmations==0);
    retrying.radioMock.success=true;retrying.loop();
    assert(retrying.consignes==2 && retrying._zone.confirmations==1);
    retrying.loop();assert(retrying.consignes==2);
    tick=614000;retrying.loop();assert(retrying.consignes==3);
    // A late start cannot transmit into Z2, and resumes in the next Z1 slot.
    tick=34000;Satellite late(1);late._initialReadPending=false;
    late.radioMock.success=false;late.loop();
    assert(!late.radioMock.sent.empty());
    for(auto at:late.radioMock.sent)assert(at<36000);
    tick=36000;const auto count=late.radioMock.sent.size();late.loop();
    assert(late.radioMock.sent.size()==count);
    tick=614000;late.radioMock.success=true;late.loop();
    assert(late._zone.confirmations==1);
    // The initial ambient exchange runs first. Manual changes then bypass the slots.
    // They do not shift the next periodic slot and do not flood on failure.
    for(byte zone=1;zone<=3;++zone){
        tick=200000;Satellite manual(zone);manual._zone.lastChange=tick;
        assert(!RadioSchedule::satelliteWindow(tick/1000,zone));
        manual.loop();assert(manual.ambiance==1 && manual.consignes==0);
        manual.loop();assert(manual.consignes==1 && manual.dates==0);
        assert(manual._zone.confirmations==1);
        manual.loop();assert(manual.consignes==1);
        tick=210000;manual._zone.lastChange=tick;manual.loop();
        assert(manual.consignes==2 && manual._zone.confirmations==2);
        tick=(600+starts[zone-1])*1000;manual.loop();
        assert(manual.consignes==3);

        tick=200000;Satellite failed(zone);failed._initialReadPending=false;
        failed._zone.lastChange=tick;failed.radioMock.success=false;
        failed.loop();assert(failed.consignes==1 && failed._zone.confirmations==0);
        failed.loop();assert(failed.consignes==1);
        tick=(600+starts[zone-1])*1000;failed.radioMock.success=true;failed.loop();
        assert(failed.consignes==2 && failed._zone.confirmations==1);
    }
    tick=14000;Satellite sameSlot(1);sameSlot._zone.lastChange=tick;
    sameSlot.loop();sameSlot.loop();assert(sameSlot.consignes==1);
    // Without Connect, Z1 reads the heating body at :03 and :08, never on a heat pump.
    for(bool pac: {false,true}){
        tick=0;Satellite alone(1);alone.cfg.connect=false;alone._chaudiere.pac=pac;
        for(uint32_t step=0;step<7000;++step){alone.loop();delay(100);}
        assert(pac ? alone.cdc==0 : alone.cdc>=2);
    }
    tick=0;Satellite physical(1);physical._modeVirtuel=false;physical.loop();
    assert(physical.radioMock.sent.empty());
    synced=false;tick=30000;assert(RadioSchedule::clockSeconds()==30);
    puts("OK: Z1 00:14, Z2 00:36, Z3 01:12; slots, retries, deadlines, startup, incomplete data, wrap and clock jumps");
}
'''

with tempfile.TemporaryDirectory(prefix='ofv-satellite-slots-') as directory:
    temp = Path(directory)
    (temp / 'Arduino.h').write_text('#pragma once\n')
    (temp / 'TimeLib.h').write_text('#pragma once\n')
    (temp / 'test.cpp').write_text(code)
    binary = temp / 'test'
    subprocess.run([
        'c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-copy',
        '-Wno-vla', '-Wno-unused-parameter',
        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
        '-I', str(temp), '-I', str(ROOT / 'src'), str(temp / 'test.cpp'), '-o', str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
