# Waveshare ESP32-P4-WIFI6-Touch-LCD-7B

本适配针对微雪 **7B / EK79007 1024×600** 开发板，32 MB Flash、32 MB PSRAM、
GT911 触摸，以及通过 SDIO 连接的 ESP32-C6 无线协处理器。
本分支只维护这一硬件目标，不维护原项目的小屏设备。项目入口与真实界面截图见
[README](../README.md)。

## 编译与烧录

使用 Python 3.10–3.14 和 PlatformIO。Rev1.3 和 Rev3.1+ 的普通版及云实景版均固定 pioarduino `61.04.00`、Arduino-ESP32 `4.0.0` 和 ESP-IDF `6.1.1`，并链接对应芯片官方预编译库中的 ESP-Hosted `2.13.1`。

实景版还需要 Git、CMake 和 Ninja。首次构建时 PlatformIO 获取固定版本的 Mbed TLS `3.6.8`，以独立的符号名称编译实景客户端依赖的接口。MQTT 和 HTTPS 使用 SDK 自带的 Mbed TLS 4。

本机全局 `pio` 若使用 Python 3.15，可在项目内使用独立环境：

```sh
python3.14 -m venv .pio-core/venv
.pio-core/venv/bin/python -m pip install platformio
source .pio-core/venv/bin/activate
```

| 实际芯片版本 | 构建环境 | 说明 |
| --- | --- | --- |
| Rev3.1 及以上 | `ws_p4_lcd_7b_camera` | production P4 库，云端实景 |
| Rev1.3 / pre-v3 | `ws_p4_lcd_7b_rev1_camera` | `esp32p4_es` 库，云端实景 |

请先按实际芯片版本选择环境。厂商特别说明：菜单中的 post-v3 不代表恰好 Rev3.0
的样片能运行 production 库；编译成功不能替代芯片版本检查。

```sh
pio run -e ws_p4_lcd_7b_camera
pio run -e ws_p4_lcd_7b_camera -t upload --upload-port /dev/你的串口
pio device monitor -b 115200 --port /dev/你的串口
```

Rev1.3 将上述环境名称替换为 `ws_p4_lcd_7b_rev1_camera`。串口按本机实际设备修改，
板载 USB-Serial/JTAG 可用于分段烧录。Rev1.3 云实景版的 Arduino 日志和 Improv 配网走 UART0（板载 USB 转串口），其余三个构建走原生 USB-Serial/JTAG。

生成可分发的固件：

```sh
python merge_bins.py --board ws_p4_lcd_7b_camera
# Rev1.3:
python merge_bins.py --board ws_p4_lcd_7b_rev1_camera
```

输出位于 `firmware/<版本>/`：`Full.bin` 是从地址 `0x0` 写入的完整镜像，
其中 P4 bootloader 在 **`0x2000`**，分区表在 `0x8000`，应用在 `0x10000`。
合并镜像的填充覆盖了 `0x9000–0xDFFF` 的 NVS；写入 `Full.bin` 会清除 Wi-Fi、
账号和实景设置，即使不使用 `--erase-all`。请先准备好重新配网和导入凭据。
`ota.bin` 仅用于已安装对应板型固件的手动 OTA 上传。
两个芯片版本使用不同的固件文件名和板型标识，更新时保持所选环境一致。
GitHub 的 P4 Release 分别附上两个芯片版本的 `Full.bin` 与 `ota.bin`。
P4 使用对应实景构建的 `ota.bin` 手动更新；不能跨芯片版本或跨有无实景的构建 OTA。
当前已经验证的保留 NVS 的更新路径是上面的 PlatformIO USB 分段刷写，且要求分区布局兼容；
不宣称 OTA 全流程已实测。具体下载、校验、安装和 macOS 数据导入见
[P4 安装与凭据操作指南](P4-INSTALL-AND-PROVISION.md)。

32 MB 分区表包含两个 13 MB OTA 槽和剩余的数据分区。首次安装或切换分区表时使用
USB 完整烧录。此板型尚未加入网页烧录器，自动在线更新未开启。

## 已接入功能

- EK79007 MIPI-DSI：双 lane、1000 Mbit/s、52 MHz DPI 时钟，HSYNC 10/160/160，
  VSYNC 1/23/12。显示由原生 RGB565 PSRAM framebuffer 驱动，按更新区域回写缓存。
- 原生 1024×600 横屏仪表盘：六个仪表、大字体、配网页、打印状态、时钟与 HMS。
  面板安装方向默认补偿 180°；设置中的 0° 是补偿后的默认方向，180° 再翻转一次。
  导入配置中的 90° / 270° 会归一到横屏。
- GT911：I2C SDA=7 / SCL=8，轮询 `0x5D`，兼容 `0x14` 地址；不驱动 INT/RST。
  沿用现有点击、长按和唤醒手势。
- 背光：GPIO32，低电平有效，5 kHz PWM，支持亮度、夜间模式和灭屏。
- ESP32-C6 Wi-Fi：由 Arduino 的 ESP-Hosted 提供，保留原有热点配网、Improv、
  MQTT、云登录和网页配置流程。
