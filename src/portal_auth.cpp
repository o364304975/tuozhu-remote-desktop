#include "portal_auth.h"

#include <Preferences.h>
#if defined(BOARD_IS_WS_P4_7B)
#include "p4_cloud_worker.h"
#endif
#include <WebServer.h>
#include <time.h>
#include <esp_random.h>
#include <mbedtls/md.h>
#include <mbedtls/base64.h>
#include "config.h"
#include "web_template.h"   // extern WebServer server; webAssetCssVersion()
#include "wifi_manager.h"   // isAPMode()

// ---------------------------------------------------------------------------
//  State
// ---------------------------------------------------------------------------
static const char*    NS            = "bh_auth";
static const uint8_t  MAX_SESSIONS  = 6;
static const uint32_t SCREEN_PIN_MS = 120000;           // on-screen PIN lifetime
static const uint32_t SHOWPIN_MIN_GAP_MS = 10000;       // no re-roll more often than this
static const uint32_t SESSION_RAM_MS = 24UL * 3600000;  // "this browser session" tokens
static const uint8_t  FREE_TRIES    = 5;

struct Session {
  char     tok[33];
  uint32_t exp;      // unix seconds, persisted sessions only
  uint32_t bornMs;   // RAM-only sessions
  uint8_t  used;
  uint8_t  persist;
};
struct PersistedSession { char tok[33]; uint32_t exp; };

static uint8_t  g_mode = PA_OFF;
static uint8_t  g_salt[8];
static uint8_t  g_hash[32];
static bool     g_hasPin = false;
static Session  g_sess[MAX_SESSIONS];

static char     g_screenPin[7] = "";
static uint32_t g_screenPinBornMs = 0;
static bool     g_screenShow = false;
static portMUX_TYPE screenLock = portMUX_INITIALIZER_UNLOCKED;

static uint8_t  g_fails = 0;
static uint32_t g_lockUntilMs = 0;

static bool clockOk() { return time(nullptr) > (time_t)NTP_SYNCED_EPOCH; }

// ---------------------------------------------------------------------------
//  Helpers
// ---------------------------------------------------------------------------
static bool hashPin(const char* pin, const uint8_t salt[8], uint8_t out[32]) {
  const size_t length = strnlen(pin, 9);
  if (length < 4 || length > 8) return false;
  uint8_t input[16];
  memcpy(input, salt, 8);
  memcpy(input + 8, pin, length);
  return mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), input, 8 + length, out) == 0;
}

static bool ctEqual(const uint8_t* a, const uint8_t* b, size_t n) {
  uint8_t d = 0;
  for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
  return d == 0;
}

static bool validPinFormat(const String& p, uint8_t minLen, uint8_t maxLen) {
  if (p.length() < minLen || p.length() > maxLen) return false;
  for (size_t i = 0; i < p.length(); i++) if (!isdigit((unsigned char)p[i])) return false;
  return true;
}

static bool screenPinLive() {
  return g_screenPin[0] && (millis() - g_screenPinBornMs) < SCREEN_PIN_MS;
}

static bool ownPinMatches(const char* pin) {
  if (!g_hasPin) return false;
  uint8_t h[32];
  return hashPin(pin, g_salt, h) && ctEqual(h, g_hash, sizeof(h));
}

static bool screenPinMatches(const char* pin) {
  if (!screenPinLive() || strlen(pin) != 6) return false;
  return ctEqual((const uint8_t*)pin, (const uint8_t*)g_screenPin, 6);
}

static bool lockedOut(uint32_t* secsLeft = nullptr) {
  if (g_fails < FREE_TRIES) return false;
  long left = (long)(g_lockUntilMs - millis());
  if (left <= 0) return false;
  if (secsLeft) *secsLeft = (uint32_t)(left + 999) / 1000;
  return true;
}

// 60 s after the 5th miss, doubling per further miss, capped at 32 min.
static void noteFailure() {
  if (g_fails < 255) g_fails++;
  if (g_fails >= FREE_TRIES) {
    uint8_t extra = g_fails - FREE_TRIES;
    if (extra > 5) extra = 5;
    g_lockUntilMs = millis() + (60000UL << extra);
  }
}

// ---------------------------------------------------------------------------
//  Persistence
// ---------------------------------------------------------------------------
bool portalAuthWriteRecord(const PortalAuthRecord& record) {
  Preferences store;
  return store.begin(NS, false) && store.putBytes("record", &record, sizeof(record)) == sizeof(record);
}

