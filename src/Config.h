#pragma once
#include <Board.h>
#include <Preferences.h>
#include "OFVNetworkManager.h"
#include "MQTT/MqttManager.h"
#include "Frisquet/NetworkID.h"
#include "RadioSettings.h"
#include "Frisquet/BoilerIdentity.h"

class Config {
    private:
        OFVNetworkManager::Options _wifiOpts;
        MqttManager::Options _mqttOpts;
        NetworkID _networkId;
        uint8_t _boilerId = BoilerIdentity::DEFAULT_ID;
        bool _boilerIdKnown = false;

        Preferences _preferences;
        // Faux si la configuration n'a pas pu être lue : les valeurs par défaut
        // en mémoire ne doivent alors pas écraser celles enregistrées.
        bool _loaded = false;

        bool _displayEnabled = true;
        uint8_t _displayBrightness = 96;
        uint16_t _displayTimeout = 60;
        bool _displayFlip = false;
        bool _displayAutoCycle = false;

        bool _useConnect = false;
        bool _developerMode = false;
        String _portalPassword = "admin";
        float _radioRxBandwidth = RadioSettings::DEFAULT_RX_BANDWIDTH;
        bool _radioLnaBypass = RadioSettings::DEFAULT_LNA_BYPASS;
        bool _useConnectPassive = false;
        bool _useSondeExterieure = false;
        bool _useDS18B20 = false;
        bool _useOpenMeteo = false;
        String _weatherLatitude, _weatherLongitude, _weatherLocation;
        bool _useSondeExistante = false;
        bool _useSatelliteZ1 = false;
        bool _useSatelliteZ2 = false;
        bool _useSatelliteZ3 = false;
        bool _useSatelliteVirtualZ1 = false;
        bool _useSatelliteVirtualZ2 = false;
        bool _useSatelliteVirtualZ3 = false;
        bool _useZone1 = true;
        bool _useZone2 = false;
        bool _useZone3 = false;
        uint16_t _pacPollInterval = 150;
        bool _pacVue = false;
        bool _pacRefusee = false;
        bool _pacConfirmee = false;
    public:
        Config();
        void load();
        void save();

        bool displayEnabled() const { return _displayEnabled; }
        void displayEnabled(bool value) { _displayEnabled = value; }
        uint8_t displayBrightness() const { return _displayBrightness; }
        void displayBrightness(uint8_t value) { _displayBrightness = value ? value : 1; }
        uint16_t displayTimeout() const { return _displayTimeout; }
        void displayTimeout(uint16_t value) { _displayTimeout = value <= 3600 ? value : 60; }
        bool displayFlip() const { return _displayFlip; }
        void displayFlip(bool value) { _displayFlip = value; }
        bool displayAutoCycle() const { return _displayAutoCycle; }
        void displayAutoCycle(bool value) { _displayAutoCycle = value; }

        bool developerMode() const { return _developerMode; }
        void developerMode(bool enabled) { _developerMode = enabled; }
        const String& portalPassword() const { return _portalPassword; }
        void portalPassword(const String& password) { _portalPassword = password; }
        float radioRxBandwidth() const { return _radioRxBandwidth; }
        void radioRxBandwidth(float bandwidth) { _radioRxBandwidth = bandwidth; }
        bool radioLnaBypass() const { return _radioLnaBypass; }
        void radioLnaBypass(bool enabled) { _radioLnaBypass = enabled; }

        OFVNetworkManager::Options& getWiFiOptions() { return _wifiOpts; }
        MqttManager::Options& getMQTTOptions() { return _mqttOpts; }
        NetworkID& getNetworkID() { return _networkId; }
        void setNetworkID(NetworkID networkId) {
            if (memcmp(_networkId.bytes, networkId.bytes, sizeof(_networkId.bytes)) != 0) {
                _pacConfirmee = false;
                _pacRefusee = false;
            }
            _networkId = networkId;
        }
        uint8_t boilerId() const { return _boilerId; }
        bool boilerIdKnown() const { return _boilerIdKnown; }
        uint16_t boilerMemoryOffset() const { return BoilerIdentity::memoryOffset(_boilerId); }
        // Renvoie true uniquement si une nouvelle identité doit être sauvegardée.
        bool boilerId(uint8_t id) {
            if (!BoilerIdentity::valid(id)) return false;
            const bool changed = !_boilerIdKnown || _boilerId != id;
            if (changed) { _pacRefusee = false; _pacConfirmee = false; }
            _boilerId = id;
            _boilerIdKnown = true;
            return changed;
        }

