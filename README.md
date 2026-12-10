# XIYUANBambu

面向 **Waveshare ESP32-P4-WIFI6-Touch-LCD-7B** 的 Bambu Lab 打印机触控看板固件。
1024 × 600 原生 DSI 屏，看打印进度、AMS 耗材、四温区与云端实景，支持简体中文 / English。

当前版本 **V0.1**。设备在联网后会自己到本仓库的 Releases 检查新版本，门户里一键升级。

> 本项目基于 [kuaner/BambuHelper](https://github.com/kuaner/BambuHelper) 的 P4 分支演进，
> 保留上游 MIT 许可与署名（见 `LICENSE`、`docs/README-bambuhelper-original.md`）。
> 看板只做**状态显示**：不切片、不控制打印、不提供摄像头直播。

## 支持范围

### 固件变体（一张板子只刷一个）

| 变体 | 屏幕 | 云端实景 | 说明 |
|---|---|---|---|
| `ws_p4_lcd_7b` | 7" 1024×600 | — | 量产 P4 硅片，基础版 |
| `ws_p4_lcd_7b_rev1` | 7" 1024×600 | — | Rev1 硬件（无相机 TLS） |
| `ws_p4_lcd_7b_camera` | 7" 1024×600 | 有 | 量产 P4 + 云端快照 |
| `ws_p4_lcd_7b_rev1_camera` | 7" 1024×600 | 有 | Rev1 + 云端快照 |

### 打印机（最多同时绑 4 台，按序列号前 3 位识别）

| 前缀 | 机型 | 前缀 | 机型 |
|---|---|---|---|
| `00M` | X1 Carbon | `094` | H2D |
| `00W` | X1 | `239` | H2D Pro |
| `03W` | X1E | `31B` | H2C |
| `01S` | P1P | `093` | H2S |
| `01P` | P1S | `32X` | H3C |
| `22E` | P2S | `331` | P3C（无插图） |
| `20P` | X2D | `030` / `039` / `26A` | A1 mini / A1 / A2L |

未知前缀也能绑定，显示为 `Bambu Lab`，腔温与风扇按实际上报字段判断。

### AMS

| 型号 | 上报名 | 盘数 | 烘干 |
|---|---|---|---|
| AMS（Gen 1） | `ams/N` | 4 | — |
| AMS 2 Pro | `n3f/N` | 4 | 有 |
| AMS Lite | `ams_f1/N` | 4 | — |
| AMS HT | `n3s/N` | 1 | 有 |
| AMS 3H | id `32` | 9（一页 3×3） | 有 |

限制：最多记录 6 个 AMS 单元，其中只有前 4 组（16 盘）保存料盘的颜色与余量；
第 5、6 组只显示温湿度与烘干倒计时。外挂料盘单独按一路显示。

## 页面

首页（相机 / 无相机两种画法）· 任务 · 耗材 · 设备 · 提醒 · 实时监控（仅相机机型）· 设置 · 待机时钟。
详情页顶部 4–5 个标签，左右滑动切页，齿轮进设置。

## 首次烧录

用 `-full.bin`（已含 bootloader + 分区表 + 应用），从 0x0 整片写入：

```bash
esptool.py --chip esp32p4 -p COM5 -b 460800 write_flash 0x0 \
  XIYUANBambu-ws_p4_lcd_7b_rev1_camera-V0.1-full.bin
```

已在使用旧固件的板子不必整片重刷，直接走 OTA（见下一节）即可，设置全部保留。

## 配网与登录拓竹账号

板子上电后若没有可用 WiFi 凭据，会自己开热点：

- 热点 `BambuHelper-XXXX`，密码 `bambu1234`，门户地址 `http://192.168.4.1`
- 手机连上后（或扫设备设置页的二维码）选 SSID、填密码 → **Save WiFi & Restart**
- 连上路由器后，用新 IP 打开完整设置页 → **Account access** 登录拓竹账号（密码 / 邮箱验证码 / 粘 token），
  或者走**局域网模式**：打印机屏幕读 Access Code，门户填序列号 + 码即可，不需要账号。
- 区域必须与账号一致（大陆账号选 China），否则会出现「登录成功但看不到设备」。

## 升级

**门户（推荐）**：`固件更新 → 在线更新 → Check for Updates` → `Install update`。
页面先问设备（`/api/update`），设备已经查过就直接出结果；手机连不上 GitHub 也不影响。

**设备自己查**：开机约 2 分钟后查一次，之后每 6 小时一次，只读 `releases/latest` 的跳转头，
不占用 API 配额、不在设备上解析 JSON。发现新版时：

- 首页右上**齿轮亮一个橙点**
- 设置页底部显示 `可升级 V0.2`（无新版时显示 `看板固件 V0.1`）

**手动**：门户 `固件更新 → 手动更新` 上传 `-ota.bin`，或 `Boot other slot` 回滚到上一个槽。

## 发版流程（发布 V0.2 时照做）

1. 改 `include/config.h` 里的 `FW_VERSION`，例如 `"V0.2"`。
2. 编四个变体：`pio run -e ws_p4_lcd_7b -e ws_p4_lcd_7b_rev1 -e ws_p4_lcd_7b_rev1_camera -e ws_p4_lcd_7b_camera`
3. 打包：`python tools/package_release.py` → `dist/V0.2/` 里是 8 个 bin + `manifest.json` + `SHA256SUMS`。
4. 在 GitHub 建 Release，**tag 必须是 `V0.2`**，把 `dist/V0.2/` 里的文件全部上传为 asset。

设备按下面的契约拼下载地址，所以**命名不能改**：

```
tag     V0.2
asset   XIYUANBambu-<BOARD_VARIANT>-V0.2-ota.bin
```

- `-ota.bin` = 应用镜像（`firmware.bin`），HTTPUpdate 直接写进空闲 OTA 槽
- `-full.bin` = 整片镜像（`firmware.factory.bin`），只用于首次 USB 烧录

仓库地址、前缀集中在 `include/fw_release.h`，换仓库只改那四行。

## 目录

```
src/           固件源码（display_p4.* 是 P4 看板渲染，fw_update.* 是更新检查）
include/       头文件与生成的资源表（字体、机型插图、门户页面）
boards/        板级 PlatformIO 配置，四个 P4 变体都在 ws_p4_lcd_7b.ini
tools/         构建辅助：p4_preview（PC 端渲染器）、release/package_release、字库与错误表生成
web/           门户前端的 app.js / app.css（构建时 gzip 进固件）
tests/         主机侧单元测试
docs/          P4 硬件、装机、运行时序与相机研究笔记
```

本地预览界面不用板子：`cmake -S tools/p4_preview -B preview-build && cmake --build preview-build`，
再 `./preview-build/p4_preview.exe out zh-CN`，输出 PPM 逐页截图。

## 版本历史

- **V0.1** — 首个公开版本：P4 全页看板、九宫格喷嘴、AMS 3H 一页九盘、云端实景页、
  设备页账号设备列表、GitHub Release 自动更新。

## 许可

MIT，见 `LICENSE`（上游版权归 Rafał Stolarek）。上游说明存档于
`docs/README-bambuhelper-original.md`。