- ES8311 扬声器：I2C `0x18`，MCLK=13、BCLK=12、LRCK=10、DOUT=9，功放使能=53。
  使用现有声音通知设置。
- LED / 外接按钮 / GPIO 蜂鸣器：默认不分配 GPIO，并对用户配置和已有 NVS 中的
  引脚进行检查，保护屏幕、音频、无线、USB、启动和存储接口。

无线 SDIO 引脚为 CLK=18、CMD=19、D0=14、D1=15、D2=16、D3=17、C6 reset=54。
正常安装只烧录 P4，C6 保留现有出厂固件，无需预先修改或重刷。此次适配没有修改
C6 固件，普通 P4 应用烧录也不会更新 C6。当前尚无实板日志表明需要更新 C6；
如果实际出现无线初始化失败，再根据 ESP-Hosted 连接/版本日志排查兼容性。

## 显示与触摸操作

- 默认 Cards 采用与 BambuDroid 安卓应用一致的构图：左侧浅色打印机面板；右侧任务名、
  大进度、剩余时间、层数、温度；底部两行 AMS。顶部依次显示名称、型号与看板自身 IP。
  首页、待机和完成状态使用同一布局。网页 **Print screen → P4 dashboard language / 看板语言** 可切换英文和简体中文，点击 **Apply Display Settings** 后生效。P4 Sans 支持常用中文及上游支持的欧洲字符，打印机名、任务名和自定义仪表标签可混排。
- 点顶部信息按钮进入或退出详情；普通点击不会误进入详情。
  详情顶部提供任务 / 耗材 / 设备 / 提醒四页；点标签切页，左右滑动也可切页。
  耗材详情内左右滑动切换 AMS；提醒页上下滑动查看更多。顶部返回箭头回首页，
  详情 60 秒无操作自动返回。首页出现提醒时可点“提醒”直接查看。
- 首页 AMS 标题右侧箭头或在右侧耗材区域左右滑动切换 AMS 组；左侧图片的手势只切图。
  默认跟随正在使用的 AMS，手动切换后保持正在查看的组。
  支持 AMS HT、外挂和超过四组 AMS 的已存储信息；没有上报/保存的料槽数据明确显示未知。
  余量只显示真实百分比，不假设整卷重量。有效 0% 湿度正常显示。
- 点顶部名称区域切换已配置的打印机；Wi-Fi 与 MQTT 在各自后台任务中自动恢复；
  齿轮打开配置入口，显示本机网址及二维码，继续使用现有网页修改网络、亮度与样式。
  触摸释放时执行操作；多指、总线错误、超时触点及唤醒触摸不会变成页面点击。
- 网页 Print screen 仍可选择 Gauges；六/八仪表、AMS 总览及可配置的整屏手势继续可用。
  网页的 Switch device status / AMS page 仍打开完整 AMS 总览。
- 喷嘴、热床、腔温和风扇区分“未上报”与真实的 0；双喷嘴规格按挤出机 id 缓存，
  增量上报不清空另一侧。新看板使用 PSRAM 帧缓存及静态图片缓存，重复数据不会重绘整屏。
- 不下载云端模型图。开机尚未取得实景时显示内置机型图，首张当前任务实景到达后
  自动切换；点击图片区可手动切换机型图与实景。两张图保持同一显示框，不裁切实景。
  实景解码和任务名查询由独立工作线程处理，失败不会清空已成功图片。
- P4 当前支持最多两个打印机连接；不维护旧项目的四 TLS 连接与模型缩略图工作线程。
- 进度条使用青绿渐变和局部移动高光，只更新该小条带，不刷新整屏。
  当前实景功能直接通过云端 TUTK 文件通道抓图，不依赖电脑或 NAS。
  协议、配置和边界见 [云端实景说明](P4-CAMERA-RESEARCH.md)。
- 截图接口支持完整 1024×600；慢速网络可用 `/screen.bmp?scale=3` 获取完整画面的缩小预览，
  或 `/screen.bmp?header=1` 获取原分辨率标题区域，避免完整 BMP 传输超时。
  `/debug` 提供触摸坐标、帧数、按压/读错误计数、看板页面及可用 PSRAM。

microSD、板载摄像头采集、麦克风、RS485 和 CAN 没有对应的 BambuHelper 业务功能。

### 新看板预览（合成数据）

![P4 安卓风格看板](images/p4-dashboard-demo.png)

上图由固件实际 C++ 绘图代码、同一字库和 PNG 解码器在桌面生成，使用合成数据。
复现方式见 [native preview](../tools/p4_preview/README.md)。

