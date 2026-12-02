#pragma once
#include <ArduinoJson.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace OpenMeteoData {
constexpr uint32_t maxAgeSeconds = 3600;

// L'API est demandée en Celsius et en secondes Unix (UTC).
inline bool decode(const char* body, size_t length, int64_t now, float& temperature, uint32_t& ttlMs) {
    if (!body || length > 2048 || now < 1704067200) return false;
    JsonDocument doc;
    if (deserializeJson(doc, body, length)) return false;
    const JsonObjectConst current = doc["current"].as<JsonObjectConst>();
    if (!current["temperature_2m"].is<float>() || !current["time"].is<uint32_t>()
        || strcmp(doc["current_units"]["temperature_2m"] | "", "°C") != 0) return false;
    const float value = current["temperature_2m"].as<float>();
    const int64_t age = now - current["time"].as<uint32_t>();
    // Aucun remplacement par 0 ni écrêtage silencieux d'une mesure invalide.
    if (!isfinite(value) || value < -30 || value > 80 || age < -900 || age >= maxAgeSeconds) return false;
    temperature = value;
    ttlMs = (maxAgeSeconds - (age > 0 ? uint32_t(age) : 0)) * 1000;
    return true;
}
}
