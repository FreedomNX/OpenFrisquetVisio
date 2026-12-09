#pragma once
#include <TimeLib.h>
#include <Arduino.h>

// Créneaux basés sur l'heure chaudière, ou sur le démarrage avant synchronisation.
// Une tentative par créneau, même en cas d'échec ; pas de rattrapage en rafale.
class RadioSchedule {
public:
    static constexpr uint8_t physicalWakeCount = 4;
    static constexpr uint32_t physicalWakeCenter(uint8_t index) { return 134 + 144 * index; }
    static constexpr uint32_t physicalWakeMargin = 10;
    // Une lecture coopérative peut attendre 5 × (30 + 5 × 408) ms.
    static constexpr uint32_t readLeadTime = 12;

    static uint32_t clockSeconds() {
        return timeStatus() == timeNotSet ? millis() / 1000UL : ::now();
    }

    static bool physicalWakeReserved(uint32_t seconds) {
        const uint32_t phase = seconds % 600;
        for (uint8_t index = 0; index < physicalWakeCount; ++index) {
            const uint32_t center = physicalWakeCenter(index);
            if (phase >= center - physicalWakeMargin - readLeadTime && phase < center + physicalWakeMargin)
                return true;
        }
        return false;
    }

    static bool quietWindow(uint32_t seconds) {
        const uint32_t phase = seconds % 600;
        // Protéger les émissions périodiques des satellites avec une marge.
        return phase < 150 || phase >= 570;
    }

    bool due(uint32_t period, uint32_t offset) {
        return dueAt(clockSeconds(), millis(), period, offset);
    }

    bool dueAt(uint32_t seconds, uint32_t uptime, uint32_t period, uint32_t offset) {
        if (quietWindow(seconds)) return false;
        return dueWindowAt(seconds, uptime, period, offset, 10);
    }

    // La sonde a son propre créneau dans la fenêtre de silence des lectures.
    // HH:x9:49 à HH:x9:58, sans déplacer les autres émissions périodiques.
    bool dueOutdoorTemperature() {
        return dueOutdoorTemperatureAt(clockSeconds(), millis());
    }

    bool dueOutdoorTemperatureAt(uint32_t seconds, uint32_t uptime) {
        return dueWindowAt(seconds, uptime, 600, 589, 10);
    }

    static bool satelliteWindow(uint32_t seconds, uint8_t zone) {
        const auto slot = satelliteSlot(zone);
        const uint32_t phase = seconds % 600;
        return phase >= slot.start && phase < slot.end;
    }

    static uint32_t satelliteWindowEnd(uint8_t zone) {
        return satelliteSlot(zone).end;
    }

    bool dueSatellite(uint8_t zone) {
        return dueSatelliteAt(clockSeconds(), millis(), zone);
    }

    bool dueSatelliteAt(uint32_t seconds, uint32_t uptime, uint8_t zone) {
        const auto slot = satelliteSlot(zone);
        return dueWindowAt(seconds, uptime, 600, slot.start, slot.end - slot.start);
    }

private:
    struct SatelliteSlot {
        uint32_t start;
        uint32_t end;
    };

    static SatelliteSlot satelliteSlot(uint8_t zone) {
        // La fin du créneau Z1 coïncide avec le début du créneau Z2.
        constexpr SatelliteSlot slots[] = {{14, 36}, {36, 60}, {72, 96}};
        if (zone < 1 || zone > 3) return {0, 0};
        return slots[zone - 1];
    }

    bool dueWindowAt(uint32_t seconds, uint32_t uptime, uint32_t period, uint32_t offset, uint32_t width) {
        if (period == 0 || offset >= period) return false;
        const uint32_t phase = seconds % period;
        if (phase < offset || phase - offset >= width) return false;
        // Empêcher une deuxième tentative dans le créneau et les doublons lors
        // d'une correction de l'heure. La soustraction résiste au wrap de millis().
        if (_attempted && (seconds / period == _lastCycle ||
            uptime - _lastAttempt < (period - width) * 1000UL)) return false;
        _attempted = true;
        _lastAttempt = uptime;
        _lastCycle = seconds / period;
        return true;
    }

    bool _attempted = false;
    uint32_t _lastAttempt = 0;
    uint32_t _lastCycle = 0;
};
