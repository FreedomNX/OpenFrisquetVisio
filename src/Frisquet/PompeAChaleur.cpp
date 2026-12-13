#include "PompeAChaleur.h"
#include "../Logs.h"

namespace {
using D = PompeAChaleur::Decodage;
constexpr uint16_t ADRESSE_ETAT = 0x7B70, ADRESSE_TAMPON = 0x7B78;
constexpr uint16_t ADRESSE_TAMPON_CDC = 0x7AC5;
constexpr uint8_t BIT_COMPRESSEUR = 0;
constexpr uint16_t PAS_DE_SONDE = 0x04F6;

double temperatureEnDixiemes(uint16_t mot) {
    return mot == PAS_DE_SONDE ? NAN : static_cast<int16_t>(mot) / 10.0;
}

bool bitOctetHaut(uint16_t mot, uint8_t bit) {
    return ((mot >> 8) >> bit) & 1;
}

// Seules les valeurs recoupées (écran de la PAC, cloud Frisquet, compteur électrique, essais) sont publiées.
const PompeAChaleur::Valeur VALEURS[] = {
    // 0x7B70 : octet haut = bits d'état
    {"pacCompresseur", "Compresseur", ADRESSE_ETAT, D::BitHaut, BIT_COMPRESSEUR, nullptr, "running", nullptr, false},
    {"pacCirculateur", "Circulateur", 0x7B70, D::BitHaut, 1, nullptr, "running", nullptr, false},
    {"pacEcsEnCours", "Production ECS en cours", 0x7B70, D::ProductionEcs, 0, nullptr, "heat", nullptr, false},
    // 0x7B73 : mode ECS appliqué par la PAC (E0 Max, 60 Eco, 40 Eco+, 00 Stop)
    {"pacModeEcs", "Mode ECS appliqué", 0x7B73, D::ModeEcs, 0, nullptr, nullptr, nullptr, true},
    {"pacDebitCondenseur", "Débit condenseur", 0x7B74, D::Entier, 0, "L/h", "volume_flow_rate", "measurement", false},
    // 0x7B78 : « T tampon » du menu Info de la PAC (eau chauffée par le condenseur, aussi dans le champ « corps de
    // chauffe » du bloc Information) ; 0x7B75 est le départ vers les radiateurs, publié par la zone 1 (0x7AC6).
    {"pacTemperatureTampon", "Température tampon", ADRESSE_TAMPON, D::Dixiemes, 0, "°C", "temperature", "measurement", false},
    {"pacConsigneTampon", "Consigne tampon", 0x7B77, D::Dixiemes, 0, "°C", "temperature", "measurement", false},
    // Retour d'eau du condenseur : avec le tampon et le débit, la chaleur intégrée suit le compteur 0x7B8E.
    {"pacTemperatureRetour", "Température retour PAC", 0x7B7D, D::Dixiemes, 0, "°C", "temperature", "measurement", false},
    // Débit × (tampon 0x7B78 − retour 0x7B7D) × 1,163 ; 0 compresseur arrêté.
    {"pacPuissanceThermique", "Puissance thermique", 0x7B74, D::PuissanceThermique, 0, "W", "power", "measurement", false},
    {"pacConsigneDepart", "Consigne de départ", 0x7B7B, D::Dixiemes, 0, "°C", "temperature", "measurement", false},
    {"pacFrequenceCompresseur", "Fréquence compresseur", 0x7B82, D::OctetBas, 0, "Hz", "frequency", "measurement", true},
    {"pacCourant", "Courant absorbé", 0x7B8A, D::Entier, 0, "A", "current", "measurement", true},
    // 0x7B8B bits 6-15 : « Cde débit cond. actuel » du menu Info (0x08CD = 35 %, affiché 035 le 30/11) ; 100 %
    // pendant la calibration quotidienne du débit (autocontrôle).
    {"pacCommandeDebit", "Commande du débit condenseur", 0x7B8B, D::CommandeDebit, 0, "%", nullptr, "measurement", true},
    // 0x7B8C : compteurs du jour en kWh entiers, remis à zéro à minuit (heure de la PAC)
    {"pacChaleurChauffageJour", "Chaleur produite chauffage (jour)", 0x7B8E, D::Entier, 0, "kWh", "energy", "total_increasing", false},
    {"pacChaleurEcsJour", "Chaleur produite ECS (jour)", 0x7B8F, D::Entier, 0, "kWh", "energy", "total_increasing", false},
    {"pacElectriciteChauffageJour", "Électricité chauffage (jour)", 0x7B90, D::Entier, 0, "kWh", "energy", "total_increasing", false},
    // Électricité ECS : 0x7B97 suit le compteur électrique de la PAC pendant la chauffe du ballon (8 soirs sur 8),
    // 0x7B91 non (1 kWh pour 2,4 mesurés).
    {"pacElectriciteEcsJour", "Électricité ECS (jour)", 0x7B97, D::Entier, 0, "kWh", "energy", "total_increasing", false},
    // Durées du jour en minutes : 0x7BB7 compte la marche du compresseur par dizaines de minutes (recoupé avec la prise
    // électrique), 0x7BB9 la production ECS à la minute ; remises à zéro à minuit.
    {"pacMarcheCompresseurJour", "Marche du compresseur (jour)", 0x7BB7, D::Dizaines, 0, "min", "duration", "total_increasing", false},
    {"pacProductionEcsJour", "Production ECS (jour)", 0x7BB9, D::Entier, 0, "min", "duration", "total_increasing", false},
    // 0x7BB3 bits 3-12 : « Temps réchauffage ECS » du menu Info (0x6200 = 64 min, affiché 064 le 30/11), durée de la
    // dernière chauffe du ballon, comptée minute par minute pendant la chauffe.
    {"pacTempsRechauffageEcs", "Temps de réchauffage ECS", 0x7BB3, D::TempsRechauffageEcs, 0, "min", "duration", "measurement", true},
    {"pacTemperatureExterieureMoyenne", "Température extérieure moyenne", 0x7BA0, D::Dixiemes, 0, "°C", "temperature", "measurement", true},
    // 0x7BA9-0x7BAA : copie des réglages du circuit 1 (0x7943-0x7944), mise à jour au retour à l'écran d'accueil.
    {"pacPenteZ1", "Pente Z1", 0x7BA9, D::Pente, 0, nullptr, nullptr, nullptr, true},
    {"pacDepartMiniZ1", "Départ mini Z1", 0x7BAA, D::OctetHaut, 0, "°C", "temperature", nullptr, true},
    {"pacDepartMaxiZ1", "Départ maxi Z1", 0x7BAA, D::OctetBas, 0, "°C", "temperature", nullptr, true},
    // Réglages SAV (essais du 03/12) : heure de l'autocontrôle quotidien (octet haut de 0x7BAD = heure − 4) et
    // anti courts cycles de l'appoint (octet haut de 0x7BB5, minutes).
    {"pacHeureAutocontrole", "Heure de l'autocontrôle", 0x7BAD, D::HeureAutocontrole, 0, nullptr, nullptr, nullptr, true},
    {"pacAntiCourtsCycles", "Anti courts cycles", 0x7BB5, D::OctetHaut, 0, "min", "duration", nullptr, true},
    // 0x7AA8 : zone 1 vue par la PAC
    {"pacDemandeChauffeZ1", "Demande de chauffe Z1", 0x7AB3, D::BitHaut, 6, nullptr, "heat", nullptr, false},
};
constexpr size_t NB_VALEURS = sizeof(VALEURS) / sizeof(VALEURS[0]);
// Anciennes entités PAC dont la découverte est retirée : en double avec les entités communes (température ECS,
// consigne de départ Z1) ou avec le tampon (0x7B78, publié avant sous le nom « Température départ PAC »), ou mal
// décodée (octet bas de 0x7BA8, pris pour la commande du circulateur en % : il vaut aussi 0x81).
const char* const OBSOLETES[] = {"pacTemperatureBallonEcs", "pacConsigneEauZ1", "pacTemperatureDepart", "pacCommandeCirculateur"};
const char* composant(const PompeAChaleur::Valeur& v) {
    return v.decodage == D::BitHaut || v.decodage == D::BitBas || v.decodage == D::ProductionEcs ? "binary_sensor" : "sensor";
}
}

