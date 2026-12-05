#include "LocalScreen.h"
#if defined(OFV_SCREEN)
#include "FrisquetManager.h"
#include "OFVNetworkManager.h"
#include "Version.h"
#include <Wire.h>
#include <TimeLib.h>
#include "oled/SSD1306Wire.h"

namespace {
constexpr uint8_t ADDRESS = 0x3C, BUTTON = 0;
// Écran propre au firmware : Heltec.display n'existe pas sur V4 / V4.3 (bibliothèque Heltec 1.1.2).
SSD1306Wire ecran(ADDRESS, SDA_OLED, SCL_OLED, RST_OLED, GEOMETRY_128_64);
String number(float value, const char* unit = " °C") {
    return isfinite(value) ? String(value, 1) + unit : String("--");
}
// Les polices couvrent le Latin-1 : accents et « ° » s'affichent (UTF-8 converti par la bibliothèque).
void retirerDernier(String& texte) {
    size_t n = texte.length();
    while (n && (static_cast<uint8_t>(texte[n - 1]) & 0xC0) == 0x80) --n;   // octets de suite UTF-8
    texte.remove(n ? n - 1 : 0);
}
String ajuster(String texte, int largeur) {
    // Ne pas laisser un texte long déborder sur le petit OLED, ni couper un caractère accentué.
    while (texte.length() && ecran.getStringWidth(texte) > largeur) retirerDernier(texte);
    return texte;
}
void line(int y, const String& text) {
    ecran.setFont(ArialMT_Plain_10);
    ecran.drawString(0, y, ajuster(text, 128));
}
// Titre de la page à gauche, heure à droite, trait dessous.
void entete(const String& titre, const char* heure) {
    ecran.setFont(ArialMT_Plain_10);
    const int place = ecran.getStringWidth(heure) + 4;
    ecran.drawString(0, 0, ajuster(titre, 128 - place));
    ecran.setTextAlignment(TEXT_ALIGN_RIGHT);
    ecran.drawString(128, 0, heure);
    ecran.setTextAlignment(TEXT_ALIGN_LEFT);
    ecran.drawHorizontalLine(0, 13, 128);
}
// La valeur de la page, dans la plus grande police où elle tient : lisible de loin.
void grand(const String& texte) {
    ecran.setFont(ArialMT_Plain_24);
    if (ecran.getStringWidth(texte) <= 128) { ecran.drawString(0, 17, texte); return; }
    ecran.setFont(ArialMT_Plain_16);
    ecran.drawString(0, 21, ajuster(texte, 128));
}
// Bas de page : une indication à gauche, la position de la page à droite.
void pied(const String& gauche, const String& droite) {
    ecran.setFont(ArialMT_Plain_10);
    const int place = droite.length() ? ecran.getStringWidth(droite) + 4 : 0;
    ecran.drawString(0, 51, ajuster(gauche, 128 - place));
    if (!place) return;
    ecran.setTextAlignment(TEXT_ALIGN_RIGHT);
    ecran.drawString(128, 51, droite);
    ecran.setTextAlignment(TEXT_ALIGN_LEFT);
}
}

LocalScreen* LocalScreen::_instance = nullptr;

bool LocalScreen::command(const uint8_t* bytes, size_t length) {
    Wire.beginTransmission(ADDRESS);
    Wire.write(uint8_t(0));
    Wire.write(bytes, length);
    return Wire.endTransmission() == 0;
}

void LocalScreen::begin(FrisquetManager& manager, OFVNetworkManager& network) {
    _manager = &manager;
    _network = &network;
    auto& cfg = manager.config();
    if (!cfg.displayEnabled()) {
        // Un redémarrage logiciel ne coupe pas forcément l'alimentation OLED.
        // Maintenir son reset évite de conserver une ancienne image allumée.
        pinMode(RST_OLED, OUTPUT);
        digitalWrite(RST_OLED, LOW);
        return;
    }
    pinMode(BUTTON, INPUT_PULLUP);
    // Vext alimente l'OLED (actif à l'état bas). Heltec.begin() l'active sur V3,
    // pas sur V4 / V4.3. Ne jamais couper cette alimentation partagée pour mettre
    // simplement l'écran en veille.
    pinMode(Vext, OUTPUT);
    digitalWrite(Vext, LOW);
    delay(50);  // démarrage à froid sur V4 : laisser l'OLED s'alimenter avant le reset et la détection
    pinMode(RST_OLED, OUTPUT);
    digitalWrite(RST_OLED, LOW);
    delay(5);
    digitalWrite(RST_OLED, HIGH);
    delay(5);
    Wire.begin(SDA_OLED, SCL_OLED, 400000);
    Wire.setTimeOut(5);
    Wire.beginTransmission(ADDRESS);
    if (Wire.endTransmission() != 0) {
        info("[ECRAN] OLED absent, affichage désactivé.");
        Wire.end();
        return;
    }
    if (!ecran.init()) {
        error("[ECRAN] Initialisation OLED impossible.");
        return;
    }
    Wire.setClock(400000);
    Wire.setTimeOut(5);
    const uint8_t setup[] = {0xAE, 0x20, 0x00};
    if (!command(setup, sizeof(setup)) || !applyHardwareSettings()) { fail(); return; }
    ecran.setTextAlignment(TEXT_ALIGN_LEFT);
    _present = true;
    _instance = this;
    loadPages(cfg.displayPages());
    home();
    _navigation.begin(millis(), digitalRead(BUTTON) == LOW, cfg.displayAutoCycle());
    render(millis());
    // Premier écran avant l'initialisation Wi-Fi/radio. Ensuite, chaque tour
    // de la boucle ne transfère qu'un fragment de l'image.
    while (_present && _uploading) transfer();
    if (_present) info("[ECRAN] OLED détecté ; navigation par PRG activée.");
}

