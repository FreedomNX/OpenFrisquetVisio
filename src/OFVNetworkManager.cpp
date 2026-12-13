#include "OFVNetworkManager.h"
#include <esp_idf_version.h>

void OFVNetworkManager::begin(const Options& opts) {
  _opts = opts;

  // Mode station only
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(_opts.wifiSleep);
  WiFi.setAutoReconnect(true);
  // Réseau maillé (plusieurs bornes, même SSID) : balayer tous les canaux et
  // choisir la borne au meilleur signal, au lieu de la première entendue.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);

#ifdef ESP_ARDUINO_VERSION_MAJOR
  // Hostname (ESP32)
  WiFi.setHostname(_opts.hostname.c_str());
#endif

  if (_opts.useStaticIp) {
    WiFi.config(_opts.localIp, _opts.gateway, _opts.subnet, _opts.dns1, _opts.dns2);
  } else {
    // DHCP par défaut
    WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);
  }

  attachEvents();
  markOffline();
  startConnect();
}

void OFVNetworkManager::attachEvents() {
  // Un seul callback global, on switch par type d’événement
  _evAny = WiFi.onEvent([this](WiFiEvent_t event, WiFiEventInfo_t info){
    switch (event) {

      case ARDUINO_EVENT_WIFI_STA_CONNECTED: {
        // Associé au point d'accès (pas d'IP encore)
        break;
      }

      case ARDUINO_EVENT_WIFI_STA_GOT_IP: {
        _tConnectStart = 0;
        _tNextAttempt = 0;
        _offlineSinceMs = 0;
        _failCount = 0;
        _everConnected = true;
        _evGotIp = true;
        break;
      }

      case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
        markOffline();
        _evReason = info.wifi_sta_disconnected.reason;
        _evDisconnected = true;
        break;
      }

      case ARDUINO_EVENT_WIFI_STA_LOST_IP: {
        // Associé mais plus d'IP (bail DHCP perdu) : traité comme une coupure
        markOffline();
        _evReason = 0xFF;
        _evDisconnected = true;
        break;
      }

      default: break;
    }
  });
}

void OFVNetworkManager::startConnect() {
  if (_opts.ssid.isEmpty()) return;

  // Petite protection : si déjà connecté, ne rien faire
  if (WiFi.isConnected()) return;

  // Début tentative
  _tConnectStart = millis();
  info("[WIFI] Connexion au WiFi...");
  WiFi.begin(_opts.ssid.c_str(), _opts.password.c_str());

  // Attente bloquante uniquement au démarrage ; ensuite les tentatives sont
  // asynchrones pour ne pas geler la radio et le portail à chaque essai.
  if (_everConnected) return;

  uint8_t status = WiFi.waitForConnectResult(10000);
  if(status == WL_CONNECTED) {
    info("[WiFi] Connexion établie.");
  } else {
    info("[WiFi] Échec de la connexion.");
  }
}

void OFVNetworkManager::scheduleReconnect() {
  // Couper la tentative en cours sans éteindre la radio WiFi
  WiFi.disconnect(false, false);

  // Calcule next attempt (backoff exponentiel borné + jitter)
  uint32_t delayMs = computeBackoffMs();
  _tNextAttempt = millis() + delayMs;

  // Incrémente le compteur d'échec (borné)
  if (_failCount < 10) _failCount++;
}

uint32_t OFVNetworkManager::computeBackoffMs() const {
  // backoff = min(max, min * 2^failCount) + jitter(0..1s)
  uint32_t base = _opts.reconnectMinMs;
  uint32_t cap  = _opts.reconnectMaxMs;
  uint32_t exp  = base << (_failCount > 8 ? 8 : _failCount); // clamp pour éviter overflow
  if (exp < base) exp = cap; // overflow safety
  uint32_t backoff = exp > cap ? cap : exp;

  uint32_t jitter = random(0, 1000); // 0..999 ms
  return backoff + jitter;
}

