#include "Chaudiere.h"
#include "../Logs.h"
#include <math.h>
#include <TimeLib.h>

void Chaudiere::begin(std::function<void(const String&)> modeEcsCommandCb) {
    info("[CHAUDIERE][MQTT] Initialisation des entités.");

    MqttDevice* device = _mqtt.getDevice("openFrisquetVisio");
    _device = device;
    _profilPac = estPac();
    nommer();

    _mqttEntities.etatChaudiere.id = "etatChaudiere";
    _mqttEntities.etatChaudiere.component = "sensor";
    _mqttEntities.etatChaudiere.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "etatChaudiere"}), 0, true);
    _mqttEntities.etatChaudiere.set("icon", "mdi:tune-variant");
    _mqtt.registerEntity(*device, _mqttEntities.etatChaudiere, true);

    _mqttEntities.anomalieChaudiere.id = "anomalieChaudiere";
    _mqttEntities.anomalieChaudiere.component = "binary_sensor";
    _mqttEntities.anomalieChaudiere.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "anomalieChaudiere"}), 0, true);
    _mqttEntities.anomalieChaudiere.set("device_class", "problem");
    _mqtt.registerEntity(*device, _mqttEntities.anomalieChaudiere, true);

    _mqttEntities.modeFonctionnement.id = "modeFonctionnement";
    _mqttEntities.modeFonctionnement.name = "Mode de fonctionnement";
    _mqttEntities.modeFonctionnement.component = "sensor";
    _mqttEntities.modeFonctionnement.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "modeFonctionnement"}), 0, true);
    _mqttEntities.modeFonctionnement.set("icon", "mdi:hvac");
    _mqtt.removeEntityDiscovery(*device, _mqttEntities.modeFonctionnement);

    _mqttEntities.tempECS.id = "temperatureECS";
    _mqttEntities.tempECS.name = "Température ECS";
    _mqttEntities.tempECS.component = "sensor";
    _mqttEntities.tempECS.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "temperatureECS"}), 0, true);
    _mqttEntities.tempECS.availabilityTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "temperatureECS", "availability"}), 0, true);
    _mqttEntities.tempECS.commandTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "temperatureECS", "set"}), 0, true);
    _mqttEntities.tempECS.set("device_class", "temperature");
    _mqttEntities.tempECS.set("state_class", "measurement");
    _mqttEntities.tempECS.set("unit_of_measurement", "°C");
    _mqtt.registerEntity(*device, _mqttEntities.tempECS, true);

    _mqttEntities.tempCDC.id = "temperatureCDC";
    _mqttEntities.tempCDC.name = "Température CDC";
    _mqttEntities.tempCDC.component = "sensor";
    _mqttEntities.tempCDC.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "temperatureCDC"}), 0, true);
    _mqttEntities.tempCDC.set("device_class", "temperature");
    _mqttEntities.tempCDC.set("state_class", "measurement");
    _mqttEntities.tempCDC.set("unit_of_measurement", "°C");
    declarerGaz(_mqttEntities.tempCDC);

    _mqttEntities.tempFumees.id = "temperatureFumees";
    _mqttEntities.tempFumees.name = "Température fumées";
    _mqttEntities.tempFumees.component = "sensor";
    _mqttEntities.tempFumees.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "temperatureFumees"}), 0, true);
    _mqttEntities.tempFumees.set("device_class", "temperature");
    _mqttEntities.tempFumees.set("state_class", "measurement");
    _mqttEntities.tempFumees.set("unit_of_measurement", "°C");
    declarerGaz(_mqttEntities.tempFumees);

    _mqttEntities.tempExterieure.id = "temperatureExterieure";
    _mqttEntities.tempExterieure.name = "Température extérieure";
    _mqttEntities.tempExterieure.component = "sensor";
    if (_cfg.useSondeExterieure() && !_cfg.useDS18B20()) {
        _mqttEntities.tempExterieure.component = "number";
    }
    _mqttEntities.tempExterieure.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "sondeExterieure", "temperatureExterieure"}), 0, true);
    _mqttEntities.tempExterieure.set("device_class", "temperature");
    _mqttEntities.tempExterieure.set("state_class", "measurement");
    _mqttEntities.tempExterieure.set("unit_of_measurement", "°C");
    _mqtt.removeEntityDiscovery(*device, _mqttEntities.tempExterieure,
        _mqttEntities.tempExterieure.component == "number" ? "sensor" : "number");
    _mqtt.registerEntity(*device, _mqttEntities.tempExterieure, true);

    _mqttEntities.puissanceInstantaneeECS.id = "puissanceInstantaneeECS";
    _mqttEntities.puissanceInstantaneeECS.name = "Puissance instantanée ECS";
    _mqttEntities.puissanceInstantaneeECS.component = "sensor";
    _mqttEntities.puissanceInstantaneeECS.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "puissanceInstantaneeECS"}), 0, true);
    _mqttEntities.puissanceInstantaneeECS.set("device_class", "power");
    _mqttEntities.puissanceInstantaneeECS.set("state_class", "measurement");
    _mqttEntities.puissanceInstantaneeECS.set("unit_of_measurement", "kW");
    declarerGaz(_mqttEntities.puissanceInstantaneeECS);

    _mqttEntities.puissanceInstantaneeChauffage.id = "puissanceInstantaneeChauffage";
    _mqttEntities.puissanceInstantaneeChauffage.name = "Puissance instantanée Chauffage";
    _mqttEntities.puissanceInstantaneeChauffage.component = "sensor";
    _mqttEntities.puissanceInstantaneeChauffage.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "puissanceInstantaneeChauffage"}), 0, true);
    _mqttEntities.puissanceInstantaneeChauffage.set("device_class", "power");
    _mqttEntities.puissanceInstantaneeChauffage.set("state_class", "measurement");
    _mqttEntities.puissanceInstantaneeChauffage.set("unit_of_measurement", "kW");
    declarerGaz(_mqttEntities.puissanceInstantaneeChauffage);

    auto declarerConsommationVeille = [&](MqttEntity& entite, PublicationVeille& publication,
                                          const char* id, const char* nom) {
        entite.id = id;
        entite.name = nom;
        entite.component = "sensor";
        publication.sujetNumerique = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", id}));
        entite.stateTopic = MqttTopic(publication.sujetNumerique.full + "/releve");
        entite.attributesTopic = entite.stateTopic;
        entite.set("device_class", "energy");
        entite.set("unit_of_measurement", "kWh");
        entite.set("state_class", "total");
        entite.set("value_template", "{{ value_json.kwh }}");
        // Minuit civil dans le fuseau HA, avec le décalage du jour du relevé.
        entite.set("last_reset_value_template",
            "{{ as_datetime(value_json.date_consommation_estimee).replace(tzinfo=now().tzinfo).isoformat() }}");
        entite.set("json_attributes_template",
            "{{ {'date_consommation_estimee': value_json.date_consommation_estimee} | tojson }}");
        declarerGaz(entite);
    };
    declarerConsommationVeille(_mqttEntities.consommationChauffage, _publicationChauffage,
                              "consommationChauffage", "Consommation chauffage (veille)");
    declarerConsommationVeille(_mqttEntities.consommationECS, _publicationEcs,
                              "consommationECS", "Consommation ECS (veille)");

    // Cumul de l'année en cours : ne fait qu'augmenter et revient à zéro au
    // 1er janvier, utilisable dans le tableau de bord Énergie.
    _mqttEntities.consommationAnnuelleChauffage.id = "consommationAnnuelleChauffage";
    _mqttEntities.consommationAnnuelleChauffage.name = "Consommation chauffage (année)";
    _mqttEntities.consommationAnnuelleChauffage.component = "sensor";
    _mqttEntities.consommationAnnuelleChauffage.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "consommationAnnuelleChauffage"}), 0, true);
    _mqttEntities.consommationAnnuelleChauffage.set("device_class", "energy");
    _mqttEntities.consommationAnnuelleChauffage.set("state_class", "total_increasing");
    _mqttEntities.consommationAnnuelleChauffage.set("unit_of_measurement", "kWh");
    declarerGaz(_mqttEntities.consommationAnnuelleChauffage);

    _mqttEntities.consommationAnnuelleECS.id = "consommationAnnuelleECS";
    _mqttEntities.consommationAnnuelleECS.name = "Consommation ECS (année)";
    _mqttEntities.consommationAnnuelleECS.component = "sensor";
    _mqttEntities.consommationAnnuelleECS.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "consommationAnnuelleECS"}), 0, true);
    _mqttEntities.consommationAnnuelleECS.set("device_class", "energy");
    _mqttEntities.consommationAnnuelleECS.set("state_class", "total_increasing");
    _mqttEntities.consommationAnnuelleECS.set("unit_of_measurement", "kWh");
    declarerGaz(_mqttEntities.consommationAnnuelleECS);

    _mqttEntities.modeECS.id = "modeECS";
    _mqttEntities.modeECS.name = "Mode ECS";
    _mqttEntities.modeECS.component = "select";
    _mqttEntities.modeECS.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "modeECS"}), 0, true);
    _mqttEntities.modeECS.commandTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "modeECS", "set"}), 0, true);
    _mqttEntities.modeECS.set("icon", "mdi:tune-variant");
    _mqttEntities.modeECS.set("entity_category", "config");
    _mqtt.registerEntity(*device, _mqttEntities.modeECS, true);

    if (modeEcsCommandCb) {
        _mqtt.onCommand(_mqttEntities.modeECS, [modeEcsCommandCb](const String& payload) {
            modeEcsCommandCb(payload);
        });
    }

    _mqttEntities.pression.id = "pression";
    _mqttEntities.pression.name = "Pression";
    _mqttEntities.pression.component = "sensor";
    _mqttEntities.pression.stateTopic = MqttTopic(MqttManager::compose({device->baseTopic, "chaudiere", "pression"}), 0, true);
    _mqttEntities.pression.set("device_class", "pressure");
    _mqttEntities.pression.set("unit_of_measurement", "bar");
    declarerGaz(_mqttEntities.pression);

    appliquerProfil();
}

