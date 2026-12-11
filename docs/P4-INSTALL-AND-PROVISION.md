# P4 固件安装、配网与看板语言

本文适用于 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B。下列命令从项目根目录运行。

## 1. 下载并校验发布固件

先核实开发板 ESP32-P4 芯片版本：Rev1.3 / pre-v3 使用
`ws_p4_lcd_7b_rev1_camera`；Rev3.1 及以上使用 `ws_p4_lcd_7b_camera`。
Rev3.0 样片不要自行按 Rev3.1 处理。可先按下一节读取芯片信息，再选择文件。
这两种构建都带实验性的云端实景功能，板型必须匹配。

有 GitHub CLI 的 macOS 可用以下命令下载最新 Release；也可从
[项目 Releases](https://github.com/o364304975/XIYUANBambu/releases) 手动下载同名文件与
`SHA256SUMS`。需要指定旧版时，将 `P4_TAG` 改为该 Release 的 tag。

```sh
REPO=o364304975/XIYUANBambu
P4_TAG="$(gh release view --repo "$REPO" --json tagName --jq .tagName)"
P4_BOARD=ws_p4_lcd_7b_rev1_camera  # 按实际芯片改为另一项
P4_RELEASE_DIR=".cache/p4-release-guide/$P4_TAG"
P4_IMAGE="XIYUANBambu-${P4_BOARD}-${P4_TAG}-full.bin"
mkdir -p "$P4_RELEASE_DIR"
gh release download "$P4_TAG" --repo "$REPO" \
  --pattern "$P4_IMAGE" --pattern SHA256SUMS --dir "$P4_RELEASE_DIR" --skip-existing
P4_EXPECTED="$(awk -v f="$P4_IMAGE" '$2 == f || $2 == "./" f || $2 == "*" f {print $1}' "$P4_RELEASE_DIR/SHA256SUMS")"
test "${#P4_EXPECTED}" -eq 64 && \
  printf '%s  %s\n' "$P4_EXPECTED" "$P4_RELEASE_DIR/$P4_IMAGE" | shasum -a 256 -c
```

看到校验 `OK` 后再继续。若文件名或清单缺失，请回到 Release 核对标签和板型。

## 2. USB 刷写与首次配网

**完整 `Full.bin` 从 `0x0` 写入，会覆盖 NVS `0x9000–0xDFFF`，从而清除 Wi-Fi、
账号、打印机和实景设置；即使没有 `--erase-all` 也一样。**完整镜像合并时在组件间
填充 `0xFF`。初装、修复或更换分区表时才按下列步骤完整刷写，并准备好重新配网和导入。
不需要擦除整片 Flash，也不要刷写板载独立的 ESP32-C6。

macOS 安装 esptool 并查看串口（需要 Python 3）：

```sh
python3 -m venv .cache/p4-esptool-venv
.cache/p4-esptool-venv/bin/python -m pip install 'esptool==5.3.0'
ls /dev/cu.*
```

连接 P4 的 USB-Serial/JTAG 接口，结合插拔前后的列表选择新增的 `/dev/cu.*`；
不要照抄其他人的串口。读取芯片型号和版本可能会重置设备：

```sh
P4_PORT=/dev/cu.替换为实际串口
.cache/p4-esptool-venv/bin/python -m esptool --port "$P4_PORT" chip-id
```

按读取结果重新核对 `P4_BOARD`、下载文件和 SHA256，然后执行：

```sh
.cache/p4-esptool-venv/bin/python -m esptool --chip esp32p4 --port "$P4_PORT" \
  --baud 460800 write-flash 0x0 "$P4_RELEASE_DIR/$P4_IMAGE"
```

刷后按屏幕提示配网：连接 `BambuRD-XXXX` 热点，密码 `bambu1234`，访问
`http://192.168.4.1` 填写家庭 Wi-Fi。设备加入网络后使用屏幕显示的 IP 配置；手机或
Mac 也应回到同一个可信局域网。实际热点状态以设备屏幕为准。

从 `v4.2.0` 起，打开设备网页，在 **Print screen → P4 dashboard language / 看板语言**
选择 English 或简体中文，点击 **Apply Display Settings**。新安装首次使用英文，保留旧版显示配置升级时
首次使用中文。网页备份通过 `display.dashboardLanguage` 保存 `en` 或 `zh-CN`，导入旧备份时保留当前选择。
界面语言与打印机账号地区独立。可在首页和详情页切换对照，并检查独立 AMS 总览和待机时钟的打印信息。
**Colors** 中的自定义仪表标签优先，
**Clock** 中的 12/24 小时制也适用于首页、预计完成时间和实景时间。网页、传统 Gauges 界面及
官方 HMS 故障正文沿用上游英文。

2026-12-04 已用合成数据完成双语桌面预览，并编译 Rev1.3 和 Rev3.1+ 实景固件。设备上的切换与
重启恢复仍待实测。

已有设备做普通更新时，之前实测的保留 NVS 路径是使用**兼容分区布局**的源码构建，
`pio run -e <实际环境> -t upload --upload-port "$P4_PORT"` 分段写入；不是写入
`Full.bin`。构建实景版需要 Python 3.10–3.14、PlatformIO、Git、CMake 和 Ninja，详见
[硬件说明](ESP32-P4-7B.md)。手动 OTA 只能用于相同芯片版本和相同有无实景构建；
尚未宣称完整 OTA 流程经过实机验收。

## 等待网络与自动重启

`v4.2.1` 的普通版和云实景版均采用 Arduino-ESP32 `4.0.0`、ESP-IDF `6.1.1` 和 ESP-Hosted `2.13.1`，共享以下恢复阶段和 `/debug` 诊断。
`v4.2.0` 发布版在曾经联网后，连续至少 5 分钟无 IPv4 且累计至少 13 次重试即可触发整机重启。

`v4.2.1` 先退避重连，每次关联成功后给 DHCP 留 30 秒。曾取得 IPv4 的看板在离线至少
90 秒且尝试连接至少 4 次后，可尝试重启 C6 的 STA 驱动。持续无 IPv4 至少 5 分钟且累计
至少 13 次恢复尝试后，才由固件兜底重启看板。开机后始终未取得 IPv4 时，两个时间门槛
分别为 3 分钟和 15 分钟。以上恢复阶段复用现有的 Hosted SDIO 连接。
新版 SDK 包含旧版共享池泄漏和 SDIO 接收计数误判的修复。[驱动版本与触发条件](P4-RUNTIME-SEQUENCE.md#sdio-接收内存)

`v4.2.2` 在达到 5 分钟（冷启动为 15 分钟）和 13 次尝试后，随退避重试查询 C6 的无线模式。路由器关机、信号弱、密码错误或 DHCP 没有分配地址时，只要 C6 正常响应，看板就持续重连。只有尝试过 STA 重启，且两次相隔 30 秒至 5 分钟的查询都确认驱动异常，应用才会重启看板。串口的 `stage=driver_probe` 记录每次查询结果，`stage=reboot` 中的 `cause=driver_probe` 标记由此触发的重启。

1. 恢复联网后，用屏幕显示的 IP 在浏览器打开 `/debug`。启用了门户 PIN 时先登录。
   `uptime` 以秒计，`reset_reason` 记录复位类别。`last_wifi_recovery_restart` 出现时，
   表示本次启动由应用的 Wi-Fi 兜底触发，并记录重启前的离线时长、尝试次数、是否尝试过
   STA 重启、内部内存及 DMA 的空闲量和最大块、PSRAM 空闲量与分配失败计数。设备从 RTC
   内存读取记录后清除标记。
2. 如再次自动重启，查看重启前的串口日志。`[wifi-recovery] stage=reboot` 和下次启动的
   `[wifi-restart] previous_boot` 对应应用兜底。`reset_reason=software` 也可能来自 SDIO
   驱动，结合重启前的 `failed to read registers`、`SDIO slave unresponsive` 或
   `Unrecoverable host sdio state` 排查。对比断线前后的 `[net-health]`、`[hosted-memory]`
   和 `[tls-memory]`，看内存总量、最大连续块和分配失败次数是否持续变化。
3. 在看板已收到打印机状态、没有进行 OTA 时，短时断开无线接入，再恢复接入。核对看板自动
   取得 IPv4 并重新收到 MQTT 打印状态，且 `uptime` 连续增长。另一次可等串口出现
   `stage=station` 后恢复接入，检查 STA 重启后的同一组结果。

2026-12-04，Rev1.3 和 Rev3.1+ 的普通版及云实景版均通过编译和分区容量检查。主机模拟覆盖普通断线、
关联后等待 DHCP、STA 驱动重启、整机兜底和 OTA 期间暂停恢复。

同日，在 Rev1.3 实景版中临时加入本机断线触发和 USB 观察。首次取得 IPv4 后，仅断开看板自身的 STA 连接，4.15 秒后重新取得 IPv4。随后请求 STA 恢复，观察到 C6 驱动停止、启动，4.41 秒后第三次取得 IPv4。两次测试期间启动计时连续增长。测试期间接入点保持在线。持续断开接入点后的恢复、RTC 中的兜底记录和长时间运行仍待实测。

测试后已将 `v4.2.1` 正式源码构建分四段写入同一 Rev1.3，四段均校验通过，NVS 保留。应用启动时写入的 `ver_app0` 与本机构建标识 `v4.2.1|682f68b7` 一致。当前 Mac 未能访问正式构建的 `/status`，本轮未核对 MQTT 和云实景。

2026-12-07，用户反馈这台 Rev1.3 自 12 月 4 日升级后，日常使用中未再遇到此前反复掉线、停在“等待网络”的现象。正式版同时更新了 ESP-Hosted 和应用重连策略。期间各级重连的实际触发次数未知，旧版现场数据也不足以区分 SDIO 接收计数误判与共享 DMA 池泄漏。

`v4.2.2` 的无线恢复策略已通过 50 项固件主机回归。冷启动和曾联网两种状态下，主机分别模拟了接入点不可用和 DHCP 无地址各 6 小时，均持续退避重连。模拟中还验证了 STA 重启后的两次明确驱动故障才允许整机重启。四个 P4 环境均通过本地编译和 OTA 容量检查，新策略待实板验证。