void OFVNetworkManager::loop() {
  if (_evGotIp) {
    _evGotIp = false;
    _evDisconnected = false;
    if (_onConnected) _onConnected();
  }

  if (_evDisconnected) {
    _evDisconnected = false;
    String reason = (_evReason == 0xFF) ? String("lost ip") : reasonToString(_evReason);
    if (_onDisconnected) _onDisconnected(reason);
    // Notre propre disconnect() et les échecs d'association génèrent aussi des
    // événements : on ne replanifie que si rien n'est déjà planifié.
    if (_opts.autoReconnect && !WiFi.isConnected() && !_tNextAttempt) {
      scheduleReconnect();
      _tConnectStart = 0;
    }
  }

  // Si connecté, rien à faire ici
  if (WiFi.isConnected()) return;

  // Si une tentative est en cours trop longue, on replanifie
  if (_tConnectStart && (millis() - _tConnectStart > _opts.firstConnectTimeoutMs)) {
    scheduleReconnect();
    _tConnectStart = 0;
  }

  // Tentative planifiée ?
  if (_tNextAttempt && (int32_t)(millis() - _tNextAttempt) >= 0) {
    _tNextAttempt = 0;
    startConnect();
    return;
  }

  // Filet de sécurité : hors ligne sans aucune tentative en cours ni planifiée
  // (événement manqué), on replanifie.
  if (!_tConnectStart && !_tNextAttempt && _opts.autoReconnect) {
    markOffline();
    scheduleReconnect();
  }
}

void OFVNetworkManager::requestReconnectNow() {
  // Force la re-tentative immédiate
  WiFi.disconnect(false, false);
  _tNextAttempt = 0;
  _tConnectStart = 0;
  _failCount = 0;
  startConnect();
}

String OFVNetworkManager::reasonToString(uint8_t reason) {
  // ESP-IDF 6 retire les anciens noms des codes 802.11 4, 6 et 7.
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
  constexpr auto assocExpire = WIFI_REASON_DISASSOC_DUE_TO_INACTIVITY;
  constexpr auto notAuthed = WIFI_REASON_CLASS2_FRAME_FROM_NONAUTH_STA;
  constexpr auto notAssoced = WIFI_REASON_CLASS3_FRAME_FROM_NONASSOC_STA;
#else
  constexpr auto assocExpire = WIFI_REASON_ASSOC_EXPIRE;
  constexpr auto notAuthed = WIFI_REASON_NOT_AUTHED;
  constexpr auto notAssoced = WIFI_REASON_NOT_ASSOCED;
#endif
  // Principaux codes (esp_wifi_types.h)
  switch (reason) {
    case WIFI_REASON_UNSPECIFIED: return "unspecified";
    case WIFI_REASON_AUTH_EXPIRE: return "auth expire";
    case WIFI_REASON_AUTH_LEAVE: return "auth leave";
    case assocExpire: return "assoc expire";
    case WIFI_REASON_ASSOC_TOOMANY: return "too many associations";
    case notAuthed: return "not authed";
    case notAssoced: return "not associated";
    case WIFI_REASON_ASSOC_LEAVE: return "assoc leave";
    case WIFI_REASON_ASSOC_NOT_AUTHED: return "assoc not authed";
    case WIFI_REASON_DISASSOC_PWRCAP_BAD: return "disassoc powercap bad";
    case WIFI_REASON_DISASSOC_SUPCHAN_BAD: return "disassoc supchan bad";
    case WIFI_REASON_IE_INVALID: return "ie invalid";
    case WIFI_REASON_MIC_FAILURE: return "mic failure";
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT: return "4-way timeout";
    case WIFI_REASON_GROUP_KEY_UPDATE_TIMEOUT: return "group key timeout";
    case WIFI_REASON_IE_IN_4WAY_DIFFERS: return "ie differs";
    case WIFI_REASON_GROUP_CIPHER_INVALID: return "group cipher invalid";
    case WIFI_REASON_PAIRWISE_CIPHER_INVALID: return "pairwise cipher invalid";
    case WIFI_REASON_AKMP_INVALID: return "akmp invalid";
    case WIFI_REASON_UNSUPP_RSN_IE_VERSION: return "rsn ie version";
    case WIFI_REASON_INVALID_RSN_IE_CAP: return "invalid rsn ie cap";
    case WIFI_REASON_802_1X_AUTH_FAILED: return "802.1x auth failed";
    case WIFI_REASON_CIPHER_SUITE_REJECTED: return "cipher suite rejected";
    case WIFI_REASON_INVALID_PMKID: return "invalid pmkid";
    case WIFI_REASON_BEACON_TIMEOUT: return "beacon timeout";
    case WIFI_REASON_NO_AP_FOUND: return "no ap found";
    case WIFI_REASON_AUTH_FAIL: return "auth fail";
    case WIFI_REASON_ASSOC_FAIL: return "assoc fail";
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "handshake timeout";
    default: {
      char buf[16]; snprintf(buf, sizeof(buf), "code %u", reason);
      return String(buf);
    }
  }
}
