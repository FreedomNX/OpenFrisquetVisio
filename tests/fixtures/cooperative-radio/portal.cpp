#include "radio-fixture.h"
#include "Frisquet/NumberParsing.h"
void delay(uint32_t) {
    assert(false && "un appel occupé ne doit pas attendre");
}

#include <string>
#include <map>
#include <cstdlib>
#include <cctype>
void error(const char *, ...) {
}
class String : public std::string {
  public:
    using std::string::string;
    String(const std::string &v) : std::string(v) {}
    bool isEmpty() const { return empty(); }
    int toInt() const { return std::atoi(c_str()); }
    String substring(size_t a, size_t b) const { return substr(a, b - a); }
    void trim() {
        auto a = find_first_not_of(" \t\r\n"), b = find_last_not_of(" \t\r\n");
        *this = a == npos ? "" : substr(a, b - a + 1);
    }
    void toLowerCase() {
        for (auto &c : *this)
            c = std::tolower(static_cast<unsigned char>(c));
    }
};
struct IPAddress {
    bool fromString(const String &) { return true; }
};
enum HTTPMethod { HTTP_GET, HTTP_POST };
struct WebServer {
    HTTPMethod verb = HTTP_POST;
    int status = 0;
    std::map<std::string, String> args;
    HTTPMethod method() { return verb; }
    bool hasArg(const char *key) { return args.count(key); }
    String arg(const char *key) { return hasArg(key) ? args[key] : String(); }
    void send(int s, const char *, const String &) { status = s; }
    void sendHeader(const char *, const char *) {}
};
struct Config {
    struct Wifi {
        String hostname, ssid, password;
        bool useStaticIp = false;
        IPAddress localIp, gateway, subnet, dns1, dns2;
    } wifi;
    struct Mqtt {
        String host, username, password, clientId, baseTopic;
        uint16_t port = 1883;
    } mqtt;
    unsigned saves = 0;
    bool screenOn = true, screenFlip = false, screenCycle = false;
    uint8_t screenBrightness = 96;
    uint16_t screenTimeout = 60;
    bool displayEnabled() { return screenOn; }
    void displayEnabled(bool v) { screenOn = v; }
    bool displayFlip() { return screenFlip; }
    void displayFlip(bool v) { screenFlip = v; }
    bool displayAutoCycle() { return screenCycle; }
    void displayAutoCycle(bool v) { screenCycle = v; }
    uint8_t displayBrightness() { return screenBrightness; }
    void displayBrightness(uint8_t v) { screenBrightness = v; }
    uint16_t displayTimeout() { return screenTimeout; }
    void displayTimeout(uint16_t v) { screenTimeout = v; }
    uint16_t pacPoll = 150;
    uint16_t pacPollInterval() { return pacPoll; }
    void pacPollInterval(uint16_t v) { pacPoll = v; }
    NetworkID network{{1, 2, 3, 4}};
    Wifi &getWiFiOptions() { return wifi; }
    Mqtt &getMQTTOptions() { return mqtt; }
    float radioRxBandwidth() { return 125; }
    void radioRxBandwidth(float) {}
    bool radioLnaBypass() { return false; }
    void radioLnaBypass(bool) {}
    void portalPassword(const String &) {}
    void save() { ++saves; }
    void setNetworkID(NetworkID v) { network = v; }
    const NetworkID &getNetworkID() { return network; }
    bool _useConnect = true;
    bool useConnect() { return _useConnect; }
    void useConnect(bool v) { _useConnect = v; }
    bool _useConnectPassive = false;
    bool useConnectPassive() { return _useConnectPassive; }
    void useConnectPassive(bool v) { _useConnectPassive = v; }
    bool weatherOn = false;
    String latitude, longitude, location;
    bool useOpenMeteo() { return weatherOn; }
    void useOpenMeteo(bool v) { weatherOn = v; }
    const String& weatherLatitude() { return latitude; }
    void weatherLatitude(const String& v) { latitude = v; }
    const String& weatherLongitude() { return longitude; }
    void weatherLongitude(const String& v) { longitude = v; }
    const String& weatherLocation() { return location; }
    void weatherLocation(const String& v) { location = v; }
    bool _useSondeExterieure = true;
    bool useSondeExterieure() { return _useSondeExterieure; }
    void useSondeExterieure(bool v) { _useSondeExterieure = v; if(v) _useSondeExistante = false; }
    bool _useSondeExistante = false;
    bool useSondeExistante() { return _useSondeExistante; }
    void useSondeExistante(bool v) {
        _useSondeExistante = v;
        if(v) { _useSondeExterieure = false; _useDS18B20 = false; }
    }
    bool _useDS18B20 = true;
    bool useDS18B20() { return _useDS18B20; }
    void useDS18B20(bool v) { _useDS18B20 = v; }
    bool _useZone1 = true;
    bool useZone1() { return _useZone1; }
    void useZone1(bool v) { _useZone1 = v; }
    bool _useZone2 = true;
    bool useZone2() { return _useZone2; }
    void useZone2(bool v) { _useZone2 = v; }
    bool _useZone3 = true;
    bool useZone3() { return _useZone3; }
    void useZone3(bool v) { _useZone3 = v; }
    bool _useSatelliteZ1 = true;
    bool useSatelliteZ1() { return _useSatelliteZ1; }
    void useSatelliteZ1(bool v) { _useSatelliteZ1 = v; }
    bool _useSatelliteZ2 = true;
    bool useSatelliteZ2() { return _useSatelliteZ2; }
    void useSatelliteZ2(bool v) { _useSatelliteZ2 = v; }
    bool _useSatelliteZ3 = true;
    bool useSatelliteZ3() { return _useSatelliteZ3; }
    void useSatelliteZ3(bool v) { _useSatelliteZ3 = v; }
    bool _useSatelliteVirtualZ1 = true;
    bool useSatelliteVirtualZ1() { return _useSatelliteVirtualZ1; }
    void useSatelliteVirtualZ1(bool v) { _useSatelliteVirtualZ1 = v; }
    bool _useSatelliteVirtualZ2 = true;
    bool useSatelliteVirtualZ2() { return _useSatelliteVirtualZ2; }
    void useSatelliteVirtualZ2(bool v) { _useSatelliteVirtualZ2 = v; }
    bool _useSatelliteVirtualZ3 = true;
    bool useSatelliteVirtualZ3() { return _useSatelliteVirtualZ3; }
    void useSatelliteVirtualZ3(bool v) { _useSatelliteVirtualZ3 = v; }
    bool _developerMode = true;
    bool developerMode() { return _developerMode; }
    void developerMode(bool v) { _developerMode = v; }
};
namespace RadioSettings {
bool validRxBandwidth(float v) {
    return v == 125;
}
bool supportsLnaBypass() {
    return true;
}
} // namespace RadioSettings
struct Device {
    FrisquetRadio &radio;
    unsigned calls = 0;
    bool associer(NetworkID &network, byte &association) {
        assert(!radio.busy());
        ++calls;
        network = {{5, 6, 7, 8}};
        association = 42;
        radio.setNetworkID(network);
        return true;
    }
    void setIdAssociation(byte) {}
    void saveConfig() {}
};
struct FrisquetManager {
    FrisquetRadio r;
    Config cfg;
    Device device{r};
    unsigned recoveries = 0;
    FrisquetRadio &radio() { return r; }
    Config &config() { return cfg; }
    Device &connect() { return device; }
    Device &sondeExterieure() { return device; }
    Device &satelliteZ1() { return device; }
    Device &satelliteZ2() { return device; }
    Device &satelliteZ3() { return device; }
    bool recupererNetworkID() {
        assert(!r.busy());
        ++recoveries;
        r.setNetworkID(cfg.network);
        return true;
    }
};
String jsonEscape(const String &v) {
    return v;
}
String networkIdToStr(const NetworkID &) {
    return "01:02:03:04";
}
bool parseNetworkIdFromString(const String &v, NetworkID &n) {
    n = {{1, 2, 3, 4}};
    return v == "01:02:03:04";
}
struct Portal {
    WebServer _srv;
    FrisquetManager _frisquetManager;
    unsigned reboots = 0;
    void clearSessions() {}
    void scheduleReboot(uint32_t) {
        ++reboots;
        _frisquetManager.radio().suspend(FrisquetRadio::Pause::Reboot, true);
    }
    void handlePostConfig();
    void handleSendRadio();
    void handleMemoryRead();
    void handleMemoryScan();
    void handlePairConnect();
    void handlePairSondeExt();
    void handlePairSatelliteZ1();
    void handlePairSatelliteZ2();
    void handlePairSatelliteZ3();
    void handleRecupNetworkId();
    bool requireRadioAvailable(bool cancelPending = false);
    bool requireDeveloperMode();
};

