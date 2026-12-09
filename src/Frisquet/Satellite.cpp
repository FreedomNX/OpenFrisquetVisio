#include "Satellite.h"
#include <math.h>
#include "../Buffer.h"

// Le transport accepte une réponse plus courte que la structure attendue et
// renvoie alors la longueur reçue. Exiger la taille complète et une longueur
// annoncée cohérente avant de lire l'état chaudière, la date ou une température.
static bool reponseComplete(const void* reponse, size_t recu, size_t attendu) {
    const size_t entete = sizeof(FrisquetRadio::RadioTrameHeader);
    return recu == attendu && static_cast<const byte*>(reponse)[entete] == attendu - entete - 1;
}

void Satellite::loadConfig() {
    getPreferences().begin((String("satCfgZ") + String(getNumeroZone())).c_str(), false);
    setIdAssociation(getPreferences().getUChar("idAssociation", 0xFF));
    getPreferences().end();
}

void Satellite::saveConfig() {   
    getPreferences().begin((String("satCfgZ") + String(getNumeroZone())).c_str(), false);
    getPreferences().putUChar("idAssociation", getIdAssociation());
    getPreferences().end();
}


void Satellite::begin(bool modeVirtuel) {
    _modeVirtuel = modeVirtuel;
    loadConfig();

    info("[SATELLITE Z%d] Initialisation du satellite [MODE %s].", _zone.getNumeroZone(), _modeVirtuel ? "VIRTUEL" : "PHYSIQUE");

    // Device commun
    MqttDevice* device = mqtt().getDevice("openFrisquetVisio");

    // SWITCH: Activation Écrasement consigne
    _mqttEntities.ecrasementConsigne.id = "ecrasementConsigneZ" + String(getNumeroZone());
    _mqttEntities.ecrasementConsigne.name = "Écrasement consigne Z" + String(getNumeroZone());
    _mqttEntities.ecrasementConsigne.component = "switch";
    _mqttEntities.ecrasementConsigne.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic,"z" + String(getNumeroZone()), "ecrasementConsigne"}), 0, true);
    _mqttEntities.ecrasementConsigne.commandTopic = MqttTopic(MqttManager::compose({device->baseTopic,"z" + String(getNumeroZone()),"ecrasementConsigne", "set"}), 0, true);
    _mqttEntities.ecrasementConsigne.set("icon", "mdi:tune-variant");
    mqtt().registerEntity(*device, _mqttEntities.ecrasementConsigne, true);
    mqtt().onCommand(_mqttEntities.ecrasementConsigne, [&](const String& payload){
        if(payload.equalsIgnoreCase("ON")) { 
            info("[SATELLITE %d] Activation de l'écrasement", getNumeroZone());
            setEcrasement(true);
        } else {
            info("[SATELLITE %d] Désactivation de l'écrasement", getNumeroZone());
            setEcrasement(false);
        }
        mqtt().publishState(_mqttEntities.ecrasementConsigne, payload);
    });

}

