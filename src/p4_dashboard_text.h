#pragma once
#include "bambu_state.h"
#include "p4_language.h"

namespace p4text {
struct Message {
  const char* en;
  const char* zh;

  constexpr const char* in(P4Language language) const {
    return language == P4Language::SimplifiedChinese ? zh : en;
  }
};

constexpr Message Printer{"Printer", "打印机"};
constexpr Message ReconnectNetwork{"Reconnecting Wi-Fi", "网络重连中"};
constexpr Message ReconnectPrinter{"Reconnecting printer", "打印机重连中"};
constexpr Message WaitingForData{"Waiting for printer data", "等待打印机数据"};
constexpr Message Printing{"Printing", "正在打印"};
constexpr Message Paused{"Paused", "打印已暂停"};
constexpr Message Preparing{"Preparing", "准备打印"};
constexpr Message Finished{"Print complete", "打印完成"};
constexpr Message Stopped{"Print stopped", "打印已停止"};
constexpr Message Ready{"Ready", "已就绪"};
constexpr Message Error{"ERR", "故障"};
constexpr Message Canceled{"CANCELED", "已取消"};
constexpr Message WaitingForJob{"Waiting for a print job", "等待新的打印任务"};
constexpr Message Progress{"Print progress", "完成进度"};
constexpr Message RemainingTime{"Time remaining", "预计剩余"};
constexpr Message CurrentLayer{"Current layer", "当前层数"};
constexpr Message LayerTotal{"of %u", "/ %u 层"};
constexpr Message HoursMinutes{"%uh %02um", "%u小时 %02u分"};
constexpr Message Minutes{"%um", "%u分钟"};
constexpr Message FinishAt{"Finish at %s", "%s 完成"};
constexpr Message ClockFinish{"ETA %s", "预计 %s 完成"};
constexpr Message ClockRemaining{"%s remaining", "预计剩余 %s"};

constexpr Message FetchingImage{"Fetching image", "正在获取实景"};
constexpr Message NoImage{"No image yet", "实景暂未就绪"};
constexpr Message NoCapture{"None yet", "暂无"};
constexpr Message Updating{"Updating", "正在更新"};
constexpr Message Off{"Off", "已关闭"};
constexpr Message WaitNetwork{"Waiting for Wi-Fi", "等待网络"};
constexpr Message WaitPrinter{"Waiting for printer", "等待打印机"};
constexpr Message WaitReady{"Waiting", "等待就绪"};
constexpr Message Soon{"Soon", "即将更新"};
constexpr Message CapturedAt{"Last %s", "获取 %s"};
constexpr Message NextCapture{"Next %s", "下次 %s"};

constexpr Message Network{"Wi-Fi", "网络"};
constexpr Message WifiExcellent{"Excellent", "Wi-Fi 极佳"};
constexpr Message WifiGood{"Good", "Wi-Fi 良好"};
constexpr Message WifiFair{"Fair", "Wi-Fi 一般"};
constexpr Message WifiWeak{"Weak", "Wi-Fi 较弱"};
constexpr Message Speed{"Speed", "速度"};
constexpr Message Silent{"Silent 50%", "静音 50%"};
constexpr Message Standard{"Standard 100%", "标准 100%"};
constexpr Message Sport{"Sport 124%", "运动 124%"};
constexpr Message Ludicrous{"Ludicrous 166%", "狂暴 166%"};
constexpr Message Nozzle{"Nozzle", "喷嘴"};
constexpr Message LeftNozzle{"Nozzle L", "左喷嘴"};
constexpr Message RightNozzle{"Nozzle R", "右喷嘴"};
constexpr Message Bed{"Bed", "热床"};
constexpr Message Chamber{"Chamber", "腔体"};
constexpr Message LiveTemp{"Current temp", "实时温度"};
constexpr Message Unheated{"Not heating", "未加热"};
constexpr Message TargetTemp{"Target %.0f°", "目标 %.0f°"};
constexpr Message HardenedSteel{"Hardened steel", "硬化钢"};
constexpr Message StainlessSteel{"Stainless steel", "不锈钢"};
constexpr Message TungstenCarbide{"Tungsten carbide", "碳化钨"};
constexpr Message NoNozzleType{"Unknown type", "规格未上报"};
// Multi-nozzle grid: one short word per nozzle, drawn in a 100px cell
constexpr Message NozEmpty{"Empty", "空"};
constexpr Message NozLoaded{"Loaded", "有料"};
constexpr Message NozHeating{"Heating", "加热"};
constexpr Message NozAtTemp{"At temp", "到温"};
constexpr Message NozStd{"STd", "STd"};            // standard tip, as the app prints it
constexpr Message NozHighTemp{"TPU 285", "TPU 285"};  // HT01 high-temperature tip
constexpr Message Fans{"Fans", "风扇"};
constexpr Message PartFan{"Part", "部件"};
constexpr Message AuxFan{"Aux", "辅助"};

constexpr Message EmptySlot{"Empty", "空料槽"};
constexpr Message NotReported{"No data", "未上报"};
constexpr Message InUse{"In use", "正在使用"};
constexpr Message Loaded{"Loaded", "已装载"};
constexpr Message Unloaded{"Unloaded", "未装载"};
constexpr Message NoTrayData{"No data", "数据不可用"};
constexpr Message FilamentLeft{"Left", "余量"};
constexpr Message ConnectSpool{"Connect an AMS or external spool to see filament", "连接 AMS 或外挂后显示耗材"};
constexpr Message Drying{" · Drying %um", " · 烘干 %u分"};
constexpr Message DryLabel{"DRY", "烘干"};
constexpr Message ExternalSpool{"External spool", "外挂料架"};
constexpr Message FilamentHint{"Swipe to switch AMS units. A dash means the amount is unknown.", "左右滑动切换 AMS · 未上报的余量保持未知"};
// A nine-tray AMS is one box, not three pages: the whole carousel fits on a
// single 3x3 page, with both climate zones printed side by side.
constexpr Message FilamentGridHint{"All trays of one AMS on this page. Humidity and temperature follow each zone.", "同一 AMS 全部料位 · 温湿度按分区分别给出"};

constexpr Message Settings{"Dashboard settings", "看板设置"};
constexpr Message DisplayNetwork{"Display / network", "显示亮度 / 网络"};
constexpr Message OpenSettings{"Open settings in your browser", "使用浏览器打开看板配置页面"};
constexpr Message ScanQr{"Scan to open settings", "扫描二维码打开配置"};
constexpr Message TouchControls{"Touch controls", "触摸操作"};
constexpr Message TouchHint{"Tap info for details. Tap the image to switch views.", "点顶部信息按钮查看详情，点图片切换实景与机型"};
constexpr Message Printers{"Printers", "多台打印机"};
constexpr Message SwitchPrinter{"Tap the printer name on the dashboard to switch.", "点首页顶部名称切换打印机"};
constexpr Message SettingsHint{"Tap the back arrow to close. Gauges uses full-screen gestures.", "点顶部箭头返回，Gauges 样式使用整屏手势"};
constexpr Message Job{"Job", "任务"};
constexpr Message Filament{"Filament", "耗材"};
constexpr Message Device{"Device", "设备"};
constexpr Message Alerts{"Alerts", "提醒"};
constexpr Message CurrentState{"Status", "当前状态"};
constexpr Message Layers{"Layers", "层数"};
constexpr Message Stage{"Print stage", "打印阶段"};
constexpr Message Plate{"Build plate", "盘号"};
// Detail pages that exist in the browser mockup but were still missing on the
// device: the job page's model card, the account printer list and the fifth
// "live view" tab.
constexpr Message ModelView{"Model preview", "模型图形"};
constexpr Message BoundPrinters{"Printers in this account", "账号下已绑定打印机"};
constexpr Message PrinterRoutes{"%u / %u", "%u / %u 路"};
constexpr Message CurrentTag{"Current", "当前"};
constexpr Message SwitchTag{"Use", "切换"};
constexpr Message DeviceHint{"Tap a row to switch the dashboard to that printer. Add or remove printers from the web page.", "点设备行＝切换为当前并返回首页 · 添加/解绑请在网页端操作"};
constexpr Message Monitor{"Live view", "实时监控"};
constexpr Message FrameNumber{"Frame %u", "第 %u 帧"};
constexpr Message FrameAt{"Captured %s", "抓取 %s"};
constexpr Message FrameEvery{"One frame every %s", "每 %s 一帧"};
constexpr Message SnapshotNote{"Cloud snapshot, not a video stream.", "云端快照，非视频流"};
constexpr Message SnapshotTag{"Snapshot", "云端快照"};
constexpr Message MonitorHint{"Swipe to change tabs · snapshot, not a video stream.", "左右滑动切页 · 快照非视频流"};
constexpr Message MonitorPaused{"Paused", "已暂停"};
constexpr Message MonitorLive{"Live", "实时监控"};
constexpr Message Online{"Online", "在线"};
constexpr Message Offline{"Offline", "离线"};
constexpr Message FirmwareShort{"Firmware", "固件"};
constexpr Message AddOnWeb{"+ Add printers on the web page", "＋ 添加打印机请在网页端操作"};
constexpr Message PrinterModel{"Printer model", "打印机型号"};
constexpr Message PrinterAddress{"Printer address", "打印机地址"};
constexpr Message Connection{"Connection", "连接方式"};
constexpr Message Cloud{"Bambu Cloud", "Bambu 云端"};
constexpr Message Lan{"Local network", "局域网直连"};
constexpr Message WifiSignal{"Wi-Fi signal", "无线信号"};
constexpr Message Door{"Door", "机门状态"};
constexpr Message DoorOpen{"Open", "已打开"};
constexpr Message DoorClosed{"Closed", "已关闭"};
constexpr Message Firmware{"Firmware", "看板固件"};
// Settings footer: the gear dot is the only on-device hint that the release
// check found something newer, so the page it opens has to name it.
constexpr Message UpdateShort{"Update", "可升级"};
constexpr Message NoAlerts{"No printer alerts", "当前没有打印机提醒"};
constexpr Message FutureAlerts{"New printer alerts will appear here.", "后续上报的故障与提醒会显示在这里"};
constexpr Message OfflineAlerts{"Printer offline. Alerts may be out of date.", "连接已断开，提醒状态可能不是最新"};
constexpr Message AlertDetails{"Open the web portal for details.", "查看网页中的完整提醒说明"};
constexpr Message AlertRange{"%u–%u of %u · Swipe up or down for more", "%u–%u / %u · 上下滑动查看更多"};
constexpr Message NavigationHint{"Swipe to change pages. Tap the back arrow to return.", "左右滑动切页，点顶部箭头返回看板"};

inline const char* printState(const BambuState& state, P4Language language, const char* fallback) {
  switch (state.gcodeStateId) {
    case GCODE_RUNNING: return Printing.in(language);
    case GCODE_PAUSE:   return Paused.in(language);
    case GCODE_PREPARE: return Preparing.in(language);
    case GCODE_FINISH:  return Finished.in(language);
    case GCODE_FAILED:  return Stopped.in(language);
    case GCODE_IDLE:    return Ready.in(language);
    default:            return fallback;
  }
}
} // namespace p4text
