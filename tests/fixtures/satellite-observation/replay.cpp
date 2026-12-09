// Traitement Satellite réel avec réponses radio synthétiques et simulation MQTT.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include "Frisquet/BoilerIdentity.h"
using byte = uint8_t;
using std::isnan;
struct RadioSchedule {};
class String : public std::string {
public:
    using std::string::string;
    String(const std::string& s): std::string(s) {}
    String(unsigned n): std::string(std::to_string(n)) {}
    String(int n): std::string(std::to_string(n)) {}
};
struct Preferences {};
struct MqttTopic {String full;};
struct MqttEntity {String value; MqttTopic stateTopic;};
struct MqttManager {
    unsigned publications = 0;
    void publishState(MqttEntity& entity, const String& value) {
        entity.value = value;
        ++publications;
    }
};
struct Config {byte boilerId(){return 0x80;}};
constexpr int ID_CHAUDIERE = 0x80;
constexpr int RADIOLIB_ERR_NONE = 0;
constexpr int RADIOLIB_ERR_ADDRESS_NOT_FOUND = -7;
constexpr int RADIOLIB_SX126X_MAX_PACKET_LENGTH = 255;
void delay(unsigned) {}
uint32_t millis() { return 100; }
void info(const char*, ...) {}
void error(const char*, ...) {}
void warning(const String&) {}
struct fword {
    byte b[2];
    uint16_t toUInt16() const { return (uint16_t(b[0]) << 8) | b[1]; }
};
struct temperature8 {byte value;};
struct temperature16 : fword {float toFloat() const { return toUInt16() / 10.0f; }};
struct Date {Date(const byte*) {}};
struct Chaudiere {
    struct ETAT_CHAUDIERE {};
    unsigned stateUpdates=0;
    void setEtatChaudiere(byte) {++stateUpdates;}
    ETAT_CHAUDIERE getEtatChaudiere() {return {};}
};
class FrisquetRadio {
public:
    #include "wire-types.inc"
    #include "radio-stub.inc"
};
#include "buffer.inc"
struct FrisquetDevice {
    FrisquetRadio& link;
    byte id, association = 0, message = 0;
    unsigned dateUpdates=0;
    FrisquetDevice(FrisquetRadio& radio, Config&, MqttManager&, byte id): link(radio), id(id) {}
    FrisquetRadio& radio() {return link;}
    Config config; Config& getConfig(){return config;}
    byte getId() {return id;}
    byte getIdMessage() {return message;}
    byte getIdAssociation() {return association;}
    void setIdMessage(byte n) {message=n;}
    void setIdAssociation(byte n) {association=n;}
    void incrementIdMessage(byte n) {message+=n;}
    void setDate(Date) {++dateUpdates;}
    bool setDateRecue(const byte* bcd) {if(!BoilerIdentity::validDate(bcd)) return false; ++dateUpdates; return true;}
    void confirmerChaudiere(byte boiler) {assert(BoilerIdentity::valid(boiler));}
};
#include "classes.inc"

void Zone::saveConfig() {}
void Zone::publishMqtt() {publierMode();}
uint8_t Zone::getNumeroZone() {return _idZone == 8 ? 1 : _idZone == 9 ? 2 : 3;}
uint8_t Zone::getIdZone() {return _idZone;}
bool Zone::programmeDisponible() const {return true;}
void Zone::setPilotageActif(bool actif) {_pilotageActif=actif;}
void Zone::setTemperatureAmbiante(float value) {_temperatureAmbiante=value;}
bool Zone::reconnaitreReglages(const byte*, size_t) {return false;}
void Zone::setTemperatureConsigne(float value) {_reglages.consigne=value;}
float Zone::getTemperatureConsigne() {return _reglages.consigne;}
void Satellite::saveConfig() {}
void Satellite::publishMqtt() {}
bool Satellite::envoyerConsigne() {assert(false && "le test ne doit jamais émettre de commande radio"); return false;}

