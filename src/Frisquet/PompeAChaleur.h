#pragma once

#include <Arduino.h>
#include <map>
#include <vector>
#include "../MQTT/MqttManager.h"

// Valeurs propres à une pompe à chaleur Frisquet (identifiant 0x84), relevées sur une TEAMAO 4 SWELL
// (firmware 36.05.0111) en écoutant la box Connect et en les recoupant avec l'écran de la PAC et un
// compteur électrique. Les blocs viennent des lectures de la box (mode passif) ou du module (mode actif) :
// 0x7B70 x28 état et températures, 0x7B8C x28 horloge et compteurs du jour, 0x7BA8 x20 réglages,
// 0x7AA8 x28 zone 1 vue par la PAC (lu seulement par le module), 0x7ABA x28 bloc Information du Connect.
class PompeAChaleur {
public:
    enum class Decodage : uint8_t { Dixiemes, Entier, OctetHaut, OctetBas, BitHaut, BitBas, Centiemes, ModeEcs,
                                    PuissanceThermique, Dizaines, ProductionEcs, Pente,
                                    HeureAutocontrole, CommandeDebit, TempsRechauffageEcs };

    struct Valeur {
        const char* id;
        const char* nom;
        uint16_t adresse;
        Decodage decodage;
        uint8_t bit;
        const char* unite;
        const char* classe;
        const char* classeEtat;
        bool diagnostic;
    };

    PompeAChaleur(MqttManager& mqtt) : _mqtt(mqtt) {}

    void begin(MqttDevice& device);
    void configurerProfil30(bool actif);
    void actualiserDecouverte(MqttDevice& device);
    // Identifiant corrigé en chaudière : retire les entités de Home Assistant et oublie les valeurs.
    void arreter(MqttDevice& device);
    // Retire la découverte de toutes les entités de la PAC, même non déclarées depuis le démarrage.
    void retirer(MqttDevice& device);
    bool active() const { return _active; }
    bool exposesExtendedMetrics() const { return !_profil30; }

    // Mots lus à partir de `adresse` (octets de données de la réponse, poids fort d'abord).
    void appliquer(uint16_t adresse, const byte* donnees, uint16_t mots);
    bool mot(uint16_t adresse, uint16_t& valeur) const;
    float temperatureTampon() const; // NAN avant la première lecture ou sans sonde.
    bool etatCompresseur(bool& enMarche) const; // Faux tant que l'état n'a pas été lu.
    // Production ECS en cours : sortie eau chaude (bit 0x04 de 0x7B71), ou consigne de départ (0x7B7B) au-dessus
    // du départ maxi du circuit 1 (0x7BAA), que seule la consigne ECS dépasse.
    bool productionEcs() const;

    // Objet JSON {id: valeur} des valeurs connues (nombre, booléen, texte ; null si pas de sonde) pour le portail.
    String json() const;

private:
    MqttManager& _mqtt;
    bool _active = false;
    bool _profil30 = false;
    bool _decouverteARafraichir = false;
    bool _mqttConnecte = false;
    uint32_t _mqttGeneration = 0;
    std::map<uint16_t, uint16_t> _memoire;
    // Dimensionnés une fois dans begin() : MqttDevice garde l'adresse de chaque entité.
    std::vector<MqttEntity> _entites;
    std::vector<String> _publie;

    String texte(const Valeur& v) const;
    uint16_t adresseSource(uint16_t adresse) const;
    bool disponible(uint16_t adresse) const;
};
