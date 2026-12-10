// Native P4 rendering of the owner's approved BambuDroid composition.
// Assets and spool provenance: assets/p4/NOTICE.md.
#include "display_p4.h"
#if defined(BOARD_IS_WS_P4_7B)
#include "fonts.h"
#include "p4_dashboard_text.h"
#include "timezones.h"
#include "hms_lookup.h"
#include "settings.h"    // dispSettings.hmsSeverityAll — the alert-visibility bar
#include "p4_ui_state.h" // p4PrinterConfigured — the device page lists bound slots
#include "p4_printer_artwork.h"
#include "p4_camera_service.h"
#include "fw_update.h"   // fwUpdateInfo — gear dot + version line
#include "config.h"      // FW_VERSION
#include <lgfx/utility/lgfx_qrcode.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

namespace {
using namespace p4ui;
namespace msg = p4text;
const char* tr(const msg::Message& message) {
  return message.in(dispSettings.dashboardLanguage);
}
const char* dashboardStage(const BambuState& state) {
  return dispSettings.dashboardLanguage == P4Language::SimplifiedChinese
    ? runningStageLabel<true>(state) : runningStageLabel(state);
}
const char* dashboardJobName(const PrinterSlot& printer, char (&cloudName)[128]) {
#if defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
  if (p4CameraJobName(printer, cloudName, sizeof(cloudName))) return cloudName;
#endif
  const char* name = dispSettings.dashboardLanguage == P4Language::SimplifiedChinese
    ? jobDisplayName<true>(printer.state) : jobDisplayName(printer.state);
  return name[0] ? name : tr(msg::WaitingForJob);
}
const char* progressLabel() { return gaugeLabelOr(gaugeLabels.progress, tr(msg::Progress)); }
const char* dashboardNozzle(char side = 0) {
  static char name[GAUGE_LABEL_LEN + 4];
  const auto& fallback = side == 'R' ? msg::RightNozzle : side == 'L' ? msg::LeftNozzle : msg::Nozzle;
  return nozzleGaugeLabel(gaugeLabels, side, tr(fallback), name);
}
constexpr uint16_t rgb(unsigned c) { return ((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 0x1f); }
constexpr uint16_t BG = rgb(0x111416), FG = rgb(0xf3f7f5), MUTED = rgb(0xbec7ce);
constexpr uint16_t GREEN = rgb(0x65d9a8), LINE = rgb(0x3c464e), SURFACE = rgb(0x1e2327);
constexpr uint16_t PAPER = PANEL_BACKGROUND, INK = rgb(0x171b1e), DIM = rgb(0x46515a);
constexpr uint16_t ORANGE = rgb(0xffc17e), RED = rgb(0xf08080);
// Product card palette. The card is a dark grey block now, so its body copy is
// white and only the state-bearing values carry colour - same mapping the
// browser mockup settled on (#333a40 card, #a9b4bc labels).
constexpr uint16_t PANEL_INK = rgb(0xffffff), PANEL_LBL = rgb(0xa9b4bc),
                   PANEL_OK = rgb(0x4bc48a), PANEL_WARN = rgb(0xffc17e),
                   PANEL_BAD = rgb(0xf08080), PANEL_MUTE = rgb(0x7d878e),
                   PANEL_DOT_ON = rgb(0xc3ccd2), PANEL_DOT_OFF = rgb(0x5c666e);
struct Model { const char* prefix; const char* name; const uint8_t* png; size_t bytes; bool chamber; bool fans; };
#define MODEL(prefix, name, asset, chamber, fans) {prefix, name, p4_art_##asset, sizeof(p4_art_##asset), chamber, fans}
const Model models[] = {
  MODEL("00M", "X1 Carbon", x1c, true, true), MODEL("00W", "X1", x1, true, true),
  MODEL("03W", "X1E", x1e, true, true), MODEL("01S", "P1P", p1p, false, true),
  MODEL("01P", "P1S", p1s, false, true), MODEL("22E", "P2S", p2s, true, true),
  MODEL("20P", "X2D", x2d, true, true), MODEL("030", "A1 mini", a1mini, false, false),
  MODEL("039", "A1", a1, false, false), MODEL("26A", "A2L", a2l, false, false),
  MODEL("094", "H2D", h2d, true, true), MODEL("239", "H2D Pro", h2dpro, true, true),
  MODEL("31B", "H2C", h2c, true, true), MODEL("093", "H2S", h2s, true, true),
  MODEL("32X", "H3C", h3c, true, true), {"331", "P3C", nullptr, 0, true, true}
};
const Model unknown = {"", "Bambu Lab", nullptr, 0, false, false};
const Model& modelFor(const PrinterConfig& config) {
  for (const auto& m : models) if (strncmp(config.serial, m.prefix, 3) == 0) return m;
  return unknown;
}

// Detail-tab order. The browser mockup keeps the live view as the fifth tab and
// hides it entirely on printers without a camera (A1 mini / A1 / A2L).
constexpr int8_t kTabPages[5] = {0, 1, 2, 3, 5};
constexpr bool kMonitorBuild =
#if defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
    true;
#else
    false;
#endif
bool monitorTabFor(const PrinterConfig& config) {
  if (!kMonitorBuild || !config.serial[0]) return false;
  if (!strncmp(config.serial, "030", 3) || !strncmp(config.serial, "039", 3) ||
      !strncmp(config.serial, "26A", 3)) return false;
  return modelFor(config).png != nullptr;  // unknown serial: no art, no camera
}
int tabCountFor(const PrinterConfig& config) { return monitorTabFor(config) ? 5 : 4; }

// Select parsed fonts directly; never invalidate display_ui's target-agnostic
// setFont cache. The caller resets that cache before returning to legacy views.
class Canvas {
public:
  lgfx::LovyanGFX& g;
  explicit Canvas(lgfx::LovyanGFX& target) : g(target) {}
  int text(const char* value, int x, int y, int width, uint16_t color = FG,
           FontID face = FONT_SMALL_2X, float scale = 1, uint16_t background = BG,
           bool middle = false, bool centered = false) {
    return draw(value, x, y, width, color, face, scale, background, true, middle, centered);
  }
  // Same layout pass without the opaque background block. LovyanGFX fills the
  // whole line box when a background colour is given, and a VLW CJK line box is
  // taller than its glyphs - in the 43px nozzle grid that fill would erase the
  // line above. Cells that stack three ranks therefore draw see-through.
  int textPlain(const char* value, int x, int y, int width, uint16_t color = FG,
                FontID face = FONT_SMALL_2X, float scale = 1,
                bool middle = false, bool centered = false) {
    return draw(value, x, y, width, color, face, scale, BG, false, middle, centered);
  }
  int textRight(const char* value, int x, int y, int width, uint16_t color,
                FontID face, float scale = 1, uint16_t background = BG) {
    // The title status has a fixed, bounded width, so measure it in one pass.
    g.setTextSize(scale);
    const lgfx::IFont* f = cachedFont(face);
    g.setFont(f ? f : &lgfx::fonts::Font2);
    g.setTextDatum(lgfx::textdatum_t::middle_right);
    g.setTextColor(color, background);
    g.drawString(value, x + width, y);
    const int result = g.textWidth(value);
    g.setTextSize(1);
    return result;
  }
  int textRightPlain(const char* value, int x, int y, int width, uint16_t color,
                     FontID face, float scale = 1) {
    g.setTextSize(scale);
    const lgfx::IFont* f = cachedFont(face);
    g.setFont(f ? f : &lgfx::fonts::Font2);
    g.setTextDatum(lgfx::textdatum_t::middle_right);
    g.setTextColor(color);
    g.drawString(value, x + width, y);
    const int result = g.textWidth(value);
    g.setTextSize(1);
    return result;
  }
  void pill(const char* value, int x, int y, int w, uint16_t color = GREEN) {
    g.fillRoundRect(x, y, w, 38, 10, SURFACE);
    text(value, x + 12, y + 7, w - 24, color, FONT_SMALL_2X, .88f, SURFACE);
  }
private:
  int draw(const char* value, int x, int y, int width, uint16_t color, FontID face,
           float scale, uint16_t background, bool fill, bool middle, bool centered) {
    if (width <= 0) return 0;
    const bool cjk = needsCjkFont(value);
    const bool fixedFace = face == FONT_CJK || face == FONT_P4_CN_SMALL || face == FONT_P4_DURATION;
    const bool smallCjk = cjk && !fixedFace && scale < .91f;
    g.setTextSize(smallCjk ? 1 : scale);
    const lgfx::IFont* f = cachedFont(cjk && !fixedFace ? (smallCjk ? FONT_P4_CN_SMALL : FONT_CJK) : face);
    g.setFont(f ? f : &lgfx::fonts::Font2);
    g.setTextDatum(centered ? lgfx::textdatum_t::middle_center :
      middle ? lgfx::textdatum_t::middle_left : lgfx::textdatum_t::top_left);
    if (fill) g.setTextColor(color, background); else g.setTextColor(color);
    char fitted[256]; snprintf(fitted, sizeof(fitted), "%s", value);
    // Trim on UTF-8 boundaries; long filenames must never bleed into actions.
    bool clipped = false;
    while (fitted[0] && g.textWidth(fitted) > width - (clipped ? g.textWidth("...") : 0)) {
      size_t n = strlen(fitted) - 1;
      while (n && (static_cast<unsigned char>(fitted[n]) & 0xc0) == 0x80) --n;
      fitted[n] = 0; clipped = true;
    }
    if (clipped) strlcat(fitted, "...", sizeof(fitted));
    g.drawString(fitted, x, y);
    const int result = g.textWidth(fitted);
    g.setTextSize(1);
    return result;
  }
};
const char* stateName(const BambuState& s, bool networkOnline) {
  if (!networkOnline) return tr(msg::ReconnectNetwork);
  if (!s.connected) return tr(msg::ReconnectPrinter);
  if (s.awaitingPrintStatus) return tr(msg::WaitingForData);
  return msg::printState(s, dispSettings.dashboardLanguage, tr(msg::WaitingForData));
}
uint16_t accent(const BambuState& s) {
  if (!s.connected || s.awaitingPrintStatus) return MUTED;
  return s.gcodeStateId == GCODE_FAILED ? RED : s.gcodeStateId == GCODE_PAUSE ? ORANGE : GREEN;
}
} // namespace

uint16_t accentP4(const BambuState& s) { return accent(s); }
uint16_t p4ui::p4ProgressPixel(int x, int width, uint32_t phase, uint16_t accent) {
  const uint32_t denom = width > 1 ? width - 1 : 1;
  const uint8_t gradient = 45 + (width > 0 ? x * 75 / denom : 0);
  auto channel = [&](uint16_t mask, uint8_t shift, int bright) {
    const int base = (accent & mask) >> shift;
    return static_cast<uint16_t>((base + (bright - base) * gradient / 255) << shift);
  };
  uint16_t color = channel(0xf800, 11, 23) | channel(0x07e0, 5, 58) | channel(0x001f, 0, 25);
  if (width < 20) return color;
  const int center = static_cast<int>(phase % (width + 160)) - 80;
  const int distance = std::abs(x - center);
  constexpr int half = 56;
  if (distance >= half) return color;
  const int light = (half - distance) * 235 / half;
  auto shine = [&](uint16_t mask, uint8_t shift, int bright) {
    const int base = (color & mask) >> shift;
    return static_cast<uint16_t>((base + (bright - base) * light / 255) << shift);
  };
  return shine(0xf800, 11, 31) | shine(0x07e0, 5, 63) | shine(0x001f, 0, 31);
}
void drawP4Progress(lgfx::LovyanGFX& g, int x, int y, int width,
                    uint8_t percent, uint32_t phase, uint16_t accent) {
  g.startWrite();
  g.setClipRect(x, y, width, p4ui::PROGRESS_H);
  g.fillRoundRect(x, y, width, p4ui::PROGRESS_H, 4, LINE);
  const int filled = width * std::min<unsigned>(100, percent) / 100;
  if (filled) {
    g.fillRoundRect(x, y, filled, p4ui::PROGRESS_H, 4, accent);
    const int from = std::min(4, filled), to = std::max(from, filled - 4);
    for (int px = from; px < to; ++px)
      g.drawFastVLine(x + px, y, p4ui::PROGRESS_H, p4ui::p4ProgressPixel(px, filled, phase, accent));
  }
  g.clearClipRect();
  g.endWrite();
}

namespace {
bool known(const BambuState& s, uint32_t flag) { return (s.p4Known & flag) != 0; }
void duration(char* out, size_t n, uint16_t minutes) {
  if (minutes >= 60) snprintf(out, n, tr(msg::HoursMinutes), minutes / 60, minutes % 60);
  else snprintf(out, n, tr(msg::Minutes), minutes);
}
void dashboardTime(char* out, size_t size, time_t stamp, bool seconds = false) {
  struct tm local{};
  if (!stamp || !localtime_r(&stamp, &local)) {
    snprintf(out, size, "--:--");
    return;
  }
  formatLocalClock(out, size, local, netSettings.use24h, seconds);
}
const char* speedName(uint8_t speed) {
  switch (speed) {
    case 1: return tr(msg::Silent); case 2: return tr(msg::Standard);
    case 3: return tr(msg::Sport); case 4: return tr(msg::Ludicrous);
    default: return "—";
  }
}
const char* wifiQuality(int rssi) {
  if (rssi >= 0) return "—";
  return rssi >= -50 ? tr(msg::WifiExcellent) : rssi >= -65 ? tr(msg::WifiGood) : rssi >= -75 ? tr(msg::WifiFair) : tr(msg::WifiWeak);
}

void header(Canvas& cv, const PrinterSlot& p, const P4DashboardView& v, time_t now, const char* deviceIp) {
  char name[100];
  snprintf(name, sizeof(name), "%s · %s", p.config.name[0] ? p.config.name : tr(msg::Printer), modelFor(p.config).name);
  constexpr int headerAxis = 38;
  int end = LEFT + cv.text(name, LEFT, headerAxis, 320, FG, FONT_CJK, 1, BG, true);
  const int clockX = netSettings.use24h ? 754 : 708;
  if (deviceIp && deviceIp[0]) cv.text(deviceIp, end + 28, headerAxis, clockX - end - 40, MUTED, FONT_CJK, 1, BG, true);
  char clock[16] = "--:--";
  if (now > 1700000000) dashboardTime(clock, sizeof(clock), now);
  cv.text(clock, clockX, 22, CLOCK_STANDBY_X - 22 - clockX, FG, FONT_BODY_2X, .85f);
  // Manual clock standby. The 28px hit target matches the other top icons.
  cv.g.drawCircle(CLOCK_STANDBY_X, 38, 12, FG);
  cv.g.drawLine(CLOCK_STANDBY_X, 38, CLOCK_STANDBY_X, 29, FG);
  cv.g.drawLine(CLOCK_STANDBY_X, 38, CLOCK_STANDBY_X + 8, 42, FG);
  cv.g.fillCircle(CLOCK_STANDBY_X, 38, 2, FG);
  // Draw icons with primitives so they remain crisp at the native resolution.
  if (v.page >= 0) {
    cv.g.drawLine(928, 27, 914, 38, FG); cv.g.drawLine(914, 38, 928, 49, FG);
    cv.g.drawLine(914, 38, 941, 38, FG);
  } else {
    cv.g.drawCircle(INFO_X,38,12,FG);
    cv.g.fillCircle(INFO_X,31,1,FG);
    cv.g.fillRect(INFO_X-1,36,3,10,FG);
#if HAS_HMS_UI
    // Alert badge: a dot on the info icon, never text on the print page.
    // Same bar the Bambu app clears (errorBadgeFor): connection-time
    // baselines, self-resolved events and severity-3 advisories never light
    // it — only what a phone would actually notify about.
    if (const ErrorBadge badge = errorBadgeFor(p.state); badge.active) {
      cv.g.fillCircle(INFO_X+10,27,6,BG);        // ring gap against the icon stroke
      cv.g.fillCircle(INFO_X+10,27,5,badge.severity <= 1 ? RED : ORANGE);
    }
#endif
  }
  // A continuous toothed outline shares the info button's 24px envelope and
  // one-pixel stroke. No filled disk or independent outer circle.
  const auto gearPoint = [](float angle, float radius, int& x, int& y) {
    x = SETTINGS_X + lroundf(cosf(angle) * radius);
    y = 38 + lroundf(sinf(angle) * radius);
  };
  int firstX=0,firstY=0,previousX=0,previousY=0;
  for (int i = 0; i < 8; ++i) {
    constexpr float step = 3.14159265f / 4;
    for (int corner = 0; corner < 4; ++corner) {
      const float a = i * step + (corner < 2 ? -.20f : .20f) * step;
      const float radius = corner == 0 || corner == 3 ? 9 : 12;
      int x=0,y=0; gearPoint(a,radius,x,y);
      if (!i && !corner) { firstX=x; firstY=y; }
      else cv.g.drawLine(previousX,previousY,x,y,FG);
      previousX=x; previousY=y;
    }
  }
  cv.g.drawLine(previousX,previousY,firstX,firstY,FG);
  cv.g.drawCircle(SETTINGS_X,38,4,FG);
  // A release the device has already confirmed gets a dot on the gear, the same
  // way an alert gets one on the info icon. The settings page spells it out;
  // this only says "there is something to look at".
  if (fwUpdateInfo().available) {
    cv.g.fillCircle(SETTINGS_X + 11, 27, 6, BG);
    cv.g.fillCircle(SETTINGS_X + 11, 27, 5, ORANGE);
  }
}

void printerPanel(Canvas& cv, const PrinterSlot& p, const P4DashboardView& view, time_t now) {
  const auto& s = p.state;
  const auto& model = modelFor(p.config);
  cv.g.fillRoundRect(LEFT, TOP, PANEL_W, PANEL_H, 20, PAPER);
  // Decode only when the printer model changes; the thumbnail is static.
  static lgfx::LGFX_Sprite art;
  static const Model* artModel = nullptr;
  if (artModel != &model || !art.getBuffer()) {
    if (!art.getBuffer()) { art.setPsram(true); art.setColorDepth(16); art.createSprite(IMAGE_W, IMAGE_CONTENT_H); }
    if (art.getBuffer()) {
      art.fillSprite(PAPER);
      if (model.png) art.drawPng(model.png, model.bytes, 0, 0, IMAGE_W, IMAGE_CONTENT_H, 0, 0, 0, 0, lgfx::datum_t::middle_center);
      else {
        art.drawRoundRect(82,8,96,130,7,PANEL_LBL);
        art.drawRect(92,30,76,96,PANEL_LBL);
      }
      artModel = &model;
    }
  }
  bool showPrinter=true;
#if defined(P4_CLOUD_CAMERA_EXPERIMENTAL)
  if(view.showCamera){
    showPrinter=false;
    if(!drawP4Camera(cv.g,p,IMAGE_X,IMAGE_Y)) {
      cv.text(p4CameraBusy()?tr(msg::FetchingImage):tr(msg::NoImage),LEFT+PANEL_W/2,
              IMAGE_Y+IMAGE_CONTENT_H/2,IMAGE_W,PANEL_LBL,FONT_P4_CN_SMALL,1,PAPER,true,true);
    }
    P4CameraTiming timing;
    p4CameraTiming(p,timing);
    char captured[24], stamp[24];
    if (timing.capturedAt) dashboardTime(captured, sizeof(captured), timing.capturedAt, true);
    else strlcpy(captured, tr(msg::NoCapture), sizeof(captured));
    const char* next=nullptr;
    if(timing.busy) next=tr(msg::Updating);
    else if(!timing.automatic) next=tr(msg::Off);
    else if(!strcmp(timing.blockedBy,"network")) next=tr(msg::WaitNetwork);
    else if(!strcmp(timing.blockedBy,"mqtt")) next=tr(msg::WaitPrinter);
    else if(timing.blockedBy[0]) next=tr(msg::WaitReady);
    else if(!timing.nextUpdateAt || timing.nextUpdateAt<=now) next=tr(msg::Soon);
    if (!next) { dashboardTime(stamp, sizeof(stamp), timing.nextUpdateAt, true); next = stamp; }
    char lastLine[48], nextLine[48], line[100];
    snprintf(lastLine, sizeof(lastLine), tr(msg::CapturedAt), captured);
    snprintf(nextLine, sizeof(nextLine), tr(msg::NextCapture), next);
    snprintf(line, sizeof(line), "%s  %s", lastLine, nextLine);
    cv.g.setFont(cachedFont(FONT_P4_CN_SMALL));
    const int center = IMAGE_X + IMAGE_W/2;
    if (cv.g.textWidth(line) <= IMAGE_W) {
      cv.text(line,center,IMAGE_META_Y,IMAGE_W,PANEL_LBL,FONT_P4_CN_SMALL,1,PAPER,true,true);
    } else {
      cv.text(lastLine,center,IMAGE_META_Y,IMAGE_W,PANEL_LBL,FONT_P4_CN_SMALL,1,PAPER,true,true);
      cv.text(nextLine,center,IMAGE_META_Y+23,IMAGE_W,PANEL_LBL,FONT_P4_CN_SMALL,1,PAPER,true,true);
    }
  }
#endif
  if(showPrinter&&art.getBuffer())art.pushSprite(&cv.g,IMAGE_X,IMAGE_Y);
  // Contain both sources in a fixed viewport. Neither switching nor the
  // source aspect ratio can move the dots or any of the information rows.
  constexpr int dotsY=IMAGE_DOTS_Y;
  cv.g.fillCircle(LEFT+PANEL_W/2-8,dotsY,4,view.showCamera?PANEL_DOT_ON:PANEL_DOT_OFF);
  cv.g.fillCircle(LEFT+PANEL_W/2+8,dotsY,4,view.showCamera?PANEL_DOT_OFF:PANEL_DOT_ON);
  // All product metrics use one 20px face and shared row axes. In particular,
  // Latin values never silently select a larger Inter face than Chinese ones.
  constexpr int networkY=PANEL_NETWORK_Y,speedY=networkY+PANEL_ROW_STEP,
                nozzleY=speedY+PANEL_ROW_STEP,fanY=nozzleY+PANEL_ROW_STEP,fanLabelY=fanY+32;
  auto productText = [&](const char* value,int x,int y,int width,uint16_t color) {
    cv.text(value,x,y,width,color,FONT_P4_CN_SMALL,1,PAPER,true);
  };
  // Dark card: labels are grey, values white, and only things that report a
  // state (signal, fan speed) take colour. An unconnected printer greys out
  // instead of inventing a value.
  const bool live = s.connected;
  uint16_t signalColor = PANEL_MUTE;
  if (live && s.wifiSignal < 0)
    signalColor = s.wifiSignal >= -65 ? PANEL_OK : s.wifiSignal >= -75 ? PANEL_WARN : PANEL_BAD;
  productText(tr(msg::Network),42,networkY,68,PANEL_LBL);
  productText(wifiQuality(s.wifiSignal),110,networkY,IMAGE_X+IMAGE_W-110,signalColor);
  productText(tr(msg::Speed),42,speedY,68,PANEL_LBL);
  productText(speedName(s.speedLevel),110,speedY,IMAGE_X+IMAGE_W-110,live?PANEL_INK:PANEL_MUTE);
  productText(dashboardNozzle(),42,nozzleY,68,PANEL_LBL);
  char nozzle[24] = "—";
  const unsigned nozzleId = s.activeNozzle > 1 ? 0 : s.activeNozzle;
  const float diameter = s.nozzleDiameterN[nozzleId] > 0 ? s.nozzleDiameterN[nozzleId] : s.nozzleDiameter;
  if (diameter > 0) snprintf(nozzle, sizeof(nozzle), "%.1f mm", diameter);
  const char* rawType = s.nozzleTypeN[nozzleId][0] ? s.nozzleTypeN[nozzleId] : s.nozzleType;
  const char* type = strcmp(rawType, "hardened_steel") == 0 ? tr(msg::HardenedSteel) : strcmp(rawType, "stainless_steel") == 0 ? tr(msg::StainlessSteel) : rawType;
  if (strlen(rawType) >= 4 && rawType == type) {
    if (rawType[2]=='0' && rawType[3]=='0') type=tr(msg::StainlessSteel);
    else if (rawType[2]=='0' && rawType[3]=='1') type=tr(msg::HardenedSteel);
    else if (rawType[2]=='0' && rawType[3]=='5') type=tr(msg::TungstenCarbide);
  }
  char nozzleLine[96];
  snprintf(nozzleLine, sizeof(nozzleLine), "%s  %s", nozzle, type[0] ? type : tr(msg::NoNozzleType));
  productText(nozzleLine,110,nozzleY,IMAGE_X+IMAGE_W-110,live?PANEL_INK:PANEL_MUTE);
  productText(tr(msg::Fans),42,fanY,68,PANEL_LBL);
  const uint8_t values[] = {s.coolingFanPct,s.auxFanPct,s.chamberFanPct};
  const uint32_t flags[] = {P4_PART_FAN,P4_AUX_FAN,P4_CHAMBER_FAN};
  const char* labels[] = {gaugeLabelOr(gaugeLabels.partFan, tr(msg::PartFan)),
                          gaugeLabelOr(gaugeLabels.auxFan, tr(msg::AuxFan)),
                          gaugeLabelOr(gaugeLabels.chamberFan, tr(msg::Chamber))};
  for (int i=0;i<(model.fans?3:1);++i) {
    char b[16];
    const bool have = known(s,flags[i]);
    if (have) snprintf(b,sizeof(b),"%u%%",values[i]); else snprintf(b,sizeof(b),"—");
    productText(b,110+i*65,fanY,65,!have?PANEL_MUTE:values[i]>0?PANEL_OK:PANEL_INK);
    const int labelX = 110 + i*65;
    const int labelWidth = i == 2 || !model.fans ? IMAGE_X + IMAGE_W - labelX : 65;
    cv.text(labels[i],labelX,fanLabelY,labelWidth,PANEL_LBL,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,PAPER,true);
  }
}

void temperature(Canvas& cv, const char* name, float value, float target, bool hasValue,
                 bool hasTarget, int x, int width, bool active) {
  cv.text(name,x,284,width,active?GREEN:MUTED,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,BG,true);
  char b[48]; if (hasValue) snprintf(b, sizeof(b), "%.0f°", value); else snprintf(b, sizeof(b), "—");
  cv.text(b,x-1,332,width,FG,FONT_P4_VALUE,.85f,BG,true);
  if (!hasTarget) strlcpy(b, tr(msg::LiveTemp), sizeof(b));
  else if (target <= 0) strlcpy(b, tr(msg::Unheated), sizeof(b));
  else snprintf(b, sizeof(b), tr(msg::TargetTemp), target);
  cv.text(b,x,370,width,MUTED,FONT_P4_CN_SMALL,1,BG);
}

// Same three lines as temperature(), one rank smaller: a nine-nozzle machine
// gives the right half of the row away to the 3x3 grid, so each reading has to
// fit roughly half the width it used to have.
void temperatureCompact(Canvas& cv, const char* name, float value, float target,
                        bool hasValue, bool hasTarget, int x, int width, bool active) {
  cv.text(name,x,284,width,active?GREEN:MUTED,FONT_P4_CN_SMALL,.85f,BG,true);
  char b[48]; if (hasValue) snprintf(b, sizeof(b), "%.0f°", value); else snprintf(b, sizeof(b), "—");
  cv.text(b,x-1,332,width,FG,FONT_P4_VALUE,.62f,BG,true);
  if (!hasTarget) strlcpy(b, tr(msg::LiveTemp), sizeof(b));
  else if (target <= 0) strlcpy(b, tr(msg::Unheated), sizeof(b));
  else snprintf(b, sizeof(b), tr(msg::TargetTemp), target);
  cv.text(b,x,370,width,MUTED,FONT_P4_CN_SMALL,1,BG);
}

// Multi-nozzle tool changer (H3C): one cell per nozzle position - colour bar,
// nozzle number, its own temperature + feed state, then the tip spec. Reads
// only what bambu_mqtt.cpp stored from print.device.nozzle.info[].
// 43px cells: the band between the progress bar (246) and the AMS title (404)
// is 150px, and three rows of 45px leave a gap on both sides.
void nozzleGrid(Canvas& cv, const BambuState& s) {
  const bool printing = s.gcodeStateId == GCODE_RUNNING || s.gcodeStateId == GCODE_PAUSE;
  const bool haveTarget = printing && s.nozzleTarget > 0;
  for (uint8_t i = 0; i < P4_NOZZLE_SLOTS; ++i) {
    const int x = 672 + (i % 3) * 104, y = 262 + (i / 3) * 45;
    const P4NozzleSlot& n = s.nozzles[i];
    const bool fed = (s.p4Known & P4_NOZZLE_GRID) && i < s.nozzleCount;
    // Colour bar mirrors the filament sitting in that nozzle; an empty nozzle
    // keeps the neutral rule colour instead of reading as black filament.
    cv.g.fillRect(x, y + 2, 3, 41, n.loaded && n.colorRgb565 ? n.colorRgb565 : LINE);
    char b[32];
    snprintf(b, sizeof(b), "N%u", (unsigned)(i + 1));
    cv.textPlain(b, x + 9, y - 1, 40, MUTED, FONT_P4_CN_SMALL, .62f);
    // Temperature: green once the nozzle is actually hot, not merely loaded.
    const bool warm = fed && n.temp >= 150.0f;
    if (fed) snprintf(b, sizeof(b), "%.0f°", n.temp); else strlcpy(b, "—", sizeof(b));
    cv.textPlain(b, x + 9, y + 21, 58, warm ? GREEN : n.loaded ? FG : MUTED,
                 FONT_P4_CN_SMALL, .9f, true);
    const bool atTemp = warm && haveTarget && n.temp >= s.nozzleTarget - 8.0f;
    const char* state = !fed ? "—"
                      : !n.loaded ? tr(msg::NozEmpty)
                      : atTemp ? tr(msg::NozAtTemp)
                      : printing ? tr(msg::NozHeating) : tr(msg::NozLoaded);
    // Right-aligned inside 78px so a 14px gutter separates each cell from the
    // next one's colour bar (the pitch stays 104).
    cv.textRightPlain(state, x + 8, y + 21, 78, MUTED, FONT_P4_CN_SMALL, .68f);
    // Tip spec, printed the way the app writes it: "0.4|STd" / "0.4|TPU 285".
    // Anchored at +30, not +34: at +34 the line box (top-anchored, unlike the
    // middle-anchored temperature) put its ink at +38..+47, i.e. 2px past the
    // cell's 45px height, so it read as glued to the next cell's "N" label
    // while leaving an 8px hole under the temperature.
    if (n.diaX100) snprintf(b, sizeof(b), "%u.%u|%s", n.diaX100 / 100,
                            (n.diaX100 / 10) % 10, tr(n.type ? msg::NozHighTemp : msg::NozStd));
    else snprintf(b, sizeof(b), "—|%s", tr(n.type ? msg::NozHighTemp : msg::NozStd));
    cv.textPlain(b, x + 9, y + 30, 84, MUTED, FONT_P4_CN_SMALL, .58f);
  }
}
void job(Canvas& cv, const PrinterSlot& p, time_t now, bool networkOnline, uint32_t progressPhase) {
  const auto& s = p.state;
  char taskName[128];
  const char* stage = dashboardStage(s);
  const char* status = (!networkOnline || !s.connected || s.awaitingPrintStatus) ? stateName(s,networkOnline) :
                       stage ? stage : s.gcodeStateId != GCODE_RUNNING ? stateName(s,networkOnline) : nullptr;
  int titleWidth = RIGHT - CONTENT;
  if (status) {
    constexpr int statusWidth = 200;
    const int used = cv.textRight(status, RIGHT - statusWidth, 96, statusWidth,
                                  accent(s), FONT_P4_CN_SMALL);
    titleWidth = std::max(0, RIGHT - used - 20 - CONTENT);
  }
  cv.text(dashboardJobName(p,taskName),
          CONTENT,96,titleWidth,FG,FONT_CJK,1,BG,true);
#if HAS_HMS_UI
  // No inline alert text on the print page: the header's info-icon dot is the
  // only main-page alert surface (see header()); codes and counts live in the
  // details page behind it.
#endif
  char b[64];
  if (known(s, P4_PROGRESS)) snprintf(b, sizeof(b), "%u", std::min<unsigned>(100, s.progress)); else snprintf(b, sizeof(b), "—");
  int width = cv.text(b,CONTENT-3,168,226,accent(s),FONT_P4_PROGRESS,.92f,BG,true);
  if (known(s, P4_PROGRESS)) cv.text("%",CONTENT+width,196,45,accent(s),FONT_BODY_2X,1.15f,BG,true);
  cv.text(progressLabel(),CONTENT,220,190,MUTED,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,BG,true);
  cv.text(tr(msg::RemainingTime),608,142,220,MUTED,FONT_P4_CN_SMALL,1,BG,true);
  if (known(s, P4_REMAINING) && s.printing) duration(b, sizeof(b), s.remainingMinutes); else snprintf(b, sizeof(b), "—");
  cv.text(b,605,188,240,FG,FONT_P4_DURATION,1,BG,true);
  if (networkOnline && s.connected && !s.awaitingPrintStatus && s.gcodeStateId == GCODE_RUNNING &&
      known(s, P4_REMAINING) && now > 1700000000) {
    time_t finish = now + s.remainingMinutes * 60;
    char hhmm[16]; dashboardTime(hhmm, sizeof(hhmm), finish);
    snprintf(b, sizeof(b), tr(msg::FinishAt), hhmm); cv.text(b,608,234,230,MUTED,FONT_P4_CN_SMALL,1,BG,true);
  }
  cv.text(gaugeLabelOr(gaugeLabels.layer,tr(msg::CurrentLayer)),850,142,150,MUTED,FONT_P4_CN_SMALL,dispSettings.smallLabels ? .8f : 1,BG,true);
  if (s.totalLayers) snprintf(b, sizeof(b), "%u", s.layerNum); else snprintf(b, sizeof(b), "—");
  cv.text(b,848,188,154,FG,FONT_P4_VALUE,1,BG,true);
  if (s.totalLayers) { snprintf(b, sizeof(b), tr(msg::LayerTotal), s.totalLayers); cv.text(b,850,234,152,MUTED,FONT_P4_CN_SMALL,1,BG,true); }
  drawP4Progress(cv.g,CONTENT,PROGRESS_Y,RIGHT-CONTENT,
                 known(s,P4_PROGRESS)?s.progress:0,progressPhase,accent(s));
  const Model& model = modelFor(p.config);
  const bool chamber = model.chamber || (&model == &unknown && known(s, P4_CHAMBER));
  const bool grid = s.multiNozzle;
  const int count = (s.dualNozzle ? 3 : 2) + (chamber ? 1 : 0);
  const int step = grid ? 100 : (RIGHT-CONTENT)/count;
  if (grid) {
    // Nine-nozzle machine: the right half is the 3x3 grid, so all three
    // readings keep to the left half at the smaller rank. The nozzle cell
    // follows whichever nozzle is in use - the slot the grid highlights - not
    // the printer-wide nozzle_temper.
    uint8_t slot = s.nozzleActive < P4_NOZZLE_SLOTS ? s.nozzleActive : P4_NOZZLE_NONE;
    if (slot == P4_NOZZLE_NONE)
      for (uint8_t i = 0; i < s.nozzleCount && i < P4_NOZZLE_SLOTS; ++i)
        if (s.nozzles[i].loaded) { slot = i; break; }
    const bool hasSlot = slot != P4_NOZZLE_NONE;
    char name[GAUGE_LABEL_LEN + 8];
    if (hasSlot) snprintf(name, sizeof(name), "%s N%u", dashboardNozzle(), (unsigned)(slot + 1));
    else strlcpy(name, dashboardNozzle(), sizeof(name));
    const bool nozzleKnown = hasSlot ? (s.p4Known & P4_NOZZLE_GRID) != 0 : known(s, P4_NOZZLE);
    temperatureCompact(cv, name, hasSlot ? s.nozzles[slot].temp : s.nozzleTemp,
                       s.nozzleTarget, nozzleKnown, known(s, P4_NOZZLE_TARGET), CONTENT, step - 8, true);
    temperatureCompact(cv, gaugeLabelOr(gaugeLabels.bed,tr(msg::Bed)), s.bedTemp, s.bedTarget,
                       known(s, P4_BED), known(s, P4_BED_TARGET), CONTENT + step, step - 8, false);
    if (chamber) temperatureCompact(cv, gaugeLabelOr(gaugeLabels.chamberTemp,tr(msg::Chamber)),
                                    s.chamberTemp, 0, known(s, P4_CHAMBER), false,
                                    CONTENT + step * 2, step - 8, false);
  } else if (s.dualNozzle) {
    const unsigned active = s.activeNozzle > 1 ? 0 : s.activeNozzle;
    temperature(cv, dashboardNozzle(active == 1 ? 'L' : 'R'), s.nozzleTempN[active], s.nozzleTargetN[active], known(s,active ? P4_NOZZLE_L : P4_NOZZLE_R), known(s,active ? P4_NOZZLE_L : P4_NOZZLE_R), CONTENT, step-8, true);
    temperature(cv, dashboardNozzle(active == 1 ? 'R' : 'L'), s.nozzleTempN[1-active], s.nozzleTargetN[1-active], known(s,active ? P4_NOZZLE_R : P4_NOZZLE_L), known(s,active ? P4_NOZZLE_R : P4_NOZZLE_L), CONTENT+step, step-8, false);
    temperature(cv, gaugeLabelOr(gaugeLabels.bed,tr(msg::Bed)), s.bedTemp, s.bedTarget, known(s,P4_BED), known(s,P4_BED_TARGET), CONTENT+step*2, step-8, false);
    if (chamber) temperature(cv, gaugeLabelOr(gaugeLabels.chamberTemp,tr(msg::Chamber)), s.chamberTemp, 0, known(s,P4_CHAMBER), false, CONTENT+step*3, step-8, false);
  } else {
    temperature(cv, dashboardNozzle(), s.nozzleTemp, s.nozzleTarget, known(s,P4_NOZZLE), known(s,P4_NOZZLE_TARGET), CONTENT, step-8, true);
    temperature(cv, gaugeLabelOr(gaugeLabels.bed,tr(msg::Bed)), s.bedTemp, s.bedTarget, known(s,P4_BED), known(s,P4_BED_TARGET), CONTENT+step, step-8, false);
    if (chamber) temperature(cv, gaugeLabelOr(gaugeLabels.chamberTemp,tr(msg::Chamber)), s.chamberTemp, 0, known(s,P4_CHAMBER), false, CONTENT+step*2, step-8, false);
  }
  if (grid) nozzleGrid(cv, s);
}

void spool(Canvas& cv, const AmsTray* t, bool active, const char* label, int x, int y, int width) {
  const bool loaded = t && t->present;
  cv.g.fillRoundRect(x, y, 41, 69, 6, rgb(0x62676c));
  cv.g.fillRoundRect(x+3, y+3, 35, 63, 4, rgb(0xa3a8ac));
  if (loaded) {
    // Unknown remain still draws a full colour block: the colour is known, it
    // is the measurement that is missing. No "?" on the spool — it reads as
    // "unknown filament", and the Bambu app leaves the block clean too.
    const int h = t->remain < 0 ? 35 : 5 + std::min<int>(100,t->remain)*40/100;
    cv.g.fillRect(x+9, y+56-h, 23, h, t->colorRgb565);
    for (int stripe=11; stripe < 32; stripe+=3) cv.g.drawFastVLine(x+stripe,y+56-h,h,LINE);
  }
  cv.g.fillRect(x+5,y+14,3,44,DIM); cv.g.fillRect(x+33,y+14,3,44,DIM);
  if (active) { cv.g.drawRoundRect(x-1,y-1,43,71,7,GREEN); cv.g.drawRoundRect(x-2,y-2,45,73,8,GREEN); }
  cv.text(label,x+52,y+1,48,active?GREEN:MUTED,FONT_SMALL_2X,.95f);
  cv.text(loaded && t->type[0] ? t->type : t ? tr(msg::EmptySlot) : tr(msg::NotReported),x+96,y+1,width-188,FG,FONT_SMALL_2X,.85f);
  char amount[16] = "—";
  if (loaded && t->remain >= 0) {
    const int grams = dispSettings.amsGrams ? filamentGramsLeft(t->remain, t->weightG) : -1;
    if (grams >= 0) snprintf(amount, sizeof(amount), "%dg", grams);
    else snprintf(amount, sizeof(amount), "%d%%", t->remain);
  }
  cv.text(amount,x+width-78,y+1,78,active?GREEN:FG,FONT_BODY_2X,.95f);
  cv.text(active?tr(msg::InUse):loaded?tr(msg::Loaded):t?tr(msg::Unloaded):tr(msg::NoTrayData),x+52,y+40,width-136,active?GREEN:MUTED,FONT_SMALL_2X,.8f);
  cv.text(tr(msg::FilamentLeft),x+width-70,y+41,68,MUTED,FONT_SMALL_2X,.75f);
}
// ── AMS pages: one physical box, not one report group ──────────────────────
// A nine-tray AMS arrives as three groups of four that share one id. The app
// keeps the box on a single page, so pages are counted per physical unit and a
// merged page draws a 3x3 grid; four-tray units keep the 2x2 cards.
struct AmsPageInfo {
  const AmsUnit* unit;
  uint8_t firstUnit, span, slotOffset, trays;
  bool merged;
};
uint8_t amsGroupTrays(const AmsUnit& u) { return u.trayCount ? u.trayCount : AMS_TRAYS_PER_UNIT; }
// One past the last group of this physical unit, and how many trays it holds.
uint8_t amsGroupEnd(const AmsState& a, uint8_t i, uint16_t& slots) {
  const uint8_t id = a.units[i].id;
  uint8_t j = i; slots = 0;
  while (j < a.unitCount && j < AMS_MAX_UNITS && a.units[j].present && a.units[j].id == id) {
    slots = (uint16_t)(slots + amsGroupTrays(a.units[j])); ++j;
  }
  return j;
}
uint8_t amsPageCount(const AmsState& a) {
  uint8_t pages = 0;
  for (uint8_t i = 0; i < a.unitCount && i < AMS_MAX_UNITS; ) {
    if (!a.units[i].present) { ++i; continue; }
    uint16_t slots = 0;
    const uint8_t end = amsGroupEnd(a, i, slots);
    pages = (uint8_t)(pages + (slots + 8) / 9);
    i = end;
  }
  return a.vtPresent ? (uint8_t)(pages + 1) : pages;
}
bool amsPageAt(const AmsState& a, uint8_t page, AmsPageInfo& out) {
  for (uint8_t i = 0; i < a.unitCount && i < AMS_MAX_UNITS; ) {
    if (!a.units[i].present) { ++i; continue; }
    uint16_t slots = 0;
    const uint8_t end = amsGroupEnd(a, i, slots);
    const uint8_t groupPages = (uint8_t)((slots + 8) / 9);
    if (page < groupPages) {
      out.unit = &a.units[i];
      out.firstUnit = i;
      out.span = (uint8_t)(end - i);
      out.slotOffset = (uint8_t)(page * 9);
      const uint16_t left = (uint16_t)(slots - out.slotOffset);
      out.trays = (uint8_t)(left > 9 ? 9 : left);
      out.merged = slots > AMS_TRAYS_PER_UNIT;
      return true;
    }
    page = (uint8_t)(page - groupPages);
    i = end;
  }
  return false;  // external spool page
}
const AmsTray* amsTrayForSlot(const AmsState& a, const AmsPageInfo& pg, unsigned slot, bool& active) {
  unsigned base = 0;
  for (uint8_t k = 0; k < pg.span; ++k) {
    const uint8_t ui = (uint8_t)(pg.firstUnit + k);
    const AmsUnit& u = a.units[ui];
    const unsigned n = amsGroupTrays(u);
    if (slot < base + n) {
      const unsigned local = slot - base;
      if (ui < a.trayUnitCount && ui < AMS_TRAY_UNITS) {
        active = a.activeTray == (unsigned)(ui * AMS_TRAYS_PER_UNIT + local);
        return &a.trays[ui * AMS_TRAYS_PER_UNIT + local];
      }
      if (a.activeTray == AMS_TRAY_OVERFLOW && a.ovUnitId == u.id &&
          a.ovTrayId == u.trayBase + local) { active = true; return &a.ovTray; }
      return nullptr;
    }
    base += n;
  }
  return nullptr;
}
// A merged page can straddle two climate zones: print one reading per zone, the
// way the app writes "16%RH·26° / 13%RH·26°".
void amsPageEnv(const AmsState& a, const AmsPageInfo& pg, char* out, size_t size) {
  struct Zone { uint8_t id, rh; bool rhKnown; float t; };
  Zone z[AMS_MAX_UNITS]; uint8_t n = 0;
  for (uint8_t k = 0; k < pg.span; ++k) {
    const AmsUnit& u = a.units[pg.firstUnit + k];
    if (u.zone == AMS_ZONE_NONE) continue;
    bool dup = false;
    for (uint8_t j = 0; j < n; ++j) if (z[j].id == u.zone) dup = true;
    if (dup || n >= AMS_MAX_UNITS) continue;
    z[n++] = Zone{u.zone, u.humidityRaw, u.humidityRawKnown, u.temp};
  }
  // Zones usually differ by a fraction of a degree; rounding both to the same
  // integer would read as a duplicate, so keep one decimal in that case.
  bool sameTemp = n > 1;
  for (uint8_t j = 1; j < n && sameTemp; ++j) if (lroundf(z[j].t) != lroundf(z[0].t)) sameTemp = false;
  out[0] = 0;
  for (uint8_t j = 0; j < n; ++j) {
    char buf[28];
    if (z[j].rhKnown) snprintf(buf, sizeof(buf), "%u%%RH\u00b7%.*f\u00b0", z[j].rh, sameTemp ? 1 : 0, z[j].t);
    else snprintf(buf, sizeof(buf), "--RH\u00b7%.*f\u00b0", sameTemp ? 1 : 0, z[j].t);
    if (!j) strlcpy(out, buf, size);
    else { const size_t len = strlen(out); snprintf(out + len, size - len, " / %s", buf); }
  }
}
// Home page: the 3x3 grid has to fit the 624px column, so each cell is a
// two-line strip over a 24x36 spool.
void spoolCompact(Canvas& cv, const AmsTray* t, bool active, const char* label, int x, int y, int width) {
  const bool loaded = t && t->present;
  cv.g.fillRoundRect(x, y + 4, 24, 36, 4, rgb(0x62676c));
  cv.g.fillRoundRect(x + 2, y + 6, 20, 32, 3, rgb(0xa3a8ac));
  if (loaded) {
    const int h = t->remain < 0 ? 18 : 3 + std::min<int>(100, t->remain) * 20 / 100;
    cv.g.fillRect(x + 6, y + 30 - h, 12, h, t->colorRgb565);
    for (int stripe = 8; stripe < 18; stripe += 3)
      cv.g.drawFastVLine(x + stripe, y + 30 - h, h, LINE);
  }
  if (active) cv.g.drawRoundRect(x - 1, y + 3, 26, 38, 5, GREEN);
  cv.textPlain(label, x + 30, y + 12, 40, active ? GREEN : MUTED, FONT_P4_CN_SMALL, .9f, true);
  cv.textPlain(loaded && t->type[0] ? t->type : t ? tr(msg::EmptySlot) : tr(msg::NotReported),
               x + 60, y + 12, width - 60 - 66, FG, FONT_P4_CN_SMALL, .72f, true);
  char amount[16] = "\u2014";
  if (loaded && t->remain >= 0) {
    const int grams = dispSettings.amsGrams ? filamentGramsLeft(t->remain, t->weightG) : -1;
    if (grams >= 0) snprintf(amount, sizeof(amount), "%dg", grams);
    else snprintf(amount, sizeof(amount), "%d%%", t->remain);
  }
  cv.textRightPlain(amount, x + width - 68, y + 12, 62, active ? GREEN : FG, FONT_P4_CN_SMALL, .9f);
  cv.textPlain(active ? tr(msg::InUse) : loaded ? tr(msg::Loaded) : t ? tr(msg::Unloaded) : tr(msg::NoTrayData),
               x + 30, y + 31, width - 36, active ? GREEN : MUTED, FONT_P4_CN_SMALL, .62f, true);
}
// Detail page has room for the app's 300x96 card, 3x3.
void spoolBig(Canvas& cv, const AmsTray* t, bool active, const char* label, int x, int y, int width) {
  const bool loaded = t && t->present;
  cv.g.fillRoundRect(x, y, 42, 76, 6, rgb(0x62676c));
  cv.g.fillRoundRect(x + 3, y + 3, 36, 70, 4, rgb(0xa3a8ac));
  if (loaded) {
    const int h = t->remain < 0 ? 38 : 5 + std::min<int>(100, t->remain) * 44 / 100;
    cv.g.fillRect(x + 9, y + 62 - h, 24, h, t->colorRgb565);
    for (int stripe = 11; stripe < 35; stripe += 3)
      cv.g.drawFastVLine(x + stripe, y + 62 - h, h, LINE);
  }
  if (active) cv.g.drawRoundRect(x - 1, y - 1, 44, 78, 7, GREEN);
  cv.textPlain(label, x + 52, y + 14, 44, active ? GREEN : MUTED, FONT_P4_CN_SMALL, 1, true);
  cv.textPlain(loaded && t->type[0] ? t->type : t ? tr(msg::EmptySlot) : tr(msg::NotReported),
               x + 96, y + 14, width - 96 - 94, FG, FONT_P4_CN_SMALL, .85f, true);
  char amount[16] = "\u2014";
  if (loaded && t->remain >= 0) {
    const int grams = dispSettings.amsGrams ? filamentGramsLeft(t->remain, t->weightG) : -1;
    if (grams >= 0) snprintf(amount, sizeof(amount), "%dg", grams);
    else snprintf(amount, sizeof(amount), "%d%%", t->remain);
  }
  cv.textRightPlain(amount, x + width - 96, y + 14, 92, active ? GREEN : FG, FONT_P4_CN_SMALL, 1.1f);
  cv.textPlain(active ? tr(msg::InUse) : loaded ? tr(msg::Loaded) : t ? tr(msg::Unloaded) : tr(msg::NoTrayData),
               x + 52, y + 46, width - 60, active ? GREEN : MUTED, FONT_P4_CN_SMALL, .8f, true);
  cv.textRightPlain(tr(msg::FilamentLeft), x + width - 96, y + 48, 92, MUTED, FONT_P4_CN_SMALL, .75f);
}
void ams(Canvas& cv, const BambuState& s, uint8_t page, int x, int top, int width, bool detail) {
  const auto& a=s.ams; const uint8_t pages=amsPageCount(a);
  if (!pages) {
    cv.text(tr(msg::ConnectSpool),x+width/2,top+(detail?155:94),width,
            MUTED,FONT_P4_CN_SMALL,1,BG,true,true);
    return;
  }
  page = (uint8_t)(page % pages);
  AmsPageInfo pg = {};
  const bool hasUnit = amsPageAt(a, page, pg);
  char title[GAUGE_LABEL_LEN + 20], env[96]="", counter[24];
  if (hasUnit) {
    const AmsUnit& u = *pg.unit;
    const char* base = gaugeLabelOr(gaugeLabels.amsBase, "AMS");
    if (pg.merged) {
      const unsigned first = pg.slotOffset + 1, last = pg.slotOffset + pg.trays;
      if (u.id >= 26) {
        if (last == first) snprintf(title, sizeof(title), "%s %u \u00b7 %u", base, u.id, first);
        else snprintf(title, sizeof(title), "%s %u \u00b7 %u-%u", base, u.id, first, last);
      } else snprintf(title, sizeof(title), "%s %c", base, 'A' + u.id);
      amsPageEnv(a, pg, env, sizeof(env));
    } else if (u.id >= 128) {
      snprintf(title,sizeof(title),"%s HT %u",base,u.id-127);
    } else if (amsUnitIsSplit(a, pg.firstUnit)) {
      const unsigned first = u.trayBase + 1;
      const unsigned last = u.trayBase + (u.trayCount ? u.trayCount : AMS_TRAYS_PER_UNIT);
      if (last == first) snprintf(title, sizeof(title), "%s %u \u00b7 %u", base, u.id, first);
      else snprintf(title, sizeof(title), "%s %u \u00b7 %u-%u", base, u.id, first, last);
    } else if (u.id < 26) {
      snprintf(title,sizeof(title),"%s %c",base,'A'+u.id);
    } else {
      snprintf(title,sizeof(title),"%s %u",base,u.id);
    }
    if (!pg.merged) {
      char rh[40]; formatAmsHumidityPair(rh,sizeof(rh),u);
      if (u.tempKnown || u.temp != 0) {
        // Two zones on one page usually sit within a degree of each other; when
        // they round to the same value, printing both would read as a repeat.
        if (u.zone2 != AMS_ZONE_NONE && u.tempKnown2 && u.tempKnown &&
            lroundf(u.temp) != lroundf(u.temp2))
          snprintf(env,sizeof(env),"%s RH \u00b7 %.0f\u00b0/%.0f\u00b0",rh,u.temp,u.temp2);
        else snprintf(env,sizeof(env),"%s RH \u00b7 %.0f\u00b0",rh,u.temp);
      } else if (u.zone2 != AMS_ZONE_NONE && u.tempKnown2)
        snprintf(env,sizeof(env),"%s RH \u00b7 %.0f\u00b0",rh,u.temp2);
      else snprintf(env,sizeof(env),"%s RH",rh);
    }
    const auto model = amsModelForUnitId(a, u.id);
    if (u.dryRemainMin && (model == AMS_MODEL_NONE || amsModelCanDry(model))) { size_t len=strlen(env); snprintf(env+len,sizeof(env)-len,tr(msg::Drying),u.dryRemainMin); }
  } else strlcpy(title, tr(msg::ExternalSpool), sizeof(title));
  // Inter's home title starts 6px below its drawing origin. Lifting the
  // title slightly balances its visible gaps to the temperature and trays.
  const int titleY = detail ? top : top - 3;
  const int end=x+cv.text(title,x,titleY,width-180,FG,FONT_SMALL_2X,1);
  cv.text(env,end+14,titleY+2,std::max(0,x+width-145-end-14),MUTED,FONT_SMALL_2X,.8f);
  snprintf(counter,sizeof(counter),"< %u / %u >",page+1,pages);
  cv.text(counter,x+width-122,titleY,122,pages>1?GREEN:MUTED,FONT_SMALL_2X,.85f);
  if (pg.merged) {
    if (detail) {
      const int cw = 300, gap = (width - cw * 3) / 2, first = top + 39;
      for (unsigned j = 0; j < pg.trays; ++j) {
        bool active = false;
        const AmsTray* t = amsTrayForSlot(a, pg, pg.slotOffset + j, active);
        char label[12]; snprintf(label, sizeof(label), "%u", pg.slotOffset + j + 1);
        spoolBig(cv, t, active, label, x + (j % 3) * (cw + gap), first + (j / 3) * 110, cw);
      }
    } else {
      const int cw = 196, gap = (width - cw * 3) / 2, first = top + 40;
      for (unsigned j = 0; j < pg.trays; ++j) {
        bool active = false;
        const AmsTray* t = amsTrayForSlot(a, pg, pg.slotOffset + j, active);
        char label[12]; snprintf(label, sizeof(label), "%u", pg.slotOffset + j + 1);
        spoolCompact(cv, t, active, label, x + (j % 3) * (cw + gap), first + (j / 3) * 46, cw);
      }
    }
  } else {
    const int rowHeight=detail?122:78, colWidth=width/2;
    const int spoolTop = detail ? top + 39 : top + 40;
    const unsigned count = !hasUnit ? 1 :
        amsUnitIsSplit(a,pg.firstUnit) && pg.unit->trayCount ? std::min<unsigned>(pg.unit->trayCount, AMS_TRAYS_PER_UNIT) : 4;
    for (unsigned j=0;j<count;++j) {
      const AmsTray* t=nullptr; AmsTray external={}; bool active=false; char label[12];
      if (hasUnit) {
        const AmsUnit& u = *pg.unit;
        if (u.id >= 26 || amsUnitIsSplit(a,pg.firstUnit)) snprintf(label,sizeof(label),"%u",u.trayBase+j+1);
        else snprintf(label,sizeof(label),"%c%u",'A'+u.id,j+1);
        if (pg.firstUnit < a.trayUnitCount && pg.firstUnit < AMS_TRAY_UNITS) {
          t=&a.trays[pg.firstUnit*4+j]; active=a.activeTray==pg.firstUnit*4+j;
        } else if (a.activeTray==AMS_TRAY_OVERFLOW && a.ovUnitId==u.id && a.ovTrayId==u.trayBase+j) { t=&a.ovTray; active=true; }
      } else {
        snprintf(label,sizeof(label),"EXT"); external.present=a.vtPresent;
        external.remain=-1; external.colorRgb565=a.vtColorRgb565;
        snprintf(external.type,sizeof(external.type),"%s",a.vtType); t=&external; active=a.activeTray==254;
      }
      // Keep a visible gap between the home's two tray rows and bottom space
      // matching the product panel; the detail page retains its full grid.
      const int rowY = spoolTop + (j/2) * rowHeight - (!detail && j >= 2 ? 5 : 0);
      spool(cv,t,active,label,x+(j%2)*colWidth,rowY,colWidth-14);
    }
  }
  if (detail)
    cv.text(pg.merged ? tr(msg::FilamentGridHint) : tr(msg::FilamentHint), x,
            pg.merged ? top + 379 : top + 310, width, MUTED, FONT_SMALL_2X, .9f);
}
void row(Canvas& cv,const char* label,const char* value,int y,uint16_t color=FG,int width=678) {
  cv.text(label,48,y,220,MUTED); cv.text(value,286,y,width,color,FONT_BODY_2X,.9f);
}

// ── Job page: model card ───────────────────────────────────────────────────
// The printer reports layer counters, never a mesh, so the card stands in for
// the mockup's isometric SVG with a body whose height follows progress: same
// reading order (shape / layer line / filament), no invented geometry.
uint16_t shade565(uint16_t c, float k) {
  int r = (c >> 11) & 0x1f, g = (c >> 5) & 0x3f, b = c & 0x1f;
  r = (int)(r * k); g = (int)(g * k); b = (int)(b * k);
  return (uint16_t)((r << 11) | (g << 5) | b);
}
const AmsTray* activeTrayOf(const BambuState& s) {
  const uint8_t t = s.ams.activeTray;
  return t < AMS_MAX_TRAYS && s.ams.trays[t].present ? &s.ams.trays[t] : nullptr;
}
void modelStack(Canvas& cv, int cx, int base, int a, int b, int h, uint16_t tint) {
  const uint16_t top = tint, left = shade565(tint, .74f), right = shade565(tint, .52f);
  cv.g.fillTriangle(cx, base - h - b, cx + a, base - h, cx, base - h + b, top);
  cv.g.fillTriangle(cx, base - h - b, cx - a, base - h, cx, base - h + b, top);
  cv.g.fillTriangle(cx - a, base - h, cx, base - h + b, cx, base + b, left);
  cv.g.fillTriangle(cx - a, base - h, cx - a, base, cx, base + b, left);
  cv.g.fillTriangle(cx + a, base - h, cx, base - h + b, cx, base + b, right);
  cv.g.fillTriangle(cx + a, base - h, cx + a, base, cx, base + b, right);
  // A rule every 9px keeps the body reading as printed layers, not a plain box.
  for (int y = base - h + 7; y < base - 5; y += 9) {
    cv.g.drawLine(cx - a, y, cx, y + b, shade565(left, .80f));
    cv.g.drawLine(cx, y + b, cx + a, y, shade565(right, .80f));
  }
}
bool modelCardVisible(const PrinterSlot& p) {
  const auto& s = p.state;
  if (!s.connected) return false;
  return s.gcodeStateId == GCODE_RUNNING || s.gcodeStateId == GCODE_PAUSE ||
         s.gcodeStateId == GCODE_FINISH;
}
void modelCard(Canvas& cv, const PrinterSlot& p) {
  constexpr int X = 560, Y = 186, W = 440, H = 348;
  const auto& s = p.state;
  const bool done = s.gcodeStateId == GCODE_FINISH;
  cv.g.fillRoundRect(X, Y, W, H, 12, rgb(0x0e1214));
  cv.g.drawRoundRect(X, Y, W, H, 12, rgb(0x1b2226));
  cv.g.fillCircle(X + 24, Y + 22, 3, done ? rgb(0x8f9aa1) : GREEN);
  cv.text(tr(msg::ModelView), X + 36, Y + 13, 200, done ? rgb(0x9aa5ac) : rgb(0xcfd8dd),
          FONT_SMALL_2X, .72f);
  char b[64];
  const char* layerLine;
  if (done) layerLine = tr(msg::Finished);
  else if (s.totalLayers) { snprintf(b, sizeof(b), "%u / %u", s.layerNum, s.totalLayers); layerLine = b; }
  else layerLine = tr(msg::Printing);
  cv.textRightPlain(layerLine, X + W - 18 - 180, Y + 16, 180,
                    done ? MUTED : GREEN, FONT_SMALL_2X, .68f);
  const AmsTray* tray = activeTrayOf(s);
  const uint16_t tint = tray && tray->colorRgb565 ? tray->colorRgb565 : LINE;
  const int height = 22 + std::min<int>(100, s.progress) * 5 / 4;
  modelStack(cv, X + W / 2, Y + 268, 104, 38, height, tint);
  char name[128];
  cv.text(dashboardJobName(p, name), X + 18, Y + H - 56, W - 36, rgb(0xdbe3e7),
          FONT_SMALL_2X, .58f);
  cv.g.fillRect(X + 18, Y + H - 27, 9, 9, tint);
  char foot[64];
  if (tray) snprintf(foot, sizeof(foot), "%s%s", tray->type[0] ? tray->type : "PLA",
                     tray->remain >= 0 ? " · " : "");
  else snprintf(foot, sizeof(foot), "%s", tr(msg::NotReported));
  if (tray && tray->remain >= 0) {
    char pct[16]; snprintf(pct, sizeof(pct), "%d%%", tray->remain);
    strlcat(foot, pct, sizeof(foot));
  }
  cv.text(foot, X + 34, Y + H - 31, W - 52, MUTED, FONT_SMALL_2X, .58f);
}

// ── Device page: the account's bound printers ──────────────────────────────
// The mockup lists every printer bound to the account (name / model-serial /
// address / door / link / signal / firmware) with the current one marked, and
// taps a row to make it current. The device has the same four slots; add and
// remove stay on the web page because the bind code flow lives in the portal.
int configuredPrinterCount() {
  int n = 0;
  for (uint8_t i = 0; i < MAX_PRINTERS; ++i)
    if (p4PrinterConfigured(p4UiPrinters()[i].config)) ++n;
  return n;
}
constexpr int DEV_ROW_Y = 184, DEV_ROW_H = 76, DEV_ROW_STEP = 80;
void deviceRow(Canvas& cv, const PrinterSlot& slot, int top, bool current) {
  constexpr int X = 48, W = 952;
  const auto& s = slot.state;
  const bool on = s.connected;
  cv.g.fillRoundRect(X, top, W, DEV_ROW_H, 12, SURFACE);
  if (current) cv.g.drawRoundRect(X, top, W, DEV_ROW_H, 12, rgb(0x40c494));
  cv.g.fillCircle(X + 26, top + 38, 4, on ? accent(s) : rgb(0x5b656c));
  // Every run carries the row's own background: an opaque BG block would sit
  // visibly darker than the card it is printed on.
  cv.text(slot.config.name, X + 44, top + 13, 250, current ? GREEN : FG, FONT_SMALL_2X, .92f, SURFACE);
  char b[96];
  snprintf(b, sizeof(b), "%s · %s", modelFor(slot.config).name, slot.config.serial);
  cv.text(b, X + 44, top + 45, 250, MUTED, FONT_SMALL_2X, .62f, SURFACE);
  const char* ip = s.localIp[0] ? s.localIp : slot.config.ip;
  cv.text(ip[0] ? ip : tr(msg::NotReported), X + 300, top + 13, 175,
          on ? FG : MUTED, FONT_SMALL_2X, .70f, SURFACE);
  const char* door = !s.doorSensorPresent ? tr(msg::NotReported)
                     : s.doorOpen ? tr(msg::DoorOpen) : tr(msg::DoorClosed);
  snprintf(b, sizeof(b), "%s %s", tr(msg::Door), door);
  cv.text(b, X + 300, top + 45, 190, MUTED, FONT_SMALL_2X, .62f, SURFACE);
  snprintf(b, sizeof(b), "%s · %s", isCloudMode(slot.config.mode) ? tr(msg::Cloud) : tr(msg::Lan),
           on ? tr(msg::Online) : tr(msg::Offline));
  cv.text(b, X + 500, top + 13, 190, on ? FG : MUTED, FONT_SMALL_2X, .66f, SURFACE);
  snprintf(b, sizeof(b), "%s · %s %s", wifiQuality(s.wifiSignal), tr(msg::FirmwareShort), FW_VERSION);
  cv.text(b, X + 500, top + 45, 234, MUTED, FONT_SMALL_2X, .54f, SURFACE);
  if (current) {
    cv.g.drawRoundRect(X + 740, top + 24, 84, 28, 9, rgb(0x40c494));
    cv.text(tr(msg::CurrentTag), X + 782, top + 38, 84, GREEN, FONT_SMALL_2X, .62f, SURFACE, true, true);
  } else {
    cv.g.drawRoundRect(X + 852, top + 24, 84, 28, 9, LINE);
    cv.text(tr(msg::SwitchTag), X + 894, top + 38, 84, MUTED, FONT_SMALL_2X, .62f, SURFACE, true, true);
  }
}
// Row hit test shared by the gesture handler, so a tap and the drawn rows can
// never drift apart.
int deviceRowAt(int y, int count) {
  if (y < DEV_ROW_Y) return -1;
  const int index = (y - DEV_ROW_Y) / DEV_ROW_STEP;
  const int inRow = (y - DEV_ROW_Y) % DEV_ROW_STEP;
  if (index >= count || inRow >= DEV_ROW_H) return -1;
  return index;
}

// ── Live view page ─────────────────────────────────────────────────────────
void monitorPage(Canvas& cv, const PrinterSlot& p, time_t now, bool networkOnline) {
  constexpr int X = 48, Y = 152, W = 704, H = 396;
  const auto& s = p.state;
  cv.g.fillRect(X, Y, W, H, rgb(0x0a0d0f));
  cv.g.drawRect(X, Y, W, H, rgb(0x1b2226));
  const bool shown = drawP4CameraScaled(cv.g, p, X, Y, W, H);
  if (!shown)
    cv.text(p4CameraBusy() ? tr(msg::FetchingImage) : tr(msg::NoImage), X, Y + H / 2,
            W, rgb(0x8b959c), FONT_SMALL_2X, 1, rgb(0x0a0d0f), true, true);
  P4CameraTiming timing{};
  p4CameraTiming(p, timing);
  char b[96], clock[24];
  // Badge: a live frame reads red, a paused/absent one grey - the mockup's
  // traffic-light pill, kept inside the frame's top-left corner.
  const bool live = shown && !timing.busy;
  cv.g.fillRoundRect(X + 14, Y + 12, 150, 30, 11, rgb(0x06090b));
  cv.g.fillCircle(X + 36, Y + 27, 4, live ? RED : rgb(0x69737a));
  cv.text(live ? tr(msg::MonitorLive) : tr(msg::MonitorPaused), X + 54, Y + 20, 108,
          rgb(0xeaf0f3), FONT_SMALL_2X, .64f);
  if (timing.capturedAt) {
    dashboardTime(clock, sizeof(clock), timing.capturedAt, true);
    cv.textRightPlain(clock, X + W - 128, Y + 20, 114, rgb(0xa6b2b9), FONT_SMALL_2X, .60f);
  }
  // A bare grey caption over a bright frame is unreadable, so the corner tag
  // gets a plate of its own — the mockup's monTag.
  cv.g.fillRoundRect(X + W - 146, Y + H - 42, 132, 28, 9, rgb(0x06090b));
  cv.text(tr(msg::SnapshotTag), X + W - 80, Y + H - 28, 132, rgb(0x9aa5ac),
          FONT_SMALL_2X, .56f, rgb(0x06090b), false, true);
  // Info column, same order as the mockup: frame / capture / cadence, then the
  // printer, its stage and the layer counter.
  constexpr int IX = 784, IW = 218;
  int iy = 158;
  if (p4CameraGeneration()) {
    snprintf(b, sizeof(b), tr(msg::FrameNumber), (unsigned)p4CameraGeneration());
    cv.text(b, IX, iy, IW, GREEN, FONT_SMALL_2X, .84f);
  }
  iy += 34;
  snprintf(b, sizeof(b), tr(msg::FrameAt),
           timing.capturedAt ? clock : tr(msg::NoCapture));
  cv.text(b, IX, iy, IW, MUTED, FONT_SMALL_2X, .68f);
  iy += 30;
  if (timing.nextUpdateAt > timing.capturedAt && timing.capturedAt) {
    uint32_t gap = (uint32_t)(timing.nextUpdateAt - timing.capturedAt);
    char every[24];
    if (gap >= 60 && gap % 60 == 0) snprintf(every, sizeof(every), "%um", (unsigned)(gap / 60));
    else snprintf(every, sizeof(every), "%us", (unsigned)gap);
    snprintf(b, sizeof(b), tr(msg::FrameEvery), every);
  } else {
    strlcpy(b, timing.busy ? tr(msg::Updating) : tr(msg::NoCapture), sizeof(b));
  }
  cv.text(b, IX, iy, IW, MUTED, FONT_SMALL_2X, .68f);
  iy += 28;
  cv.g.fillRect(IX, iy, IW, 1, LINE);
  iy += 14;
  const char* stage = (!networkOnline || !s.connected || s.awaitingPrintStatus)
                        ? stateName(s, networkOnline)
                        : (dashboardStage(s) ? dashboardStage(s) : stateName(s, networkOnline));
  snprintf(b, sizeof(b), "%s · %s", p.config.name, stage);
  cv.text(b, IX, iy, IW, FG, FONT_SMALL_2X, .64f);
  iy += 30;
  if (s.totalLayers) snprintf(b, sizeof(b), "%u / %u", s.layerNum, s.totalLayers);
  else strlcpy(b, tr(msg::NoTrayData), sizeof(b));
  cv.text(b, IX, iy, IW, MUTED, FONT_SMALL_2X, .68f);
  iy += 42;
  cv.text(tr(msg::SnapshotNote), IX, iy, IW, MUTED, FONT_SMALL_2X, .58f);
  (void)now;
}

#if HAS_HMS_UI
// One entry's visibility under the errorBadgeFor bar, itemised so the alert
// list can apply it per record: the dot and the list agree on what counts as
// an alert, and records the Bambu app does not surface stay off the device.
bool alertEntryVisible(const BambuState& s, uint8_t hmsIndex) {
  const HmsEntry& e = s.hms[hmsIndex];
  const uint8_t sev = hmsSeverityOf(e.code);
  if (sev < 1 || sev > 3) return false;                        // info/unknown: never alerts
  if (sev == 3 && !dispSettings.hmsSeverityAll) return false;   // "important only" default
  if (hmsIsBaseline(s, e.attr, e.code)) return false;           // standing before we connected
  if (hmsIsSelfResolved(e.attr, e.code)) return false;          // printer handled it (#181)
  if (hmsIsRejectedCommand(e.attr, e.code) && !s.hmsOwnCmdRejected) return false;  // (#185)
  return true;
}
#endif
void details(Canvas& cv,const PrinterSlot& p,const P4DashboardView& v,time_t now,const char* deviceIp,bool networkOnline) {
  const auto& s=p.state;
  if (v.page==4) {
    cv.text(tr(msg::Settings),40,100,900,FG,FONT_BODY_2X);
    row(cv,tr(msg::DisplayNetwork),tr(msg::OpenSettings),175);
    char url[80]; snprintf(url,sizeof(url),"http://%s",deviceIp && deviceIp[0]?deviceIp:"bambuhelper.local");
    cv.text(url,48,235,920,GREEN,FONT_LARGE_2X);
    cv.text(tr(msg::ScanQr),48,305,610,MUTED);
    // LGFX 1.2.24's C getModule returns an unnormalised byte mask through a
    // C++ bool ABI. Read the documented bit grid directly (also correct on PC).
    QRCode qr; uint8_t modules[137]; // version 4: ceil(33*33/8)
    if (lgfx_qrcode_initText(&qr, modules, 4, ECC_LOW, url) == 0) {
      cv.g.fillRect(748,185,205,205,0xffff);
      for (int y=0;y<qr.size;++y) for (int x=0;x<qr.size;++x) {
        const int bit=y*qr.size+x;
        if (modules[bit/8] & (1u<<(7-bit%8))) cv.g.fillRect(768+x*5,205+y*5,5,5,0x0000);
      }
    }
    row(cv,tr(msg::TouchControls),tr(msg::TouchHint),397);
    row(cv,tr(msg::Printers),tr(msg::SwitchPrinter),453);
    cv.text(tr(msg::SettingsHint),48,539,600,MUTED,FONT_SMALL_2X,.9f);
    // Version line lives here rather than on the device tab: this is the page
    // reached by the gear, i.e. the one the dot on the gear points at.
    {
      const FwUpdateInfo& up = fwUpdateInfo();
      char vf[64];
      if (up.available) snprintf(vf,sizeof(vf),"%s %s",tr(msg::UpdateShort),up.latest);
      else snprintf(vf,sizeof(vf),"%s %s",tr(msg::Firmware),FW_VERSION);
      cv.textRightPlain(vf,692,539,276,up.available?ORANGE:MUTED,FONT_SMALL_2X,.72f);
    }
    return;
  }
  const int tabCount = tabCountFor(p.config);
  const char* tabs[]={tr(msg::Job),tr(msg::Filament),tr(msg::Device),tr(msg::Alerts),tr(msg::Monitor)};
  // Five tabs shrink to the mockup's 172px / 192px pitch; four keep 224/240.
  const int tabW = tabCount==5?172:224, tabPitch = tabCount==5?192:240;
  for(int i=0;i<tabCount;++i) {
    const int x=40+i*tabPitch; const bool on = v.page==kTabPages[i];
    cv.g.fillRoundRect(x,TAB_Y,tabW,TAB_H,12,on?rgb(0x203b33):SURFACE);
    // Middle datum on the pill's centreline — a top-left datum made the
    // label sit visibly low in the 50px button.
    cv.text(tabs[i],x+tabW/2,TAB_Y+TAB_H/2,tabW-12,on?GREEN:MUTED,FONT_SMALL_2X,1,on?rgb(0x203b33):SURFACE,true,true);
  }
  char b[180];
  if(v.page==0) {
    char title[128];
    const bool card = modelCardVisible(p);
    cv.text(dashboardJobName(p,title),48,161,card?488:920,FG,FONT_BODY_2X);
    // The model card owns the right half, so the value column narrows with it.
    const int valueWidth = card ? 262 : 678;
    row(cv,tr(msg::CurrentState),stateName(s,networkOnline),225,accent(s),valueWidth);
    snprintf(b,sizeof(b),"%u / %u",s.layerNum,s.totalLayers); row(cv,gaugeLabelOr(gaugeLabels.layer,tr(msg::Layers)),s.totalLayers?b:"—",284,FG,valueWidth);
    if(known(s,P4_REMAINING)&&s.printing) duration(b,sizeof(b),s.remainingMinutes); else snprintf(b,sizeof(b),"—");
    row(cv,tr(msg::RemainingTime),b,343,FG,valueWidth);
    const char* stage=networkOnline && s.connected && !s.awaitingPrintStatus ? dashboardStage(s) : nullptr;
    row(cv,tr(msg::Stage),stage?stage:stateName(s,networkOnline),402,FG,valueWidth);
    snprintf(b,sizeof(b),"%u",s.plateIdx); row(cv,tr(msg::Plate),s.plateIdx?b:"—",461,FG,valueWidth);
    if(card) modelCard(cv,p);
  } else if(v.page==1) {
    ams(cv,s,v.amsPage,48,169,928,true);
  } else if(v.page==2) {
    // Account view, as the mockup has it: every bound printer on one list.
    int count = 0;
    for (uint8_t i = 0; i < MAX_PRINTERS; ++i) {
      const PrinterSlot& slot = p4UiPrinters()[i];
      if (!p4PrinterConfigured(slot.config)) continue;
      const int rowTop = DEV_ROW_Y + count * DEV_ROW_STEP;
      // Serial identity, not pointer identity: the host preview hands the
      // renderer a copy of the slot it wants drawn.
      const bool current = slot.config.serial[0] && !strcmp(slot.config.serial, p.config.serial);
      deviceRow(cv, slot, rowTop, current);
      ++count;
    }
    cv.text(tr(msg::BoundPrinters),48,148,600,MUTED,FONT_SMALL_2X,.84f);
    // "3 / 4": the CJK 路 does not survive at this size in the small face, and
    // the heading above already says these are printers.
    snprintf(b,sizeof(b),"%u / %u",(unsigned)count,(unsigned)MAX_PRINTERS);
    cv.textRightPlain(b,824,148,176,count>=MAX_PRINTERS?MUTED:GREEN,FONT_SMALL_2X,.74f);
    if (!count) cv.text(tr(msg::NotReported),48,260,920,MUTED,FONT_BODY_2X,.8f);
    if (count < MAX_PRINTERS) {
      const int barY = DEV_ROW_Y + count * DEV_ROW_STEP + 8;
      cv.g.fillRoundRect(48,barY,952,44,12,SURFACE);
      cv.g.drawRoundRect(48,barY,952,44,12,LINE);
      cv.text(tr(msg::AddOnWeb),48,barY+11,952,MUTED,FONT_SMALL_2X,.72f);
    }
  } else if(v.page==5) {
    monitorPage(cv,p,now,networkOnline);
  } else {
#if HAS_HMS_UI
    // Visible set only: a stopped-print error first (a cancel is the user's
    // own doing and shows as a state word instead), then the HMS records that
    // clear the alertEntryVisible bar. Filtered records are not listed at
    // all — the Bambu app does not surface them either.
    int8_t visible[1 + HMS_MAX_ENTRIES]; unsigned count = 0;
    if (s.printError && !printErrorIsCancel(s.printError)) visible[count++] = -1;
    for (uint8_t i = 0; i < s.hmsCount; ++i)
      if (alertEntryVisible(s, i)) visible[count++] = (int8_t)i;
    if(!count) {
      cv.text(tr(msg::NoAlerts),48,196,920,GREEN,FONT_BODY_2X);
      cv.text(s.connected?tr(msg::FutureAlerts):tr(msg::OfflineAlerts),48,258,920,MUTED);
    } else {
      const unsigned offset=std::min<unsigned>(v.alertOffset,count-1);
      for(unsigned i=offset;i<std::min<unsigned>(count,offset+2);++i) {
        const int y=166+(i-offset)*175; const char* description=nullptr;
        if(visible[i]<0) { printErrorFormatCode(s.printError,b,sizeof(b)); description=printErrorLookupText(p.config.serial,s.printError); }
        else { const auto& e=s.hms[visible[i]]; hmsFormatCode(e.attr,e.code,b,sizeof(b)); description=hmsLookupText(p.config.serial,e.attr,e.code); }
        cv.text(b,48,y,920,ORANGE,FONT_BODY_2X);
        if(!description) description=tr(msg::AlertDetails);
        // Wrap without breaking UTF-8; English catalogue text uses measured words.
        char wrapped[512]; snprintf(wrapped,sizeof(wrapped),"%s",description);
        char* cursor=wrapped;
        for(int line=0;line<3&&*cursor;++line) {
          char* end=cursor; char* lastSpace=nullptr;
          cv.g.setFont(cachedFont(FONT_SMALL_2X)); cv.g.setTextSize(.9f);
          while(*end) { if(*end==' ')lastSpace=end; char saved=end[1]; end[1]=0; int w=cv.g.textWidth(cursor); end[1]=saved; if(w>900)break; ++end; }
          if(*end&&lastSpace&&lastSpace>cursor)end=lastSpace;
          if(end==cursor)++end;
          char saved=*end; *end=0; cv.text(cursor,48,y+45+line*29,920,MUTED,FONT_SMALL_2X,.9f); *end=saved; cursor=end; while(*cursor==' ')++cursor;
        }
      }
      snprintf(b,sizeof(b),tr(msg::AlertRange),offset+1,std::min<unsigned>(count,offset+2),count);
      cv.text(b,48,539,920,MUTED,FONT_SMALL_2X,.9f);
    }
#endif
  }
  // Each tab carries the hint that matches what it can actually do: the device
  // list switches printers, the live view only explains the snapshot cadence.
  if(v.page==2) cv.text(tr(msg::DeviceHint),48,553,920,MUTED,FONT_SMALL_2X,.72f);
  else if(v.page==5) cv.text(tr(msg::MonitorHint),48,553,920,MUTED,FONT_SMALL_2X,.72f);
  else if(v.page!=1 && v.page!=3) cv.text(tr(msg::NavigationHint),48,553,920,MUTED,FONT_SMALL_2X,.85f);
  (void)now;
}
}

void followP4ActiveAms(P4DashboardView& v,const AmsState& a){
  if(v.amsManual)return;
  uint8_t page=0;
  for(uint8_t i=0;i<a.unitCount&&i<AMS_MAX_UNITS;++i){
    if(!a.units[i].present)continue;
    if((a.activeTray<AMS_MAX_TRAYS&&a.activeTray/4==i)||
       (a.activeTray==AMS_TRAY_OVERFLOW&&a.ovUnitId==a.units[i].id &&
        a.ovTrayId / AMS_TRAYS_PER_UNIT == a.units[i].trayBase / AMS_TRAYS_PER_UNIT)){v.amsPage=page;return;}
    ++page;
  }
  if(a.activeTray==254&&a.vtPresent)v.amsPage=page;
}
P4Action p4DashboardGesture(P4DashboardView& v,const BambuState& s,p4ui::Gesture gesture,p4ui::Point p,int tabCount) {
  using namespace p4ui;
  if(gesture==Gesture::None || p.x<0 || p.x>=W || p.y<0 || p.y>=H)return P4Action::None;
  const int pages=amsPageCount(s.ams);
  const bool onDetail = v.page>=0 && v.page<4 || v.page==5;
  if(gesture==Gesture::Left||gesture==Gesture::Right) {
    const int step=gesture==Gesture::Left?1:-1;
    if(v.page<0) {
      if(imageContains(p)) {v.showCamera=!v.showCamera;v.cameraChosen=true;}
      else if(homeAmsContains(p)&&pages) {v.amsPage=(v.amsPage+pages+step)%pages;v.amsManual=true;}
    }
    else if(v.page==1&&p.y>=150) { if(pages){v.amsPage=(v.amsPage+pages+step)%pages;v.amsManual=true;} }
    else if(onDetail) {
      int index=0; for(int i=0;i<tabCount;++i) if(kTabPages[i]==v.page) index=i;
      v.page=kTabPages[(index+tabCount+step)%tabCount]; v.alertOffset=0;
    }
    return P4Action::None;
  }
  if(gesture==Gesture::Up||gesture==Gesture::Down) {
#if HAS_HMS_UI
    int count=s.hmsCount+(s.printError?1:0);
    if(v.page==3) v.alertOffset=std::max(0,std::min(std::max(0,count-2),v.alertOffset+(gesture==Gesture::Up?2:-2)));
#endif
    return P4Action::None;
  }
  if(p.y<68) {
    if(clockStandbyContains(p)) return P4Action::ClockStandby;
    if(p.x>=SETTINGS_X-13&&p.x<W) v.page=4;
    else if(p.x>=DETAILS_X&&p.x<DETAILS_X+DETAILS_W&&p.y>=DETAILS_Y&&p.y<DETAILS_Y+DETAILS_H)v.page=v.page>=0?-1:0;
    else if(p.x<790&&v.page<0)return P4Action::NextPrinter;
    return P4Action::None;
  }
  if(v.page>=0) {
    // Tab pitch follows the count: five tabs shrink to 192, four stay at 240.
    const int tabW = tabCount==5?172:224, tabPitch = tabCount==5?192:240;
    if(onDetail&&p.y>=TAB_Y&&p.y<TAB_Y+TAB_H&&p.x>=40&&p.x<40+tabCount*tabPitch) {
      const int i=(p.x-40)/tabPitch;
      if(i<tabCount) { v.page=kTabPages[i]; v.alertOffset=0; }
    }
    // Device page: tapping a row makes that printer current (the mockup's
    // "tap a row to switch, add/remove in the portal" behaviour).
    else if(v.page==2) {
      int row=0; int8_t slotIndex=-1;
      for(uint8_t i=0;i<MAX_PRINTERS;++i) {
        if(!p4PrinterConfigured(p4UiPrinters()[i].config)) continue;
        if(row++==deviceRowAt(p.y, MAX_PRINTERS)) { slotIndex=(int8_t)i; break; }
      }
      if(slotIndex>=0) { v.switchTo=slotIndex; return P4Action::SwitchPrinter; }
    }
    else if(v.page==1&&p.y>=155&&p.y<210&&p.x>850&&pages) {v.amsPage=(v.amsPage+pages+(p.x<920?-1:1))%pages;v.amsManual=true;}
  }
  else if(imageContains(p)) {
    v.showCamera=!v.showCamera; v.cameraChosen=true;
  }
  else if(homeAmsContains(p) && pages) {
    if (p.y < AMS_Y+40 && p.x > 870) v.amsPage=(v.amsPage+pages+(p.x<936?-1:1))%pages;
    else v.page=1;
    v.amsManual=true;
  }
  return P4Action::None;
}
void drawP4Dashboard(lgfx::LovyanGFX& g,const PrinterSlot& p,const P4DashboardView& v,time_t now,const char* deviceIp,bool networkOnline,uint32_t progressPhase) {
  Canvas cv(g); g.fillScreen(BG); g.setTextWrap(false);
  header(cv,p,v,now,deviceIp);
  if(v.page<0) { printerPanel(cv,p,v,now); job(cv,p,now,networkOnline,progressPhase); ams(cv,p.state,v.amsPage,CONTENT,AMS_Y,RIGHT-CONTENT,false); }
  else details(cv,p,v,now,deviceIp,networkOnline);
  g.setTextSize(1); g.setFont(nullptr);
}

// Public page count: physical AMS boxes, so the runtime's arrow/gesture math
// matches what ams() actually draws.
uint8_t p4AmsPageCount(const AmsState& ams) { return amsPageCount(ams); }

// Detail-tab count for the current printer: 5 with a camera (live view tab),
// 4 otherwise. Gesture and renderer must agree, so both read this one rule.
int p4DetailTabCount(const PrinterConfig& config) { return tabCountFor(config); }

namespace {
struct ClockPrintStatus {
  bool active = false;
  bool progressKnown = false;
  uint8_t progress = 0;
  bool remainingKnown = false;
  uint16_t remaining = 0;
  int32_t finishMinute = 0;
  int8_t gcodeState = 0;
  bool operator==(const ClockPrintStatus& other) const {
    return active == other.active && progressKnown == other.progressKnown &&
           progress == other.progress && remainingKnown == other.remainingKnown &&
           remaining == other.remaining && finishMinute == other.finishMinute &&
           gcodeState == other.gcodeState;
  }
};
ClockPrintStatus previousClockPrintStatus;
}

void resetP4ClockPrintStatus() {
  previousClockPrintStatus = {};
}

void drawP4ClockPrintStatus(lgfx::LovyanGFX& g,const PrinterSlot& printer,time_t now) {
  const auto& state=printer.state;
  ClockPrintStatus next;
  next.active=state.connected && !state.awaitingPrintStatus && state.printing;
  next.progressKnown=known(state,P4_PROGRESS);
  next.progress=next.progressKnown?std::min<unsigned>(100,state.progress):0;
  next.remainingKnown=known(state,P4_REMAINING);
  next.remaining=state.remainingMinutes;
  next.finishMinute=(next.remainingKnown && now>1700000000)
    ? int32_t((now+state.remainingMinutes*60)/60) : 0;
  next.gcodeState=state.gcodeStateId;
  if(next==previousClockPrintStatus) return;
  const bool hadStatus=previousClockPrintStatus.active;
  previousClockPrintStatus=next;
  if(!hadStatus&&!next.active) return;

  constexpr int cardX=152,cardY=405,cardW=720,cardH=112;
  g.fillRoundRect(cardX,cardY,cardW,cardH,18,BG);
  if(!next.active) return;
  g.fillRoundRect(cardX,cardY,cardW,cardH,18,SURFACE);
  Canvas cv(g);
  char progress[GAUGE_LABEL_LEN + 8];
  if(next.progressKnown) snprintf(progress,sizeof(progress),"%s %u%%",progressLabel(),next.progress);
  else snprintf(progress,sizeof(progress),"%s --",progressLabel());
  char finish[64]={};
  if(next.finishMinute) {
    const time_t stamp=time_t(next.finishMinute)*60;
    char clock[16];
    dashboardTime(clock, sizeof(clock), stamp);
    snprintf(finish, sizeof(finish), tr(msg::ClockFinish), clock);
  } else if(next.remainingKnown) {
    char durationText[32]={};
    duration(durationText,sizeof(durationText),next.remaining);
    snprintf(finish,sizeof(finish),tr(msg::ClockRemaining),durationText);
  } else {
    snprintf(finish,sizeof(finish),tr(msg::ClockFinish),"--:--");
  }
  cv.text(progress,180,437,300,FG,FONT_P4_CN_SMALL,1,SURFACE,true);
  cv.text(finish,500,437,344,FG,FONT_P4_CN_SMALL,1,SURFACE,true);
  const uint16_t color=state.gcodeStateId==GCODE_PAUSE
    ? ORANGE : dispSettings.statusOkColor;
  drawP4Progress(g,182,477,660,next.progress,0,color);
}
#endif
