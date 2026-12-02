#pragma once
#include <stdint.h>

// Déclencher à HH:x9:19, trente secondes avant le créneau radio HH:x9:49.
// Le premier relevé est immédiat ; une erreur permet une nouvelle tentative
// après cinq minutes. Aucun rattrapage des créneaux manqués.
class OpenMeteoSchedule {
public:
    bool due(uint32_t seconds, uint32_t uptime) {
        if (_pending) return false;
        const uint32_t phase = seconds % 600;
        const bool slot = phase >= 559 && phase < 569;
        const bool regular = slot && (!_slotAttempted || seconds / 600 != _lastCycle);
        const bool retry = _failed && uint32_t(uptime - _completedAt) >= 300000;
        if (_attempted && (!regular && !retry)) return false;
        // Éviter une deuxième requête si le démarrage ou un ajustement de
        // l'horloge vient juste de provoquer une lecture.
        if (_attempted && uint32_t(uptime - _lastAttempt) < 60000) return false;
        if (slot) {
            _slotAttempted = true;
            _lastCycle = seconds / 600;
        }
        _attempted = _pending = true;
        _lastAttempt = uptime;
        return true;
    }
    void complete(bool success, uint32_t uptime) {
        _pending = false;
        _failed = !success;
        _completedAt = uptime;
    }
private:
    bool _attempted = false, _pending = false, _failed = false, _slotAttempted = false;
    uint32_t _lastCycle = 0, _lastAttempt = 0, _completedAt = 0;
};