static bool savePortalState() {
  PortalAuthRecord record{};
  record.mode = g_mode;
  record.hasPin = g_hasPin;
  memcpy(record.salt, g_salt, sizeof(g_salt));
  memcpy(record.hash, g_hash, sizeof(g_hash));
  for (size_t i = 0; i < MAX_SESSIONS; ++i) {
    if (!g_sess[i].used || !g_sess[i].persist) continue;
    memcpy(record.sessions[i].token, g_sess[i].tok, sizeof(g_sess[i].tok));
    record.sessions[i].expires = g_sess[i].exp;
  }
#if defined(BOARD_IS_WS_P4_7B)
  return p4CloudSavePortalAuth(record);
#else
  return portalAuthWriteRecord(record);
#endif
}

void portalAuthInit() {
  memset(g_sess, 0, sizeof(g_sess));
  Preferences p;
  if (!p.begin(NS, true)) return;   // namespace absent: everything stays off
  if (p.isKey("record")) {
    PortalAuthRecord record{};
    if (p.getBytes("record", &record, sizeof(record)) != sizeof(record) || record.mode > PA_SCREEN_PIN) {
      g_mode = PA_SCREEN_PIN;
      return;
    }
    g_hasPin = record.hasPin;
    g_mode = record.mode == PA_OWN_PIN && !g_hasPin ? PA_SCREEN_PIN : record.mode;
    memcpy(g_salt, record.salt, sizeof(g_salt));
    memcpy(g_hash, record.hash, sizeof(g_hash));
    for (size_t i = 0; i < MAX_SESSIONS; ++i) {
      const auto& saved = record.sessions[i];
      if (!saved.expires || strnlen(saved.token, sizeof(saved.token)) != 32) continue;
      memcpy(g_sess[i].tok, saved.token, sizeof(saved.token));
      g_sess[i].exp = saved.expires;
      g_sess[i].used = g_sess[i].persist = 1;
    }
    return;
  }
  // Read older upstream PIN settings until the next successful save migrates them.
  g_mode = p.getUChar("mode", PA_OFF);
  if (g_mode > PA_SCREEN_PIN) g_mode = PA_OFF;
  g_hasPin = p.getBytes("salt", g_salt, 8) == 8 && p.getBytes("hash", g_hash, 32) == 32;
  if (g_mode == PA_OWN_PIN && !g_hasPin) g_mode = PA_SCREEN_PIN;   // never lock with no way in
  PersistedSession ps[MAX_SESSIONS];
  size_t len = p.getBytesLength("sess");
  if (len && len % sizeof(PersistedSession) == 0 && len <= sizeof(ps)) {
    p.getBytes("sess", ps, len);
    for (size_t i = 0; i < len / sizeof(PersistedSession); i++) {
      g_sess[i].used = 1; g_sess[i].persist = 1; g_sess[i].exp = ps[i].exp;
      memcpy(g_sess[i].tok, ps[i].tok, sizeof(g_sess[i].tok));
      g_sess[i].tok[32] = '\0';
    }
  }
  p.end();
}

bool portalAuthFactoryReset() {
  Preferences p;
  return p.begin(NS, false) && p.clear();
}

uint8_t portalAuthMode() { return g_mode; }

// ---------------------------------------------------------------------------
//  Sessions
// ---------------------------------------------------------------------------
static void clearSessions() {
  memset(g_sess, 0, sizeof(g_sess));
}

// remember: 0 = this browser session, else days. Returns the token.
static const char* newSession(uint16_t rememberDays, bool store = true) {
  Session* slot = nullptr;
  for (auto& s : g_sess) if (!s.used) { slot = &s; break; }
  if (!slot) {   // full: evict the oldest RAM session, else the soonest-expiring persisted one
    for (auto& s : g_sess)
      if (!s.persist && (!slot || (int32_t)(s.bornMs - slot->bornMs) < 0)) slot = &s;
    if (!slot) {
      slot = &g_sess[0];
      for (auto& s : g_sess) if (s.exp < slot->exp) slot = &s;
    }
  }
  const Session previous = *slot;
  memset(slot, 0, sizeof(*slot));
  for (int i = 0; i < 16; i++) sprintf(slot->tok + i * 2, "%02x", (unsigned)(esp_random() & 0xFF));
  slot->used = 1;
  slot->bornMs = millis();
  // Without a synced clock an expiry cannot be written down; keep it in RAM.
  if (rememberDays && clockOk()) {
    slot->persist = 1;
    slot->exp = (uint32_t)time(nullptr) + (uint32_t)rememberDays * 86400UL;
  }
  if (store && (slot->persist || previous.persist) && !savePortalState()) {
    *slot = previous;
    return nullptr;
  }
  return slot->tok;
}

