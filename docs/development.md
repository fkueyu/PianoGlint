# 开发说明

[English](development.en.md) | **中文**

## 环境

- Arduino-ESP32 **3.3.12**，EspUsbHost **2.10.1**。开发板和接线见 [安装与接线](setup.md)。
- 前端使用 Node.js **22.18.0 或更新版本**及 pnpm **10 或更新版本**。
- 网页打包和宿主测试使用 Python **3.9 或更新版本**。固件宿主测试需要 macOS 或 Linux 上的 C++17 编译器。

以下命令均在项目根目录运行。仓库根目录的 `Makefile` 把它们收成几个目标，等价于下面的逐条命令：

```sh
make test        # 固件宿主测试和管理页交互测试
make web         # 网页依赖安装、类型检查、单测和构建
make assets      # make web 之后重新生成内嵌页面头文件
make check       # 设置/场景契约
make check-assets # 生成页面头文件与网页源码一致
make firmware    # 编译 OTA 镜像，ARDUINO_CLI=... 指定 arduino-cli
```

## 构建网页

更改按钮、提示文字或间距前，参照 [设备界面设计规范](interface-design.md)。

```sh
pnpm --dir web/control-panel install --frozen-lockfile
pnpm --dir web/control-panel typecheck
pnpm --dir web/control-panel test
pnpm --dir web/control-panel build
python3 tools/build_control_panel.py
python3 tools/build_management.py
```

灯光设置和灯位校准由 `web/control-panel/` 的 Vue 应用提供，设备路径为 `/lighting` 和 `/calibration`。连接、设备、预设与录音由 `web/management/` 提供；灯光/灯位页签只跳转到 Vue 页面，不再内嵌回退表单。`index.html` 是页面骨架，`index.css` 和按职责拆分的脚本由打包脚本按标记内联，主题与连接页、设备页样式再合并进去。打包脚本合并页面资源并压缩，将结果写入固件模块目录 `firmware/piano_glint/src/` 的 `control_panel_ui.h` 和 `management_ui.h`。两个页面共用 `web/shared/theme.css` 的设计令牌、`web/shared/mast.css` 的页头结构、`web/shared/theme-mode.js` 的主题偏好和 `web/shared/ui-language.js` 的中英界面；页面头部的小脚本在样式加载前把 `<html data-theme>` 写成解析后的浅色或深色，管理页打包时会把该模块去掉 `export` 后内联。两个页面都用 `docs/assets/` 的 logo：管理页在 `index.html` 的 `{{favicon}}`、`{{logo}}` 处由打包脚本替换成 data URI，控制面板通过 Vite 内联导入，因此页面始终是单文件、不请求外部资源。固件使用仓库内的生成文件，可直接编译。修改网页源码时需同步更新生成文件和前端第三方许可证。

## 回归测试

```sh
python3 tools/check_settings_schema.py
python3 tools/build_control_panel.py --check
python3 tools/build_management.py --check
python3 tools/test_firmware.py
node tests/web/management.test.cjs
```