// Noms et options qui dépendent de la machine. Les identifiants d'entité restent ceux de la chaudière
// pour conserver l'historique de Home Assistant.
void Chaudiere::nommer() {
    _mqttEntities.etatChaudiere.name = _profilPac ? "État PAC" : "État chaudière";
    _mqttEntities.anomalieChaudiere.name = _profilPac ? "Anomalie PAC" : "Anomalie chaudière";
    // La PAC n'a pas de variantes « Horaires » du mode ECS.
    _mqttEntities.modeECS.setRaw("options", _profilPac ? R"(["Max","Eco","Eco+","Stop"])"
        : R"(["Max","Eco","Eco Horaires","Eco+", "Eco+ Horaires", "Stop"])");
}

// Entités propres à la chaudière gaz (corps de chauffe, fumées, puissances, consommations, pression) : sur
// PAC, leur découverte est retirée pour que Home Assistant les supprime. La PAC affiche sa pression d'eau mais
// ne l'expose pas en radio (0x7BAE vaut 1,30 en permanence quand l'écran affiche 1,4 à 1,5 bar).
void Chaudiere::declarerGaz(MqttEntity& entite) {
    if (_profilPac) _mqtt.removeEntityDiscovery(*_device, entite);
    else _mqtt.registerEntity(*_device, entite, true);
}

