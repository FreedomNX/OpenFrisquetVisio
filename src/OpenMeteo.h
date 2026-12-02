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
    enum class Failure : uint8_t { None, Network, Clock, Begin, Transport, Http, Size, Read, Payload };
    struct Result {
        bool ok;
        float temperature;
        uint32_t receivedAt, ttlMs;
        Failure failure = Failure::None;
        int httpCode = 0, tlsCode = 0, readCode = 0;
        uint32_t freeHeap = 0, largestBlock = 0;
        char detail[128] = {};
    };
    static void taskEntry(void* self);
    void run();
    bool fetch(Result& result);
    QueueHandle_t _results = nullptr, _requests = nullptr;
    OpenMeteoSchedule _schedule;
    float _latitude = 0, _longitude = 0;
    bool _valid = false;
    uint32_t _receivedAt = 0, _ttlMs = 0;
};
