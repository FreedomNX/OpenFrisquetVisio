#include "OpenMeteo.h"
#include "OpenMeteoData.h"
#include "OpenMeteoCertificates.h"
#include "Logs.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <esp_heap_caps.h>

namespace {
// Taille bornée même si le serveur ignore Content-Length ou utilise chunked.
class Body : public Stream {
public:
    char data[2049]{};
    size_t size = 0;
    bool overflow = false;
    size_t write(uint8_t value) override { return write(&value, 1); }
    size_t write(const uint8_t* bytes, size_t length) override {
        if (length > sizeof(data) - 1 - size) { overflow = true; return 0; }
        memcpy(data + size, bytes, length);
        size += length;
        return length;
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
};
}

bool OpenMeteo::begin(float latitude, float longitude) {
    if (_results || !isfinite(latitude) || !isfinite(longitude)
        || latitude < -90 || latitude > 90 || longitude < -180 || longitude > 180) return false;
    _latitude = latitude;
    _longitude = longitude;
    _results = xQueueCreate(1, sizeof(Result));
    if (!_results) return false;
    _requests = xQueueCreate(1, sizeof(bool));
    if (!_requests) {
        vQueueDelete(_results);
        _results = nullptr;
        return false;
    }
    // Horloge système pour TLS et la fraîcheur UTC ; indépendante de TimeLib
    // qui conserve l'heure civile reçue de la chaudière.
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
    if (xTaskCreate(taskEntry, "open-meteo", 10240, this, 1, nullptr) != pdPASS) {
        vQueueDelete(_requests);
        vQueueDelete(_results);
        _requests = _results = nullptr;
        return false;
    }
    return true;
}

void OpenMeteo::taskEntry(void* self) { static_cast<OpenMeteo*>(self)->run(); }

void OpenMeteo::run() {
    for (;;) {
        bool request;
        if (xQueueReceive(_requests, &request, portMAX_DELAY) != pdTRUE) continue;
        Result result{};
        if (!WiFi.isConnected()) result.failure = Failure::Network;
        else if (time(nullptr) < 1704067200) result.failure = Failure::Clock;
        else result.ok = fetch(result);
        xQueueOverwrite(_results, &result);
    }
}

// Appelé uniquement dans la boucle principale avec l'heure chaudière : ne pas
// lire TimeLib depuis le worker HTTPS, ni confondre heure civile et UTC système.
void OpenMeteo::refreshAt(uint32_t boilerSeconds) {
    if (!_requests || !WiFi.isConnected() || time(nullptr) < 1704067200) return;
    if (_schedule.due(boilerSeconds, millis())) {
        const bool request = true;
        xQueueOverwrite(_requests, &request);
    }
}

bool OpenMeteo::fetch(Result& result) {
    result.freeHeap = ESP.getFreeHeap();
    result.largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    WiFiClientSecure client;
    client.setCACert(OPEN_METEO_ROOTS);
    client.setHandshakeTimeout(10);
    HTTPClient http;
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    const String url = String("https://api.open-meteo.com/v1/forecast?latitude=") + String(_latitude, 6)
        + "&longitude=" + String(_longitude, 6)
        + "&current=temperature_2m&temperature_unit=celsius&timeformat=unixtime";
    if (!http.begin(client, url)) { result.failure = Failure::Begin; return false; }
    http.setUserAgent("OpenFrisquetVisio");
    result.httpCode = http.GET();
    if (result.httpCode <= 0) {
        result.failure = Failure::Transport;
        result.tlsCode = client.lastError(result.detail, sizeof(result.detail));
        if (!result.tlsCode) snprintf(result.detail, sizeof(result.detail), "%s", HTTPClient::errorToString(result.httpCode).c_str());
    } else if (result.httpCode != HTTP_CODE_OK) {
        result.failure = Failure::Http;
    } else if (http.getSize() > 2048) {
        result.failure = Failure::Size;
    } else {
        Body body;
        result.readCode = http.writeToStream(&body);
        if (body.overflow) result.failure = Failure::Size;
        else if (result.readCode < 0) {
            result.failure = Failure::Read;
            snprintf(result.detail, sizeof(result.detail), "%s", HTTPClient::errorToString(result.readCode).c_str());
        } else {
            OpenMeteoData::Diagnostic diagnostic;
            const bool ok = OpenMeteoData::decode(body.data, body.size, time(nullptr), result.temperature, result.ttlMs, &diagnostic);
            result.receivedAt = millis();
            if (!ok) {
                result.failure = Failure::Payload;
                snprintf(result.detail, sizeof(result.detail), "%s ; âge=%lld s ; JSON=%s",
                         OpenMeteoData::describe(diagnostic.error), static_cast<long long>(diagnostic.ageSeconds), diagnostic.jsonError);
            }
            http.end();
            return ok;
        }
    }
    http.end();
    return false;
}

bool OpenMeteo::poll(float& temperature) {
    if (!_results) return false;
    Result result;
    if (xQueueReceive(_results, &result, 0) == pdTRUE) {
        _schedule.complete(result.ok, millis());
        if (result.ok && uint32_t(millis() - result.receivedAt) < result.ttlMs) {
            _receivedAt = result.receivedAt;
            _ttlMs = result.ttlMs;
            _valid = true;
            temperature = result.temperature;
            info("[OPEN-METEO] Température extérieure : %.1f °C.", temperature);
            return true;
        }
        const char* reason = "résultat périmé avant traitement";
        switch (result.failure) {
            case Failure::None: break;
            case Failure::Network: reason = "Wi-Fi déconnecté"; break;
            case Failure::Clock: reason = "heure système non synchronisée"; break;
            case Failure::Begin: reason = "initialisation HTTPS impossible"; break;
            case Failure::Transport: reason = "connexion DNS/TCP/TLS ou délai HTTP"; break;
            case Failure::Http: reason = "statut HTTP refusé par le serveur"; break;
            case Failure::Size: reason = "réponse supérieure à 2048 octets"; break;
            case Failure::Read: reason = "lecture HTTP interrompue"; break;
            case Failure::Payload: reason = "réponse météo rejetée"; break;
        }
        char message[224];
        snprintf(message, sizeof(message), "[OPEN-METEO] %s HTTP=%d TLS=%d RX=%d heap=%lu/%lu : %.80s ; réessai 5m.",
                 reason, result.httpCode, result.tlsCode, result.readCode,
                 static_cast<unsigned long>(result.freeHeap), static_cast<unsigned long>(result.largestBlock), result.detail);
        warning(message);
    }
    if (_valid && uint32_t(millis() - _receivedAt) >= _ttlMs) {
        _valid = false;
        temperature = NAN;
        warning("[OPEN-METEO] Température périmée ; envoi suspendu jusqu'à une nouvelle mesure.");
        return true;
    }
    return false;
}