bool LocalScreen::applyHardwareSettings() {
    // Orientation matérielle ; le tampon reste dans l'ordre natif 128 x 64.
    auto& cfg = _manager->config();
    const uint8_t setup[] = {uint8_t(cfg.displayFlip() ? 0xA0 : 0xA1), uint8_t(cfg.displayFlip() ? 0xC0 : 0xC8),
                             0x81, cfg.displayBrightness()};
    return command(setup, sizeof(setup));
}

void LocalScreen::fail() {
    _present = false;
    _uploading = false;
    error("[ECRAN] OLED indisponible, affichage arrêté jusqu'au redémarrage.");
}

bool LocalScreen::availableBus() const {
    auto& radio = _manager->radio();
    return !radio.busy() && !radio.hasPendingPacket();
}

void LocalScreen::loadPages(const String& list) {
    _pages.clear();
    int debut = 0;
    while (debut <= static_cast<int>(list.length())) {
        int fin = list.indexOf(',', debut);
        if (fin < 0) fin = list.length();
        if (fin > debut) _pages.push_back(list.substring(debut, fin));
        debut = fin + 1;
    }
    _index = 0;
}

bool LocalScreen::available(const String& id) const {
    auto& cfg = _manager->config();
    if (id == "zone1") return cfg.useZone1();
    if (id == "zone2") return cfg.useZone2();
    if (id == "zone3") return cfg.useZone3();
    for (const auto& page : ScreenPages::FIXES) if (id == page.id) return true;
    return false;
}

String LocalScreen::currentPage() const {
    return _index < _pages.size() && available(_pages[_index]) ? _pages[_index] : String("accueil");
}

void LocalScreen::home() {
    _index = _pages.size();
    advance();
}

void LocalScreen::advance() {
    // Page suivante disponible ; aucune disponible : l'accueil (currentPage).
    const size_t n = _pages.size();
    for (size_t essai = 0; essai < n; ++essai) {
        _index = _index + 1 < n ? _index + 1 : 0;
        if (available(_pages[_index])) break;
    }
    _dirty = true;
}

void LocalScreen::loop() {
    if (!_present) return;
    const uint32_t now = millis();
    const auto action = _navigation.poll(now, digitalRead(BUTTON) == LOW);
    if (action == ScreenNavigation::Action::Next) advance();
    if (action == ScreenNavigation::Action::Home) home();
    if (action == ScreenNavigation::Action::Wake || action == ScreenNavigation::Action::ToggleCycle)
        _dirty = true;
    if (_navigation.cycleDue(now, _manager->config().displayCycle())) { advance(); _navigation.pageChanged(now); }
    if (_navigation.shouldSleep(now, _manager->config().displayTimeout())) _navigation.sleep();
    _desiredPower = _navigation.awake();
    // Les gestes sont traités même pendant une transaction radio, mais aucun
    // transfert I2C ne prend alors de temps à la réception.
    if (!availableBus()) return;
    if (_reconfigure) {
        // Réglages enregistrés depuis le portail : appliqués sans redémarrer la carte.
        _reconfigure = false;
        auto& cfg = _manager->config();
        if (!applyHardwareSettings()) { fail(); return; }
        loadPages(cfg.displayPages());
        home();
        _navigation.cycling(cfg.displayAutoCycle());
        _navigation.pageChanged(now);
    }
    if (!_desiredPower) {
        if (_power) {
            const uint8_t off = 0xAE;
            if (!command(&off, 1)) { fail(); return; }
            _power = false;
        }
        _uploading = false;
        return;
    }
    if (!_uploading && (_dirty || now - _lastRender >= 1000)) render(now);
    if (_uploading) transfer();
}

void LocalScreen::render(uint32_t now) {
    draw(currentPage(), _index, now);
    _lastRender = now;
    _dirty = false;
    _offset = 0;
    _uploading = true;
}

bool LocalScreen::preview(const String& id, uint8_t* image) {
    if (!_present || !available(id)) return false;
    // Une image en cours d'envoi serait mêlée à l'aperçu : elle est refaite au tour suivant.
    _uploading = false;
    size_t index = _pages.size();
    for (size_t i = 0; i < _pages.size(); ++i)
        if (_pages[i] == id) { index = i; break; }
    draw(id, index, millis());
    memcpy(image, ecran.buffer, 1024);
    _dirty = true;
    return true;
}

