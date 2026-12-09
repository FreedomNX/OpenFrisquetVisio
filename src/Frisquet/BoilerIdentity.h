#pragma once
#include <stdint.h>

namespace BoilerIdentity {
constexpr uint8_t DEFAULT_ID = 0x80;
// Kit d'ambiance VisioLed (F3AA41558) des Prestige à régulation LED : il répond au satellite
// physique sous l'identifiant radio 0x83 (sans rapport avec le type de trame 0x83 d'un refus).
// Sa réponse suit la requête d'environ 13 ms et échappe souvent à l'observation.
inline bool visioLed(uint8_t id) { return id == 0x83; }
inline bool valid(uint8_t id) { return id == 0x80 || visioLed(id) || id == 0x84; }
inline uint8_t alternate(uint8_t id) { return id == 0x84 ? 0x80 : 0x84; }
inline uint16_t memoryOffset(uint8_t id) { return id == 0x84 ? 0xC8 : 0; }
// Pompe à chaleur (observé sur une TEAMAO 4 SWELL, identifiant 0x84, firmware 36.05.0111) : mode ECS codé
// autrement, pas de consommations en 0x7AE0 / 0xA063, état de la PAC dans 0x7B70-0x7BD2.
inline bool heatPump(uint8_t id) { return id == 0x84; }
// Nom de la machine dans les messages du journal.
inline const char* name(uint8_t id) { return heatPump(id) ? "PAC" : "chaudière"; }
// Mode ECS en 0xA0FC sur une PAC (écrit par la box Connect) : B9 Max, 99 Eco, 91 Eco+, 81 Stop.
// Conversion vers / depuis les codes de mode ECS de la chaudière (Chaudiere::MODE_ECS) ; 0xFF = inconnu.
constexpr uint8_t HEAT_PUMP_ECS[][2] = {{0xB9, 0x00}, {0x99, 0x08}, {0x91, 0x18}, {0x81, 0x28}};
inline uint8_t heatPumpEcsMode(uint8_t raw) {
    for (const auto& m : HEAT_PUMP_ECS) if (m[0] == raw) return m[1];
    return 0xFF;
}
// Mode ECS appliqué par la PAC (octet bas de 0x7B73, un bit par cran) : E0 Max, 60 Eco, 40 Eco+, 00 Stop.
constexpr uint8_t HEAT_PUMP_ECS_APPLIED[][2] = {{0xE0, 0x00}, {0x60, 0x08}, {0x40, 0x18}, {0x00, 0x28}};
inline uint8_t heatPumpEcsAppliedMode(uint8_t applied) {
    for (const auto& m : HEAT_PUMP_ECS_APPLIED) if (m[0] == applied) return m[1];
    return 0xFF;
}
inline uint8_t heatPumpEcsRaw(uint8_t mode) {
    for (const auto& m : HEAT_PUMP_ECS) if (m[1] == mode) return m[0];
    return 0;
}

// Date reçue en BCD : YY MM DD hh mm ss (années 2000 à 2099).
inline bool validDate(const uint8_t* bytes) {
    uint8_t date[6];
    for (unsigned i = 0; i < 6; ++i) {
        if ((bytes[i] >> 4) > 9 || (bytes[i] & 15) > 9) return false;
        date[i] = (bytes[i] >> 4) * 10 + (bytes[i] & 15);
    }
    if (date[1] < 1 || date[1] > 12 || date[3] > 23 || date[4] > 59 || date[5] > 59) return false;
    const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const uint8_t maxDay = days[date[1] - 1] + (date[1] == 2 && date[0] % 4 == 0 ? 1 : 0);
    return date[2] >= 1 && date[2] <= maxDay;
}
}
