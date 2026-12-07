"""Run Config::load/save with an in-memory NVS to check issue #31 (ASan/UBSan)."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def without_includes(path):
    return '\n'.join(line for line in path.read_text().splitlines()
                     if not line.startswith(('#include', '#pragma once')))


code = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <cstdio>
struct String : std::string {
    using std::string::string;
    explicit String(uint8_t value) : std::string(std::to_string(value)) {}
    bool isEmpty() const { return empty(); }
};
String operator+(const String& a, const char* b) { String result(a); result.append(b); return result; }
String operator+(const String& a, uint8_t b) { return (a + std::to_string(b).c_str()); }
struct IPAddress {
    explicit operator bool() const { return false; }
    uint8_t operator[](unsigned) const { return 0; }
    bool fromString(const String&) { return false; }
};
void delay(unsigned) {}
void error(const char*) { assert(false); }
struct OFVNetworkManager { struct Options {
    String hostname, ssid, password;
    bool useStaticIp, autoReconnect, wifiSleep;
    IPAddress localIp, gateway, subnet, dns1, dns2;
    unsigned long firstConnectTimeoutMs, reconnectMinMs, reconnectMaxMs;
}; };
struct MqttManager { struct Options {
    String clientId, host, username, password, baseTopic;
    uint16_t port, keepAliveSec;
    bool cleanSession;
}; };
class Preferences {
    std::string current;
    bool readOnly = false;
public:
    using Bytes = std::vector<uint8_t>;
    using Namespace = std::map<std::string, Bytes>;
    static std::map<std::string, Namespace> nvs;
    static unsigned legacyOpens;
    bool begin(const char* name, bool ro) {
        assert(current.empty());
        if (!strcmp(name, "net-conf")) ++legacyOpens;
        if (ro && !nvs.count(name)) return false;
        current = name; readOnly = ro;
        nvs[current];
        return true;
    }
    void end() { assert(!current.empty()); current.clear(); }
    bool isKey(const char* key) const { return nvs.at(current).count(key); }
    size_t getBytes(const char* key, void* value, size_t size) const {
        const auto& data = nvs.at(current).at(key);
        assert(data.size() == size);
        memcpy(value, data.data(), size); return size;
    }
    size_t putBytes(const char* key, const void* value, size_t size) {
        assert(!readOnly && !current.empty());
        const auto* bytes = static_cast<const uint8_t*>(value);
        nvs[current][key] = Bytes(bytes, bytes + size); return size;
    }
    uint8_t getUChar(const char* key, uint8_t fallback) const {
        uint8_t value = fallback;
        if (isKey(key)) getBytes(key, &value, sizeof(value));
        return value;
    }
    void putUChar(const char* key, uint8_t value) { putBytes(key, &value, sizeof(value)); }
    bool getBool(const char* key, bool fallback) const {
        bool value = fallback;
        if (isKey(key)) getBytes(key, &value, sizeof(value));
        return value;
    }
    void putBool(const char* key, bool value) { putBytes(key, &value, sizeof(value)); }
    String getString(const char* key, const char* fallback) const {
        if (!isKey(key)) return fallback;
        return String(reinterpret_cast<const char*>(nvs.at(current).at(key).data()));
    }
    float getFloat(const char*, float fallback) const { return fallback; }
    uint16_t getUShort(const char* key, uint16_t fallback) const {
        uint16_t value = fallback;
        if (isKey(key)) getBytes(key, &value, sizeof(value));
        return value;
    }
    unsigned long getULong(const char*, unsigned long fallback) const { return fallback; }
    void putString(const char* key, const String& value) { putBytes(key, value.c_str(), value.length() + 1); }
    void putFloat(const char*, float) {}
    void putUShort(const char* key, uint16_t value) { putBytes(key, &value, sizeof(value)); }
    void putULong(const char*, unsigned long) {}
};
std::map<std::string, Preferences::Namespace> Preferences::nvs;
unsigned Preferences::legacyOpens = 0;
'''
code += without_includes(ROOT / 'src/Frisquet/NetworkID.h') + '\n'
code += without_includes(ROOT / 'src/RadioSettings.h') + '\n'
code += without_includes(ROOT / 'src/Frisquet/BoilerIdentity.h') + '\n'
code += without_includes(ROOT / 'src/Config.h') + '\n'
code += without_includes(ROOT / 'src/Config.cpp') + '\n'
code += r'''
void seed(const char* ns, const char* key, const NetworkID& id) {
    Preferences::nvs[ns][key] = Preferences::Bytes(id.bytes, id.bytes + sizeof(id.bytes));
}
void expect(Config& config, const NetworkID& expected) {
    assert(!memcmp(config.getNetworkID().bytes, expected.bytes, sizeof(expected.bytes)));
}
void reset() { Preferences::nvs.clear(); Preferences::legacyOpens = 0; }
int main() {
    const NetworkID oldId(0x11, 0x22, 0x33, 0x44), pairedId(0x55, 0x66, 0x77, 0x88);
    // Both namespaces exist: the latest pairing must survive boot and settings saves.
    reset(); seed("net-conf", "net_id", oldId); seed("sysconfig", "networkID", pairedId);
    Config boot; boot.load(); expect(boot, pairedId);
    assert(Preferences::legacyOpens == 0);
    boot.developerMode(true); boot.save();
    Config reboot; reboot.load(); expect(reboot, pairedId); assert(reboot.developerMode());
    assert(Preferences::legacyOpens == 0);
    // Old installations still migrate, then keep a newly paired ID after reboot.
    reset(); seed("net-conf", "net_id", oldId);
    Config migrated; migrated.load(); expect(migrated, oldId);
    assert(Preferences::legacyOpens == 1);
    migrated.save();
    Config migratedReboot; migratedReboot.load(); expect(migratedReboot, oldId);
    assert(Preferences::legacyOpens == 1);
    migratedReboot.setNetworkID(pairedId); migratedReboot.save();
    Config pairedReboot; pairedReboot.load(); expect(pairedReboot, pairedId);
    assert(Preferences::legacyOpens == 1);
    assert(Preferences::nvs.at("net-conf").count("net_id") == 1);
    // Boiler identity defaults, validation, persistence and settings saves.
    assert(!pairedReboot.boilerIdKnown() && pairedReboot.boilerId()==0x80);
    assert(!pairedReboot.boilerId(0x20) && !pairedReboot.boilerIdKnown());
    assert(pairedReboot.boilerId(0x84)); pairedReboot.save();
    Config boilerReboot; boilerReboot.load();
    assert(boilerReboot.boilerIdKnown() && boilerReboot.boilerId()==0x84 && boilerReboot.boilerMemoryOffset()==0xC8);
    assert(!boilerReboot.boilerId(0x84)); boilerReboot.save();
    Config settingsReboot; settingsReboot.load();assert(settingsReboot.boilerId()==0x84);
    Preferences::nvs["sysconfig"]["boilerId"] = Preferences::Bytes(1,0x42);
    Config invalidBoiler;invalidBoiler.load();assert(!invalidBoiler.boilerIdKnown() && invalidBoiler.boilerId()==0x80);
    assert(invalidBoiler.boilerId(0x80));invalidBoiler.save();
    Config defaultConfirmed;defaultConfirmed.load();assert(defaultConfirmed.boilerIdKnown() && defaultConfirmed.boilerMemoryOffset()==0);
    // Current installations and fresh installations without a legacy ID.
    reset(); seed("sysconfig", "networkID", pairedId);
    Config current; current.load(); expect(current, pairedId);
    assert(Preferences::legacyOpens == 0);
    assert(!current.useSondeExistante()); // Une ancienne configuration n'invente pas une sonde.
    for (unsigned mode : {0U, 1U, 2U, 3U}) {
        current.useSondeExterieure(mode >= 2);
        current.useDS18B20(mode == 3);
        current.useSondeExistante(mode == 1);
        current.save();
        Config probeReboot; probeReboot.load();
        assert(probeReboot.useSondeExistante() == (mode == 1));
        assert(probeReboot.useSondeExterieure() == (mode >= 2));
        assert(probeReboot.useDS18B20() == (mode == 3));
        probeReboot.save(); // Une sauvegarde sans changement conserve la sélection.
        Config again; again.load(); assert(again.useSondeExistante() == (mode == 1));
    }
    current.useSondeExterieure(true); current.useDS18B20(false);
    current.useOpenMeteo(true); current.weatherLatitude("0"); current.weatherLongitude("-1.234567");
    current.weatherLocation("Maison test"); current.save();
    Config weather; weather.load();
    assert(weather.useOpenMeteo() && weather.weatherLatitude() == "0" && weather.weatherLongitude() == "-1.234567");
    assert(weather.weatherLocation() == "Maison test");
    weather.useDS18B20(true); assert(!weather.useOpenMeteo());
    weather.useDS18B20(false); weather.useSondeExistante(true); assert(!weather.useOpenMeteo());
    current.useSondeExistante(true);
    assert(!current.useSondeExterieure() && !current.useDS18B20());
    current.useSondeExterieure(true); assert(!current.useSondeExistante());
    reset(); Config fresh; fresh.load(); expect(fresh, NetworkID());
    reset(); Preferences::nvs["net-conf"];
    Config noLegacyId; noLegacyId.load(); expect(noLegacyId, NetworkID());
    assert(noLegacyId.displayEnabled() && noLegacyId.displayBrightness() == 96 && noLegacyId.displayTimeout() == 60);
    assert(!noLegacyId.displayFlip() && !noLegacyId.displayAutoCycle());
    noLegacyId.displayEnabled(false); noLegacyId.displayBrightness(22); noLegacyId.displayTimeout(0);
    noLegacyId.displayFlip(true); noLegacyId.displayAutoCycle(true); noLegacyId.save();
    Config screenReboot; screenReboot.load();
    assert(!screenReboot.displayEnabled() && screenReboot.displayBrightness() == 22 && screenReboot.displayTimeout() == 0);
    assert(screenReboot.displayFlip() && screenReboot.displayAutoCycle());
    screenReboot.displayTimeout(3601); assert(screenReboot.displayTimeout() == 60);
    // Intervalle de lecture de la PAC : 150 s sans clé enregistrée, de 60 à 600 s, et drapeau « PAC vue ».
    assert(screenReboot.pacPollInterval() == 150 && !screenReboot.pacVue());
    screenReboot.pacPollInterval(600); screenReboot.pacVue(true); screenReboot.save();
    assert(Preferences::nvs.at("sysconfig").count("pacPoll") && Preferences::nvs.at("sysconfig").count("pacVue"));
    Config pacReboot; pacReboot.load(); assert(pacReboot.pacPollInterval() == 600 && pacReboot.pacVue());
    pacReboot.boilerId(0x84);
    assert(!pacReboot.heatPump() && pacReboot.pacAIdentifier());
    pacReboot.pacConfirmee(true); pacReboot.save();
    Config knownPac; knownPac.load(); assert(knownPac.heatPump());
    knownPac.boilerId(0x80); assert(!knownPac.heatPump() && !knownPac.pacConfirmee());
    knownPac.boilerId(0x84); assert(knownPac.pacAIdentifier() && !knownPac.heatPump());
    // 0x84 qui a refusé la lecture de 0x7B70 : profil chaudière conservé après redémarrage.
    assert(!pacReboot.pacRefusee()); pacReboot.pacRefusee(true); pacReboot.save();
    Config refusReboot; refusReboot.load(); assert(refusReboot.pacRefusee());
    pacReboot.pacPollInterval(59); assert(pacReboot.pacPollInterval() == 150);
    pacReboot.pacPollInterval(60); assert(pacReboot.pacPollInterval() == 60);
    pacReboot.pacPollInterval(601); assert(pacReboot.pacPollInterval() == 150);
    for (uint16_t stored : {0, 59, 601, 65535}) {
        Preferences::nvs["sysconfig"]["pacPoll"] = Preferences::Bytes(
            reinterpret_cast<uint8_t*>(&stored), reinterpret_cast<uint8_t*>(&stored) + sizeof(stored));
        Config invalidPoll; invalidPoll.load(); assert(invalidPoll.pacPollInterval() == 150);
    }
    puts("OK: current pairing preserved across reboot/settings saves, legacy migration, fresh NVS");
}
'''

with tempfile.TemporaryDirectory(prefix='frisquet-config-migration-') as directory:
    cpp = Path(directory) / 'test.cpp'
    cpp.write_text(code)
    binary = Path(directory) / 'test'
    subprocess.run(['c++', '-std=c++11', '-fsanitize=address,undefined',
                    '-fno-omit-frame-pointer', str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