#include "methods.inc"
// Paquets synthétiques : seuls les champs utilisés par le traitement sont renseignés.
std::vector<byte> makeRequest(byte mode) {
    static_assert(sizeof(FrisquetRadio::RadioTrameHeader) == 6);
    static_assert(sizeof(FrisquetRadio::RadioTrameInit) == 9);
    std::vector<byte> request(23, 0);
    FrisquetRadio::RadioTrameHeader header;
    header.idDestinataire = ID_CHAUDIERE;
    header.idExpediteur = 8;
    header.idAssociation = 1;
    header.idMessage = 2;
    header.idReception = 1;
    header.type = FrisquetRadio::INIT;
    memcpy(request.data(), &header, sizeof(header));
    // Lire A029 et écrire quatre mots dans A02F.
    request[6] = 0xA0; request[7] = 0x29; request[9] = 0x15;
    request[10] = 0xA0; request[11] = 0x2F; request[13] = 4; request[14] = 8;
    request[16] = 200; // 20 degrés mesurés
    request[18] = 210; // 21 degrés demandés
    request[20] = mode;
    return request;
}

std::vector<byte> makeReply(byte mode) {
    const auto request = makeRequest(mode);
    FrisquetRadio::RadioTrameHeader header, response;
    memcpy(&header, request.data(), sizeof(header));
    header.answer(response);
    std::vector<byte> reply(49, 0);
    memcpy(reply.data(), &response, sizeof(response));
    reply[6] = 42;
    for (unsigned zone = 0; zone < 3; ++zone) {
        reply[20 + zone * 10] = 200;
        reply[22 + zone * 10] = 210;
        reply[24 + zone * 10] = mode;
    }
    return reply;
}