void Satellite::loop() {
    
    bool& firstLoop = _initialReadPending;
    const bool cdcGereeParConnect = getConfig().useConnect();
    if(firstLoop && !_modeVirtuel) {
        firstLoop = false;
        publishMqtt();
        _zone.publishMqtt();
    }

    uint32_t now = millis();

    if(! estAssocie() || !_modeVirtuel) {
        return;
    }

    // Une commande locale est prioritaire et ne décale pas le cycle fixe.
    // Mémoriser la tentative même en cas d'échec pour éviter de réémettre à
    // chaque loop() hors créneau ; les prochains essais seront périodiques.
    const uint32_t changement = _zone.getLastChange();
    if (changement > _zone.getLastEnvoi() && changement != _lastDirectChange) {
        _lastDirectChange = changement;
        info("[SATELLITE Z%d] Envoi direct après modification de consigne.", getNumeroZone());
        if (envoyerConsigne()) {
            firstLoop = false; // La réponse fournit aussi la date et l'état.
            _zone.refreshLastEnvoi();
            incrementIdMessage(3);
            _consigneSchedule.dueSatellite(getNumeroZone());
            _consigneWindowActive = false;
            _zone.publishMqtt();
            publishMqtt();
        } else {
            error("[SATELLITE Z%d] Échec de l'envoi direct : attente du créneau périodique.", getNumeroZone());
        }
        return;
    }

    // Sans Connect : :03 et :08 de chaque tranche, hors créneaux des satellites. Pas de corps de chauffe sur PAC.
    if (this->getId() == ID_ZONE_1 && !cdcGereeParConnect && !_chaudiere.estPac()
        && (_cdcSchedules[0].due(600, 180) || _cdcSchedules[1].due(600, 480))) {
        info("[SATELLITE Z%d] Récupération de la température CDC...", getNumeroZone());
        if (recupererTemperatureCDC()) {
            _lastRecuperationTemperatureCDC = now;
            _chaudiere.publishMqtt();
        } else {
            _lastRecuperationTemperatureCDC = now <= 60000 ? 1 : now - 60000;
            error("[SATELLITE Z%d] Échec de la récupération de la température CDC.", getNumeroZone());
        }
        delay(100);
    }

    // Une fenêtre par cycle. Un échec peut être réessayé dans cette fenêtre,
    // sans réinitialiser sa durée à chaque passage dans loop().
    if (_consigneSchedule.dueSatellite(getNumeroZone())) {
        _consigneWindowStarted = millis();
        const uint32_t end = 30 + 24 * getNumeroZone();
        // TimeLib expose les secondes entières : réserver la seconde courante
        // pour ne jamais prolonger le créneau après une remise à l'heure.
        _consigneWindowDuration = (end - RadioSchedule::clockSeconds() % 600 - 1) * 1000UL;
        _consigneWindowActive = true;
    }
    if (!_consigneWindowActive) return;
    const uint32_t elapsed = millis() - _consigneWindowStarted;
    if (elapsed + 100 >= _consigneWindowDuration ||
        !RadioSchedule::satelliteWindow(RadioSchedule::clockSeconds(), getNumeroZone())) {
        _consigneWindowActive = false;
        return;
    }
    FrisquetRadio::TransmitWindow window(radio(), _consigneWindowDuration - elapsed);

    if (firstLoop) {
        // La mise à l'heure peut déplacer notre créneau : le revérifier au
        // passage suivant avant d'envoyer les consignes.
        if (recupererDate()) firstLoop = false;
        return;
    }

    if (isnan(_zone.getTemperatureAmbiante()) || isnan(_zone.getTemperatureConsigne())
        || _zone.getMode() == Zone::MODE_ZONE::INCONNU) {
        if (recupererInfosChaudiere()) {
            _consigneWindowActive = false;
            publishMqtt();
            _zone.publishMqtt();
        }
    } else {
        info("[SATELLITE Z%d] Envoi de la consigne.", getNumeroZone());
        if(envoyerConsigne()) {
            _consigneWindowActive = false;
            _zone.refreshLastEnvoi();
            incrementIdMessage(3);
            _zone.publishMqtt();
            publishMqtt();
        } else {
            error("[SATELLITE Z%d] Échec de l'envoi : réessai dans le créneau disponible.", getNumeroZone());
        }
    }
}

void Satellite::publishMqtt() {
    mqtt().publishState(*mqtt().getDevice("openFrisquetVisio")->getEntity("ecrasementConsigneZ" + String(getNumeroZone())), getEcrasement() ? "ON" : "OFF");
    if(this->getId() == ID_ZONE_1) { // Seulement sur Z1 (leader)
        _chaudiere.publishMqtt();
    }
}

bool Satellite::recupererInfosChaudiere() {
    if(! estAssocie() || getNumeroZone() == 0) {
        return false;
    }

    struct donneesZones_t {
        FrisquetRadio::RadioTrameHeader header;
        uint8_t longueur;
        temperature16 temperatureExterieure;
        byte i1[2];
        uint8_t date[6];  // format reçu "YY MM DD hh mm ss"
        byte etatChaudiere; // mode chaudière à valider 0X20 Hors gel 0x24 = Hors gel contact sec 0X28 = Fonctionnement
        uint8_t jourSemaine; // format wday
        temperature16 temperatureAmbianteZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i2 = 0x00;
        uint8_t modeZ1 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i3[4] = {0x00, 0xC6, 0x00, 0xC6};
        temperature16 temperatureAmbianteZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i4 = 0x00;
        uint8_t modeZ2 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i5[4] = {0x00, 0x00, 0x00, 0x00};
        temperature16 temperatureAmbianteZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i6 = 0x00;
        uint8_t modeZ3 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i7[4] = {0x00, 0x00, 0x00, 0x00};
    } donneesZones;

    size_t length = 0;
    int16_t err;

    info("[Satellite %d] Récupération des informations %s.", _zone.getNumeroZone(),
         getConfig().nomAppareil());
    
    uint8_t retry = 0;
    do {
        length = sizeof(donneesZones_t);
        err = this->radio().sendAsk(
            this->getId(), 
            getConfig().boilerId(),
            this->getIdAssociation(),
            this->incrementIdMessage(),
            0x01,
            0xA029,
            0x0015,
            (byte*)&donneesZones,
            length
        );
        
        if(err != RADIOLIB_ERR_NONE || !reponseComplete(&donneesZones, length, sizeof(donneesZones))) {
            delay(30);
            continue;
        }

        setEtatChaudiere(donneesZones.etatChaudiere);
        setDateRecue(donneesZones.date);
        
        return true;
    } while(retry++ < 1);

    return false;
}

