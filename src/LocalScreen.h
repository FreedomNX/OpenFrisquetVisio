#pragma once
#include <Board.h>
#if defined(OFV_SCREEN)
#include "ScreenNavigation.h"
#include <vector>

class FrisquetManager;
class OFVNetworkManager;

class LocalScreen {
public:
    void begin(FrisquetManager& manager, OFVNetworkManager& network);
    void loop();
    // L'écran détecté, pour le portail ; nullptr sans OLED.
    static LocalScreen* instance() { return _instance; }
    // Image d'une page (1024 octets, ordre natif SSD1306 : une colonne de 8 pixels par octet, 8 bandes de
    // 128 colonnes) pour l'aperçu du portail. Faux si la page n'existe pas ou n'est pas disponible.
    bool preview(const String& id, uint8_t* image);
    // Pages, défilement, luminosité et orientation relus dans la configuration, sans redémarrage.
    void reconfigure() { _reconfigure = true; }
private:
    static LocalScreen* _instance;
    bool _reconfigure = false;
    FrisquetManager* _manager = nullptr;
    OFVNetworkManager* _network = nullptr;
    ScreenNavigation _navigation;
    bool _present = false, _dirty = true, _uploading = false;
    bool _desiredPower = true, _power = false;
    // Pages choisies dans le portail (ScreenPages.h), dans l'ordre ; _index : page affichée.
    std::vector<String> _pages;
    size_t _index = 0;
    uint16_t _offset = 0;
    uint32_t _lastRender = 0;
    bool command(const uint8_t* bytes, size_t length);
    bool availableBus() const;
    void fail();
    void loadPages(const String& list);
    bool available(const String& id) const;
    String currentPage() const;
    void home();
    void advance();
    bool applyHardwareSettings();
    void draw(const String& id, size_t index, uint32_t now);
    void render(uint32_t now);
    void transfer();
};
#endif