void PompeAChaleur::begin(MqttDevice& device) {
    info("[PAC][MQTT] Initialisation des entités de la pompe à chaleur.");
    _active = true;
    _entites.resize(NB_VALEURS);
    _publie.resize(NB_VALEURS);
    for (size_t i = 0; i < NB_VALEURS; ++i) {
        const Valeur& v = VALEURS[i];
        MqttEntity& e = _entites[i];
        e.id = v.id;
        e.name = v.nom;
        e.component = composant(v);
        e.stateTopic = MqttTopic(MqttManager::compose({device.baseTopic, "pac", v.id}), 0, true);
        if (v.unite) e.set("unit_of_measurement", v.unite);
        if (v.classe) e.set("device_class", v.classe);
        if (v.classeEtat) e.set("state_class", v.classeEtat);
        if (v.diagnostic) e.set("entity_category", "diagnostic");
    }
    _decouverteARafraichir = true;
    actualiserDecouverte(device);
    for (const char* id : OBSOLETES) {
        MqttEntity ancienne;
        ancienne.id = id;
        ancienne.component = "sensor";
        _mqtt.removeEntityDiscovery(device, ancienne);
    }
}

void PompeAChaleur::configurerProfil30(bool actif) {
    if (_profil30 == actif) return;
    _profil30 = actif;
    _decouverteARafraichir = true;
    for (auto& publication : _publie) publication = String();
}