bool Satellite::recupererTemperatureCDC() {
    if(! estAssocie() || getNumeroZone() == 0) {
        return false;
    }

    struct donneesTemperatureCDC_t {
        FrisquetRadio::RadioTrameHeader header;
        uint8_t longueurDonnees;
        temperature16 temperatureCDC;
    } donneesTemperatureCDC;

    size_t length = 0;
    int16_t err;

    uint8_t retry = 0;
    do {
        length = sizeof(donneesTemperatureCDC_t);
        err = this->radio().sendAsk(
            this->getId(),
            getConfig().boilerId(),
            this->getIdAssociation(),
            this->incrementIdMessage(),
            0x01,
            0xA05E,
            0x0001,
            (byte*)&donneesTemperatureCDC,
            length
        );

        if(err != RADIOLIB_ERR_NONE
            || !reponseComplete(&donneesTemperatureCDC, length, sizeof(donneesTemperatureCDC))) {
            delay(30);
            continue;
        }

        float temperatureCDC = donneesTemperatureCDC.temperatureCDC.toFloat();
        _chaudiere.setTemperatureCDC(temperatureCDC);
        debug("[SATELLITE Z%d] Température CDC : %.1f°C", getNumeroZone(), temperatureCDC);
        return true;
    } while(retry++ < 1);

    return false;
}

bool Satellite::envoyerTemperatureAmbiante() {
    if(! estAssocie() || getNumeroZone() == 0) {
        return false;
    }

    if(isnan(_zone.getTemperatureAmbiante()) || _zone.getNumeroZone() == 0) {
        error("[SATELLITE Z%d] Impossible d'envoyer la température ambiante, configuration incomplète.", getNumeroZone());
        return false;
    }

    struct donneesSatellite_t {
        temperature16 temperatureAmbiante;
    } payload;

    struct donneesZones_t {
        FrisquetRadio::RadioTrameHeader header;
        uint8_t longueur;
        temperature16 temperatureExterieure;
        byte i1[2];
        uint8_t date[6];  // format reçu "YY MM DD hh mm ss"
        byte etatChaudiere; // mode chaudière à valider 0X20 Hors gel 0x24 = Hors gel contact sec 0X28 = Fonctionnement
        uint8_t jourSemaine; // format wday
        temperature16 temperatureAmbianteZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i2 = 0x00;
        uint8_t modeZ1 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i3[4] = {0x00, 0xC6, 0x00, 0xC6};
        temperature16 temperatureAmbianteZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i4 = 0x00;
        uint8_t modeZ2 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i5[4] = {0x00, 0x00, 0x00, 0x00};
        temperature16 temperatureAmbianteZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i6 = 0x00;
        uint8_t modeZ3 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i7[4] = {0x00, 0x00, 0x00, 0x00};
    } donneesZones;

    
    payload.temperatureAmbiante = _zone.getTemperatureAmbiante();

    size_t length = 0;
    int16_t err;

    info("[Satellite %d] Envoi de la température ambiante %0.2f", _zone.getNumeroZone(), payload.temperatureAmbiante.toFloat());
    
    uint8_t retry = 0;
    do {
        length = sizeof(donneesZones_t);
        err = this->radio().sendInit(
            this->getId(), 
            getConfig().boilerId(),
            this->getIdAssociation(),
            this->incrementIdMessage(),
            0x01, 
            0xA029,
            0x0015,
            0xA02F + (0x0005 * (getNumeroZone() - 1)),
            0x0001,
            (byte*)&payload,
            sizeof(payload),
            (byte*)&donneesZones,
            length
        );
        
        if(err != RADIOLIB_ERR_NONE || !reponseComplete(&donneesZones, length, sizeof(donneesZones))) {
            delay(30);
            continue;
        }

        setEtatChaudiere(donneesZones.etatChaudiere);
        setDateRecue(donneesZones.date);
        
        return true;
    } while(retry++ < 1);

    return false;
}