void Chaudiere::appliquerProfil() {
    if (!_device) return;
    if (_profilPac != estPac()) {
        _profilPac = estPac();
        info("[CHAUDIERE][MQTT] Entités adaptées à la %s.", BoilerIdentity::name(_cfg.boilerId()));
        nommer();
        _mqtt.registerEntity(*_device, _mqttEntities.etatChaudiere, true);
        _mqtt.registerEntity(*_device, _mqttEntities.anomalieChaudiere, true);
        _mqtt.registerEntity(*_device, _mqttEntities.modeECS, true);
        for (MqttEntity* entite : {&_mqttEntities.tempCDC, &_mqttEntities.tempFumees,
                                   &_mqttEntities.puissanceInstantaneeECS, &_mqttEntities.puissanceInstantaneeChauffage,
                                   &_mqttEntities.consommationChauffage, &_mqttEntities.consommationECS,
                                   &_mqttEntities.consommationAnnuelleChauffage, &_mqttEntities.consommationAnnuelleECS,
                                   &_mqttEntities.pression})
            declarerGaz(*entite);
    }
    // Entités propres à la PAC : seulement avec un Connect, seul à lire ses blocs.
    const bool entitesPac = _profilPac && _cfg.useConnect();
    if (entitesPac && !_pac.active()) {
        _pac.begin(*_device);
        if (!_cfg.pacVue()) { _cfg.pacVue(true); _cfg.save(); }
    } else if (!entitesPac && _pac.active()) {
        _pac.arreter(*_device);
    } else if (!entitesPac && _cfg.pacVue() && _mqtt.connected()) {
        // Entités d'une PAC vue avant un redémarrage (identifiant corrigé pendant une coupure MQTT) : retirées
        // une fois le broker joint, puis oubliées.
        _pac.retirer(*_device);
        _cfg.pacVue(false);
        _cfg.save();
    }
}

