# 安装与接线

[English](setup.en.md) | **中文**

## 准备硬件

| 部件 | 参考配置 |
| --- | --- |
| 控制板 | ESP32-S3 N16R8，16 MB Flash、8 MB OPI PSRAM，板上有 USB 主机口和独立的 USB 转串口 |
| 数字钢琴 | 已验证 Roland FP-90，通过 USB COMPUTER 口收发 USB MIDI |
| 灯带 | 12V WS2815 RGB，默认配置 176 颗、144 颗/米、GRB。实际数量与色序可在网页调整 |
| 电源 | 适合灯带标称功率及长度的 12V 电源，以及开发板所需的 USB 供电 |
| 线材 | 两条可传输数据的 USB 线，以及适合板上主机口的转接线 |

## 连接钢琴和灯带

1. 将钢琴的 `USB COMPUTER` 接到 S3 的原生 `USB` 口。主机口需要按开发板说明提供 5V VBUS。同时将标为 `COM` 或 `UART` 的转串口接到电脑，用于上传与串口监视。
2. 断电时连接灯带。先标记灯带输入端，按下表连接。备份数据线 BI 按所购灯带说明处理。若数据输入要求 5V 电平，在 GPIO18 与 DIN 之间使用适合单向高速数字信号的电平转换器。
3. 确认极性和共地后上电。将灯带峰值功耗和供电余量按实际灯带规格核算。12V 的正极只接灯带供电端，S3 和 USB VBUS 仍使用各自规定的电压。

| 灯带输入端 | 接到 |
| --- | --- |
| `+12V` | 独立 12V 电源正极 |
| `GND` | 12V 电源负极与 ESP32-S3 GND |
| `DIN` | 来自 ESP32-S3 `GPIO18` 的数据信号 |

不同 WS2815 型号及成品灯带的规格见 [Worldsemi WS2815 系列资料](https://www.world-semi.com/web/index.php?classid=306&id=0&lanstr=en&topclassid=16)。

## 上传固件

1. 在 Arduino IDE 中按 [Espressif 安装说明](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html) 安装 `esp32 by Espressif Systems` **3.3.12**，通过库管理器安装 `EspUsbHost` **2.10.1**。
2. 打开 [piano_glint.ino](../firmware/piano_glint/piano_glint.ino)。在「工具」中选择下表配置。草图目录自带适用于 16 MB Flash 的 [分区表](../firmware/piano_glint/partitions.csv)，用于网页设置和 MIDI 曲库存储。
3. 选择 `COM` 对应的串口，点击上传。升级已有设备前，在网页导出灯光设置并下载需要保留的 MIDI 曲目。

| Arduino IDE 菜单 | 选项 |
| --- | --- |
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | 8M with spiffs (3MB APP/1.5MB SPIFFS) |
| USB CDC On Boot | Disabled |

## 网页更新固件

当前版本通过 COM 口安装一次后，后续可在「设备与备份 → 固件更新」完成；设备已联网时可直接检查官网最新版本，也可以继续上传本地 `.bin`。

### 在线更新

1. 确认设备已连接可上网的 Wi-Fi，打开「设备与备份 → 固件更新」。
2. 点击「检查更新」，设备会读取官网清单并显示最新版本。
3. 有新版本时点击「立即更新」并确认；设备下载应用镜像、按清单 SHA-256 校验后写入备用分区，然后自动重启。
4. 重新打开管理页核对版本。在线更新只写入应用分区，灯光设置、Wi-Fi 和曲库不受影响。

### 本地更新

1. 从项目根目录选择带日期和编译号的 `piano_glint-YYYYMMDD.NNN.bin`。使用 Arduino IDE 时，可通过「草图 → 导出已编译的二进制文件」取得 `piano_glint.ino.bin` 应用文件。
2. 停止播放和录音，保存需要保留的设置草稿。打开设备管理页，选择固件文件，点击「安装并重启」，再选择「确认安装」。
3. 灯带按实际写入进度依次亮起琥珀色，校验时变蓝，校验通过后全条亮绿并自动重启。期间保持供电。首次从旧版本更新时，按当时页面显示的提示完成确认。
4. 重新打开管理页，检查固件状态，并核对灯光设置和曲库。网页更新只写入备用应用分区，灯光设置、Wi-Fi 和曲库保存在各自的数据分区。

## 首次检查

1. 串口监视器使用 **115200**。启动后查看 `SELFTEST_EFFECTS OK`、`LED_READY` 和 `USB_READY 1`。
2. 连接 `PianoGlint` 热点（默认密码 `88888888`），打开 [设备管理页](http://192.168.4.1)。在「连接」页可加入家中的 2.4 GHz Wi-Fi。获取地址后，将手机或电脑切回同一网络，再打开「管理地址」。设备同时以固定地址 `pianoglint.local` 响应，路由器换发 IP 后仍可用它访问。
3. 在「灯位校准」试亮中央 C，校验红绿蓝三通道，再开启「自由演奏亮灯」验证按下与松开。
4. 在跟弹 App 中选 `PianoGlint`，试听一段曲目，再测试跟弹提示和错音反馈。

## 排障

| 现象 | 检查 |
| --- | --- |
| 钢琴未连接 | 钢琴已开机、数据线插在 `USB COMPUTER`、S3 原生 USB 口有 VBUS、网页转发已启用 |
| 灯带不亮 | 灯带有 12V 供电、控制板与灯带共地、数据接入 DIN、总亮度大于零。串口发送小写 `l` 可定位低中高三个灯位 |
| 颜色对不上 | 在「灯位校准 → 灯带规格与音域」校验红绿蓝，根据实际灯带选择色序 |
| 找不到网页 | 确认在同一 Wi-Fi，改用 `http://pianoglint.local`，查看串口 `WIFI_STA_READY` 或接入设备热点 |
| 灯带末端闪红灯 | 设备连不上已保存的 Wi-Fi，正在按退避间隔重试。检查路由器与 2.4 GHz 频段；需要换网时重启设备并接入 `PianoGlint` 热点重新配置 |

管理页使用局域网 HTTP。请在可信网络完成配置，结束后可在设备页关闭本次配置服务。