bool Satellite::envoyerConsigne() {
    if(! estAssocie() || getNumeroZone() == 0) {
        return false;
    }

    if(isnan(_zone.getTemperatureAmbiante()) || isnan(_zone.getTemperatureConsigne()) || _zone.getMode() == Zone::MODE_ZONE::INCONNU || _zone.getNumeroZone() == 0) {
        error("[SATELLITE Z%d] Impossible d'envoyer la consigne, configuration incomplète.", getNumeroZone());
        return false;
    }

    struct donneesSatellite_t {
        temperature16 temperatureAmbiante;
        temperature16 temperatureConsigne;
        uint8_t i1 = 0x00; 
        uint8_t mode = 0x00; // 0x01 Confort, 0x02 Reduit, etc.
        fword options = (uint16_t)0x0000;
    } payload;

    struct donneesZones_t {
        FrisquetRadio::RadioTrameHeader header;
        uint8_t longueur;
        temperature16 temperatureExterieure;
        byte i1[2];
        uint8_t date[6];  // format reçu "YY MM DD hh mm ss"
        byte etatChaudiere; // mode chaudière à valider 0X20 Hors gel 0x24 = Hors gel contact sec 0X28 = Fonctionnement
        uint8_t jourSemaine; // format wday
        temperature16 temperatureAmbianteZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i2 = 0x00;
        uint8_t modeZ1 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i3[4] = {0x00, 0xC6, 0x00, 0xC6};
        temperature16 temperatureAmbianteZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i4 = 0x00;
        uint8_t modeZ2 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i5[4] = {0x00, 0x00, 0x00, 0x00};
        temperature16 temperatureAmbianteZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        temperature16 temperatureConsigneZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
        byte i6 = 0x00;
        uint8_t modeZ3 = 0x00;                       // 0x05 auto - 0x06 confort - 0x07 reduit - 0x08 hors gel
        byte i7[4] = {0x00, 0x00, 0x00, 0x00};
    } donneesZones;

    
    payload.temperatureAmbiante = _zone.getTemperatureAmbiante();
    payload.temperatureConsigne = _zone.getTemperatureConsigne();
    switch(_zone.getMode()) {
        case Zone::MODE_ZONE::AUTO :
            if(_zone.confortActif()) {
                payload.mode =  _zone.derogationActive() ? MODE::CONFORT_DEROGATION : MODE::CONFORT_AUTO;
            } else {
                payload.mode =  _zone.derogationActive() ? MODE::REDUIT_DEROGATION : MODE::REDUIT_AUTO;
            }
            break;
        case Zone::MODE_ZONE::CONFORT :
            payload.mode = MODE::CONFORT_PERMANENT;
            break;
        case Zone::MODE_ZONE::REDUIT :
            payload.mode = MODE::REDUIT_PERMANENT;
            break;
        case Zone::MODE_ZONE::HORS_GEL :
            payload.mode = MODE::HORS_GEL;
            break;
        default:
            info("[SATELLITE Z%d] Mode inconnu, impossible d'envoyer la consigne.", getNumeroZone());
            return false;
    }

    if(getEtatChaudiere().arretChauffage) {
        payload.mode = MODE::HORS_GEL;
        payload.temperatureConsigne = isnan(_zone.getTemperatureHorsGel()) ? 8.0f : _zone.getTemperatureHorsGel();
    } 

    const MODE modeEnvoye = (MODE)payload.mode;
    payload.mode = encodeModeForSend(modeEnvoye);
    
    size_t length = 0;
    int16_t err;

    info("[Satellite %d] Envoi de la consigne %0.2f, amb %0.2f, mode %s %d.",
         _zone.getNumeroZone(), payload.temperatureConsigne.toFloat(),
         _zone.getTemperatureAmbiante(), _zone.getNomMode().c_str(), payload.mode);
    
    uint8_t retry = 0;
    do {
        length = sizeof(donneesZones_t);
        err = this->radio().sendInit(
            this->getId(), 
            getConfig().boilerId(),
            this->getIdAssociation(),
            this->incrementIdMessage(),
            0x01, 
            0xA029,
            0x0015,
            0xA02F + (0x0005 * (getNumeroZone() - 1)),
            0x0004,
            (byte*)&payload,
            sizeof(payload),
            (byte*)&donneesZones,
            length
        );
        
        if(err != RADIOLIB_ERR_NONE || !reponseComplete(&donneesZones, length, sizeof(donneesZones))) {
            delay(30);
            continue;
        }

        setEtatChaudiere(donneesZones.etatChaudiere);
        if(modeEnvoye == MODE::HORS_GEL) _zone.confirmerMode(Zone::MODE_ZONE::HORS_GEL, 0x10);
        else _zone.confirmerMode();
        debug("[SATELLITE Z%d] Retour état chaudière : 0x%02X", getNumeroZone(), donneesZones.etatChaudiere);
        debug("[SATELLITE Z%d] Retour état chaudière : %s", getNumeroZone(), getEtatChaudiere().getLibelle().c_str());
        setDateRecue(donneesZones.date);
        
        return true;
    } while(retry++ < 1);

    return false;
}