void Chaudiere::publishMqtt() {
    _mqtt.publishState(_mqttEntities.etatChaudiere, getNomEtatChaudiere());
    _mqtt.publishState(_mqttEntities.anomalieChaudiere, !etatChaudiereConnu() ? "None" : getEtatChaudiere().anomalieDetecte() ? "ON" : "OFF");

    const bool temperatureEcsDisponible = isfinite(getTemperatureECS());
    if (temperatureEcsDisponible) {
        _mqtt.publishState(_mqttEntities.tempECS, getTemperatureECS());
    } else {
        // Remplacer aussi l'ancienne valeur retenue ("None" = état inconnu dans HA).
        _mqtt.publishState(_mqttEntities.tempECS, "None");
    }
    _mqtt.publishAvailability(_mqttEntities.tempECS, temperatureEcsDisponible);
    if (!_cfg.useSondeExterieure() && !isnan(getTemperatureExterieure())) {
        _mqtt.publishState(_mqttEntities.tempExterieure, getTemperatureExterieure());
    }
    if (!_profilPac) publierGaz();

    publishModeEcs();

    if (!_profilPac && !isnan(getPression())) {
        _mqtt.publishState(_mqttEntities.pression, getPression());
    }
}

void Chaudiere::publierGaz() {
    if (!isnan(getTemperatureCDC())) {
        _mqtt.publishState(_mqttEntities.tempCDC, getTemperatureCDC());
    }
    if (!isnan(getTemperatureFumees())) {
        _mqtt.publishState(_mqttEntities.tempFumees, getTemperatureFumees());
    }
    if (!isnan(getPuissanceInstantaneeECS())) {
        _mqtt.publishState(_mqttEntities.puissanceInstantaneeECS, getPuissanceInstantaneeECS());
    }
    if (!isnan(getPuissanceInstantaneeChauffage())) {
        _mqtt.publishState(_mqttEntities.puissanceInstantaneeChauffage, getPuissanceInstantaneeChauffage());
    }

    publierConsommationVeille(_mqttEntities.consommationChauffage, getConsommationChauffage(), _publicationChauffage);
    publierConsommationVeille(_mqttEntities.consommationECS, getConsommationECS(), _publicationEcs);

    if (getConsommationAnnuelleChauffage() >= 0
        && _lastPubConsommationAnnuelleChauffage != getConsommationAnnuelleChauffage()
        && _mqtt.publishState(_mqttEntities.consommationAnnuelleChauffage, (float)getConsommationAnnuelleChauffage(), 0)) {
        _lastPubConsommationAnnuelleChauffage = getConsommationAnnuelleChauffage();
    }
    if (getConsommationAnnuelleECS() >= 0
        && _lastPubConsommationAnnuelleECS != getConsommationAnnuelleECS()
        && _mqtt.publishState(_mqttEntities.consommationAnnuelleECS, (float)getConsommationAnnuelleECS(), 0)) {
        _lastPubConsommationAnnuelleECS = getConsommationAnnuelleECS();
    }
}