static Session* sessionFromCookie() {
  String c = server.header("Cookie");
  int i = c.indexOf("bhs=");
  if (i < 0 || (int)c.length() < i + 4 + 32) return nullptr;
  char tok[33];
  memcpy(tok, c.c_str() + i + 4, 32);
  tok[32] = '\0';
  for (auto& s : g_sess) {
    if (!s.used || !ctEqual((const uint8_t*)s.tok, (const uint8_t*)tok, 32)) continue;
    if (s.persist && !clockOk()) return nullptr;
    bool expired = s.persist ? (uint32_t)time(nullptr) >= s.exp
                             : (millis() - s.bornMs) >= SESSION_RAM_MS;
    if (expired) {
      memset(&s, 0, sizeof(s));  // Its stored expiry also holds after reboot.
      return nullptr;
    }
    return &s;
  }
  return nullptr;
}

static void sendSessionCookie(const char* tok, uint16_t rememberDays) {
  String v = "bhs=";
  v += tok;
  v += "; Path=/; HttpOnly; SameSite=Strict";
  if (rememberDays) { v += "; Max-Age="; v += String((uint32_t)rememberDays * 86400UL); }
  server.sendHeader("Set-Cookie", v);
}

// HTTP Basic with the own PIN as password (any user name), for curl.
// 1 = valid, 0 = absent, -1 = present but wrong.
static int basicAuthState() {
  if (g_mode != PA_OWN_PIN || !server.hasHeader("Authorization")) return 0;
  String h = server.header("Authorization");
  if (!h.startsWith("Basic ")) return 0;
  String b64 = h.substring(6);
  b64.trim();
  uint8_t dec[64];
  size_t olen = 0;
  if (mbedtls_base64_decode(dec, sizeof(dec) - 1, &olen, (const uint8_t*)b64.c_str(), b64.length()) != 0)
    return -1;
  dec[olen] = '\0';
  const char* colon = strchr((const char*)dec, ':');
  if (!colon) return -1;
  return ownPinMatches(colon + 1) ? 1 : -1;
}

// ---------------------------------------------------------------------------
//  Gate
// ---------------------------------------------------------------------------
bool portalAuthOk() {
  if (g_mode == PA_OFF || isAPMode()) return true;
  if (sessionFromCookie()) return true;
  return !lockedOut() && basicAuthState() == 1;
}