void LocalScreen::draw(const String& id, size_t index, uint32_t now) {
    auto& boiler = _manager->chaudiere();
    auto& radio = _manager->radio();
    ecran.clear();
    const bool stale = radio.hasValidReception() && now - radio.lastValidReceptionMs() > 900000;
    char heure[6] = "--:--";
    if (timeStatus() != timeNotSet) snprintf(heure, sizeof(heure), "%02d:%02d", hour(), minute());
    size_t rang = 0, total = 0;
    for (size_t i = 0; i < _pages.size(); ++i) {
        if (!available(_pages[i])) continue;
        ++total;
        if (i == index) rang = total;
    }
    const String position = total > 1 && rang ? String(rang) + "/" + String(total) + (_navigation.cycling() ? " >" : "") : String();
    const String alerte = stale ? "Radio : rien depuis 15 min" : String();
    // Bas des pages à une seule valeur : l'état de l'appareil (« Chauffage arrêté », « Production ECS »…).
    const String etat = stale ? alerte : boiler.etatChaudiereConnu() ? boiler.getNomEtatChaudiere() : String();
    const float probe = _manager->sondeExterieure().getTemperatureExterieure();
    const float outdoor = _manager->config().useSondeExterieure() && isfinite(probe)
        ? probe : boiler.getTemperatureExterieure();
    const String appareil = "Chaudière";

    if (id == "accueil") {
        entete(boiler.etatChaudiereConnu() ? boiler.getNomEtatChaudiere() : appareil, heure);
        grand("Ext. " + number(outdoor));
        pied(stale ? alerte : String(_network->isConnected() ? "Wi-Fi ok" : "Wi-Fi --")
            + (_manager->mqtt().connected() ? "  MQTT ok" : "  MQTT --"), position);
    } else if (id.startsWith("zone")) {
        const int n = id.substring(4).toInt();
        Zone* zones[] = {&_manager->connect().getZone1(), &_manager->connect().getZone2(), &_manager->connect().getZone3()};
        Zone& zone = *zones[n - 1];
        entete("Zone " + String(n) + " · " + zone.getNomMode(), heure);
        grand(number(zone.getTemperatureAmbiante()));
        pied(stale ? alerte : zone.boostActif() ? String("Boost actif")
            : "Consigne " + number(zone.getTemperatureConsigne()), position);
    } else if (id == "exterieure") {
        entete("Extérieure", heure);
        grand(number(outdoor));
        pied(etat, position);
    } else if (id == "ecs") {
        entete("Eau chaude", heure);
        grand(number(boiler.getTemperatureECS()));
        pied(stale ? alerte : "Mode " + boiler.getNomModeECS(), position);
    } else if (id == "production") {
        entete(stale ? appareil + " - radio ancienne" : appareil, heure);
        line(15, "ECS " + number(boiler.getTemperatureECS()));
        line(27, "Chauffage " + number(boiler.getPuissanceInstantaneeChauffage(), " kW"));
        line(39, "Puiss. ECS " + number(boiler.getPuissanceInstantaneeECS(), " kW"));
        pied(!boiler.etatChaudiereConnu() ? "Anomalie : --"
            : boiler.getEtatChaudiere().anomalie ? "Anomalie détectée" : "Anomalie : aucune", position);
    } else if (id == "reseau") {
        entete(_network->isConnected() ? _network->ipStr() : String("AP ") + WiFi.softAPIP().toString(), heure);
        line(15, _network->isConnected() ? "Wi-Fi " + String(_network->rssi()) + " dBm" : "Wi-Fi déconnecté");
        line(27, String("MQTT ") + (_manager->mqtt().connected() ? "connecté" : "déconnecté"));
        line(39, !radio.hasValidReception() ? "Radio : aucune trame" :
            String("Radio : trame il y a ") + String((now - radio.lastValidReceptionMs()) / 1000) + " s");
        pied(OPENFRISQUETVISIO_VERSION, position);
    }
}

void LocalScreen::transfer() {
    // Au plus une transaction I2C par tour de boucle : environ 0,8 ms de
    // données à 400 kHz, timeout 5 ms en cas de panne. Aucun display() bloquant.
    if (_offset == 1026) {
        const uint8_t on = 0xAF;
        if (!command(&on, 1)) { fail(); return; }
        _power = true;
        _uploading = false;
        return;
    }
    if (_offset == 0) {
        const uint8_t bounds[] = {0x21, 0, 127, 0x22, 0, 7};
        if (!command(bounds, sizeof(bounds))) { fail(); return; }
        _offset = 1;
        return;
    }
    const size_t start = _offset - 1;
    Wire.beginTransmission(ADDRESS);
    Wire.write(uint8_t(0x40));
    Wire.write(ecran.buffer + start, 32);
    if (Wire.endTransmission() != 0) { fail(); return; }
    _offset += 32;
    if (_offset == 1025) {
        _uploading = false;
        if (!_power) {
            // Allumer au tour suivant après l'image complète, sans flash du
            // contenu de la RAM OLED au démarrage ou au réveil.
            _offset = 1026;
            _uploading = true;
        }
    }
}
#endif
