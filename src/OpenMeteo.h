#pragma once
#include <Arduino.h>
#include "OpenMeteoSchedule.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

// Le worker HTTPS n'accède jamais à la radio, à MQTT, ni à la configuration.
// La boucle principale récupère les résultats par une file FreeRTOS.
class OpenMeteo {
public:
    bool begin(float latitude, float longitude);
    bool poll(float& temperature);
    void refreshAt(uint32_t boilerSeconds);
private:
    struct Result { bool ok; float temperature; uint32_t receivedAt, ttlMs; };
    static void taskEntry(void* self);
    void run();
    bool fetch(Result& result);
    QueueHandle_t _results = nullptr, _requests = nullptr;
    OpenMeteoSchedule _schedule;
    float _latitude = 0, _longitude = 0;
    bool _valid = false;
    uint32_t _receivedAt = 0, _ttlMs = 0;
};