bool portalAuthGuard() {
  if (g_mode == PA_OFF || isAPMode()) return true;
  if (sessionFromCookie()) return true;
  uint32_t left = 0;
  if (!lockedOut(&left)) {
    int b = basicAuthState();
    if (b == 1) { g_fails = 0; return true; }
    if (b == -1) noteFailure();
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(401, "text/plain", "Sign-in required");
  return false;
}

// ---------------------------------------------------------------------------
//  On-screen PIN
// ---------------------------------------------------------------------------
bool portalAuthCopyScreenPin(char (&out)[7]) {
  portENTER_CRITICAL(&screenLock);
  const bool visible = g_screenShow && screenPinLive();
  if (visible) memcpy(out, g_screenPin, sizeof(out));
  else out[0] = 0;
  portEXIT_CRITICAL(&screenLock);
  return visible;
}

void portalAuthDismissScreen() {
  portENTER_CRITICAL(&screenLock);
  g_screenShow = false;
  portEXIT_CRITICAL(&screenLock);
}

static void retireScreenPin() {
  portENTER_CRITICAL(&screenLock);
  g_screenPin[0] = 0;
  g_screenShow = false;
  portEXIT_CRITICAL(&screenLock);
}

// ---------------------------------------------------------------------------
//  Endpoints
// ---------------------------------------------------------------------------
static void handleShowPin() {
  if (g_mode == PA_OFF || isAPMode()) { server.send(400, "text/plain", "Security is off"); return; }
  uint32_t left = 0;
  if (lockedOut(&left)) {
    server.send(429, "text/plain", String("Too many attempts. Try again in ") + left + " s.");
    return;
  }
  // Re-asking within a few seconds re-shows the same PIN instead of rolling a
  // new one, so a double click does not invalidate what is on screen.
  char nextPin[7];
  const bool roll = !screenPinLive() || millis() - g_screenPinBornMs >= SHOWPIN_MIN_GAP_MS;
  if (roll) snprintf(nextPin, sizeof(nextPin), "%06u", (unsigned)(esp_random() % 1000000UL));
  portENTER_CRITICAL(&screenLock);
  if (roll) {
    memcpy(g_screenPin, nextPin, sizeof(nextPin));
    g_screenPinBornMs = millis();
  }
  g_screenShow = true;
  portEXIT_CRITICAL(&screenLock);
  server.send(200, "text/plain", "OK");
}

static uint16_t rememberArg() {
  long d = server.hasArg("remember") ? server.arg("remember").toInt() : 0;
  return (d == 7 || d == 30) ? (uint16_t)d : 0;
}

static void handleLogin() {
  if (g_mode == PA_OFF || isAPMode()) { server.send(200, "text/plain", "OK"); return; }
  uint32_t left = 0;
  if (lockedOut(&left)) {
    server.send(429, "text/plain", String("Too many attempts. Try again in ") + left + " s.");
    return;
  }
  String pin = server.arg("pin");
  pin.trim();
  bool viaScreen = screenPinMatches(pin.c_str());
  bool ok = viaScreen || (g_mode == PA_OWN_PIN && ownPinMatches(pin.c_str()));
  if (!ok) {
    noteFailure();
    server.send(401, "text/plain", lockedOut(&left)
                ? String("Wrong PIN. Locked for ") + left + " s."
                : String("Wrong PIN."));
    return;
  }
  g_fails = 0;
  uint16_t days = rememberArg();
  const char* session = newSession(days);
  if (!session) { server.send(503, "text/plain", "Could not save session. Retry sign-in."); return; }
  if (viaScreen) retireScreenPin();
  sendSessionCookie(session, days);
  server.send(200, "text/plain", "OK");
}

static void handleLogout() {
  if (Session* s = sessionFromCookie()) {
    const Session previous = *s;
    memset(s, 0, sizeof(*s));
    if (previous.persist && !savePortalState()) {
      *s = previous;
      server.send(503, "text/plain", "Could not remove remembered session.");
      return;
    }
  }
  server.sendHeader("Set-Cookie", "bhs=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
  server.send(200, "text/plain", "OK");
}

static void handleGetConfig() {
  if (!portalAuthGuard()) return;
  String j = "{\"mode\":";
  j += g_mode;
  j += ",\"hasPin\":";
  j += g_hasPin ? "true" : "false";
  j += ",\"signedIn\":";
  j += sessionFromCookie() ? "true" : "false";
  j += "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

static void handleSetConfig() {
  if (!portalAuthGuard()) return;
  const String mode = server.arg("mode");
  if (!validPinFormat(mode, 1, 1)) { server.send(400, "text/plain", "Bad mode"); return; }
  long m = mode.toInt();
  if (m < PA_OFF || m > PA_SCREEN_PIN) { server.send(400, "text/plain", "Bad mode"); return; }
  String pin = server.arg("pin");
  pin.trim();
  uint8_t oldSalt[sizeof(g_salt)], oldHash[sizeof(g_hash)];
  memcpy(oldSalt, g_salt, sizeof(g_salt));
  memcpy(oldHash, g_hash, sizeof(g_hash));
  const bool oldHasPin = g_hasPin;
  bool pinChanged = false;
  if (pin.length()) {
    if (!validPinFormat(pin, 4, 8)) { server.send(400, "text/plain", "PIN must be 4-8 digits."); return; }
    uint8_t salt[sizeof(g_salt)], hash[sizeof(g_hash)];
    esp_fill_random(salt, sizeof(salt));
    if (!hashPin(pin.c_str(), salt, hash)) {
      server.send(503, "text/plain", "Could not update PIN.");
      return;
    }
    memcpy(g_salt, salt, sizeof(salt));
    memcpy(g_hash, hash, sizeof(hash));
    g_hasPin = true;
    pinChanged = true;
  }
  if (m == PA_OWN_PIN && !g_hasPin) { server.send(400, "text/plain", "Set a PIN first."); return; }
  const uint8_t prev = g_mode;
  g_mode = (uint8_t)m;
  Session oldSessions[MAX_SESSIONS];
  memcpy(oldSessions, g_sess, sizeof(g_sess));
  const char* session = nullptr;
  if (g_mode != prev || pinChanged) {
    clearSessions();
    if (g_mode != PA_OFF) session = newSession(30, false);
  }
  if (!savePortalState()) {
    g_mode = prev;
    g_hasPin = oldHasPin;
    memcpy(g_hash, oldHash, sizeof(g_hash));
    memcpy(g_salt, oldSalt, sizeof(g_salt));
    memcpy(g_sess, oldSessions, sizeof(g_sess));
    server.send(503, "text/plain", "Could not save portal settings.");
    return;
  }
  retireScreenPin();
  g_fails = 0;
  if (session) sendSessionCookie(session, 30);
  server.send(200, "text/plain", "OK");
}

void portalAuthRegisterRoutes() {
  server.on("/auth/login",   HTTP_POST, handleLogin);
  server.on("/auth/showpin", HTTP_POST, handleShowPin);
  server.on("/auth/logout",  HTTP_POST, handleLogout);
  server.on("/auth/config",  HTTP_GET,  handleGetConfig);
  server.on("/auth/config",  HTTP_POST, handleSetConfig);
}

// ---------------------------------------------------------------------------
//  Sign-in page (served at / instead of the portal)
// ---------------------------------------------------------------------------
static const char LOGIN_HTML_1[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en" data-theme="dark"><head><meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>BambuHelper - Sign in</title>
<link rel="stylesheet" href="/app.css?v=)rawliteral";

static const char LOGIN_HTML_2[] PROGMEM = R"rawliteral(">
<script>(function(){try{var t=localStorage.getItem('bh-theme');if(t!=='light'&&t!=='dark'){t=(window.matchMedia&&window.matchMedia('(prefers-color-scheme: light)').matches)?'light':'dark';}document.documentElement.setAttribute('data-theme',t);}catch(e){}})();</script>
</head><body>
<div style="max-width:380px;margin:12vh auto 0;padding:0 16px">
  <div class="card">
    <div class="card-head"><div><h3>BambuHelper</h3><p id="lead"></p></div></div>
    <div class="field"><label for="pin">PIN</label>
      <input type="password" id="pin" inputmode="numeric" autocomplete="off" maxlength="8" autofocus></div>
    <div class="field"><label for="rem">Remember this browser</label>
      <select id="rem"><option value="0">Until the browser closes</option><option value="7">7 days</option><option value="30" selected>30 days</option></select></div>
    <div class="action-bar" style="gap:var(--sp-2);flex-wrap:wrap">
      <button type="button" class="btn btn-primary" onclick="signIn()">Sign in</button>
      <button type="button" class="btn btn-ghost" id="showBtn" onclick="showPin()">Show PIN on device</button>
    </div>
    <div id="msg" role="status" aria-live="polite" class="small" style="margin-top:var(--sp-2)"></div>
  </div>
</div>
<script>
var MODE=)rawliteral";

static const char LOGIN_HTML_3[] PROGMEM = R"rawliteral(;
function el(i){return document.getElementById(i);}
function msg(t,bad){var m=el('msg');m.textContent=t;m.style.color=bad?'var(--danger)':'';}
function post(u,b){return fetch(u,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:b}).then(function(r){return r.text().then(function(t){return{ok:r.ok,t:t};});});}
function showPin(){post('/auth/showpin','').then(function(r){if(r.ok){msg('A PIN is now on the device screen for 2 minutes.');el('pin').focus();}else msg(r.t,true);}).catch(function(){msg('Device not reachable.',true);});}
function signIn(){var p=el('pin').value.trim();if(!p){msg('Enter the PIN.',true);return;}
  post('/auth/login','pin='+encodeURIComponent(p)+'&remember='+el('rem').value).then(function(r){if(r.ok)location.reload();else{msg(r.t,true);el('pin').select();}}).catch(function(){msg('Device not reachable.',true);});}
el('pin').addEventListener('keydown',function(e){if(e.key==='Enter')signIn();});
el('lead').textContent=MODE==1?'Enter your portal PIN. Forgot it? Show a one-time PIN on the device.':'Press "Show PIN on device", then type the PIN from the screen.';
</script></body></html>)rawliteral";

void portalAuthSendLoginPage() {
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  server.sendContent_P(LOGIN_HTML_1);
  server.sendContent(webAssetCssVersion());
  server.sendContent_P(LOGIN_HTML_2);
  server.sendContent(String(g_mode));
  server.sendContent_P(LOGIN_HTML_3);
  server.sendContent("");   // terminate the chunked response
}
