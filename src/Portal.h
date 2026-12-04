#pragma once
#include <Arduino.h>
#include <WebServer.h>
#include <Preferences.h>
#include "Config.h"
#include "Logs.h"
#include "FrisquetManager.h"

// Déclaration anticipée (forward declaration) : seul Portal.cpp inclut
// generated/WebAssets.h, sinon chaque .cpp incluant Portal.h recompilerait
// les pages du portail.
// @see https://en.cppreference.com/w/cpp/language/class#Forward_declaration
namespace WebAssets { struct StaticAsset; }

// Portail Web de configuration + logs (adapté à ton Config)
class Portal {
public:
  explicit Portal(FrisquetManager& frisquetManager, uint16_t port = 80);

  // startApFallbackIfNoWifi = monte un AP "ESP32-Setup" si pas de Wi-Fi actif
  void begin(bool startApFallbackIfNoWifi = false);
  void startAp();
  void loop();

private:
  WebServer _srv;
  FrisquetManager& _frisquetManager;

  // AP fallback
  bool _apRunning = false;
  String _apSsid = "OpenFrisquetVisio-Setup";
  String _apPass = "frisquetconfig";

  static constexpr uint32_t SESSION_DURATION_MS = 12UL * 60 * 60 * 1000;
  struct Session {
    char token[65] = {};
    uint64_t started = 0;
  };
  Session _sessions[4];
  uint8_t _failedLogins = 0;
  bool _loginBlocked = false;
  uint32_t _loginBlockedAt = 0;

  // Handlers
  void handleLoginPage();
  void handleLogin();
  void handleLogout();
  void handleIndex();            // GET /
  void handleSettingsPage();     // GET /settings
  void handleLogo();             // GET /logo.png
  void handlePing();             // GET /api/ping
  void handleDashboard();        // GET /api/dashboard
  void handleProgrammationPage();
  void handleGetProgrammation();
  void handlePostProgrammation();
  void handleReessaiZone();
  void handleHistoriqueVeille();
  void handleGetConfig();        // GET /api/config
  void handlePostConfig();       // POST /api/config
  void handlePostScreen();       // POST /api/screen (sans redémarrage)
  void handleScreenPreview();    // GET /api/screen/preview
  void handleReboot();           // POST /api/reboot
  void handleGetLogs();          // GET /api/logs
  void handleLogsPage();         // GET /logs
  void handleClearLogs();        // GET /logs/clear
  void handleMemoryRead();       // GET /api/memory
  bool requireRadioAvailable(bool cancelPending = false);
  void handleMemoryScan();       // GET /api/memory/scan
  void handleMemoryPage();       // GET /memory
  void handleStatus();
  void handleRadioLogsPage();
  void handleSendRadio();
  void handleUpdate();           // POST /api/update (finish)
  void handleUpdateUpload();     // POST /api/update (upload)
  void handlePairConnect();
  void handlePairSondeExt();
  void handlePairSatelliteZ1();
  void handlePairSatelliteZ2();
  void handlePairSatelliteZ3();
  void handleRecupNetworkId();


  // Utils
  bool isAuthenticated();
  bool requireAuthentication();
  String sessionCookie();
  void createSession();
  void clearSessions();
  void sendLoginPage(int status, const char* message);
  void sendStaticAsset(const WebAssets::StaticAsset& asset);
  void onAuthenticated(const char* uri, HTTPMethod method, void (Portal::*handler)(),
                       void (Portal::*uploadHandler)() = nullptr);
  bool requireDeveloperMode();
  bool scheduleReboot(uint32_t delayMs = 800);
  bool hexStringToBufferRaw(const String& hex, uint8_t* buffer, size_t maxLen, size_t& outLen);

  // AP

  void cancelHttpUpdate();
  bool _httpUpdateActive = false;
  String _lastUpdateError;
};