bool Satellite::onReceive(byte* donnees, size_t length) {
    if(length < sizeof(FrisquetRadio::RadioTrameHeader)) {
        return false;
    }
    ReadBuffer readBuffer(donnees, length);
    FrisquetRadio::RadioTrameHeader* header = (FrisquetRadio::RadioTrameHeader*) readBuffer.getBytes(sizeof(FrisquetRadio::RadioTrameHeader));

    //info("[SATELLITE Z] Interception envoi consigne.", header->type);
    if(!_modeVirtuel) {

        // Les échanges de consigne de 23 octets ne contiennent pas le programme.
        // Attendre une écriture complète A154 : paramètres (6) + programme (42).
        if(header->type == FrisquetRadio::MessageType::INIT &&
           header->idExpediteur == getId() && !header->isAck() &&
           readBuffer.remainingLength() >= sizeof(FrisquetRadio::RadioTrameInit)) {
            ReadBuffer configurationBuffer = readBuffer;
            FrisquetRadio::RadioTrameInit requete;
            configurationBuffer.getBytes((byte*)&requete, sizeof(requete));
            if(requete.adresseMemoireEcriture.toUInt16() == 0xA154 &&
               requete.tailleMemoireEcriture.toUInt16() == 0x0018 &&
               requete.longueurDonneesEcriture == 48 && configurationBuffer.remainingLength() >= 48) {
                byte parametres[6];
                configurationBuffer.getBytes(parametres, sizeof(parametres));
                Zone::Programmation programmation;
                configurationBuffer.getBytes((byte*)&programmation, sizeof(programmation));
                if(header->idDestinataire == getConfig().boilerId() && header->idAssociation == getIdAssociation()
                   && _zone.reconnaitreReglages(donnees + sizeof(*header) + sizeof(requete), 48)) {
                    info("[SATELLITE Z%d] Commande confirmée par les réglages A154 du satellite.", getNumeroZone());
                }
                _zone.setProgrammation(programmation, true);
                _zone.saveConfig();
                info("[SATELLITE Z%d] Programmation hebdomadaire reçue.", getNumeroZone());
                return true;
            }
        }

        // Le kit VisioLed reçoit aussi l'ambiance seule : un mot écrit en A02F, sans lecture.
        if(length == sizeof(FrisquetRadio::RadioTrameHeader) + sizeof(FrisquetRadio::RadioTrameInit) + 2
           && header->type == FrisquetRadio::MessageType::INIT && header->idExpediteur == getId()
           && !header->isAck() && BoilerIdentity::visioLed(header->idDestinataire)) {
            ReadBuffer ambianceBuffer = readBuffer;
            FrisquetRadio::RadioTrameInit requete;
            ambianceBuffer.getBytes((byte*)&requete, sizeof(requete));
            temperature16 ambiance;
            ambianceBuffer.getBytes((byte*)&ambiance, sizeof(ambiance));
            const float temperature = ambiance.toFloat();
            if(getNumeroZone() >= 1 && getNumeroZone() <= 3 &&
               requete.adresseMemoireEcriture.toUInt16() == 0xA02F + (0x0005 * (getNumeroZone() - 1)) &&
               requete.tailleMemoireEcriture.toUInt16() == 0x0001 && requete.longueurDonneesEcriture == 2 &&
               temperature > 0 && temperature < 50) {
                _zone.setTemperatureAmbiante(temperature);
                _zone.publishMqtt();
                info("[SATELLITE Z%d] Ambiance lue dans la requête courte : %.1f °C.", getNumeroZone(), temperature);
                return true;
            }
        }

        if(length == 23 && header->type == FrisquetRadio::MessageType::INIT && header->idExpediteur == this->getId() && header->idMessage != getIdMessage()
           && BoilerIdentity::valid(header->idDestinataire)) { // Réception en écoute
            FrisquetRadio::RadioTrameInit* requete = (FrisquetRadio::RadioTrameInit*) readBuffer.getBytes(sizeof(FrisquetRadio::RadioTrameInit));
            const uint16_t adresseConsigne = 0xA02F + (0x0005 * (getNumeroZone() - 1));
            if(!header->isAck() && getNumeroZone() >= 1 && getNumeroZone() <= 3 &&
               requete->adresseMemoireEcriture.toUInt16() == adresseConsigne &&
               requete->tailleMemoireEcriture.toUInt16() == 0x0004 &&
               requete->longueurDonneesEcriture == 8) { // Envoi consigne de cette zone

                if (!getEcrasement()) {
                    auto expected = *header;
                    expected.idExpediteur = header->idDestinataire;
                    expected.idDestinataire = getId();
                    expected.idReception |= 0x80;
                    if (!radio().beginObservation(getId(), expected)) return false;
                    memcpy(_observationPacket, donnees, sizeof(_observationPacket));
                    _observationPending = true;
                    return true;
                }
                return applyObservation(donnees, nullptr, 0);
            }
        }
    } else {
        if(header->idAssociation != getIdAssociation() || header->isAck()) {
            return false;
        }

        //radio().sendAnswer(getId(), header->idExpediteur, header->idAssociation, header->idMessage, header->idReception, header->type, {}, 0);
        return true;
    }

    return false;
}

void Satellite::pollObservation() {
    if (!_observationPending) return;
    if (!radio().ownsObservation(getId())) {
        _observationPending = false; // Annulée par OTA/configuration/écrasement.
        return;
    }
    if (!radio().observationReady(getId())) return;
    byte reply[RADIOLIB_SX126X_MAX_PACKET_LENGTH];
    size_t length = sizeof(reply);
    const int16_t result = radio().takeObservation(getId(), reply, length);
    _observationPending = false;
    if (result == RADIOLIB_ERR_NONE && applyObservation(_observationPacket, reply, length)) return;
    // Un refus explicite de l'échange ne confirme pas la requête du satellite.
    if (result != RADIOLIB_ERR_ADDRESS_NOT_FOUND) appliquerRequeteSeule(_observationPacket);
}

