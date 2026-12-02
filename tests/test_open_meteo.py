"""Decode real weather payloads and exercise the real queued-result/expiry method."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
for libs in sorted((ROOT / '.pio/libdeps').glob('*/')):
    if (libs / 'ArduinoJson/src/ArduinoJson.h').exists():
        break
else:
    raise SystemExit('Installer les dépendances PlatformIO.')
source = (ROOT / 'src/OpenMeteo.cpp').read_text()
poll = source[source.index('bool OpenMeteo::poll('):]
program = r'''
#include "OpenMeteoData.h"
#include <cassert>
#include <cstring>
#include <string>
#include <vector>
using String = std::string;
static uint32_t clockMs;
uint32_t millis() { return clockMs; }
void info(const char*, ...) {}
static String lastWarning;
void warning(const char* message) { lastWarning = message; }
std::vector<unsigned char> queued;
int xQueueReceive(void*, void* destination, unsigned) {
    if (queued.empty()) return 0;
    memcpy(destination, queued.data(), queued.size()); queued.clear(); return 1;
}
#define private public
#include "OpenMeteo.h"
#undef private
''' + poll + r'''
int main() {
    OpenMeteoSchedule schedule;
    assert(schedule.due(100, 1000)); // Premier relevé immédiat.
    assert(!schedule.due(101, 2000)); // Une seule requête en cours.
    schedule.complete(true, 2000);
    assert(!schedule.due(558, 459000));
    assert(schedule.due(559, 460000)); // 30 s avant le créneau 589.
    schedule.complete(true, 461000);
    assert(!schedule.due(560, 461000));
    assert(!schedule.due(569, 470000));
    assert(schedule.due(1159, 1060000)); // Cycle suivant, toutes les 10 minutes.
    schedule.complete(true, 1061000);
    assert(!schedule.due(1758, 1659000));
    assert(!schedule.due(1770, 1671000)); // Créneau manqué : pas de rattrapage.
    assert(schedule.due(2359, 2260000));
    schedule.complete(true, 2261000);
    assert(!schedule.due(2359, 2320000)); // Même cycle, même après une minute.

    OpenMeteoSchedule retry;
    assert(retry.due(0, 0));
    retry.complete(false, 5000);
    assert(!retry.due(304, 304999));
    assert(retry.due(305, 305000));
    retry.complete(true, 306000);
    assert(retry.due(559, 559000)); // Le retry ne décale pas le calendrier fixe.

    OpenMeteoSchedule startupNearSlot;
    assert(startupNearSlot.due(550, 1000));
    startupNearSlot.complete(true, 2000);
    assert(!startupNearSlot.due(559, 10000)); // Pas de doublon après le démarrage.
    assert(startupNearSlot.due(1159, 610000));

    OpenMeteoSchedule rollover;
    const uint32_t beforeWrap = UINT32_MAX - 1000;
    assert(rollover.due(100, beforeWrap));
    rollover.complete(false, beforeWrap);
    assert(!rollover.due(101, 0));
    assert(rollover.due(401, 300000));

    const int64_t now = 1796210100;
    float temperature = 42; uint32_t ttl = 123;
    auto payload = [&](const std::string& value, int64_t timestamp) {
        return std::string("{\"current_units\":{\"temperature_2m\":\"°C\"},\"current\":{\"time\":")
            + std::to_string(timestamp) + ",\"temperature_2m\":" + value + "}}";
    };
    auto decode = [&](const std::string& body) {
        return OpenMeteoData::decode(body.c_str(), body.size(), now, temperature, ttl);
    };
    assert(decode(payload("3.0", now - 900)) && temperature == 3 && ttl == 2700000);
    assert(decode(payload("0", now)) && temperature == 0 && ttl == 3600000);
    assert(decode(payload("-12.5", now)) && temperature == -12.5f);
    for (const auto& invalid : {"null", "true", "\"3\"", "81", "-31", "1e99"})
        assert(!decode(payload(invalid, now)));
    assert(!decode(payload("3", now - 3600)));
    assert(!decode(payload("3", now + 901)));
    assert(!decode("{}") && !decode("{\"current\":null}"));
    assert(!decode("{invalide") && !decode(std::string(2049, ' ')));
    std::string units = payload("3", now); units.replace(units.find("°C"), 3, "°F");
    assert(!decode(units));
    assert(!OpenMeteoData::decode(units.c_str(), units.size(), 0, temperature, ttl));
    OpenMeteoData::Diagnostic diagnostic;
    auto diagnose = [&](const std::string& body, OpenMeteoData::Error error) {
        assert(!OpenMeteoData::decode(body.c_str(), body.size(), now, temperature, ttl, &diagnostic));
        assert(diagnostic.error == error);
        assert(strlen(OpenMeteoData::describe(error)) > 0);
    };
    diagnose("{bad json", OpenMeteoData::Error::Json);
    assert(strlen(diagnostic.jsonError) > 0);
    diagnose("{\"error\":true,\"reason\":\"invalid request\"}", OpenMeteoData::Error::Api);
    diagnose(payload("null", now), OpenMeteoData::Error::Temperature);
    diagnose(payload("3", now - 3600), OpenMeteoData::Error::Stale);
    assert(diagnostic.ageSeconds == 3600);
    diagnose(payload("3", now + 901), OpenMeteoData::Error::Future);
    assert(diagnostic.ageSeconds == -901);
    diagnose(payload("81", now), OpenMeteoData::Error::Range);
    diagnose(units, OpenMeteoData::Error::Units);

    auto queue = [&](OpenMeteo::Result result) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(&result);
        queued.assign(bytes, bytes + sizeof(result));
    };
    OpenMeteo weather;
    assert(!weather.poll(temperature));
    weather._results = &weather;
    clockMs = 1000;
    queue({true, -4.5f, clockMs, 60000});
    assert(weather.poll(temperature) && temperature == -4.5f);
    queue({false, 0, 0, 0});
    assert(!weather.poll(temperature) && temperature == -4.5f);
    OpenMeteo::Result failed{};
    failed.failure = OpenMeteo::Failure::Transport;
    failed.httpCode = -1; failed.tlsCode = -32512; failed.freeHeap = 43000; failed.largestBlock = 16000;
    strcpy(failed.detail, "SSL allocation failed");
    queue(failed);
    assert(!weather.poll(temperature) && temperature == -4.5f);
    assert(lastWarning.find("HTTP=-1") != String::npos && lastWarning.find("TLS=-32512") != String::npos);
    assert(lastWarning.find("43000/16000") != String::npos && lastWarning.find("SSL allocation failed") != String::npos);
    failed.failure = OpenMeteo::Failure::Http; failed.httpCode = 429; failed.tlsCode = 0;
    queue(failed); assert(!weather.poll(temperature));
    assert(lastWarning.find("HTTP=429") != String::npos && lastWarning.size() < 224);
    clockMs = 60999; assert(!weather.poll(temperature));
    clockMs = 61000; assert(weather.poll(temperature) && isnan(temperature));
    assert(!weather.poll(temperature));
    queue({true, 8, 1000, 60000}); // Ne pas réactiver une mesure déjà périmée dans la file.
    assert(!weather.poll(temperature) && isnan(temperature));
    clockMs = UINT32_MAX - 1000;
    queue({true, 0, clockMs, 2000});
    assert(weather.poll(temperature) && temperature == 0);
    clockMs = 500; assert(!weather.poll(temperature));
    clockMs = 1000; assert(weather.poll(temperature) && isnan(temperature));
    queue({true, 7, clockMs, 60000});
    assert(weather.poll(temperature) && temperature == 7);
    puts("OK: Open-Meteo JSON, units, bounds, nulls, freshness, failed reads, recovery, ten-minute slots and millis rollover");
}
'''
with tempfile.TemporaryDirectory() as directory:
    temp = Path(directory)
    (temp / 'freertos').mkdir()
    (temp / 'Arduino.h').write_text('#pragma once\n#include <cstdint>\n')
    (temp / 'freertos/FreeRTOS.h').write_text('#pragma once\n#define pdTRUE 1\n')
    (temp / 'freertos/queue.h').write_text('#pragma once\nusing QueueHandle_t = void*;\n')
    (temp / 'test.cpp').write_text(program)
    binary = temp / 'test'
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    '-I', str(temp), '-I', str(ROOT / 'src'), '-I', str(libs / 'ArduinoJson/src'),
                    str(temp / 'test.cpp'), '-o', str(binary)], check=True)
    subprocess.run([binary], check=True)
