#pragma once
#include <Arduino.h>

// Pages de l'écran local (Heltec). La configuration garde une liste ordonnée d'identifiants séparés par des
// virgules, parmi les pages ci-dessous. Un identifiant inconnu ou indisponible (zone non utilisée) est
// sauté.
namespace ScreenPages {
struct Page { const char* id; const char* nom; };
constexpr Page FIXES[] = {
    {"accueil", "Accueil : état, extérieure, Wi-Fi et MQTT"},
    {"zone1", "Zone 1 : ambiante, mode et consigne"},
    {"zone2", "Zone 2 : ambiante, mode et consigne"},
    {"zone3", "Zone 3 : ambiante, mode et consigne"},
    {"exterieure", "Température extérieure"},
    {"ecs", "Température de l'eau chaude (ballon)"},
    {"production", "Résumé chaudière : ECS, puissances, anomalie"},
    {"reseau", "Réseau et radio : adresse, Wi-Fi, MQTT, dernière trame, version"},
};
constexpr size_t NB_FIXES = sizeof(FIXES) / sizeof(FIXES[0]);
constexpr const char* DEFAUT = "accueil,zone1,zone2,zone3,production,reseau";
constexpr size_t LONGUEUR_MAX = 600;

// Vrai si `id` est déjà un des identifiants de `liste` (séparés par des virgules).
inline bool contient(const String& liste, const String& id) {
    String courant;
    for (size_t i = 0; i <= liste.length(); ++i) {
        if (i == liste.length() || liste[i] == ',') {
            if (courant == id) return true;
            courant = "";
        } else {
            courant += liste[i];
        }
    }
    return false;
}

// Liste nettoyée : identifiants de lettres et de chiffres, sans doublon ; vide ou invalide → DEFAUT.
inline String nettoyer(const String& liste) {
    String out, id;
    for (size_t i = 0; i <= liste.length(); ++i) {
        if (i == liste.length() || liste[i] == ',') {
            if (id.length() && !contient(out, id) && out.length() + id.length() + 1 <= LONGUEUR_MAX) {
                if (out.length()) out += ',';
                out += id;
            }
            id = "";
        } else if (isalnum(static_cast<unsigned char>(liste[i]))) {
            id += liste[i];
        } else {
            return String(DEFAUT);
        }
    }
    return out.length() ? out : String(DEFAUT);
}
}