bool Satellite::applyObservation(byte* request, byte* buffZones, size_t lengthRx) {
    ReadBuffer readBuffer(request, sizeof(_observationPacket));
    auto* header = (FrisquetRadio::RadioTrameHeader*)readBuffer.getBytes(sizeof(FrisquetRadio::RadioTrameHeader));
    FrisquetRadio::RadioTrameInit requete;
    readBuffer.getBytes((byte*)&requete, sizeof(requete));
    struct donneesSatellite_t {
        temperature16 temperatureAmbiante;
        temperature16 temperatureConsigne;
        uint8_t i1 = 0x00;
        uint8_t mode = 0x00; // 0x01 Confort, 0x02 Reduit, etc.
        uint8_t i2[2] = {0};
    }* donneesSatellite = (donneesSatellite_t*) readBuffer.getBytes(sizeof(*donneesSatellite));

    byte modeObserve = MODE::INCONNU;
    if(! getEcrasement()) {
        if (!buffZones || lengthRx < sizeof(*header) + 1 || buffZones[2] != header->idAssociation
            || buffZones[sizeof(*header)] != lengthRx - sizeof(*header) - 1
            || buffZones[sizeof(*header)] != 2U * requete.tailleMemoireLecture.toUInt16()) return false;
        readBuffer = ReadBuffer(buffZones, lengthRx);

        struct donneesZones_t {
            FrisquetRadio::RadioTrameHeader header;
            uint8_t longueur;
            temperature16 temperatureExterieure;
            byte i1[2];
            uint8_t date[6];  // format reçu "YY MM DD hh mm ss"
            byte etatChaudiere; // mode chaudière à valider
            uint8_t jourSemaine; // format wday
            temperature16 temperatureAmbianteZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
            temperature16 temperatureConsigneZ1;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
            byte i2 = 0x00;
            uint8_t modeZ1 = 0x00;                       // Options A02F : Auto 0x20, Confort 0x01, Boost 0x40
            byte i3[4] = {0x00, 0xC6, 0x00, 0xC6};
            temperature16 temperatureAmbianteZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
            temperature16 temperatureConsigneZ2;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
            byte i4 = 0x00;
            uint8_t modeZ2 = 0x00;                       // Même format A02F pour la zone 2
            byte i5[4] = {0x00, 0x00, 0x00, 0x00};
            temperature16 temperatureAmbianteZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
            temperature16 temperatureConsigneZ3;    // Début 5°C -> 0 = 50 = 5°C - MAX 30°C
            byte i6 = 0x00;
            uint8_t modeZ3 = 0x00;                       // Même format A02F pour la zone 3
            byte i7[4] = {0x00, 0x00, 0x00, 0x00};
        }* donneesZones = (donneesZones_t*)readBuffer.getBytes(sizeof(donneesZones_t));

        const bool blocZones = requete.adresseMemoireLecture.toUInt16() == 0xA029
            && requete.tailleMemoireLecture.toUInt16() == 0x0015
            && lengthRx >= sizeof(donneesZones_t);
        const bool lectureUnMot = requete.tailleMemoireLecture.toUInt16() == 1
            && lengthRx == sizeof(*header) + 1 + 2;
        if (!blocZones && !lectureUnMot) return false;

        confirmerChaudiere(header->idDestinataire);

        // Les anciens satellites lisent un seul mot (ex. A033) et reçoivent
        // neuf octets. Ambiance, consigne et mode restent dans leur requête ;
        // seule la réponse A029 complète fournit les informations chaudière.
        if (blocZones) {
            // Format A02F (ex. 0x25 = Auto Confort), distinct d'A154.
            switch(getNumeroZone()) {
                case 1: modeObserve = donneesZones->modeZ1; break;
                case 2: modeObserve = donneesZones->modeZ2; break;
                case 3: modeObserve = donneesZones->modeZ3; break;
            }

            setEtatChaudiere(donneesZones->etatChaudiere);
            setDateRecue(donneesZones->date);
        }
    }

    setIdAssociation(header->idAssociation);
    setIdMessage(header->idMessage);
    _zone.setTemperatureAmbiante(donneesSatellite->temperatureAmbiante.toFloat());

    if(! getEcrasement()) {
        // La réponse chaudière confirme aussi une zone Connect,
        // sans attendre une nouvelle écriture de configuration A154.
        const byte modeConfirme = _zone.getSource() == Zone::SOURCE::CONNECT
            ? modeObserve : donneesSatellite->mode;
        if(setModeFromRaw(modeConfirme)) {
            _zone.confirmerMode();
        }
        // La consigne observée et les réglages demandés au Connect sont conservés séparément.
        _zone.setTemperatureConsigne(donneesSatellite->temperatureConsigne.toFloat());
        saveConfig();
        _zone.saveConfig();
        publishMqtt();
        _zone.publishMqtt();
        return true;
    }

    if(getMode() == MODE::INCONNU) {
        setModeFromRaw(donneesSatellite->mode);
    }
    if(isnan(_zone.getTemperatureConsigne())) {
        _zone.setTemperatureConsigne(donneesSatellite->temperatureConsigne.toFloat());
    }

    info("[SATELLITE Z%d] Écrasement de données.", getNumeroZone());

    incrementIdMessage(3);

    if(!this->envoyerConsigne()) {
        error("[SATELLITE Z%d] Échec de l'écrasement.", getNumeroZone());
    } else {
        info("[SATELLITE Z%d] Écrasement réussie.", getNumeroZone());
    }

    saveConfig();
    _zone.saveConfig();
    publishMqtt();
    _zone.publishMqtt();
    return true;
}