        bool useConnect() { return _useConnect; }
        bool useConnect(bool useConnect) { _useConnect = useConnect; return _useConnect; }
        bool useConnectPassive() { return _useConnectPassive; }
        bool useConnectPassive(bool useConnectPassive) { _useConnectPassive = useConnectPassive; return _useConnectPassive; }
        bool useSondeExterieure() { return _useSondeExterieure; }
        bool useSondeExterieure(bool useSondeExterieure) {
            _useSondeExterieure = useSondeExterieure;
            if (useSondeExterieure) _useSondeExistante = false;
            return _useSondeExterieure;
        }
        // Choix d'affichage/configuration : une sonde déjà reliée à la chaudière
        // ne doit jamais activer l'émulation radio d'une sonde extérieure.
        bool useSondeExistante() const { return _useSondeExistante; }
        void useSondeExistante(bool enabled) {
            _useSondeExistante = enabled;
            if (enabled) { _useSondeExterieure = false; _useDS18B20 = false; }
        }
        bool useOpenMeteo() const { return _useOpenMeteo && _useSondeExterieure && !_useDS18B20; }
        void useOpenMeteo(bool enabled) { _useOpenMeteo = enabled; }
        const String& weatherLatitude() const { return _weatherLatitude; }
        void weatherLatitude(const String& value) { _weatherLatitude = value; }
        const String& weatherLongitude() const { return _weatherLongitude; }
        void weatherLongitude(const String& value) { _weatherLongitude = value; }
        const String& weatherLocation() const { return _weatherLocation; }
        void weatherLocation(const String& value) { _weatherLocation = value; }
        bool useDS18B20() { return _useDS18B20; }
        bool useDS18B20(bool useDS18B20) { _useDS18B20 = useDS18B20; return _useDS18B20; }
        bool useSatelliteZ1() { return _useSatelliteZ1; }
        bool useSatelliteZ1(bool useSatelliteZ1) { _useSatelliteZ1 = useSatelliteZ1; return _useSatelliteZ1; }
        bool useSatelliteZ2() { return _useSatelliteZ2; }
        bool useSatelliteZ2(bool useSatelliteZ2) { _useSatelliteZ2 = useSatelliteZ2; return _useSatelliteZ2; }
        bool useSatelliteZ3() { return _useSatelliteZ3; }
        bool useSatelliteZ3(bool useSatelliteZ3) { _useSatelliteZ3 = useSatelliteZ3; return _useSatelliteZ3; }
        bool useSatelliteVirtualZ1() { return _useSatelliteVirtualZ1; };
        void useSatelliteVirtualZ1(bool useSatelliteVirtualZ1) { _useSatelliteVirtualZ1 = useSatelliteVirtualZ1; }
        bool useSatelliteVirtualZ2() { return _useSatelliteVirtualZ2; };
        void useSatelliteVirtualZ2(bool useSatelliteVirtualZ2) { _useSatelliteVirtualZ2 = useSatelliteVirtualZ2; }
        bool useSatelliteVirtualZ3() { return _useSatelliteVirtualZ3; };
        void useSatelliteVirtualZ3(bool useSatelliteVirtualZ3) { _useSatelliteVirtualZ3 = useSatelliteVirtualZ3; }
        bool useZone1() { return _useZone1; }
        bool useZone1(bool useZone1) { _useZone1 = useZone1; return _useZone1; }
        bool useZone2() { return _useZone2; }
        bool useZone2(bool useZone2) { _useZone2 = useZone2; return _useZone2; }
        bool useZone3() { return _useZone3; }
        bool useZone3(bool useZone3) { _useZone3 = useZone3; return _useZone3; }

        // Pompe à chaleur en Connect actif : secondes entre deux lectures de l'état (0x7B70) et de la zone 1.
        uint16_t pacPollInterval() const { return _pacPollInterval; }
        void pacPollInterval(uint16_t value) { _pacPollInterval = value >= 60 && value <= 600 ? value : 150; }
        // Entités de la PAC déclarées : à retirer si l'identifiant redevient celui d'une chaudière.
        bool pacVue() const { return _pacVue; }
        void pacVue(bool value) { _pacVue = value; }
        // 0x84 refusant la lecture de l'état PAC (0x7B70) en Connect actif : pas une PAC, profil chaudière.
        // Oublié quand l'identifiant change.
        bool pacRefusee() const { return _pacRefusee; }
        void pacRefusee(bool value) { _pacRefusee = value; if (value) _pacConfirmee = false; }
        bool pacConfirmee() const { return _pacConfirmee; }
        void pacConfirmee(bool value) { _pacConfirmee = value; if (value) _pacRefusee = false; }
        // 0x84 est un candidat : seul un bloc PAC valide confirme le profil.
        bool pacAIdentifier() const { return BoilerIdentity::heatPump(_boilerId) && !_pacConfirmee && !_pacRefusee; }
        bool heatPump() const { return BoilerIdentity::heatPump(_boilerId) && _pacConfirmee && !_pacRefusee; }
        const char* nomAppareil() const { return heatPump() ? "PAC" : "chaudière"; }
};
