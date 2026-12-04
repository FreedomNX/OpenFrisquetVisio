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
private:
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
    void render(uint32_t now);
    void transfer();
};
#endif
