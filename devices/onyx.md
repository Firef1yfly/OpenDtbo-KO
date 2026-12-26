# Redmi Turbo 4 Pro (onyx) — 135 Hz 临时屏幕超频

## 设备与 ABI

| 项目 | 值 |
| --- | --- |
| 设备代号 | `onyx`（Redmi Turbo 4 Pro，25053RT47C） |
| 系统指纹 | `Redmi/onyx/onyx:17/CP2A.260605.016/OS4.0.4.0.XOLCNXM` |
| 内核版本 (`uname -r`) | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` |
| KO `vermagic` | `6.6.118-4k-ge148935a1d48-dirty SMP preempt mod_unload modversions aarch64` |
| 厂商 | MIUI / HyperOS |
| 许可 | GPL-2.0-only |

## 适配条目

- 推荐（v3.1）：ID `onyx-135hz-oc136b`，`ko/onyx/oc136b.ko`，33536 字节，SHA-256 `810b90147d05fa8d28a55429e7517090b244c1341edcefbfa61a495dc0ac9f8e`，源码 [`src/oc136b.c`](../src/oc136b.c)
- 对照（v3.0，deprecated）：ID `onyx-135hz-oc136b-v3.0`，`ko/onyx/oc136b-v3.0.ko`，33152 字节，SHA-256 `1702244363ee1ea852e2482fb51e0ec9debe2006b648538d3041caaf273a995b`，源码 [`src/oc136b-v3.0.c`](../src/oc136b-v3.0.c)。未保留 120Hz fallback，App 运行时加载会触发 `failed to find mode` 风暴与闪屏/黑屏，仅用于早期加载场景对照或回退
- 加载参数：`insmod <koPath> inject=1`

## 实现策略

`in-place-rewrite`：就地改写原 120 Hz 档位，而非追加新档位（追加档会导致系统 baseMode 仍锁定 120 Hz、
熄屏后回退）。具体改动只发生在运行内存：

- `mode fps@0x2c`：120 → 135
- `mode clk@0x30`：1110990000 Hz → 1250000000 Hz（DSI bit clock）
- `priv_info+0xf78`：1110990000 Hz → 1250000000 Hz（真实 PLL 时钟源）
- `drm_display_mode.clock`：468211 kHz → 526737 kHz（pixel clock，按 ×135/120 换算）
- `drm_display_mode.name`：`120vid` → `135vid`
- 在 REC3（原 30 Hz 档）保留 120 Hz / 1110.99 MHz fallback（只拷贝 timing/porch，保留 REC3 原生 `priv_info/cmd_sets`），使 `dsi_display_find_mode(fps=120)` 可命中，避免运行时 120 Hz 请求触发 `failed to find mode` 风暴
- 发 DRM hotplug，随后重启 HWC 重新枚举模式列表

配套的厂商刷新率设置（6 条，见 `catalog.json` 的 `settings`）：
`secure miui_refresh_rate=135`、`secure user_refresh_rate=135`、`system is_smart_fps=0`、
`system peak_refresh_rate=135`、`system min_refresh_rate=135`、`global user_preferred_refresh_rate=135`。
其中真正锁定 baseMode 的是 `secure` 下的两项。

## 验证证据（2026-12-26）

- 内核日志出现 `OC136 IN-PLACE REWRITE`，`set_mode` 日志 `fps=135 clk=1250000000`
- `com.hm.fps`（读取 `Display.getRefreshRate()`）读到 **135 Hz**
- SF `activeMode=135Hz`，`baseMode mDisplayModeSpecs render:(0,135)`，DRM modes 含 `1280x2772x135vid`
- 运行时从干净 120 Hz 基线启用，`com.hm.fps` 读到 135 Hz、`set_mode fps=135 clk=1250000000`、0 条 `failed to find mode`
- 空闲瞬间偶发 122–130 Hz 波动为 MIUI 动态刷新率策略短暂降档，触摸屏幕后恢复 135 Hz，非模块失效

## 注意事项

- 仅适用于上述 `device` 与 `kernelRelease` 完全一致的设备；换内核或 OTA 后需重新编译匹配条目。
- 关闭方式：`rmmod oc136b` + 删除 6 条 settings + 重启 HWC；重启手机自动失效。
- 不改 `PREFERRED` 标志，不主动调用 vendor 复杂内核函数，避免 modeset 死锁。
- 不写入任何分区；使用前请自行评估风险。
