# 架构

[English](architecture.en.md) | **中文**

## 分层

```text
                ┌─────────────── 浏览器 ───────────────┐
                │ /            管理页（原生 HTML/JS）  │
                │ /lighting    控制面板（Vue + Naive UI）│
                └───────────────────┬──────────────────┘
                                    │ HTTP JSON
                ┌───────────────────┴──────────────────┐
                │ web_server.cpp  路由 + 响应管道       │
                │ web_wifi / web_settings / web_library │
                │ web_firmware    各资源处理器          │
                │ web_config.h    设置契约、校验        │
                └───────────────────┬──────────────────┘
                                    │ 内存状态
                ┌───────────────────┴──────────────────┐
                │ device_state    设备共享对象与标志    │
                │ web_api         Web 命令、状态与 hooks│
                │ piano_lights    灯效合成              │
                │ midi_library / recording / smf / …    │
                └───────────────────┬──────────────────┘
                                    │
                USB MIDI / BLE MIDI / RMT 灯带 / LittleFS
```

固件运行在单个 Arduino 主循环里：USB/BLE MIDI 进入 `web_api`/`session_controller`，灯效在 `piano_lights` 中合成，HTTP 服务在同一进程内提供内嵌网页和 JSON API。网页不是必须的外部服务，设备启动后即可离线打开。

## 唯一来源

同一份定义只写一处，其他位置引用它。新增或修改时先找这张表。

| 内容 | 唯一来源 | 使用方 |
| --- | --- | --- |
| 灯光设置契约（字段、默认值、枚举） | `schemas/light-settings.json` | 固件侧由 `tools/gen_settings_contract.py` 生成 `settings_contract.h`；两个前端副本由 `tools/check_settings_schema.py` 兜底校验 |
| 设置校验规则（范围、组合约束） | `firmware/piano_glint/src/web_config.h` | 固件 |
| 设计令牌（颜色、间距、控件高度） | `web/shared/theme.css` | 控制面板、管理页 |
| 设备接口路径 | `web/shared/endpoints.ts` | 控制面板、管理页、固件；`make check-routes` 校验两端一致 |
| 场景文档（版本、字段、枚举、上限） | `schemas/scene-document.json` | 固件解析、管理页场景编辑器、`/api/scenes`；`tools/check_scene_schema.py` 校验一致性 |
| 页头结构（品牌、logo、状态 chip） | `web/shared/mast.css` | 控制面板、管理页 |
| 主题模式（跟随系统/浅色/深色） | `web/shared/theme-mode.js` | 两个前端；解析结果写到 `<html data-theme>`，页面头部的小脚本在 CSS 之前恢复偏好 |
| 界面语言（中文/English） | `web/shared/ui-language.js` + `tools/build_management.py` | Vue 在渲染时取词；管理页构建两份静态页，由固件按 cookie/Accept-Language 选择，动态文案用 `t()`；切换原地更新并重渲染 |
| 内嵌页面 | `firmware/piano_glint/src/{control_panel_ui,management_ui}.h`（生成） | 固件；`make check-assets` 保证与网页源码一致 |
| 固件版本 | `firmware/piano_glint/src/firmware_version.h` | 设备页、OTA |
| 灯位映射规则 | `PianoLights::position` | 前端预览、校准页 |

## 模块边界

