#pragma once
#include <ArduinoJson.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace OpenMeteoData {
constexpr uint32_t maxAgeSeconds = 3600;

enum class Error { None, Body, Clock, Json, Api, Temperature, Timestamp, Units, Range, Future, Stale };
struct Diagnostic {
    Error error = Error::None;
    int64_t ageSeconds = 0;
    const char* jsonError = "";
};
inline const char* describe(Error error) {
    switch (error) {
        case Error::None: return "OK";
        case Error::Body: return "corps absent ou trop volumineux";
        case Error::Clock: return "heure système non synchronisée";
        case Error::Json: return "JSON invalide";
        case Error::Api: return "erreur retournée par l'API";
        case Error::Temperature: return "température absente ou non numérique";
        case Error::Timestamp: return "horodatage Unix absent ou invalide";
        case Error::Units: return "unité différente de Celsius";
        case Error::Range: return "température hors plage -30..80 °C";
        case Error::Future: return "mesure datée dans le futur";
        case Error::Stale: return "mesure vieille d'au moins une heure";
    }
    return "réponse invalide";
}

// L'API est demandée en Celsius et en secondes Unix (UTC).
inline bool decode(const char* body, size_t length, int64_t now, float& temperature,
                   uint32_t& ttlMs, Diagnostic* diagnostic = nullptr) {
    Diagnostic local;
    Diagnostic& report = diagnostic ? *diagnostic : local;
    report = Diagnostic{};
    auto reject = [&](Error error) { report.error = error; return false; };
    if (!body || !length || length > 2048) return reject(Error::Body);
    if (now < 1704067200) return reject(Error::Clock);
    JsonDocument doc;
    const auto jsonError = deserializeJson(doc, body, length);
    if (jsonError) {
        report.jsonError = jsonError.c_str();
        return reject(Error::Json);
    }
    if (doc["error"] == true) return reject(Error::Api);
    const JsonObjectConst current = doc["current"].as<JsonObjectConst>();
    if (!current["temperature_2m"].is<float>()) return reject(Error::Temperature);
    if (!current["time"].is<uint32_t>()) return reject(Error::Timestamp);
    if (strcmp(doc["current_units"]["temperature_2m"] | "", "°C") != 0) return reject(Error::Units);
    const float value = current["temperature_2m"].as<float>();
    report.ageSeconds = now - current["time"].as<uint32_t>();
    // Aucun remplacement par 0 ni écrêtage silencieux d'une mesure invalide.
    if (!isfinite(value) || value < -30 || value > 80) return reject(Error::Range);
    if (report.ageSeconds < -900) return reject(Error::Future);
    if (report.ageSeconds >= maxAgeSeconds) return reject(Error::Stale);
    temperature = value;
    ttlMs = (maxAgeSeconds - (report.ageSeconds > 0 ? uint32_t(report.ageSeconds) : 0)) * 1000;
    return true;
}
}