void Chaudiere::publishModeEcs() {
    if (getModeECS() != MODE_ECS::INCONNU) {
        _mqtt.publishState(_mqttEntities.modeECS, getNomModeECS().c_str());
    }
}

void Chaudiere::setTemperatureExterieure(float temperature) {
    _temperatureExterieure = temperature;
}

void Chaudiere::setModeFonctionnement(uint16_t modeFonctionnement) {
    _modeFonctionnementRaw = modeFonctionnement;

    // Le bit 1 distingue le chauffage ECS du chauffage radiateurs.
    // Le bit 0 doit rester positionné pour que la valeur soit reconnue.
    switch (modeFonctionnement & 0x0003) {
        case 0x0001:
            _modeFonctionnement = MODE_FONCTIONNEMENT::CHAUFFAGE_RADIATEURS;
            break;
        case 0x0003:
            _modeFonctionnement = MODE_FONCTIONNEMENT::CHAUFFAGE_ECS;
            break;
        default:
            _modeFonctionnement = MODE_FONCTIONNEMENT::FONCTIONNEMENT_INCONNU;
            break;
    }
}

String Chaudiere::getNomModeFonctionnement() const {
    switch (getModeFonctionnement()) {
        case MODE_FONCTIONNEMENT::CHAUFFAGE_RADIATEURS:
            return "Chauffage radiateurs";
        case MODE_FONCTIONNEMENT::CHAUFFAGE_ECS:
            return "Chauffage ECS";
        default:
            return "Inconnu";
    }
}

// L'état 0x20 sur PAC : chauffage arrêté par la PAC elle-même (observé au-dessus d'environ 8,8 °C dehors,
// reprise sous 7 °C, décision prise au passage du satellite) ; la production ECS reste possible.
String Chaudiere::nomEtatPac() const {
    uint16_t etat;
    const bool connu = _pac.mot(0x7B70, etat);
    if (_pac.productionEcs()) return "Production ECS";
    if (etatChaudiereConnu() && !_etatChaudiere.fonctionnement) return "Chauffage arrêté";
    if (!connu) return etatChaudiereConnu() ? "Fonctionnement" : "Inconnu";
    return (etat >> 8) & 0x01 ? "Chauffage" : "En attente";
}

String Chaudiere::getNomEtatChaudiere() const {
    if (estPac()) return nomEtatPac();
    // Le bit "fonctionnement" du satellite ne reflète que la zone chauffage :
    // pendant une relance ECS il reste à 0. On donne donc la priorité au mode
    // radio (trame Connect) quand il indique une production d'eau chaude.
    if(getModeFonctionnement() == MODE_FONCTIONNEMENT::CHAUFFAGE_ECS) return "Chauffage ECS";
    if(etatChaudiereConnu() && !_etatChaudiere.fonctionnement) return "Veille";
    switch(getModeFonctionnement()) {
        case MODE_FONCTIONNEMENT::CHAUFFAGE_RADIATEURS:
            return etatChaudiereConnu() && _etatChaudiere.arretChauffage ? "Veille" : "Chauffage";
        default:
            // Sans Connect, le satellite reçoit l'état général mais pas
            // le mode détaillé permettant de distinguer chauffage et ECS.
            return etatChaudiereConnu() && _etatChaudiere.fonctionnement ? "Fonctionnement" : "Inconnu";
    }
}

void Chaudiere::setTemperatureECS(float temperature) {
    // 0x04F6 en dixièmes = 127 °C : sentinelle indiquant une ECS non gérée.
    _temperatureECS = temperature == 127.0f ? NAN : temperature;
}