设置契约检查比较 `schemas/light-settings.json`、固件校验、控制面板类型和管理页表单，任何一处枚举或字段漂移都会失败。固件只在首次使用时解析默认设置 JSON，之后缓存该文档并向校验/重置返回克隆，避免每次预览和保存重复分配。宿主测试覆盖 MIDI 解析与转发逻辑、灯效、预设、录音、曲库和 MIDI 文件解析。Web 交互测试使用固件实际内嵌的管理页。涉及 USB、蓝牙及灯带的改动，还需在 [参考硬件](setup.md#准备硬件) 上核对输入输出。

### 灯效检查

| 场景 | 检查点 |
| --- | --- |
| 开机 | 两侧光点减速汇合，过渡到中心淡出时保持同一形状。 |
| 待机 | 亮度为「待机亮度」100% 时的效果上限；滑块按百分比缩放，最高不超过这些值。同色呼吸逐帧同步，继承彩虹时整条灯带共享一个缓慢变化的色相。呼吸使用约 8..64/255 的亮度（低端约峰值的 1/8）；单向/双向扫描是约「灯珠数/14」长的实心光条，头部一颗灯做亚像素过渡（硬朗），尾部约「灯珠数/22」渐隐（柔），一个来回约 8 秒（待机速度 100%），靠近两端时尾巴先收掉再换向；极光上限 32/255，由三片以不同速度左右漂移、明暗交替的柔光帘叠加而成，再叠一层很淡的流动细纹；叠加处更亮。低亮度下的取整余数在相邻帧之间交替（约 75 Hz，高于闪烁融合），每一帧内整条灯带的颜色和亮度一致。最暗的 4 级不参与交替：一级就是这部分光的大半，交替只会变成闪烁，因此保持最近一级。 |
| 待机·波纹 | 单峰约 16% 灯带宽，沿灯带往返（约 8 秒单程），底光约 10%，上限 40/255。 |
| 待机·熔岩 | 四团 11–24% 宽的光团以 19–33 秒周期漂移、明暗呼吸，重叠处取较亮者；底光 6%，上限 40/255。 |
| 待机·涟漪 | 三圈错开 1.4 秒的圆环从随机位置向外扩散并淡出，环宽约「灯珠数/30」，上限 40/255。 |
| 待机·星尘 | 每颗灯珠有 2.6–7.8 秒的独立周期，亮起后在 0.5–1.2 秒内淡出，同时约 15% 点亮，上限 56/255。 |
| 待机·烟花 | 两束约每 2.6 秒交替：先亮核心，再扩散成圆环，约 1.6 秒熄灭，上限 56/255。 |
| 待机·彩虹 | 9 秒转一圈的彩虹沿灯带铺开并移动；使用「按键彩虹」的调色板、色相跨度和起始色相，不随待机配色来源，上限 48/255。 |
| 演奏与试听 | 检查即时按键、渐隐、力度、踏板、彩虹及邻灯。脉冲松键的内缘分帧渐隐。力度彩虹在轻弹色与重弹色之间过渡，「力度曲线」越大，轻弹越接近重弹色；待机与试亮按音域展示两端色。 |
| 跟弹与结束 | 检查当前提示、预亮、错音和重练。按键、换组、断线及清灯按事件立即切换。 |
| 校准、预设及试亮 | 校准定位与 RGB 检测按操作切换。试亮时，配色调整沿用设置过渡。 |
| OTA | 亮灯长度平滑跟随写入字节数：约 50 Hz 逐帧缓动到最新写入位置，最前端灯珠连续渐亮显示不足一颗的进度，不随网络分包的到达节奏跳动；校验时保持长度并转为蓝色，完整校验通过后亮满绿灯；每次闪存操作前等待在途帧结束并暂停输出、写完恢复，避免中断关闭期间 DMA 欠载导致灯带乱闪。 |

## 编译固件

按 [Arduino-ESP32 安装说明](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html) 配置开发板索引和依赖，或使用 Arduino IDE 打开草图。

```sh
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install EspUsbHost@2.10.1
python3 tools/build_management.py
python3 tools/build_firmware.py
```

脚本将 OTA 应用固件直接输出到项目根目录，文件名为 `piano_glint-YYYYMMDD.NNN.bin`。日期按北京时间计算，同一天的编译号从 `001` 起，根据根目录中已有的编号文件递增。文件名和设备状态显示相同的版本号。直接使用 Arduino IDE 编译时显示编译日期和 `.000`。

如需指定 Arduino CLI 或复用已有构建目录，可传入 `--arduino-cli` 和 `--build-path`。

## 固件入口

`firmware/piano_glint/` 只保留 Arduino 草图入口和分区表，其余模块放在 `firmware/piano_glint/src/`，由 Arduino 构建自动加入包含路径。

| 文件 | 职责 |
| --- | --- |
| `piano_glint.ino` | 初始化 USB、蓝牙、灯光和 Web 服务，调度事件 |
| `ble_midi.h`、`midi_flow.h` | 蓝牙 MIDI 编解码和转发队列 |
| `piano_keys.h`、`piano_lights.h`/`.cpp`、`led_strip.h` | 琴键映射、灯效合成与 LED 输出 |
| `web_server.cpp`、`web_config.h` | HTTP 接口、设置校验和设备端持久化 |
| `web_api.h`/`.cpp`、`device_state.h`/`.cpp`、`device_actions.h` | 设备共享状态、Web 命令/状态/hooks、跨文件辅助声明 |
| `recording.cpp`、`midi_library.cpp`、`smf.cpp` | MIDI 录制、曲库存储、文件解析与回放 |

灯光配置与场景组分别保存在 LittleFS 的 `/pgl_settings.json` 和 `/pgl_scenes.json`。Wi-Fi 与 MIDI 各自保存在 `/pgl_wifi.json` 和 `/pgl-midi/`。修改持久化格式时，应验证设备已有设置的加载和失败后恢复。USB 枚举问题可单独用 [USB MIDI 排障草图](../tools/usb_midi_probe/usb_midi_probe.ino) 检查。