int main() {
    for (const byte raw : {0x25, 0x20, 0x05, 0x45, 0x01}) {
        for (const auto source : {Zone::CONNECT, Zone::SATELLITE_PHYSIQUE}) {
            MqttManager mqtt; Config config; FrisquetRadio radio; Chaudiere boiler;
            Zone zone(8, mqtt); zone.setSource(source); zone._mqttPret=true;
            // Représenter la consigne mémorisée ; l’état observé est initialement inconnu.
            zone.setMode(Zone::AUTO, true);
            Satellite satellite(radio, config, mqtt, zone, boiler);
            auto request=makeRequest(raw);
            radio.reply=makeReply(raw);
            assert(request.size()==23 && radio.reply.size()==49);
            assert(satellite.onReceive(request.data(), request.size()));
            assert(zone._modeObserve==Zone::INCONNU);
            memset(request.data(), 0xDD, request.size()); // la requête conservée doit être une copie indépendante
            satellite.pollObservation();
            printf("octet=0x%02X source=%s demande=%u observe=%u mode=%s regime=%s boost=%s\n",
                raw, source==Zone::CONNECT ? "Connect" : "satellite", zone._reglages.mode,
                zone._modeObserve, zone._mqttEntities.preset.value.c_str(),
                zone._mqttEntities.regime.value.c_str(), zone._mqttEntities.boost.value.c_str());

            const auto mode=(raw==0x25 || raw==0x20) ? Zone::AUTO : Zone::CONFORT;
            const char* preset=raw==0x45 ? "Boost" : mode==Zone::AUTO ? "Auto" : "Confort";
            assert(zone._modeObserve==mode);
            assert(zone._mqttEntities.preset.value==preset);
            assert(zone._mqttEntities.regime.value==(raw==0x20 ? "Réduit" : "Confort"));
            assert(zone._mqttEntities.boost.value==(raw==0x45 ? "ON" : "OFF"));

        }
    }
    for (bool overrideMode : {false,true}) {
        MqttManager mqtt; Config config; FrisquetRadio radio; Chaudiere boiler;
        Zone zone(8,mqtt); zone.setSource(Zone::CONNECT); zone._mqttPret=true;
        Satellite satellite(radio,config,mqtt,zone,boiler);
        auto request=makeRequest(0x25);radio.reply=makeReply(0x25);
        assert(satellite.onReceive(request.data(),request.size()));
        if (overrideMode) satellite.setEcrasement(true);
        else radio.cancelObservation();
        satellite.pollObservation();
        assert(!satellite._observationPending && zone._modeObserve==Zone::INCONNU);
        assert(!mqtt.publications);
    }
    for (unsigned raw : {0x21,0x24,0x22,0x23,0x26,0x27,0x00,0x04,0x10,0x14,0x41,0x08,0x40,0x60,0x80,0xff}) {
        for (unsigned zoneNumber=1;zoneNumber<=3;++zoneNumber) {
            MqttManager mqtt; Config config; FrisquetRadio radio; Chaudiere boiler;
            const byte id=zoneNumber+7;
            Zone zone(id,mqtt); zone.setSource(Zone::CONNECT); zone._mqttPret=true;
            zone.setMode(Zone::CONFORT); zone.setModeOptions(0x41);
            Satellite satellite(radio,config,mqtt,zone,boiler);
            auto request=makeRequest(0x25); request[1]=id;
            request[11]=0x2F+5*(zoneNumber-1);
            radio.reply=makeReply(0x25); radio.reply[0]=id;
            // Contredire volontairement la requête pour vérifier la source utilisée.
            radio.reply[24+(zoneNumber-1)*10]=raw;
            assert(satellite.onReceive(request.data(),request.size()));
            satellite.pollObservation();
            const bool invalid=raw==0x08 || raw==0x40 || raw==0x60 || raw==0x80 || raw==0xff;
            if (invalid) assert(zone._modeObserve==Zone::INCONNU);
            else {
                const auto expected=(raw==0x10 || raw==0x14) ? Zone::HORS_GEL : (raw&0x22) ? Zone::AUTO : (raw&1) ? Zone::CONFORT : Zone::REDUIT;
                assert(zone._modeObserve==expected);
                if (raw==0x10 || raw==0x14) assert(zone._mqttEntities.preset.value=="Hors Gel");
                if (raw&2) assert(zone._mqttEntities.preset.value==((raw&1) ? "Dérogation Confort" : "Dérogation Réduit"));
                assert(bool(zone._optionsObservees&0x40)==bool(raw&0x40));
            }
            if (invalid) {
                assert(zone._reglages.mode==Zone::CONFORT && zone._reglages.options==0x41);
            }
        }
    }
    // Toute réponse chaudière trop courte est rejetée avant mise à jour de l’état observé.
    for (size_t size=0;size<49;++size) {
        MqttManager mqtt; Config config; FrisquetRadio radio; Chaudiere boiler;
        Zone zone(8,mqtt); zone.setSource(Zone::CONNECT); zone._mqttPret=true;
        Satellite satellite(radio,config,mqtt,zone,boiler);
        auto request=makeRequest(0x25);
        radio.reply=makeReply(0x25);radio.reply.resize(size);
        assert(satellite.onReceive(request.data(),request.size()));
        satellite.pollObservation();
        assert(zone._modeObserve==Zone::INCONNU && mqtt.publications==0);
    }

    // Capture Prestige 2012 : le satellite lit un seul mot A033, et non le
    // grand bloc A029. La réponse complète ne fait donc que neuf octets.
    const std::vector<byte> legacyRequest={
        0x80,0x08,0xB0,0x10,0x01,0x17,0xA0,0x33,0x00,0x01,
        0xA0,0x2F,0x00,0x04,0x08,0x00,0xE1,0x00,0xD7,0x00,0x01,0x00,0xD2};
    const std::vector<byte> legacyReply={0x08,0x80,0xB0,0x10,0x81,0x17,0x02,0x00,0xC6};
    for(byte boilerId: {0x80,0x84}) for(byte zoneId: {8,9,10}) {
        // Seule Z1 est capturée ; les autres combinaisons vérifient le routage.
        for(unsigned scenario=0;scenario<9;++scenario) {
            MqttManager mqtt;Config config;FrisquetRadio radio;Chaudiere boiler;
            Zone zone(zoneId,mqtt);zone.setSource(Zone::SATELLITE_PHYSIQUE);zone._mqttPret=true;
            Satellite satellite(radio,config,mqtt,zone,boiler);
            auto request=legacyRequest;request[0]=boilerId;request[1]=zoneId;
            request[11]+=5*(zoneId-8);
            radio.reply=legacyReply;radio.reply[0]=zoneId;radio.reply[1]=boilerId;
            if(scenario==1)radio.reply[2]^=1; // wrong association
            if(scenario==2)radio.reply[6]=3; // inconsistent length
            if(scenario==3)radio.reply.resize(8); // truncated word
            if(scenario==4)radio.reply.clear(); // no reply
            if(scenario==5)request[9]=0x15; // short reply to a long read
            if(scenario==6){radio.reply.push_back(0);radio.reply[6]=3;} // malformed word
            if(scenario==7)radio.reply[3]^=1; // wrong message
            if(scenario==8)radio.reply[1]=0x20; // wrong boiler
            assert(satellite.onReceive(request.data(),request.size()));
            assert(!mqtt.publications);
            satellite.pollObservation();
            if(scenario==0) {
                assert(zone._temperatureAmbiante==22.5f && zone.getTemperatureConsigne()==21.5f);
                assert(zone._modeObserve==Zone::CONFORT);
                assert(zone._mqttEntities.preset.value=="Confort" && mqtt.publications);
                assert(satellite.getIdAssociation()==0xB0 && satellite.getIdMessage()==0x10);
                // 00 C6 is not an ambient temperature, a date or boiler status.
                assert(!satellite.dateUpdates && !boiler.stateUpdates);
                assert(!satellite.onReceive(request.data(),request.size()));
            } else {
                assert(!mqtt.publications && zone._modeObserve==Zone::INCONNU);
                assert(!satellite.dateUpdates && !boiler.stateUpdates);
            }
        }
    }
    // Une réponse courte fournit la consigne, mais aucun mode chaudière Connect.
    {
        MqttManager mqtt;Config config;FrisquetRadio radio;Chaudiere boiler;
        Zone zone(8,mqtt);zone.setSource(Zone::CONNECT);zone._mqttPret=true;
        zone.setMode(Zone::CONFORT);
        Satellite satellite(radio,config,mqtt,zone,boiler);
        auto request=legacyRequest;radio.reply=legacyReply;
        assert(satellite.onReceive(request.data(),request.size()));
        satellite.pollObservation();
        assert(zone._temperatureAmbiante==22.5f && zone.getTemperatureConsigne()==21.5f);
        assert(zone._modeObserve==Zone::INCONNU);
        assert(!satellite.dateUpdates && !boiler.stateUpdates);
    }

    // Kit VisioLed (0x83) : sa réponse échappe souvent à l'écoute. Sans réponse exploitable,
    // la requête du satellite physique est appliquée, sans état chaudière ni date inventés.
    for(byte zoneId: {8,9,10}) for(unsigned scenario=0;scenario<7;++scenario) {
        MqttManager mqtt;Config config;FrisquetRadio radio;Chaudiere boiler;
        Zone zone(zoneId,mqtt);zone._mqttPret=true;
        zone.setSource(scenario==4 ? Zone::CONNECT : Zone::SATELLITE_PHYSIQUE);
        Satellite satellite(radio,config,mqtt,zone,boiler);
        auto request=makeRequest(0x25);request[0]=0x83;request[1]=zoneId;request[11]+=5*(zoneId-8);
        radio.reply=makeReply(0x25);radio.reply[0]=zoneId;radio.reply[1]=0x83;
        if(scenario==1 || scenario==4)radio.reply.clear(); // réponse manquée
        if(scenario==2)radio.reply[2]^=1; // autre association
        if(scenario==3)radio.reply.resize(48); // réponse tronquée
        if(scenario==6){radio.reply.resize(7);radio.reply[5]=0x83;radio.reply[6]=0x02;} // refus
        assert(satellite.onReceive(request.data(),request.size()));
        assert(!mqtt.publications);
        if(scenario==5)radio.cancelObservation(); // observation annulée
        satellite.pollObservation();
        if(scenario>=4) { // zone Connect, annulation ou refus : rien n'est appliqué
            assert(!mqtt.publications && zone._modeObserve==Zone::INCONNU && isnan(zone._temperatureAmbiante));
            continue;
        }
        assert(zone._temperatureAmbiante==20.0f && zone.getTemperatureConsigne()==21.0f);
        assert(zone._modeObserve==Zone::AUTO && zone._mqttEntities.preset.value=="Auto" && mqtt.publications);
        assert(satellite.getIdAssociation()==1 && satellite.getIdMessage()==2);
        assert(boiler.stateUpdates==(scenario==0 ? 1U : 0U) && !satellite.dateUpdates);
        assert(!satellite.onReceive(request.data(),request.size())); // doublon ignoré
    }

    // Réponse A029 du kit captée seule : état chaudière, date et valeurs de la zone.
    for(byte zoneId: {8,9,10}) for(unsigned scenario=0;scenario<10;++scenario) {
        MqttManager mqtt;Config config;FrisquetRadio radio;Chaudiere boiler;
        Zone zone(zoneId,mqtt);zone._mqttPret=true;
        zone.setSource(scenario==7 ? Zone::CONNECT : Zone::SATELLITE_PHYSIQUE);
        Satellite satellite(radio,config,mqtt,zone,boiler);
        auto reply=makeReply(0x25);reply[0]=zoneId;reply[1]=0x83;
        const byte date[]={0x26,0x01,0x15,0x10,0x30,0x00};
        memcpy(reply.data()+11,date,sizeof(date));
        reply[17]=0x28;
        for(unsigned z=0;z<3;++z)reply[20+z*10]=190+10*z; // 19, 20 et 21 °C
        if(scenario==1)reply[1]=0x80; // autre chaudière : comportement inchangé
        if(scenario==2)reply[0]=zoneId==8 ? 9 : 8; // autre satellite
        if(scenario==3)reply[4]=0x01; // pas une réponse
        if(scenario==4)reply[6]=41; // longueur annoncée incohérente
        if(scenario==5)reply.resize(48); // tronquée
        if(scenario==6)reply.push_back(0); // trop longue
        if(scenario==8)satellite.setEcrasement(true);
        if(scenario==9)satellite._modeVirtuel=true;
        const bool accepted=scenario==0;
        assert(satellite.onReponseChaudiere(reply.data(),reply.size())==accepted);
        if(!accepted) {
            assert(!mqtt.publications && !boiler.stateUpdates && !satellite.dateUpdates);
            assert(isnan(zone._temperatureAmbiante) && zone._modeObserve==Zone::INCONNU);
            continue;
        }
        assert(zone._temperatureAmbiante==19.0f+(zoneId-8) && zone.getTemperatureConsigne()==21.0f);
        assert(zone._modeObserve==Zone::AUTO && mqtt.publications);
        assert(boiler.stateUpdates==1 && satellite.dateUpdates==1);
        assert(satellite.getIdAssociation()==1 && satellite.getIdMessage()==2);
    }

    // Requête courte du kit (17 octets) : le satellite n'écrit que l'ambiance en A02F.
    for(byte zoneId: {8,9,10}) for(unsigned scenario=0;scenario<8;++scenario) {
        MqttManager mqtt;Config config;FrisquetRadio radio;Chaudiere boiler;
        Zone zone(zoneId,mqtt);zone.setSource(Zone::SATELLITE_PHYSIQUE);zone._mqttPret=true;
        Satellite satellite(radio,config,mqtt,zone,boiler);
        std::vector<byte> request={0x83,zoneId,1,3,1,FrisquetRadio::INIT,
            0,0,0,0,0xA0,byte(0x2F+5*(zoneId-8)),0,1,2,0,195}; // 19,5 °C
        if(scenario==1)request[0]=0x80; // autre chaudière : comportement inchangé
        if(scenario==2)request[11]=zoneId==8 ? 0x34 : 0x2F; // autre zone
        if(scenario==3)request[13]=2; // deux mots
        if(scenario==4)request[14]=3; // longueur incohérente
        if(scenario==5)request[4]=0x81; // réponse
        if(scenario==6)request[16]=0; // 0 °C : non plausible
        if(scenario==7)request[1]=zoneId==8 ? 9 : 8; // autre satellite
        const bool accepted=scenario==0;
        assert(satellite.onReceive(request.data(),request.size())==accepted);
        assert(!radio.pending && !satellite._observationPending);
        if(!accepted) {
            assert(!mqtt.publications && isnan(zone._temperatureAmbiante));
            continue;
        }
        assert(zone._temperatureAmbiante==19.5f && mqtt.publications);
        assert(zone._modeObserve==Zone::INCONNU && !boiler.stateUpdates && !satellite.dateUpdates);
    }
    puts("OK : modes, réponses longues et capture ancienne A033 de neuf octets, validation et absence de données chaudière inventées, kit VisioLed 0x83.");
}