// Kit VisioLed : sans réponse exploitable, la requête du satellite physique porte
// encore l'ambiance mesurée, la consigne et le mode de la zone (format A02F).
// Les autres chaudières continuent d'exiger leur réponse avant toute mise à jour.
bool Satellite::appliquerRequeteSeule(byte* request) {
    ReadBuffer readBuffer(request, sizeof(_observationPacket));
    auto* header = (FrisquetRadio::RadioTrameHeader*)readBuffer.getBytes(sizeof(FrisquetRadio::RadioTrameHeader));
    if (!BoilerIdentity::visioLed(header->idDestinataire)
        || _zone.getSource() != Zone::SOURCE::SATELLITE_PHYSIQUE) return false;
    readBuffer.getBytes(sizeof(FrisquetRadio::RadioTrameInit));
    struct donneesSatellite_t {
        temperature16 temperatureAmbiante;
        temperature16 temperatureConsigne;
        uint8_t i1;
        uint8_t mode;
    }* donneesSatellite = (donneesSatellite_t*) readBuffer.getBytes(sizeof(donneesSatellite_t));
    const float ambiante = donneesSatellite->temperatureAmbiante.toFloat();
    const float consigne = donneesSatellite->temperatureConsigne.toFloat();

    setIdAssociation(header->idAssociation);
    setIdMessage(header->idMessage);
    if (ambiante > 0 && ambiante < 50) _zone.setTemperatureAmbiante(ambiante);
    if (consigne > 0 && consigne < 50) _zone.setTemperatureConsigne(consigne);
    if (setModeFromRaw(donneesSatellite->mode)) _zone.confirmerMode();
    saveConfig();
    _zone.saveConfig();
    publishMqtt();
    _zone.publishMqtt();
    info("[SATELLITE Z%d] Réponse du kit VisioLed non captée : requête du satellite appliquée (%.1f / %.1f °C).",
         getNumeroZone(), ambiante, consigne);
    return true;
}

// Kit VisioLed : réponse A029 captée sans la requête du satellite, par exemple
// reçue pendant une autre trame. Elle porte l'état chaudière, la date et les zones.
bool Satellite::onReponseChaudiere(byte* donnees, size_t length) {
    struct reponseZones_t {
        FrisquetRadio::RadioTrameHeader header;
        uint8_t longueur;
        temperature16 temperatureExterieure;
        byte i1[2];
        uint8_t date[6];  // format reçu "YY MM DD hh mm ss"
        byte etatChaudiere;
        uint8_t jourSemaine;
        struct {
            temperature16 temperatureAmbiante;
            temperature16 temperatureConsigne;
            byte i1;
            uint8_t mode;  // Format A02F, comme dans la requête du satellite
            byte i2[4];
        } zones[3];
    };
    static_assert(sizeof(reponseZones_t) == 49, "réponse A029 de 0x15 mots");
    if (_modeVirtuel || getEcrasement() || _zone.getSource() != Zone::SOURCE::SATELLITE_PHYSIQUE
        || length != sizeof(reponseZones_t) || getNumeroZone() < 1 || getNumeroZone() > 3) return false;
    auto* reponse = (reponseZones_t*)donnees;
    if (reponse->header.idDestinataire != getId() || !BoilerIdentity::visioLed(reponse->header.idExpediteur)
        || reponse->header.type != FrisquetRadio::MessageType::INIT || !reponse->header.isAck()
        || reponse->longueur != sizeof(reponseZones_t) - sizeof(FrisquetRadio::RadioTrameHeader) - 1) return false;
    const auto& donneesZone = reponse->zones[getNumeroZone() - 1];
    const float ambiante = donneesZone.temperatureAmbiante.toFloat();
    const float consigne = donneesZone.temperatureConsigne.toFloat();

    confirmerChaudiere(reponse->header.idExpediteur);
    setEtatChaudiere(reponse->etatChaudiere);
    setDateRecue(reponse->date);
    setIdAssociation(reponse->header.idAssociation);
    setIdMessage(reponse->header.idMessage);
    if (ambiante > 0 && ambiante < 50) _zone.setTemperatureAmbiante(ambiante);
    if (consigne > 0 && consigne < 50) _zone.setTemperatureConsigne(consigne);
    if (setModeFromRaw(donneesZone.mode)) _zone.confirmerMode();
    saveConfig();
    _zone.saveConfig();
    publishMqtt();
    _zone.publishMqtt();
    info("[SATELLITE Z%d] Réponse A029 du kit VisioLed captée seule (%.1f / %.1f °C).",
         getNumeroZone(), ambiante, consigne);
    return true;
}

