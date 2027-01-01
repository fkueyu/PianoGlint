# 安全说明

[English](SECURITY.en.md) | **中文**

PianoGlint 是一个运行在家庭局域网内的设备：管理页面由 ESP32-S3 直接提供（HTTP，无 TLS），默认热点 `PianoGlint` 带密码。部署前请阅读以下约定。

## 报告漏洞

请不要公开提交安全相关的 issue。优先使用 GitHub 的 **Security → Report a vulnerability**（私密 advisory），或者通过仓库维护者主页上的联系方式私下告知。请在报告中包含：固件版本、复现步骤、影响范围（是否能在同一局域网内触发）。

我们会在确认问题后尽快回复，并在修复发布后于 [更新日志](CHANGELOG.md) 中说明。

## 设计上的已知边界

- 管理页面使用 HTTP，不做 TLS 终止；请仅在可信局域网内使用，避免把设备暴露到公网。
- 设备页的排障快照会导出 Wi-Fi 状态、琴键数量等运行信息，但**不包含** Wi-Fi 名称、地址、密码或会话令牌；分享前仍建议检查一遍。
- 会话令牌通过 `/api/session` 下发，写操作要求 `X-PGL-Token` 头；OTA 上传另外要求一次性票据。
- 在线更新从 `http://ainx.ink/pianoglint/firmware/` 读取清单和应用镜像，设备按清单里的 SHA-256 校验完整性。该通道未使用 TLS，也没有清单签名；能篡改网络流量的攻击者可以同时替换清单和镜像。请只在可信网络使用在线更新，或改用本地 `.bin` 上传。

## 在线更新签名迁移计划

`firmware/piano_glint/src/online_manifest.h` 已把清单解析抽成可宿主测试的纯模块（`tests/firmware/online_manifest_test.cpp`），并为未来的 `signature` 字段定义了规范：

1. 规范待签名字节：`version + "\n" + file + "\n" + size + "\n" + sha256`（`manifestSigningPayload()`），字段与官网清单 v1 一致；`signature` 为 64 字节 Ed25519 签名的 88 字符 base64 编码，与清单同级。
2. 维护者离线保管 Ed25519 私钥，用固件内置的公钥验签后再流式写入 OTA 备用槽；验签失败必须拒绝更新，而不是回退到无签名清单。
3. 目前**尚未内置公钥、也未启用验签**，因此设备只把 SHA-256 当作完整性校验；请继续遵循上一节的受信任网络约束。签名启用后应在设备页与本文档同步移除该限制说明，并更新清单 schema 版本以拒绝旧的无签名清单。
