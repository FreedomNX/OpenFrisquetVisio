"""Router vers les satellites physiques les réponses chaudière captées sans leur requête."""
from pathlib import Path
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


code = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "Frisquet/BoilerIdentity.h"
using byte = uint8_t;
constexpr int RADIOLIB_ERR_NONE = 0;
constexpr size_t RADIOLIB_SX126X_MAX_PACKET_LENGTH = 255;
uint32_t millis() { return 0; }
void info(const char*, ...) {}
void logRadio(bool, const byte*, size_t, float = 0) {}
volatile uint32_t instantReceptionMs = 0;
struct FrisquetRadio {
''' + extract('src/Frisquet/FrisquetRadio.h', 'struct RadioTrameHeader') + r''';
    static volatile bool receivedFlag, interruptReceive;
    std::vector<byte> packet;
    bool hasReceivedPacket() { return !packet.empty(); }
    int readData(byte* out, size_t) { memcpy(out, packet.data(), packet.size()); return 0; }
    size_t getPacketLength() { return packet.size(); }
    float getLastPacketRSSI() { return -60; }
    int startReceive() { return 0; }
    bool popBufferedPacket(byte*, size_t&, float*, uint32_t*) { return false; }
    bool busy() { return false; }
};
volatile bool FrisquetRadio::receivedFlag = false;
volatile bool FrisquetRadio::interruptReceive = false;
struct Config {
    bool sat[3] = {true, true, true}, virt[3] = {false, false, false};
    bool useConnect() { return false; }
    bool useConnectPassive() { return false; }
    bool useSatelliteZ1() { return sat[0]; } bool useSatelliteVirtualZ1() { return virt[0]; }
    bool useSatelliteZ2() { return sat[1]; } bool useSatelliteVirtualZ2() { return virt[1]; }
    bool useSatelliteZ3() { return sat[2]; } bool useSatelliteVirtualZ3() { return virt[2]; }
};
struct Connect {
    byte getId() { return 0x7E; }
    void observerSatellite(byte*, size_t, uint32_t) {}
    bool onReceive(byte*, size_t) { assert(false); return false; }
};
struct Satellite {
    byte id; unsigned requests = 0, replies = 0;
    explicit Satellite(byte n) : id(n) {}
    byte getId() { return id; }
    bool onReceive(byte*, size_t) { ++requests; return true; }
    bool onReponseChaudiere(byte*, size_t) { ++replies; return true; }
};
struct FrisquetManager {
    FrisquetRadio _radio; Config _cfg; Connect _connect;
    Satellite _satelliteZ1{8}, _satelliteZ2{9}, _satelliteZ3{10};
    void onRadioReceive();
};
''' + extract('src/FrisquetManager.cpp', 'void FrisquetManager::onRadioReceive()') + r'''
// Trame synthétique de 49 octets : seuls l'en-tête et la longueur servent au routage.
void route(FrisquetManager& manager, byte to, byte from) {
    manager._radio.packet.assign(49, 0);
    manager._radio.packet[0] = to; manager._radio.packet[1] = from;
    manager._radio.packet[4] = 0x81; manager._radio.packet[5] = 0x17;
    manager.onRadioReceive();
}

int main() {
    for (byte boiler : {0x80, 0x83, 0x84}) for (unsigned zone = 0; zone < 3; ++zone) {
        FrisquetManager manager;
        Satellite* satellites[] = {&manager._satelliteZ1, &manager._satelliteZ2, &manager._satelliteZ3};
        // Réponse chaudière adressée à un satellite physique : il décide de l'utiliser.
        route(manager, 8 + zone, boiler);
        for (unsigned other = 0; other < 3; ++other)
            assert(satellites[other]->replies == (other == zone ? 1U : 0U) && !satellites[other]->requests);
        // Requête du satellite physique : chemin d'écoute inchangé.
        route(manager, boiler, 8 + zone);
        assert(satellites[zone]->requests == 1 && satellites[zone]->replies == 1);
    }
    {   // Les trames adressées à un satellite virtuel gardent leur traitement.
        FrisquetManager manager; manager._cfg.virt[0] = true;
        route(manager, 8, 0x83);
        assert(manager._satelliteZ1.requests == 1 && !manager._satelliteZ1.replies);
    }
    {   // Zone non utilisée ou expéditeur qui n'est pas une chaudière : rien n'est routé.
        FrisquetManager manager; manager._cfg.sat[1] = false;
        route(manager, 9, 0x83);
        route(manager, 8, 0x20);
        assert(!manager._satelliteZ1.replies && !manager._satelliteZ2.replies);
        assert(!manager._satelliteZ1.requests && !manager._satelliteZ2.requests);
    }
    puts("OK : réponses chaudière captées seules routées vers Z1/Z2/Z3 physiques, 0x80/0x83/0x84");
}
'''

with tempfile.TemporaryDirectory(prefix='ofv-reply-routing-') as directory:
    root = Path(directory)
    (root / 'Board.h').write_text(
        '#pragma once\n#include <stdint.h>\n#include <stddef.h>\n'
        '#include <string.h>\nusing byte=uint8_t;\n')
    (root / 'test.cpp').write_text(code)
    binary = root / 'test'
    subprocess.run([
        'c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-copy',
        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
        '-I', str(root), '-I', str(ROOT / 'src'), str(root / 'test.cpp'), '-o', str(binary),
    ], check=True)
    subprocess.run([str(binary)], check=True)