#include "portal-methods.inc"

using R = FrisquetRadio;
void reserve(Portal &p) {
    R::RadioTrameHeader header;
    header.idExpediteur = 0x7e;
    header.idDestinataire = 0x80;
    assert(p._frisquetManager.r.beginObservation(8, header));
}
int main(int argc, char **argv) {
    assert(argc == 2);
    for (auto handler : {&Portal::handleSendRadio, &Portal::handleMemoryRead,
                         &Portal::handleMemoryScan}) {
        for (bool developer : {false, true}) {
            Portal p;
            reserve(p);
            p._frisquetManager.cfg.developerMode(developer);
            (p.*handler)();
            assert(p._srv.status == (developer ? 503 : 403));
            assert(p._frisquetManager.r.ownsObservation(8));
        }
    }
    if (std::string(argv[1]) == "config") {
        const std::pair<const char *, const char *> invalid[] = {
            {"wifiIp", "invalide"}, {"wifiGw", "invalide"}, {"wifiMask", "invalide"},
            {"wifiDns1", "invalide"}, {"wifiDns2", "invalide"}, {"networkID", "invalide"},
            {"wifiHostname", "mon_heltec"}, {"wifiSsid", "0123456789abcdef0123456789abcdefX"},
            {"wifiPass", "court"}, {"mqttBaseTopic", "frisquet/#"},
            {"displayEnabled", "invalide"}, {"displayFlip", "invalide"}, {"displayAutoCycle", "invalide"},
            {"useSondeExistante", "invalide"},
            {"displayBrightness", "invalide"}, {"displayTimeout", "invalide"}, {"pacPollInterval", "invalide"}};
        for (const auto &[field, value] : invalid) {
            Portal p;
            reserve(p);
            p._srv.args[field] = value;
            p.handlePostConfig();
            assert(p._srv.status == 400 && p.reboots == 0 && p._frisquetManager.cfg.saves == 0);
            assert(p._frisquetManager.r.ownsObservation(8));
            const auto &cfg = p._frisquetManager.cfg;
            assert(cfg.wifi.hostname.empty() && cfg.wifi.ssid.empty() && cfg.wifi.password.empty() &&
                   cfg.mqtt.baseTopic.empty());
            assert(cfg.screenOn && cfg.screenBrightness == 96 && cfg.pacPoll == 150);
        }
        for (const auto& invalid : {std::make_pair("displayBrightness", "0"), {"displayBrightness", "256"},
                                   {"displayTimeout", "3601"}, {"displayTimeout", "-1"},
                                   {"pacPollInterval", "59"}, {"pacPollInterval", "601"}, {"pacPollInterval", ""}}) {
            Portal p;
            p._srv.args = {{invalid.first, invalid.second}, {"wifiSsid", "ne-pas-modifier"}};
            p.handlePostConfig();
            assert(p._srv.status == 400 && p.reboots == 0 && p._frisquetManager.cfg.saves == 0);
            assert(p._frisquetManager.cfg.wifi.ssid.empty() && p._frisquetManager.cfg.pacPoll == 150);
        }
        // Intervalle de lecture de la PAC : bornes 60 et 600 acceptées, absent = inchangé.
        for (const char* intervalle : {"60", "600", static_cast<const char*>(nullptr)}) {
            Portal p;
            p._frisquetManager.cfg.pacPoll = 300;
            if (intervalle) p._srv.args = {{"pacPollInterval", intervalle}};
            p.handlePostConfig();
            assert(p._srv.status == 200 && p._frisquetManager.cfg.saves == 1);
            assert(p._frisquetManager.cfg.pacPoll == (intervalle ? std::atoi(intervalle) : 300));
        }
        for (const auto& args : {
                std::map<std::string, String>{{"useOpenMeteo", "invalid"}},
                {{"weatherLatitude", "nan"}, {"weatherLongitude", "2"}},
                {{"weatherLatitude", "91"}, {"weatherLongitude", "2"}},
                {{"weatherLatitude", "48"}, {"weatherLongitude", "181"}},
                {{"weatherLatitude", "48"}},
                {{"useOpenMeteo", "true"}},
                {{"useOpenMeteo", "true"}, {"weatherLatitude", "48"}, {"weatherLongitude", "2"}, {"useDS18B20", "true"}},
                {{"weatherLocation", String(201, 'x')}}}) {
            Portal p;
            p._srv.args = args;
            p._srv.args["wifiSsid"] = "ne-pas-modifier";
            p.handlePostConfig();
            assert(p._srv.status == 400 && p._frisquetManager.cfg.saves == 0);
            assert(p._frisquetManager.cfg.wifi.ssid.empty() && !p._frisquetManager.cfg.weatherOn);
        }
        Portal meteo;
        meteo._srv.args = {{"useOpenMeteo", "true"}, {"useSondeExt", "true"}, {"useDS18B20", "false"},
                           {"weatherLatitude", "0"}, {"weatherLongitude", "-180"}, {"weatherLocation", "Maison"}};
        meteo.handlePostConfig();
        assert(meteo._srv.status == 200 && meteo._frisquetManager.cfg.weatherOn);
        assert(meteo._frisquetManager.cfg.latitude == "0" && meteo._frisquetManager.cfg.longitude == "-180");
        Portal accepted;
        reserve(accepted);
        accepted._srv.args = {{"displayEnabled", "false"}, {"displayBrightness", "255"},
                              {"displayTimeout", "0"}, {"displayFlip", "true"}, {"displayAutoCycle", "true"},
                              {"wifiHostname", "open-frisquet-visio"}, {"wifiSsid", "MaBox"},
                              {"wifiPass", ""}, {"mqttBaseTopic", "maison/frisquet"}};
        accepted.handlePostConfig();
        assert(accepted._frisquetManager.cfg.wifi.hostname == "open-frisquet-visio" &&
               accepted._frisquetManager.cfg.mqtt.baseTopic == "maison/frisquet");
        assert(accepted._srv.status == 200 && accepted.reboots == 1 &&
               accepted._frisquetManager.cfg.saves == 1);
        assert(!accepted._frisquetManager.cfg.screenOn && accepted._frisquetManager.cfg.screenFlip
            && accepted._frisquetManager.cfg.screenCycle && accepted._frisquetManager.cfg.screenBrightness == 255
            && accepted._frisquetManager.cfg.screenTimeout == 0);
        assert(!accepted._frisquetManager.r.ownsObservation(8) && accepted._frisquetManager.r.busy());
        Portal existingProbe;
        existingProbe._srv.args = {{"useSondeExt", "false"}, {"useDS18B20", "false"}, {"useSondeExistante", "true"}};
        existingProbe.handlePostConfig();
        const auto& probe = existingProbe._frisquetManager.cfg;
        assert(existingProbe._srv.status == 200 && probe._useSondeExistante);
        assert(!probe._useSondeExterieure && !probe._useDS18B20);
    } else {
        using Handler = void (Portal::*)();
        for (Handler handler : {&Portal::handlePairConnect, &Portal::handlePairSondeExt,
                                &Portal::handlePairSatelliteZ1, &Portal::handlePairSatelliteZ2,
                                &Portal::handlePairSatelliteZ3, &Portal::handleRecupNetworkId}) {
            {
                Portal p;
                reserve(p);
                (p.*handler)();
                assert(p._srv.status == 200 && !p._frisquetManager.r.busy());
                assert(p._frisquetManager.device.calls + p._frisquetManager.recoveries == 1);
            }
            for (auto reason : {R::Pause::ArduinoOta, R::Pause::HttpOta, R::Pause::Reboot}) {
                Portal p;
                p._frisquetManager.r.suspend(reason, true);
                (p.*handler)();
                assert(p._srv.status == 503 && p._frisquetManager.r.busy());
                assert(p._frisquetManager.device.calls + p._frisquetManager.recoveries == 0);
            }
            Portal invalid;
            reserve(invalid);
            invalid._srv.verb = HTTP_GET;
            (invalid.*handler)();
            assert(invalid._srv.status == 405 && invalid._frisquetManager.r.ownsObservation(8));
        }
        Portal disabled;
        reserve(disabled);
        disabled._frisquetManager.cfg.useConnect(false);
        disabled.handlePairConnect();
        assert(disabled._srv.status == 400 && disabled._frisquetManager.r.ownsObservation(8));
        Portal passive;
        reserve(passive);
        passive._frisquetManager.cfg.useConnectPassive(true);
        passive.handlePairConnect();
        assert(passive._srv.status == 400 && passive._frisquetManager.r.ownsObservation(8));
        Portal ordinary;
        reserve(ordinary);
        assert(!ordinary.requireRadioAvailable());
        assert(ordinary._srv.status == 503 && ordinary._frisquetManager.r.ownsObservation(8));
    }
    puts("OK : validation HTTP, préemption des observations et protection OTA/redémarrage");
}
