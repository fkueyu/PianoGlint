<img src="docs/assets/logo.png" width="96" alt="PianoGlint logo">

# PianoGlint

[English](README.en.md) | **中文**

PianoGlint 是一个开源的数字钢琴灯带控制器。它把 MIDI 音符映射到实体琴键上方的灯珠，可用于自由演奏灯效、跟弹提示和 MIDI 录制回放。

- 官网产品页：<https://ainx.ink/pianoglint/>
- 在线刷写与固件下载：<https://ainx.ink/pianoglint/flash/>

```text
iPad / 跟弹 App  ←─ 蓝牙 MIDI ─→  ESP32-S3  ←─ USB MIDI ─→  数字钢琴
                                  │
                               GPIO18
                                  ↓
                              WS2815 灯带
```

## 功能

- 逐键校准和分段修正，适配灯带安装方向、密度与琴键位置。
- 单色、多点渐变、流动彩虹（8 组调色板）、音阶、分音区和演奏密度配色，支持独立邻灯颜色、待机动画和灯光预设。
- 曲库支持本地 MIDI 跟弹，弹齐当前一组琴键再继续，可循环练习 A/B 片段；音符预览会随播放高亮。
- 自由演奏与跟弹可分别设置颜色和亮度。踏板可轮换灯光预设。
- 在设备上录制、上传、下载及回放标准 MIDI 文件。在曲目预览中查看音符分布和选取练习片段，支持整库备份和恢复。
- 手机、平板和电脑均可通过浏览器管理设备。界面支持中文/English 切换，语言按钮在主题按钮旁；网页内嵌在固件中，可通过设备热点直接访问，在局域网内也有固定地址 `pianoglint.local`。
- 设备页可检查官网最新版本并在线更新：下载应用镜像、按 SHA-256 校验后写入备用分区；本地上传 `.bin` 的方式保留。

## 快速开始

不想自己编译时，可在 [官网在线刷写页](https://ainx.ink/pianoglint/flash/) 用 Chrome 或 Edge 直接刷入，或下载合并镜像/应用镜像。GitHub 仓库只包含源代码，不提供构建产物。

当前参考硬件为 ESP32-S3 N16R8、12V WS2815 RGB 灯带和 Roland FP-90。其他数字钢琴需要支持 USB MIDI，兼容性请结合 [安装与接线](docs/setup.md) 的验收步骤确认。

1. 按 [安装与接线](docs/setup.md) 准备硬件，把钢琴接到 S3 的 USB 主机口，通过另一端的 COM 口上传 [固件草图](firmware/piano_glint/piano_glint.ino)。
2. 设备首次启动时，连接 `PianoGlint` 热点，密码为 `88888888`。在浏览器打开 [192.168.4.1](http://192.168.4.1)，可在「连接」页配置 2.4 GHz Wi-Fi。
3. 在「灯位校准」设置灯珠数量、方向和色序，点网页琴键核对对应位置。开启「自由演奏亮灯」后试弹。使用跟弹 App 时，在跟弹 App 的蓝牙 MIDI 列表中选 `PianoGlint`。

更多操作见 [使用说明](docs/user-guide.md)。

## 目录

| 目录 | 内容 |
| --- | --- |
| `firmware/piano_glint/` | Arduino 草图入口与分区表；`src/` 下是 MIDI 路由、灯效、曲库、配置服务和内嵌网页 |
| `web/control-panel/` | Vue 和 Element Plus 实现的灯光设置与灯位校准 |
| `web/management/` | 连接、设备与备份、预设、录音与曲库管理页 |
| `web/shared/` | 两个前端共用的设计令牌和页头样式 |
| `schemas/` | 灯光设置契约的机器可读规格（`make check` 校验三处实现一致） |
| `tools/` | 网页打包、固件构建与测试脚本、灯带选型页和 USB MIDI 排障草图 |
| `tests/` | 固件宿主测试和管理页交互测试 |
| `docs/` | 中英双语的安装、使用、界面设计、架构和开发说明 |
| `Makefile`、`.github/` | 常用命令入口、issue/PR 模板与依赖更新配置 |

## 开发

开发环境、`make` 常用命令和验证流程见 [开发说明](docs/development.md)，参与方式见 [贡献指南](CONTRIBUTING.md) 和 [行为准则](CODE_OF_CONDUCT.md)；界面规范见 [设备界面设计](docs/interface-design.md)。版本变更见 [更新日志](CHANGELOG.md)，安全问题请按 [安全说明](SECURITY.md) 私下报告。

## 致谢

- PianoGlint 的灵感来自 onlaj 的 Piano LED Visualizer。原项目用树莓派把钢琴演奏映射成灯带效果。PianoGlint 受这一想法启发，将控制器做成 ESP32-S3 设备，并加入 USB MIDI 转发、跟弹灯光和网页校准。[Piano LED Visualizer 原项目](https://github.com/onlaj/Piano-LED-Visualizer)
- 待机呼吸灯的亮度变化和灯效切换的淡入淡出参考了 WLED。[WLED 原项目](https://github.com/wled/WLED)

## 许可证

项目源码采用 [MIT 许可证](LICENSE)，版权归 AINX；项目灵感来自 onlaj 的 Piano LED Visualizer，详见[致谢](#致谢)。固件依赖 [EspUsbHost](https://github.com/tanakamasayuki/EspUsbHost) 和 [Arduino-ESP32](https://github.com/espressif/arduino-esp32)，第三方许可证与版权声明见 [第三方许可证](THIRD_PARTY_LICENSES.md)。内嵌管理页所用依赖见 [前端第三方许可证](web/control-panel/THIRD_PARTY_LICENSES.md)。