String Satellite::getNomMode() {
    switch(this->getMode()) {
        case MODE::CONFORT_AUTO:
            return "Auto - Confort";
        case MODE::REDUIT_AUTO:
            return "Auto - Réduit";
        case MODE::CONFORT_PERMANENT:
            return "Confort";
        case MODE::REDUIT_PERMANENT:
            return "Réduit";
        case MODE::CONFORT_DEROGATION:
            return "Confort - Dérog";
        case MODE::REDUIT_DEROGATION:
            return "Réduit - Dérog";
        case MODE::HORS_GEL:
            return "Hors Gel";
    }

    return "Inconnu";
}

Satellite::MODE Satellite::getMode() {
    switch(_zone.getMode()) {
        case Zone::MODE_ZONE::AUTO :
            if(_zone.confortActif()) {
                return _zone.derogationActive() ? MODE::CONFORT_DEROGATION : MODE::CONFORT_AUTO;
            } else {
                return _zone.derogationActive() ? MODE::REDUIT_DEROGATION : MODE::REDUIT_AUTO;
            }
        case Zone::MODE_ZONE::CONFORT :
            return MODE::CONFORT_PERMANENT;
        case Zone::MODE_ZONE::REDUIT :
            return MODE::REDUIT_PERMANENT;
        case Zone::MODE_ZONE::HORS_GEL :
            return MODE::HORS_GEL;
        default:
            return MODE::INCONNU;
    }
}

void Satellite::setMode(Satellite::MODE mode) { 
    switch(mode) {
        case MODE::CONFORT_AUTO :
            _zone.setMode(Zone::MODE_ZONE::AUTO, true);
            break;
        case MODE::CONFORT_DEROGATION :
            _zone.setMode(Zone::MODE_ZONE::AUTO, true, true);
            break;
        case MODE::REDUIT_AUTO :
            _zone.setMode(Zone::MODE_ZONE::AUTO, false);
            break;
        case MODE::REDUIT_DEROGATION :
            _zone.setMode(Zone::MODE_ZONE::AUTO, false, true);
            break;
        case MODE::CONFORT_PERMANENT :
            _zone.setMode(Zone::MODE_ZONE::CONFORT);
            break;
        case MODE::REDUIT_PERMANENT :
            _zone.setMode(Zone::MODE_ZONE::REDUIT);
            break;
        case MODE::HORS_GEL :
            _zone.setMode(Zone::MODE_ZONE::HORS_GEL);
            break;
    }
}

Satellite::MODE Satellite::decodeModeFromRaw(uint8_t rawMode) const {
    if (rawMode & MODE_BIT_HORS_GEL) {
        return (rawMode & ~(MODE_BIT_HORS_GEL | MODE_BIT_ETAT_INTERNE)) == 0
            ? MODE::HORS_GEL : MODE::INCONNU;
    }
    if (rawMode & ~MODE_BITS_CONNUS) {
        return MODE::INCONNU;
    }

    // Boost observé en Confort permanent (0x45). Ne pas accepter des
    // combinaisons Auto/dérogation/réduit dont le sens n'est pas établi.
    if ((rawMode & MODE_BIT_BOOST)
        && (rawMode & ~(MODE_BIT_BOOST | MODE_BIT_ETAT_INTERNE)) != MODE_BIT_CONFORT) {
        return MODE::INCONNU;
    }

    // Le bit 0x04 est un état interne du satellite : il ne distingue pas
    // Auto de permanent et n'est pas interprété.
    const bool confort = (rawMode & MODE_BIT_CONFORT) != 0;
    if (rawMode & MODE_BIT_DEROGATION) {
        return confort ? MODE::CONFORT_DEROGATION : MODE::REDUIT_DEROGATION;
    }
    if (rawMode & MODE_BIT_AUTO) {
        return confort ? MODE::CONFORT_AUTO : MODE::REDUIT_AUTO;
    }
    return confort ? MODE::CONFORT_PERMANENT : MODE::REDUIT_PERMANENT;
}

uint8_t Satellite::encodeModeForSend(Satellite::MODE mode) const {
    return (uint8_t)mode;
}

bool Satellite::setModeFromRaw(uint8_t rawMode) {
    MODE decodedMode = decodeModeFromRaw(rawMode);

    if (decodedMode == MODE::INCONNU) {
        char hexMode[5];
        snprintf(hexMode, sizeof(hexMode), "%02X", rawMode);
        warning(String("[SATELLITE Z") + String(getNumeroZone()) + "] Mode satellite inconnu: 0x" + String(hexMode));
        return false;
    }

    setMode(decodedMode);
    _zone.setModeOptions((_zone.getModeOptions() & ~MODE_BIT_BOOST) | (rawMode & MODE_BIT_BOOST));
    return true;
}