void PompeAChaleur::actualiserDecouverte(MqttDevice& device) {
    if (!_active || !_decouverteARafraichir) return;
    _decouverteARafraichir = false;
    for (size_t i = 0; i < NB_VALEURS; ++i) {
        if (disponible(VALEURS[i].adresse)) _mqtt.registerEntity(device, _entites[i], true);
        else _mqtt.removeEntityDiscovery(device, _entites[i]);
    }
}

void PompeAChaleur::arreter(MqttDevice& device) {
    retirer(device);
    _memoire.clear();
    _publie.assign(_publie.size(), String());
    _active = false;
}

void PompeAChaleur::retirer(MqttDevice& device) {
    for (const Valeur& v : VALEURS) {
        MqttEntity e;
        e.id = v.id;
        e.component = composant(v);
        _mqtt.removeEntityDiscovery(device, e);
    }
    for (const char* id : OBSOLETES) {
        MqttEntity ancienne;
        ancienne.id = id;
        ancienne.component = "sensor";
        _mqtt.removeEntityDiscovery(device, ancienne);
    }
}

bool PompeAChaleur::mot(uint16_t adresse, uint16_t& valeur) const {
    auto it = _memoire.find(adresse);
    if (it == _memoire.end()) return false;
    valeur = it->second;
    return true;
}

float PompeAChaleur::temperatureTampon() const {
    uint16_t valeur;
    return mot(adresseSource(ADRESSE_TAMPON), valeur) ? temperatureEnDixiemes(valeur) : NAN;
}

uint16_t PompeAChaleur::adresseSource(uint16_t adresse) const {
    return _profil30 && adresse == ADRESSE_TAMPON ? ADRESSE_TAMPON_CDC : adresse;
}

bool PompeAChaleur::disponible(uint16_t adresse) const {
    const uint16_t source = adresseSource(adresse);
    return !_profil30 || (source >= 0x7AA8 && source <= 0x7B17);
}

bool PompeAChaleur::etatCompresseur(bool& enMarche) const {
    uint16_t valeur;
    if (!disponible(ADRESSE_ETAT) || !mot(ADRESSE_ETAT, valeur)) return false;
    enMarche = bitOctetHaut(valeur, BIT_COMPRESSEUR);
    return true;
}

bool PompeAChaleur::productionEcs() const {
    if (_profil30) return false;
    // 0x7B71 bit 0x04 : sortie eau chaude de la PAC, levée pendant toute la chauffe du ballon (03/12 22:08-22:45)
    // et jamais en chauffage. Le bit 3 de l'octet haut de 0x7B70 n'est pas l'ECS : il se lève 10 à 25 minutes au
    // démarrage en chauffage quand la consigne de départ dépasse le tampon de 14 K ou plus.
    uint16_t sorties, consigne, departs;
    if (mot(0x7B71, sorties) && (sorties & 0x04)) return true;
    if (!mot(0x7B7B, consigne) || !mot(0x7BAA, departs) || consigne == PAS_DE_SONDE || !(departs & 0xFF)) return false;
    return static_cast<int16_t>(consigne) > static_cast<int16_t>((departs & 0xFF) * 10);
}

