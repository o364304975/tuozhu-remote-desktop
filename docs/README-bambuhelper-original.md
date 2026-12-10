# BambuHelper for ESP32-P4

面向 **Waveshare ESP32-P4-WIFI6-Touch-LCD-7B** 的 Bambu Lab 打印机触控看板。
在 1024 × 600 屏幕上查看打印进度、AMS 耗材和定时更新的云端实景。看板支持简体中文和 English。

[下载 v4.2.2 固件](https://github.com/kuaner/BambuHelper/releases/tag/v4.2.2) · [选择芯片版本与刷机方式](#构建与刷机)

这个分支按 P4 的显示、内存和交互需求独立演进，不维护原项目的小屏设备与旧版布局。
打印机状态来自 Bambu Lab MQTT；项目不提供切片、打印控制或摄像头直播功能。

![打印实景与 AMS 实时看板](docs/images/p4-live-dashboard.png)

*Rev1.3 实板的原生 1024 × 600 截图：云端 X2D 实时打印数据、舱内实景和 AMS 状态。*

## 看板语言 / Dashboard language

在设备网页打开 **Print screen → P4 dashboard language / 看板语言**，选择 **简体中文** 或 **English**，点击 **Apply Display Settings**。新安装默认英文，从旧版保留显示配置升级时默认中文。配置备份会保存语言选择，导入没有语言字段的旧备份会保留当前选择。

To switch languages, open **Print screen → P4 dashboard language** in the device web portal, choose **English** or **简体中文**, then click **Apply Display Settings**.

Cards 首页、四个详情页、齿轮设置、独立 AMS 总览和待机时钟的打印信息都会切换语言。打印机名和任务名保留原文，仪表标签优先使用 **Colors** 里的自定义名称。预计完成时间和实景更新时间沿用 **Clock** 的 12/24 小时制。配置网页、传统 Gauges 界面和官方 HMS 故障说明使用上游英文。

## 看板与操作

- **打印概览**：任务名称、大号进度、渐变进度条与移动高光、预计剩余时间、完成时间和当前层数。
- **打印参数**：左右喷嘴、热床和腔体温度，网络、速度、喷嘴规格与三路风扇状态。
- **AMS / 耗材**：四料槽一页，显示耗材颜色、类型、装载状态、余量、温湿度和正在使用的料槽。支持 AMS、AMS HT、AMS 3H（九槽）、AMS 3P（七槽）和外挂耗材。网页可开启克数估算，有线盘重量和余量时显示克数。
- **机型图 / 实景切换**：点击或左右滑动左侧图片区切换；图片框、圆点和下方信息保持固定位置。
- **详情页**：右上角 info 进入任务、耗材、设备、提醒四页；顶部箭头返回。提醒页可上下滑动，详情 60 秒无操作自动返回。
- **AMS 翻页**：点击耗材区进入当前页的耗材详情。默认跟随正在使用的 AMS；点击标题箭头或在右侧耗材区左右滑动后，保持用户选中的页面。
- **多台打印机**：点击首页顶部名称区域切换，支持最多两台同时连接的打印机。
- **看板设置**：齿轮页显示本机配置网址和二维码；网页可修改 Wi-Fi、打印机、显示、亮度及通知设置。Wi-Fi & System 的 Security 可开启自设 PIN 或屏幕一次性 PIN，默认关闭。局域网的 `/status` 保留给只读集成，摄像头配置、诊断、截图和 OTA 需要登录。

没有上报的温度、料槽余量等数据显示为未知，不会把真实 `0` 当成缺省值。AMS 没有数据时，
提示在整个耗材区域内居中显示。

## 云端打印实景

看板可以直接取得当前打印机舱内的一张真实 JPEG，**不需要 Bambu Studio 插件、
电脑截图服务、NAS、视频解码器或 RTSP 转发**。

| 没有实景 / 启动回退 | 已取得当前任务实景 |
| --- | --- |
| ![打印机机型图](docs/images/p4-printer-dashboard.png) | ![云端打印实景](docs/images/p4-live-dashboard.png) |

- 开机尚未取得实景时显示内置机型图，首张当前任务实景到达后自动切换；用户手动选择不被后台刷新覆盖。
- 首页可见且联网时自动刷新，成功后 **5 分钟**一次；失败独立指数退避，保留最后一张有效图片。
- 实景下方显示实际获取时间与下一次更新时间，不将旧图片伪装成刚刚获取。
- 图片按原比例完整缩放，不裁切画面；按打印机序列号、任务和打印盘匹配，避免旧任务图片混入新任务。
- Rev1.3 / pre-v3 和 Rev3.1+ 各有独立的实景固件。此前已在 Rev1.3 看板和中国区 X2D 上实测取图，Rev3.1+ 已通过编译验证。
- 云端实景需要额外的应用签名凭据。它不是仅粘贴 Bambu token 就能使用的公开接口；
  配置接口、字段和开发工具见 [云端实景配置](docs/P4-CAMERA-RESEARCH.md)。不要提交 token、
  私钥、连接票据、NVS 备份或真实腔体图片。

## 架构

P4 版本不把所有工作放进一个 Arduino 主循环。**渲染主循环不发起网络请求、
MQTT、HTTPS 或 NVS 操作**；外部工作由各自后台任务完成，通过完整快照交换状态。

```mermaid
flowchart LR
  subgraph Owners[独立后台任务]
    W[p4_wifi<br/>无线、NTP、网络状态]
    M[bambu_mqtt<br/>TLS、订阅、遥测解析]
    C[p4_cloud<br/>云 API、登录、NVS 提交]
    K[p4_camera<br/>TUTK / DTLS、JPEG 解码]
    H[p4_web<br/>配置网页、OTA、截图 HTTP]
  end
  S[有界 SPSC 快照与命令队列]
  U[主循环<br/>GT911、视图、 framebuffer]
  W --> S
  M --> S
  C --> S
  K --> S
  S --> U
  H <--> S
  H -->|队列 / 快照| C
```

- Wi-Fi、MQTT、云端 API 和实景分别恢复；云端或实景失败不会重建正常的 Wi-Fi。
- SPSC 邮箱只发布完整快照；正在读取的缓冲区不被生产者覆盖，快照读写不互相等待。
  需要可靠顺序的命令使用 FreeRTOS 队列。
- 画面、触摸和视图状态只属于 UI；网页截图在面板绘制完成后复制一帧，不创建持续截图流水线。
- 大图像、网络数据、邮箱槽及可放入外部内存的执行栈使用 PSRAM；**FreeRTOS TCB
  始终使用内部 RAM**。NVS 与 Flash 写入任务的执行栈也保留在内部 RAM。
- 短期 HTTPS 与 TUTK/DTLS 由独立实景任务执行；辅助 TLS 互斥不等待，失败有退避，
  任务名称查询不会阻塞图片显示或触摸。

完整启动、网络恢复、快照、缓冲区所有权与上板验收时序见
[P4 运行时序](docs/P4-RUNTIME-SEQUENCE.md)。

## 硬件与连接

| 项目 | 当前支持 |
| --- | --- |
| 开发板 | Waveshare ESP32-P4-WIFI6-Touch-LCD-7B |
| 显示 / 触摸 | EK79007 MIPI-DSI，1024 × 600 / GT911 |
| 存储 | 32 MB Flash、32 MB PSRAM |
| 无线 | 板载 ESP32-C6，通过 ESP-Hosted / SDIO 连接 |
| 打印机 | 已实测中国区云端 X2D；LAN / Cloud MQTT 代码仍可选，其他型号需实测 |
| 音频 | ES8311 提示音接口已接入，完整通知场景未作为本版验收项 |

microSD、板载摄像头采集、RS485、CAN 和麦克风不属于当前看板功能。无线连接只需刷写 P4，
不要随应用固件重刷 ESP32-C6。

## 构建与刷机

普通看板和下表的云实景版均使用 **Arduino-ESP32 `4.0.0`、ESP-IDF `6.1.1` 和官方配套的 ESP-Hosted `2.13.1`**。无线驱动包含共享 DMA 池释放和 SDIO 接收计数修复。
从源码构建需要 Python 3.10–3.14 和 PlatformIO。云实景版还需要 Git、CMake 和 Ninja 来编译实景客户端使用的 Mbed TLS `3.6.8`。MQTT 和 HTTPS 使用 SDK 自带的 TLS 库。

| 芯片 / 功能 | PlatformIO 环境 | v4.2.2 发布附件 |
| --- | --- | --- |
| Rev1.3 / pre-v3，云端实景 | `ws_p4_lcd_7b_rev1_camera` | [Full.bin](https://github.com/kuaner/BambuHelper/releases/download/v4.2.2/BambuHelper-ws_p4_lcd_7b_rev1_camera-v4.2.2-Full.bin) · [ota.bin](https://github.com/kuaner/BambuHelper/releases/download/v4.2.2/BambuHelper-ws_p4_lcd_7b_rev1_camera-v4.2.2-ota.bin) |
| Rev3.1+，云端实景 | `ws_p4_lcd_7b_camera` | [Full.bin](https://github.com/kuaner/BambuHelper/releases/download/v4.2.2/BambuHelper-ws_p4_lcd_7b_camera-v4.2.2-Full.bin) · [ota.bin](https://github.com/kuaner/BambuHelper/releases/download/v4.2.2/BambuHelper-ws_p4_lcd_7b_camera-v4.2.2-ota.bin) |

可用发布页的校验文件核对下载的镜像。[SHA256SUMS.txt](https://github.com/kuaner/BambuHelper/releases/download/v4.2.2/SHA256SUMS.txt)

正式发布时，在 `main` 更新 `FW_VERSION` 后推送同名 `vX.Y.Z` tag。GitHub Actions 会自动编译两种芯片版本，生成 Full / OTA 与 SHA256 校验文件，并创建 GitHub Release；无需手动上传固件。

```sh
# 本机 Rev1.3：编译、USB 刷写与日志
pio run -e ws_p4_lcd_7b_rev1_camera
pio run -e ws_p4_lcd_7b_rev1_camera -t upload --upload-port /dev/你的串口
pio device monitor -b 115200 --port /dev/你的串口
```

`Full.bin` 用于完整 USB 恢复，从地址 `0x0` 写入；`ota.bin` 用于相同芯片版本、
相同实景构建的手动网页 OTA。**不能跨芯片版本或跨有无实景的构建进行 OTA。**
**`Full.bin` 覆盖 NVS，会清除 Wi-Fi、账号和实景设置**，即使没有指定整片擦除。
OTA 当前不是无人值守升级；已验证的保留 NVS 的 USB 更新是上面的 PlatformIO 分段烧录，
且要求分区布局兼容。刷机不需要擦除整片 Flash。

本版不包含上游 Web Flasher 或其他设备镜像。详细引脚、镜像地址、分区与硬件限制见
[P4 硬件说明](docs/ESP32-P4-7B.md)。下载校验、首次配网和保留配置的升级步骤见
[P4 安装与配网指南](docs/P4-INSTALL-AND-PROVISION.md)。

## 验证与诊断

```sh
python3 -m unittest discover -s tests -v
cmake -S tools/p4_preview -B .cache/p4-preview-build
cmake --build .cache/p4-preview-build -j 4
.cache/p4-preview-build/p4_preview .cache/p4-preview
```

HMS 提醒按当前打印机的机型筛选和查找说明。X2D 会滤掉换料阻力的常驻提示，X1 Carbon 保留同一码。

设备网页提供只读诊断：`/status`、`/debug`、`/camera/status`，以及按需生成一帧的
`/screen.bmp?scale=1`。桌面预览使用合成数据；`docs/images/` 中的看板图来自真实设备截图。

`v4.2.1` 已更新无线驱动。看板掉线后先重新连接，关联后给 DHCP 留出 30 秒。持续离线时会先尝试重启 C6 无线驱动。如果最终触发整机兜底重启，可在 `/debug` 查看当时的尝试次数和内存余量。
在 Rev1.3 实板上，用诊断构建主动断开看板的 Wi-Fi 后，4.15 秒重新取得 IPv4。随后触发 C6 的 STA 驱动重启，4.41 秒再次取得 IPv4。两次恢复期间看板持续运行。路由器持续不可用及长时间运行仍待验证。
实测后已保留配置刷入 `v4.2.1` 正式源码构建，四段写入及新应用启动记录均已核实。

`v4.2.2` 收紧了整机重启条件。路由器关闭、密码错误或 DHCP 长时间没有分配地址时，看板持续退避重连。尝试重启 C6 的 STA 驱动后，只有两次独立的控制查询都确认驱动异常，应用才会重启看板。
[无线恢复与诊断](docs/P4-INSTALL-AND-PROVISION.md#等待网络与自动重启)

已用合成数据分别渲染 24 张英文和 24 张简体中文看板画面，覆盖自定义仪表标签和 12/24 小时制。实板切换语言和重启后恢复选择仍待实测。

此前在 Rev1.3 已实测 USB 刷入、Wi-Fi、中国区 MQTT、触控、AMS、云端实景、机型图回退和
5 分钟刷新计划。Rev3.1+ 只进行编译验证。双打印机、LAN 摄像头和通知音仍待实测。

## 来源与许可

项目最初基于 [Keralots/BambuHelper](https://github.com/Keralots/BambuHelper)，当前分支的
P4 看板、云端实景与运行时架构独立维护。界面构图参考所有者认可的 BambuDroid 设计。

上游 BambuHelper 代码的 MIT 声明见 [LICENSE](LICENSE)。
Bambu Studio 打印机图片及 `lib/BambuTUTK` 传输模块使用 AGPL-3.0；包含该模块的固件
须遵守对应许可。Noto Sans SC 字体使用 SIL OFL，耗材图形保留 ISC 许可。来源与完整声明见
[assets/p4/NOTICE.md](assets/p4/NOTICE.md)、[lib/BambuTUTK/NOTICE.md](lib/BambuTUTK/NOTICE.md)
和 [docs/licenses/](docs/licenses/)。