2026-10-26 在 Rev1.3 实板烧录验证新看板，云端打印数据恢复，设置与返回由用户点击确认。
GT911 原始坐标在默认方向已与画面一致；仅用户设置 180° 时翻转坐标。
顶部显示看板自身 IP，名称、型号和 IP 使用相同 24px 字体并共用垂直中轴；
打印机 IP 保留在设备详情页。进度数字使用 112px 字体，顶端与右侧指标标签对齐，
其余数值行、说明行和温度行采用统一水平中轴。左侧固定为网络 / 速度 / 喷嘴 / 风扇，
四行间距 42px，标签和值使用同一套 20px 字体；喷嘴直径与材质合并在同一行。
左侧图片使用 294×236 固定区域，圆点与下方信息的位置不随图片切换改变；
实景完整缩放居中，留白与卡片共用同一底色。实景下方显示实际获取时间与下一次
刷新计划（同一行、20px 字号、精确到秒）；抓取中或等待网络时显示对应状态，不能把旧图标成刚获取。
实景使用该区域内固定的 16:9 窗口，时间行紧邻画面下缘；其他源图比例完整缩放到
该窗口，时间文字不会遮挡图像。图片、时间和圆点的调整不改变下方四行信息坐标。
正常实景刷新间隔为 5 分钟，失败仍独立指数退避。
实机截图用于核对标题/IP 对齐和布局。AMS 无数据时提示在整个耗材区域内居中。
AMS 标题与上下内容按实际字形边界保留相同空白，不受中英文不同字体的行高影响。
首页第二行耗材向上收紧，底部留白与左侧打印机面板一致。

112px VLW 字体的绘制会在栈上临时分配整块字形位图；实板首次收到打印数据后曾触发
8KB `loopTask` 栈保护。P4 单独将主循环栈配置为 24KB，其他板型保持原值。
`/debug` 的 `loop_stack_min_bytes` 是 ESP-IDF 返回的历史最小剩余栈字节数，用于实板验证余量。

## 中国区云配置

实板已使用 `bambulab.cn` 登录 Cookie 中的 `token` 值连接中国区云端；仅填写该字段的值，
不要粘贴整段 Cookie。区域选择 China/CN。使用 My printers 返回的序列号，避免手工漏字：
MQTT 连接成功仅证明已登录云端，不代表所订阅的序列号正确。当前 API 使用中国区域名，
MQTT 为 `cn.mqtt.bambulab.com:8883`。

## 验证边界

已在 Rev1.3 实板验证屏幕、180° 方向、Wi-Fi、中国区 MQTT 实时打印数据与 GT911 按压事件，以及两台 AMS 2 的准确湿度（包含 0%）。
Cards、AMS 总览、料槽条和截图按实板渲染结果检查。生产版芯片环境另做编译验证。
当前只有一台云端 X2D 可供测试；双打印机、LAN 摄像头、通知音与 OTA 的完整运行流程
仍需对应设备或场景验证，不能把编译通过等同于这些场景全部实测。
若点屏初始化失败，固件会关闭背光并在串口报告失败步骤，避免继续访问空 framebuffer。

配置测试使用 `python -m unittest discover -s tests`，覆盖 OTA 分区边界、P4 ROM
bootloader 地址、保留 GPIO、屏幕旋转、GT911 坐标读取/错误/超时、多指取消、滑动与
唤醒抑制、AMS 零值与增量合并、喷嘴规格按 id 合并。桌面预览另验证页面命中与渲染。

后续网络/渲染解耦版本已拆分 Wi-Fi、MQTT、云存储/HTTPS、实景与网页工作线程，
主循环只合成完整快照、处理触摸和绘制；不会直接发起网络请求。`/screen.bmp`
只有收到网页请求时才抓一帧，不再周期性重复渲染。主机并发测试和桌面渲染验证已通过。
2026-10-27 在 Rev1 实板验证了中国区云端 MQTT 与 TUTK 实景同时工作、实景连续刷新、
任务名称查询和配置保存；抓图期间 MQTT 持续接收数据，配置写入不再触发 Flash 栈断言。
SDIO 接收缓冲和大块 TLS 缓冲按缓存行对齐放入 PSRAM，保留内部 DMA 内存。
启动、恢复、快照与大图缓冲的时序约束见 [P4 运行时序](P4-RUNTIME-SEQUENCE.md)。
本轮尚未进行真实断网/恢复和长时间运行验证，不把上述取图成功记录等同于所有恢复场景通过。

P4 新字体与机型图片只链接到两个 P4 环境；各自仍须使用对应芯片版本的固件。
素材、字体来源和许可证见 [assets/p4/NOTICE.md](../assets/p4/NOTICE.md)。

引脚和时序来自用户提供的厂商资料库：
`examples/arduino/libraries/displays/displays_config.h`、
`examples/arduino/libraries/GFX_Library_for_Arduino/src/databus/Arduino_ESP32DSIPanel.cpp`、
`examples/arduino/examples/09_Audio_Playback/` 和 `examples/arduino/README_ZH.md`。
另见[微雪官方文档](https://docs.waveshare.net/ESP32-P4-WIFI6-Touch-LCD-7B/)
、[pioarduino 61.04.00](https://github.com/pioarduino/platform-espressif32/releases/tag/61.04.00) 和 [pioarduino 55.03.313](https://github.com/pioarduino/platform-espressif32/releases/tag/55.03.313)。
