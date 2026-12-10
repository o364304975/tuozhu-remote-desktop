// Synthetic data only. Uses the actual firmware renderer, PNG decoder and fonts.
#include "display_p4.h"
#include "p4_camera_service.h"
#include "p4_frame_damage.h"
#include "real_scenes.h"
#include "settings.h"
#include "fonts.h"
#include <cassert>
#include <fstream>
#include <vector>
#include <filesystem>
#include <cstdio>
P4UiSettings p4UiSettings;
// The device page lists every printer bound to the account, so the renderer
// needs a slot array even on the host. Slot 0 mirrors whatever main() draws.
static PrinterSlot previewPrinters[MAX_PRINTERS];
static uint8_t previewActivePrinter = 0;
PrinterSlot* p4UiPrinters() { return previewPrinters; }
uint8_t& p4UiActivePrinterIndex() { return previewActivePrinter; }
// The demo printer is an X2D, a camera model: five detail tabs (the live view
// is the fifth), so every navigation assert below uses the same tab count the
// renderer draws.
static P4Action previewGesture(P4DashboardView& v, const BambuState& s,
                               p4ui::Gesture g, p4ui::Point pt) {
  return p4DashboardGesture(v, s, g, pt, 5);
}
int main(int argc,char** argv) {
  const std::string output=argc>1?argv[1]:".cache/p4-preview";
  const char* tag = argc > 2 ? argv[2] : "zh-CN";
  auto& language = p4UiSettings.dispSettings.dashboardLanguage;
  language = p4LanguageFromTag(tag, P4Language::SimplifiedChinese);
  if (strcmp(tag, p4LanguageTag(language)) != 0) {
    std::fprintf(stderr, "Usage: p4_preview [output-directory] [en|zh-CN]\n");
    return 2;
  }
  p4UiSettings.netSettings.use24h = true;
  std::filesystem::create_directories(output);
  PrinterSlot p={};
  snprintf(p.config.name,sizeof(p.config.name),"演示打印机");
  snprintf(p.config.serial,sizeof(p.config.serial),"20P-DEMO");
  snprintf(p.config.ip,sizeof(p.config.ip),"192.0.2.20");
  auto& s=p.state;
  s.connected=s.printing=s.dualNozzle=true; s.activeNozzle=1;
  s.gcodeStateId=GCODE_RUNNING; s.progress=52; s.remainingMinutes=536;
  s.layerNum=488; s.totalLayers=1272; s.p4Known=0xffffffff;
  s.nozzleTempN[0]=54; s.nozzleTempN[1]=250; s.nozzleTargetN[1]=250;
  s.bedTemp=s.bedTarget=60; s.chamberTemp=45;
  s.wifiSignal=-42; s.speedLevel=2; s.coolingFanPct=30; s.chamberFanPct=80;
  s.nozzleDiameter=.4f; snprintf(s.nozzleType,sizeof(s.nozzleType),"hardened_steel");
  snprintf(s.subtaskName,sizeof(s.subtaskName),"像素风可堆叠大容量收纳箱");
  s.ams.present=true; s.ams.unitCount=s.ams.trayUnitCount=2; s.ams.activeTray=0;
  const uint16_t colors[]={0xfd00,0x04bb,0xcdd6,0x0248};
  const int remains[]={60,62,91,19};
  for(int i=0;i<2;++i) {
    s.ams.units[i].present=true; s.ams.units[i].id=i; s.ams.units[i].trayCount=4;
    s.ams.units[i].temp=31; s.ams.units[i].humidityRawKnown=true;
    s.ams.units[i].humidityRaw=i?0:5;
    for(int j=0;j<4;++j) {
      auto& t=s.ams.trays[i*4+j]; t.present=true; t.colorRgb565=colors[j]; t.remain=remains[j];
      snprintf(t.type,sizeof(t.type),"%s",j==1?"PLA Basic":"PETG Basic");
    }
  }
  s.ams.vtPresent=true; snprintf(s.ams.vtType,sizeof(s.ams.vtType),"PLA");
  // Device page: three printers bound to the account, as the mockup lists them.
  fillRealH3C(previewPrinters[1]);
  fillRealX2D(previewPrinters[2]);
  P4DashboardView v;
  assert(!v.showCamera);
  assert(previewGesture(v, s, p4ui::Gesture::Tap,
                            {p4ui::CLOCK_STANDBY_X, 38}) == P4Action::ClockStandby);
  assert(v.page == -1);
  {
    bool live=false,chosen=false; uint32_t seen=0;
    followP4CameraDefault(live,chosen,seen,1,false);
    assert(!live&&seen==1);
    followP4CameraDefault(live,chosen,seen,2,true);
    assert(live);
    chosen=true; live=false;
    followP4CameraDefault(live,chosen,seen,3,true);
    assert(!live);
  }
  // The remaining preview cases exercise both manually selected images.
  v.showCamera = true;
  lgfx::LGFX_Sprite frame; frame.setColorDepth(16); frame.createSprite(1024,600);
  auto saveFrame=[&](const char* name) {
    std::ofstream out(output+"/"+name+".ppm",std::ios::binary);
    out<<"P6\n1024 600\n255\n";
    std::vector<lgfx::bgr888_t> row(1024);
    for(int y=0;y<600;++y) { frame.readRectRGB(0,y,1024,1,row.data()); out.write(reinterpret_cast<char*>(row.data()),row.size()*3); }
  };
  auto render=[&](const char* name) {
    // Keep the account list in step with the slot being drawn: the device page
    // marks the current printer by serial, and slot 0 is always this one.
    previewPrinters[0] = p;
    drawP4Dashboard(frame,p,v,1792937760,"192.0.2.30",true);
    saveFrame(name);
  };
  using namespace p4ui;
  p4UiSettings.netSettings.use24h = false;
  render("dashboard-12h");
  frame.fillScreen(0);
  drawP4ClockPrintStatus(frame,p,1792937760);
  saveFrame("clock-print-12h");
  p4UiSettings.netSettings.use24h = true;
  snprintf(p4UiSettings.gaugeLabels.bed,sizeof(p4UiSettings.gaugeLabels.bed),"Łóżko");
  render("custom-label");
  p4UiSettings.gaugeLabels.bed[0] = 0;
  render("dashboard-camera");
  {
    // Exercise the real LovyanGFX clipping path used on the panel. A sequence
    // of partial copies must match a full frame at either display rotation.
    for (int rotation : {0, 2}) {
      lgfx::LGFX_Sprite panel;
      panel.setColorDepth(16); assert(panel.createSprite(1024,600));
      panel.setRotation(rotation);
      frame.pushSprite(&panel, 0, 0);
      const auto* pixels = static_cast<const uint16_t*>(frame.getBuffer());
      std::vector<uint16_t> old(pixels, pixels + 1024 * 600);
      auto verify = [&] {
        pixels = static_cast<const uint16_t*>(frame.getBuffer());
        p4FrameDamage(old.data(), pixels, 1024, 600, [&](int x, int y, int w, int h) {
          panel.setClipRect(x, y, w, h);
          frame.pushSprite(&panel, 0, 0);
        });
        panel.clearClipRect();
        for (int y = 0; y < 600; ++y) for (int x = 0; x < 1024; ++x)
          assert(panel.readPixel(x, y) == frame.readPixel(x, y));
        std::copy_n(pixels, old.size(), old.begin());
      };
      s.progress = 53; s.bedTemp = 61; v.showCamera = false;
      drawP4Dashboard(frame,p,v,1792937820,"192.0.2.30",true,320);
      verify();
      s.progress = 52; s.bedTemp = 60; v.showCamera = true;
      drawP4Dashboard(frame,p,v,1792937760,"192.0.2.30",true);
      verify();
      panel.deleteSprite();
    }
  }
  std::vector<uint16_t> cameraPage(1024 * 600);
  frame.readRect(0, 0, 1024, 600, cameraPage.data());
  previewGesture(v, s, p4ui::Gesture::Tap, {180, 200});
  assert(v.page == -1 && !v.showCamera);
  render("dashboard-printer");
  std::vector<uint16_t> printerPage(1024 * 600);
  frame.readRect(0, 0, 1024, 600, printerPage.data());
  size_t outsideDifferences = 0;
  for (int y = 0; y < 600; ++y) for (int x = 0; x < 1024; ++x) {
    const bool picture = x >= IMAGE_X && x < IMAGE_X + IMAGE_W &&
                         y >= IMAGE_Y && y <= IMAGE_DOTS_Y + 5;
    const bool dots = y >= IMAGE_DOTS_Y - 5 && y <= IMAGE_DOTS_Y + 5;
    const bool timing = x >= IMAGE_X && x < IMAGE_X + IMAGE_W &&
                        y >= IMAGE_META_Y - 12 && y < IMAGE_META_Y + 12;
    if (!picture && !dots && !timing && cameraPage[y * 1024 + x] != printerPage[y * 1024 + x]) {
      if (++outsideDifferences < 5)
        std::fprintf(stderr, "Unexpected image-switch change at %d,%d\n", x, y);
    }
  }
  assert(outsideDifferences == 0);
  previewGesture(v, s, p4ui::Gesture::Tap, {180, 200});
  assert(v.showCamera);
  // Gestures are scoped to the rectangle where they began. A swipe-like tap
  // on the carousel must never switch AMS or latch its manual-page override.
  const auto originalAmsPage = v.amsPage;
  previewGesture(v,s,Gesture::Left,{180,200});
  assert(!v.showCamera && v.amsPage==originalAmsPage && !v.amsManual);
  previewGesture(v,s,Gesture::Right,{180,200});
  assert(v.showCamera && v.amsPage==originalAmsPage && !v.amsManual);
  previewGesture(v,s,Gesture::Left,{180,PANEL_NETWORK_Y});
  assert(v.showCamera && v.amsPage==originalAmsPage && !v.amsManual);
  previewGesture(v,s,Gesture::Left,{600,180});
  assert(v.showCamera && v.amsPage==originalAmsPage && !v.amsManual);
  const auto gradientA = p4ui::p4ProgressPixel(0, 340, 300, 0x65d9);
  const auto gradientB = p4ui::p4ProgressPixel(339, 340, 300, 0x65d9);
  assert(gradientA != gradientB);
  assert(p4ui::p4ProgressPixel(0, 340, 300, 0x65d9) ==
         p4ui::p4ProgressPixel(0, 340, 1500, 0x65d9));
  s.stgCur=1;
  snprintf(s.subtaskName,sizeof(s.subtaskName),"像素风可堆叠大容量收纳箱桌面整理器加长任务名称");
  render("title-stage");
  s.stgCur=0;
  snprintf(s.subtaskName,sizeof(s.subtaskName),"像素风可堆叠大容量收纳箱");
  render("title-full");
  const int untouched = frame.readPixel(346, 96);
  drawP4Progress(frame,p4ui::CONTENT,p4ui::PROGRESS_Y,p4ui::RIGHT-p4ui::CONTENT,52,300,accentP4(p.state));
  assert(frame.readPixel(400,p4ui::PROGRESS_Y+3) != frame.readPixel(600,p4ui::PROGRESS_Y+3));
  assert(frame.readPixel(346,96) == untouched);
  frame.setFont(cachedFont(FONT_P4_PROGRESS));
  assert(frame.textWidth("100")<235); frame.setFont(nullptr);
  s.progress=100; render("progress-100"); s.progress=52;
  // Navigation tests execute the same hit targets used by the firmware.
  s.ams.activeTray=5;followP4ActiveAms(v,s.ams);assert(v.amsPage==1&&!v.amsManual);
  s.ams.activeTray=0;followP4ActiveAms(v,s.ams);assert(v.amsPage==0);
  previewGesture(v,s,Gesture::Left,{600,450}); assert(v.amsPage==1); render("ams-zero-humidity");
  // Unknown remain still shows a clean colour block: the filament is known,
  // only its measurement is missing. No "?" painted on the spool (app parity).
  s.ams.trays[4].remain=-1; render("ams-unknown-remain"); s.ams.trays[4].remain=91;
  followP4ActiveAms(v,s.ams);assert(v.amsPage==1&&v.amsManual);
  assert(v.showCamera);
  previewGesture(v,s,Gesture::Tap,{500,180}); assert(v.page==-1);
  previewGesture(v,s,Gesture::Tap,{500,500}); assert(v.page==1 && v.amsPage==1);
  previewGesture(v,s,Gesture::Tap,{924,38}); assert(v.page==-1);
  previewGesture(v,s,Gesture::Tap,{180,200}); assert(v.page==-1&&!v.showCamera);
  previewGesture(v,s,Gesture::Tap,{180,200}); assert(v.page==-1&&v.showCamera);
  previewGesture(v,s,Gesture::Tap,{924,38}); assert(v.page==0); render("detail-job");
  previewGesture(v,s,Gesture::Tap,{370,110}); assert(v.page==1); render("detail-filament");
  previewGesture(v,s,Gesture::Left,{600,450}); assert(v.amsPage==2); render("external-spool");
  previewGesture(v,s,Gesture::Tap,{600,110}); assert(v.page==2); render("detail-device");
  // Fifth tab: the live view the mockup keeps for camera printers only.
  previewGesture(v,s,Gesture::Tap,{894,110}); assert(v.page==5); render("detail-monitor");
  previewGesture(v,s,Gesture::Tap,{100,110}); assert(v.page==0);
  previewGesture(v,s,Gesture::Tap,{840,110}); assert(v.page==3); render("detail-alerts-empty");
  p4UiSettings.dispSettings.hmsEnabled=true;
  s.printError=0x03008007; s.hmsCount=3;
  s.hms[0]={0x03001a00,0x00020002}; s.hms[1]=s.hms[0]; s.hms[2]=s.hms[0];
  render("detail-alerts");
  previewGesture(v,s,Gesture::Up,{600,450}); assert(v.alertOffset==2);
  previewGesture(v,s,Gesture::Tap,{980,35}); assert(v.page==4); render("settings");
  previewGesture(v,s,Gesture::Tap,{1000,38}); assert(v.page==4);
  previewGesture(v,s,Gesture::Tap,{1023,38}); assert(v.page==4);
  previewGesture(v,s,Gesture::Tap,{955,38}); assert(v.page==4);
  v.page=-1;
  previewGesture(v,s,Gesture::Tap,{949,38}); assert(v.page==0);
  previewGesture(v,s,Gesture::Tap,{1000,38}); assert(v.page==4);
  previewGesture(v,s,Gesture::Tap,{949,38}); assert(v.page==-1);
  v.page=4;
  previewGesture(v,s,Gesture::Tap,{924,35}); assert(v.page==-1);
  previewGesture(v,s,Gesture::Tap,{924,35}); assert(v.page==0);
  previewGesture(v,s,Gesture::Tap,{924,35}); assert(v.page==-1);
  render("alert-badge");   // main page still carrying the alert state above
  {
    // rgb(0xff,0xc1,0x7e) ORANGE, rgb(0xf0,0x80,0x80) RED — a stopped-print
    // error dots red, an HMS fault amber. The old inline badge painted text
    // here; only the header icon dot may carry either colour now.
    constexpr uint16_t kOrange = 0xfe0f, kRed = 0xf410;
    bool dotSeen = false;
    for (int y = 16; y <= 38; ++y) for (int x = 916; x <= 944; ++x) {
      const uint16_t px = frame.readPixel(x, y);
      if (px == kOrange || px == kRed) { dotSeen = true; break; }
    }
    assert(dotSeen && "alert dot missing on the info icon");
    for (int y = 106; y <= 140; ++y) for (int x = 870; x <= 1004; ++x) {
      const uint16_t px = frame.readPixel(x, y);
      assert((px != kOrange && px != kRed) && "inline alert badge is back");
    }
  }
  s.connected=false; render("offline");
  s={}; snprintf(s.subtaskName,sizeof(s.subtaskName),"超长中文任务名称用于验证边界不会覆盖右侧信息或超出屏幕显示范围"); render("unknown-data");
  s.connected=true; s.gcodeStateId=GCODE_IDLE; s.ams.unitCount=6; s.ams.trayUnitCount=4;
  for(int i=0;i<6;++i) { s.ams.units[i].present=true; s.ams.units[i].id=i<4?i:128+i-4; }
  v.amsPage=5; render("overflow-ams-ht");
  snprintf(p.config.serial,sizeof(p.config.serial),"039-DEMO"); render("a1-idle");
  // A2L (26A): single nozzle, no chamber gauge, single fan gauge, AMS lite trays.
  snprintf(p.config.serial,sizeof(p.config.serial),"26A-DEMO");
  v={}; s={};
  s.connected=s.printing=true; s.activeNozzle=0;
  s.gcodeStateId=GCODE_RUNNING; s.progress=47; s.remainingMinutes=191;
  s.layerNum=96; s.totalLayers=205; s.p4Known=0xffffffff;
  s.nozzleTemp=220; s.nozzleTarget=220; s.bedTemp=s.bedTarget=60;
  s.wifiSignal=-55; s.speedLevel=1; s.coolingFanPct=70;
  s.nozzleDiameter=.4f; snprintf(s.nozzleType,sizeof(s.nozzleType),"stainless_steel");
  snprintf(s.subtaskName,sizeof(s.subtaskName),"桌面收纳盒 v3");
  s.ams.present=true; s.ams.unitCount=s.ams.trayUnitCount=1;
  s.ams.units[0].present=true; s.ams.units[0].id=0; s.ams.units[0].trayCount=4;
  s.ams.units[0].temp=28; s.ams.units[0].humidityRawKnown=true; s.ams.units[0].humidityRaw=12;
  for(int j=0;j<4;++j) {
    auto& t=s.ams.trays[j]; t.present=true; t.colorRgb565=colors[j]; t.remain=remains[j];
    snprintf(t.type,sizeof(t.type),"%s",j==1?"PLA Basic":"PETG Basic");
  }
  s.ams.activeTray=0;
  render("a2l-dashboard");
  v.page=1; render("a2l-detail"); v.page=2; render("a2l-device");
  v={};
  {
    // State filled from cloud-capture/*.json by gen_real_scenes.py, so these
    // frames show what the printers actually reported, not invented numbers.
    const PrinterSlot saved = p;
    const auto shoot = [&](void (*fill)(PrinterSlot&), const char* name) {
      p = saved;
      p.state = BambuState{};
      fill(p);
      render(name);
    };
    shoot(fillRealA2L, "real-a2l");
    shoot(fillRealH3C, "real-h3c");
    shoot(fillRealX2D, "real-x2d");
    // The H3C feeds nine trays from one unit, which the firmware splits into
    // three pages; page three is the only one that proves tray 9 lands alone.
    v = {};
    p = saved; p.state = BambuState{}; fillRealH3C(p);
    v.amsPage = 2; render("real-h3c-ams3");
    v.amsPage = 1; render("real-h3c-ams2");
    v = {};
    p = saved;
  }
  snprintf(p.config.serial,sizeof(p.config.serial),"32X-DEMO");
  s.ams = {}; s.ams.present = true; s.ams.unitCount = s.ams.trayUnitCount = 3;
  for (unsigned i = 0; i < 3; ++i) {
    auto& unit = s.ams.units[i];
    unit.present = true; unit.id = 32; unit.trayBase = 4*i; unit.trayCount = i == 2 ? 1 : 4;
  }
  s.ams.trays[8].present = true; s.ams.trays[8].remain = 55; s.ams.trays[8].weightG = 750;
  snprintf(s.ams.trays[8].type, sizeof(s.ams.trays[8].type), "PLA");
  p4UiSettings.dispSettings.amsGrams = true;
  assert(filamentGramsLeft(55,750) == 413 && filamentGramsLeft(-1,750) < 0 && filamentGramsLeft(55,0) < 0);
  s.ams.activeTray=8; v={}; followP4ActiveAms(v,s.ams); assert(v.amsPage==2);
  render("ams-3h-tray-nine");
  previewGesture(v,s,Gesture::Tap,{500,500}); assert(v.page==1 && v.amsPage==2);
  render("ams-3h-detail");
  frame.setFont(nullptr); frame.deleteSprite(); releaseCachedFonts();
}