- **固件 Web 层**按资源拆分：`web_server.cpp` 负责路由、响应头和设备任务；`web_wifi`、`web_settings`、`web_library`、`web_firmware` 分别处理配网、设置/场景、曲库和 OTA。共享声明集中在 `web_internal.h`。HTTP 守卫（Host/DNS rebinding、token、Origin、上传文件名、Content-Type）的纯判定抽在 `web_guards.h`，由 `tests/firmware/web_guard_test.cpp` 在宿主机回归。
- **灯效**由 `piano_lights.cpp` 负责状态、命令和 MIDI 路由；渲染拆成 `piano_lights_render/effects/colors/standby/compose` 五个实现文件。待机效果只在 `piano_lights_standby.cpp` 内修改。
- **MIDI 桥接编码**：`midi_bridge.h` 抽离 USB-MIDI 批量打包与 BLE-MIDI 时间戳/静音报文编码，`.ino` 主循环只负责调度与队列；`tests/firmware/midi_bridge_test.cpp` 在宿主机回归线格式。
- **App 提示路由**：`synthesia_router.h` 是无 Arduino 依赖的纯 C++ 路由，拆分 Synthesia 的提示音（`note_on` 力度 1，只进灯带）与发声音符（力度 > 1，转发钢琴），并按提示通道给出左右手配色组；`piano_glint.ino` 负责自动识别会话和把路由结果写入各队列。弹琴吧的 SysEx 提示协议仍在 `.ino` 里，不受影响。
- **曲库**由 `midi_library.cpp`（条目与文件）、`practice_presets.cpp`、`library_backup.cpp` 组成；它们共用 `midi_library_internal.h`。
- **控制面板**是 Vue + Naive UI，负责 `/lighting` 和 `/calibration`；只有这两个页面需要复杂表单和实时试亮。
- **管理页**是原生 HTML/JS，负责连接、设备备份、场景、录音和曲库。脚本在 `web/management/` 下按 `qr → index → device → presets → connection → library → scenes → monitor → practice → panels` 拼接；共享工具在最早的 shell，面板刷新和离开保护在最后的 `panels.js`。
- **两个前端共用** `mast.css` 外壳、`theme.css` 令牌和 `theme-mode.js`；修改导航、主题或卡片尺度时必须改共享文件，避免两套界面漂移。

## 持久化与 OTA

- 灯光设置保存在 LittleFS 的 `/pgl_settings.json`，场景组保存在 `/pgl_scenes.json`；Wi-Fi 和 MIDI 配置各有独立文件。
- 设置采用“默认值 + 覆盖字段”建模；固件缓存解析后的默认设置，并向校验/重置返回克隆。
- 设备有两个等大的 OTA 应用分区 `app0`/`app1`（对外显示为运行槽 A/B）和一个数据分区。OTA 写入未运行的槽，校验后切换启动项；失败时由 Arduino/ESP-IDF 的 OTA 流程回滚。数据分区不随应用槽切换。
- 网页升级只上传应用镜像，不修改灯光设置、Wi-Fi 或曲库。
- 体积预算由 `tools/check_budget.py` 守护：应用镜像超过 `app0` 分区 80% 告警、90% 拒绝编译产物；内嵌页面 gzip 分别限控制面板 450 KiB、管理页中英各 140 KiB（达预算 90% 告警），在 `make check-budget` 与固件构建时执行。

## 构建与验证

```sh
make test        # 固件宿主测试、管理页交互测试
make check       # 生成设置契约头并校验设置/场景/路由契约
make check-routes # endpoints.ts 与固件路由一致
make check-budget # 内嵌页面与应用镜像体积预算
make check-assets # 内嵌页面头文件与网页源码一致
make firmware    # OTA 镜像
```

详细环境与命令见 [开发说明](development.md)，界面约束见 [设备界面设计](interface-design.md)。

## 当前风险

1. `web/management/library.js` 仍是管理页最大的单文件。职责已经收窄到曲库本身，但如果继续增加预览、练习或备份逻辑，应拆成独立模块。
2. 内嵌网页头文件是生成物但仍入库，编译不依赖前端工具链；`.github/workflows/checks.yml` 在每次推送和 PR 上运行 `make test check-all` 与 `make web`，并用 `make check-assets` 阻止生成物漂移；固件镜像仍在本地编译并需实机验证。
3. 管理页使用局域网 HTTP，没有 TLS。设备应只放在可信网络，安全边界见 [安全说明](../SECURITY.md)。
4. 灯位映射同时存在于固件 `PianoLights::position` 和前端 `web/control-panel/src/mapping.ts`；`tests/firmware/fixtures/pixel-positions.txt` 是两端共用的黄金用例，修改一侧必须同时更新另一侧。
5. 固件改动必须在实机验证启动和灯带输出。宿主测试无法捕获 Xtensa 代码生成、USB 枚举和 RMT 时序问题。

## 启动与回滚经验

PianoGlint 曾出现过“OTA 显示成功但版本号不变”：新镜像在开机时 panic，引导程序回滚到旧应用槽。最终定位到 `parseLightSettings` 按值返回较大的 `LightSettings`，在 Xtensa -O2 下触发返回槽指针被覆盖的代码生成问题；改成填充调用方引用后恢复稳定。

这类问题无法靠宿主测试发现。固件版本应始终以设备页显示的构建号为准；排障时同时查看串口启动日志、运行槽 A/B 和 OTA 回滚状态。