String PompeAChaleur::texte(const Valeur& v) const {
    uint16_t w;
    if (!mot(adresseSource(v.adresse), w)) return String();
    char b[16];
    switch (v.decodage) {
        case D::Dixiemes: {
            const double temperature = temperatureEnDixiemes(w);
            return isnan(temperature) ? String("None") : String(dtostrf(temperature, 0, 1, b));
        }
        case D::Entier: return String(w);
        case D::OctetHaut: return String(w >> 8);
        case D::OctetBas: return String(w & 0xFF);
        case D::BitHaut: return bitOctetHaut(w, v.bit) ? "ON" : "OFF";
        case D::BitBas: return ((w & 0xFF) >> v.bit) & 1 ? "ON" : "OFF";
        case D::Centiemes: return dtostrf(w / 100.0, 0, 2, b);
        case D::Dizaines: return String(static_cast<unsigned>(w) * 10U);
        case D::Pente: return dtostrf(((w & 0xFF) >> 4) / 10.0, 0, 1, b);
        case D::HeureAutocontrole:
            snprintf(b, sizeof(b), "%02u:00", static_cast<unsigned>(((w >> 8) + 4) % 24));
            return b;
        case D::CommandeDebit: return String(w >> 6);
        case D::TempsRechauffageEcs: return String((w >> 3) & 0x3FF);
        case D::ProductionEcs: return productionEcs() ? "ON" : "OFF";
        case D::PuissanceThermique: {
            uint16_t depart, retour;
            bool compresseur;
            if (!etatCompresseur(compresseur) || !mot(ADRESSE_TAMPON, depart) || !mot(0x7B7D, retour)) return String();
            if (depart == PAS_DE_SONDE || retour == PAS_DE_SONDE) return "None";
            const float ecart = (static_cast<int16_t>(depart) - static_cast<int16_t>(retour)) / 10.0f;
            return dtostrf(compresseur && ecart > 0 ? w * 1.163 * ecart : 0.0, 0, 0, b);
        }
        case D::ModeEcs:
            switch (w & 0xFF) {
                case 0xE0: return "Max";
                case 0x60: return "Eco";
                case 0x40: return "Eco+";
                case 0x00: return "Stop";
                default:
                    snprintf(b, sizeof(b), "0x%02X", w & 0xFF);
                    return b;
            }
    }
    return String();
}

void PompeAChaleur::appliquer(uint16_t adresse, const byte* donnees, uint16_t mots) {
    if (!_active || !donnees) return;
    for (uint16_t k = 0; k < mots; ++k) {
        _memoire[adresse + k] = static_cast<uint16_t>(donnees[2 * k] << 8 | donnees[2 * k + 1]);
    }
    // Après une reconnexion au broker (redémarré sans persistance, valeurs retenues perdues), republier
    // toutes les valeurs connues, comme les zones.
    const bool connecte = _mqtt.connected();
    const uint32_t generation = _mqtt.connectionGeneration();
    const bool tout = connecte && (!_mqttConnecte || generation != _mqttGeneration);
    _mqttConnecte = connecte;
    if (connecte) _mqttGeneration = generation;
    for (size_t i = 0; i < NB_VALEURS; ++i) {
        const Valeur& v = VALEURS[i];
        if (!disponible(v.adresse)) continue;
        const uint16_t source = adresseSource(v.adresse);
        if (!tout && (source < adresse || source >= adresse + mots)) continue;
        if (tout) _publie[i] = String();
        const String t = texte(v);
        if (!t.length() || t == _publie[i]) continue;
        if (_mqtt.publishState(_entites[i], t)) _publie[i] = t;
    }
}

String PompeAChaleur::json() const {
    String out = "{";
    bool premier = true;
    for (size_t i = 0; i < NB_VALEURS; ++i) {
        const Valeur& v = VALEURS[i];
        if (!disponible(v.adresse)) continue;
        const String t = texte(v);
        if (!t.length()) continue;
        String valeur;
        if (t == "ON" || t == "OFF") valeur = t == "ON" ? "true" : "false";
        else if (t == "None") valeur = "null";
        else if (v.decodage == D::ModeEcs || v.decodage == D::HeureAutocontrole) valeur = "\"" + t + "\"";
        else valeur = t;
        if (!premier) out += ",";
        out += "\"";
        out += v.id;
        out += "\":";
        out += valeur;
        premier = false;
    }
    out += "}";
    return out;
}