void Chaudiere::setTemperatureCDC(float temperature) {
    _temperatureCDC = temperature;
}

void Chaudiere::publierConsommationVeille(const MqttEntity& entite, int16_t valeur, PublicationVeille& publication) {
    if (valeur >= 0 && valeur != publication.derniereValeurBrute && _mqtt.publishState(publication.sujetNumerique, valeur))
        publication.derniereValeurBrute = valeur;
    if (!publication.enAttente) return;
    const time_t date = time_t(publication.jour) * 86400;
    char iso[16];
    snprintf(iso, sizeof(iso), "%04d-%02d-%02d", year(date), month(date), day(date));
    JsonDocument releve;
    releve["kwh"] = publication.valeurDatee;
    releve["date_consommation_estimee"] = iso;
    if (_mqtt.publishJson(entite.stateTopic, releve)) publication.enAttente = false;
}

void Chaudiere::setConsommationVeille(int16_t chauffage, int16_t ecs, uint32_t jour) {
    // Garder le dernier relevé daté jusqu’à publication, même si une lecture
    // sans date arrive pendant une coupure MQTT.
    _publicationChauffage.recevoir(chauffage, jour);
    _publicationEcs.recevoir(ecs, jour);
    _consommationGazChauffage = chauffage;
    _consommationGazECS = ecs;
    _jourConsommation = jour;
    _collecteVeille.recevoir(_cfg, {jour, chauffage, ecs}, millis());
}

void Chaudiere::traiterHistorique() {
    if (!_collecteVeille.traiter(_cfg, millis())) {
        warning("[CHAUDIERE] Échec de la sauvegarde du relevé quotidien.");
    }
}

void Chaudiere::setConsommationAnnuelle(int32_t chauffage, int32_t ecs) {
    _consommationAnnuelleChauffage = chauffage;
    _consommationAnnuelleECS = ecs;
}


String Chaudiere::getNomModeECS() const {
    switch (getModeECS()) {
        case MODE_ECS::STOP:
            return "Stop";
        case MODE_ECS::MAX:
            return "Max";
        case MODE_ECS::ECO:
            return "Eco";
        case MODE_ECS::ECO_HORAIRES:
            return "Eco Horaires";
        case MODE_ECS::ECOPLUS:
            return "Eco+";
        case MODE_ECS::ECOPLUS_HORAIRES:
            return "Eco+ Horaires";
        default:
            break;
    }

    return "Inconnu";
}

bool Chaudiere::setModeECS(MODE_ECS modeECS) {
    _modeECS = modeECS;
    return true;
}

bool Chaudiere::setModeECS(const String& modeECS) {
    if (modeECS.equalsIgnoreCase("Max")) {
        setModeECS(MODE_ECS::MAX);
    } else if (modeECS.equalsIgnoreCase("Eco")) {
        setModeECS(MODE_ECS::ECO);
    } else if (modeECS.equalsIgnoreCase("Eco+")) {
        setModeECS(MODE_ECS::ECOPLUS);
    } else if (!estPac() && modeECS.equalsIgnoreCase("Eco Horaires")) {
        setModeECS(MODE_ECS::ECO_HORAIRES);
    } else if (!estPac() && modeECS.equalsIgnoreCase("Eco+ Horaires")) {
        setModeECS(MODE_ECS::ECOPLUS_HORAIRES);
    } else if (modeECS.equalsIgnoreCase("Stop")) {
        setModeECS(MODE_ECS::STOP);
    } else {
        return false;
    }

    return true;
}

void Chaudiere::publishEtat() {
    _mqtt.publishState(_mqttEntities.etatChaudiere, getNomEtatChaudiere());
}

void Chaudiere::publishPression() {
    if (!_profilPac && !isnan(getPression())) _mqtt.publishState(_mqttEntities.pression, getPression());
}

void Chaudiere::setPression(float pression) {
    _pression = pression;
}
