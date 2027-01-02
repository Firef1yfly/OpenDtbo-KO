# Redmi Turbo 4 Pro (onyx) — 135 Hz 临时屏幕超频

> 本文是单机型适配记录与实测证据。原理与利用链见 [`PRINCIPLE.md`](../PRINCIPLE.md)，适配方法见 [`ADAPTATION.md`](../ADAPTATION.md)。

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

- 未验证（v3.1，实验性）：ID `onyx-135hz-oc136b`，`ko/onyx/onyx135-fallback.ko`，33536 字节，SHA-256 `810b90147d05fa8d28a55429e7517090b244c1341edcefbfa61a495dc0ac9f8e`，源码 [`src/oc136b.c`](../src/oc136b.c)；REC3 保留 120Hz / 1110.99MHz fallback。2026-12-27 复测在息屏至 AOD 关闭→开屏路径出现 S1 黑屏（Command transfer failed 0→28），不作为已验证版本
- 已验证（v3.0）：ID `onyx-135hz-oc136b-v3.0`，`ko/onyx/onyx135-legacy.ko`，33152 字节，SHA-256 `1702244363ee1ea852e2482fb51e0ec9debe2006b648538d3041caaf273a995b`，源码 [`src/oc136b-v3.0.c`](../src/oc136b-v3.0.c)。未保留 120Hz fallback，运行时需按「注意事项」一次性触发并立即重启 HWC
- 未上机（v1.0，实验性）：ID `onyx-144hz-oc144`，`ko/onyx/onyx144.ko`，23672 字节，SHA-256 `58e23adde359bbafaeaa261c944c28217855456e392352be4fa0ef5c79708c59`，源码 [`src/oc144.c`](../src/oc144.c)。144Hz / 1333.188MHz 目标，静态核对通过，真机验证未完成，详见下文「144 Hz 实验性条目」
- 已验证（v1.1 对照构建）：ID `onyx-135hz-oc135`，`ko/onyx/onyx135.ko`，23672 字节，SHA-256 `97afa0fa3dedd5497598c09d0b45e4daa125a3616e7c27613af0cee1344ffbaa`，源码 [`src/oc135.c`](../src/oc135.c)。与 oc144 同一代码路径、目标值改回 135Hz/1250MHz（v3.0 同值）。2027-01-01 真机 A/B 通过：com.hm.fps=135、`clk_rate=1250000000`×8、DRM 135vid、CTF=0、`failed to find mode` 触发期后停增、两轮熄屏无黑屏。据此反证 oc144@1333MHz 首测黑屏系时钟 LP 裕量而非代码，详见「对照构建」章节
- 阶梯档（v1.0，实验性，未真机）：ID `onyx-137hz-oc1272`，`ko/onyx/onyx137-1272.ko`，23704 字节，SHA-256 `dc24c88e5ab8a05bf58875e351396717253510e78674acc6badec23ad18595c4`，`insmod inject=1` 即烧录 1272000000MHz≈137Hz，源码 [`src/oc_ladder.c`](../src/oc_ladder.c)
- 阶梯档（v1.0，实验性，未真机）：ID `onyx-139hz-oc1290`，`ko/onyx/onyx139.ko`，23704 字节，SHA-256 `376b9c4d58aa0becccdf63d1e7bab6ad949cc79d1c36fa6b916315e055ca7f88`，`insmod inject=1` 即烧录 1290000000MHz≈139Hz，源码 [`src/oc_ladder.c`](../src/oc_ladder.c)
- 阶梯档（v1.0，实验性，未真机）：ID `onyx-141hz-oc1305`，`ko/onyx/onyx141.ko`，23704 字节，SHA-256 `fe9d101d50ab67c0c9a1a1388876c54521c9e3728c0e04d74eb4e9e75f108bbd`，`insmod inject=1` 即烧录 1305000000MHz≈141Hz，源码 [`src/oc_ladder.c`](../src/oc_ladder.c)
- 阶梯档（v1.0，实验性，未真机）：ID `onyx-143hz-oc1320`，`ko/onyx/onyx143.ko`，23704 字节，SHA-256 `7cea8e4ac3ef629bbe76747ae0fce2da82956800441f86ca86a87a04c7f36083`，`insmod inject=1` 即烧录 1320000000MHz≈143Hz，源码 [`src/oc_ladder.c`](../src/oc_ladder.c)
- 阶梯档（v1.0，实验性，未真机）：ID `onyx-144hz-oc1330`，`ko/onyx/onyx144-1330.ko`，23704 字节，SHA-256 `7c37531c09dea132cae529b8dddcbd2ab60d424c1619738b0fcb50e2557732f8`，`insmod inject=1` 即烧录 1330000000MHz≈144Hz，源码 [`src/oc_ladder.c`](../src/oc_ladder.c)
- 阶梯档（v1.0，实验性，未真机）：ID `onyx-137hz-oc1265`，`ko/onyx/onyx137.ko`，23704 字节，SHA-256 `04c68f0748bccc01d48bd2d57f66f1c5607d2c997a72f129f2779526cd26cd13`，`insmod inject=1` 即烧录 1265MHz≈137Hz，源码 [`src/oc_ladder.c`](../src/oc_ladder.c)。对应用户 DTBO 实测「1265=144档实跑137+」稳定点，用于钉死 1250 与 1272 之间的上限
- 旧内核适配（v3.0，实验性，未在该内核真机验证）：ID `onyx-135hz-oc136b-v3.0-ab15511674`，`ko/onyx/onyx135-ab15511674.ko`，33192 字节，SHA-256 `0d52c720afae8ea0f77cd4496abf16a8c67dc40142b8d2c29f565f829e2dfa76`，源码 [`src/oc136b-ab15511674.c`](../src/oc136b-ab15511674.c)。适配 `6.6.118-android15-8-ge56cf6b09cca-ab15511674-4k`（HyperOS 3 / Android 16 一类旧 ROM）；旧 ROM 厂商 `msm_drm.ko` 的 `priv_info->clk_rate_hz` 位于 `+0xf18`（新内核 `+0xf78`），详见下文「旧内核 ab15511674 适配」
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

## 历史测试记录（2026-12-26，v3.1）

- 内核日志出现 `OC136 IN-PLACE REWRITE`，`set_mode` 日志 `fps=135 clk=1250000000`
- `com.hm.fps`（读取 `Display.getRefreshRate()`）读到 **135 Hz**
- SF `activeMode=135Hz`，`baseMode mDisplayModeSpecs render:(0,135)`，DRM modes 含 `1280x2772x135vid`
- 运行时从干净 120 Hz 基线启用，`com.hm.fps` 读到 135 Hz、`set_mode fps=135 clk=1250000000`、0 条 `failed to find mode`
- 空闲瞬间偶发 122–130 Hz 波动为 MIUI 动态刷新率策略短暂降档，触摸屏幕后恢复 135 Hz，非模块失效

## 验证证据（2026-12-27，v3.0 运行时复现）

- 预置 `system peak_refresh_rate/min_refresh_rate=135`、`global user_preferred_refresh_rate=135`、`secure user_refresh_rate=120`；设备解锁、Awake、`com.hm.fps/.hm` 前台
- `insmod onyx135-legacy.ko inject=1`；单次 `service call SurfaceFlinger 1035 i32 2` → sleep 1 → `i32 0` → sleep 2 → 立即 `kill composer-service` 一次
- 等用户态软重启（zygote64/SurfaceFlinger/composer-service/system_server 新 PID，约 30–60s）完成后唤醒解锁 → `com.hm.fps` 前台 → `1035 i32 0` 选 mode0 → 写 `secure miui_refresh_rate=135`、`secure user_refresh_rate=135`、`system is_smart_fps=0`
- 结果：DRM `135vid/90vid/60vid/30vid`，SF `[135.0, 90.0, 60.000004]`，`activeMode=135.00Hz(id=0)`，`baseModeId=1 render(0.0 135.0)`，`FPS cur:135`，`set_mode fps=135 clk_rate=1250000000`，`com.hm.fps` 连续读到 135（偶发 122–126），`Command transfer failed=0`，`failed to find mode` 仅触发期 21 条不再增长
- 熄屏至 AOD 关闭（`keyevent 26` → 约 30s 后 BL=0）再开屏：BL=1365、CF/DSI=0，解锁后 `com.hm.fps` 仍 135
- 2 次独立复现均成功（其中一次重启后清干净基线从头复现）

## 144 Hz 实验性条目（oc144 v1.0，已首测：活跃期真 144，LP 第二循环黑屏）

`src/oc144.c` / `ko/onyx/onyx144.ko` / `profiles/onyx-144hz.json`。挂接点、结构偏移、
写入顺序与一次性触发约束完全沿用已验证的 v3.0 就地改写核心，仅目标值参数化：

- `new_fps`（默认 144，允许范围 [121,165]）、`new_clk_hz`（默认 1333188000，允许范围
  (1110990000, 1.5GHz]），init 内校验并一次性推导派生值，handler/workqueue 不再重算；
- DSI bit clock：1110990000 × 144/120 = **1333188000 Hz**（精确整除，无舍入）；
- DRM pixel clock：468211 kHz × 1333188000/1110990000 = **561853 kHz**（随时钟比例推导；
  默认档与 fps 比例结果一致）；厂商 `crtc_clock@+28` 同步写；
- DRM mode name：`1280x2772x144vid`（17 字节含 NUL，与已验证血统写入宽度一致）；
- 加固项（相对 v3.0 新增）：`ksize(priv) ≥ 0xf80` 才写 priv 时钟；`-Wall -Wextra` 自身代码零告警；
- 不引入 snprintf / 浮点 / 格式化数字拼接，符号集收敛在 v3.0 已被设备接受的 14 项 CRC 内。

### 静态核对结果（2027-01-01，`tools/verify_ko_abi.py`，全部通过）

| 项 | 结果 |
| --- | --- |
| vermagic | 与 catalog 声明逐字符一致 |
| KCFI `init_module` type-ID | `.init.text` 首 word `a6c5b136` |
| struct module 布局 | `cleanup_module` 偏移 `0x5b8` |
| 未定义符号覆盖 | 13 个 + module_layout 全有 `__versions` 条目（14 项 = 896 B） |
| CRC 逐项 | 与设备已接受的 v3.0 二进制及 msm_drm symvers 双基准一致 |
| 段结构 | `__versions/.modinfo/.init.text/.note.gnu.build-id` 与基线同构 |

### 首测记录（2027-01-01 22:2x，用户真机，证据 `oc144-black-0101-dmesg.txt` 2.1MB）

- `insmod onyx144.ko inject=1`（默认 144Hz/1333188000Hz）→ 单次触发成功，dmesg
  `OC144 IN-PLACE REWRITE: 120Hz -> 144Hz/1333188000Hz`、DRM `561853kHz/144vid` 发布正常；
- **活跃期真跑 1333.188MHz**：驱动 `set_mode clk_rate=1333188000 fps=144` 出现 10 次，
  首用约 3 分钟无异常 → 面板/链路在活跃路径可达 144 全速，高于 DTBO 时代观察的 ~1272 异常点；
- 第一个 LP 循环（t=560s suspend→resume，伴随 `panel not initialized!` 警告）幸存并重编程成功；
- **第二个 LP 循环（t=587–621s）崩溃**：`Command transfer failed` ×98、`dsi_dma_cmd_timeout` ×98、
  `underrun` ×8、`failed to find mode` ×56，系统停在 Dozing，开屏无画面 = 黑屏；
- `adb reboot` 恢复，基线干净（无 oc144、modes 回 120vid、CTF=0）；settings 六条 144 需单独恢复。
- 同日第二次默认档复测（证据 `oc144-1333-2nd-0101-dmesg.txt`）暴露**第二种失败签名**：
  熄屏干净（CTF=0）、开屏上电路径被厂商校验拒绝——
  `dsi_ctrl_host_timing_update: invalid panel mode for resolution switch` → `dsi_display_prepare`
  rc=-22 → `buffer underrun` ×9，面板点不亮、系统停 Dozing。即 1333.188MHz 在 LP 命令与
  分辨率切换校验两面都撞墙，上限必须在 (1250, 1333) 内阶梯确定。

随后 oc135 v1.1 对照构建在同机同流程下 135/1250MHz 两轮 LP 全过（见「对照构建」章节），
排除代码因素：本条目黑屏为 **LP 路径时钟裕量**问题，与 135 的 S1 同源。

### 真机阶梯方案（找 LP 稳定上限，靠近 144）

已知边界：1250MHz LP 稳定（v3.0 与 oc135 双重证明）；1272MHz 实测**静默失锁黑屏**（CTF=0/timeout=0/underrun=0，证据 `oc1272-black-0102-dmesg.txt`）；1333.188MHz 活跃期稳定、LP 第二循环崩（CTF×98）或开屏切换校验 rc=-22+underrun。由此新增 `oc1265`（1265MHz，≈137Hz）单档钉死 1250~1272 之间的上限。
上限在两者之间，线性映射 ≈135→144Hz。每档操作：

1. **重启**清场（就地改写不可 rmmod 回滚），开机后只读核对干净基线（无模块、120vid、CTF=0、
   `failed to find mode` 不增长）；
2. `su -c 'insmod /data/local/tmp/onyx144.ko inject=1 new_fps=<FPS> new_clk_hz=<CLK>'`，
   档位建议 `1272000000/137` → `1290000000/139` → `1305000000/141` → `1320000000/143`，
   按结果二分；1265MHz 及以下视为已知安全区不必重复；
3. 单次 `1035 i32 2` → sleep 1 → `i32 0` → 立即 kill composer-service → 等软重启 →
   `i32 0` → 写 6 条 settings（值=<FPS>）→ `com.hm.fps` 确认读数为标称 fps（允许 ±2 波动）；
4. **两轮**「熄屏→等 AOD 关闭（≈30s）→开屏解锁→verify」；期间盯 `Command transfer failed`
   计数（基线 0，任何增长即判该档 LP 不稳，判黑屏只用亮度节点）；
5. 通过则升一档，失败即记该档为上限-1 档并 `adb reboot` 清场；每轮只改一个变量。

2027-01-01 起提供**单档 KO**（`oc1272/oc1290/oc1305/oc1320/oc1330`，源
[`src/oc_ladder.c`](../src/oc_ladder.c)，批量构建 [`scripts/build_ladder.sh`](../scripts/build_ladder.sh)）：
`insmod ocXXXX.ko inject=1` 即为本档，无需输入参数，App 目录直接选择；
`onyx144.ko` 保留用于任意频率覆盖。PC 侧亦可用
[`scripts/ladder_level.sh`](../scripts/ladder_level.sh) 做单档自动化（每档独立开机、
自动两轮 LP 复测、黑屏自动重启恢复）。

1. 每轮开机基线先只读核对（无 oc144、DRM 无 144vid、settings 基线、CTF/FTM=0）；
2. 第一轮 `insmod onyx144.ko inject=1 new_fps=144 new_clk_hz=1250000000`：仅证明管线在
   已知安全时钟下可用（预期实际 ≈135~136Hz，以 `com.hm.fps` 读数为准，不以模块日志判生效）；
3. 之后每轮只改 `new_clk_hz`（1250→1272→1290→1310→1333.188MHz，重启一次进一档），
   每档记录 com.hm.fps、`set_mode clk_rate`、CTF/`failed to find mode` 计数、
   熄屏→AOD 关闭→开屏复测与花屏观察；
4. 任一档出现持续 CTF、闪屏或黑屏即停在该档，重启清场并记入本节；
   1333MHz 全档稳定才允许把本条目升级 verified 并更新 `verifiedOn` 与证据摘要。

触发纪律与 135Hz v3.0 相同：单次 `1035` 触发后立即重启 HWC，禁止连续触发；
`rmmod` 不回滚就地改写，彻底恢复需重启。

## 对照构建：oc135 v1.1（oc144 方法，135Hz/1250MHz，已验证）

用途：判定 oc144@1333.188MHz 首测（2027-01-01）「活跃期真 144 可用、第二个 LP 循环 CTF 风暴黑屏」
是**时钟/面板裕量**问题还是**代码**问题。本 KO 与 oc144 共享同一份代码路径（派生自
`src/oc144.c`，仅目标值改回 v3.0 已验证的 135Hz / 1250MHz），静态核对同样全过
（vermagic / KCFI a6c5b136 / cleanup@0x5b8 / 14 项 CRC 对齐设备已接受的 v3.0 基线）。

### 验证证据（2027-01-01，真机 A/B，用户操作 + leader 只读取证）

- 内核日志 `OC135 IN-PLACE REWRITE: 120Hz -> 135Hz/1250000000Hz` ×1（单次触发）
- 驱动 `dsi_display_set_mode ... clk_rate=1250000000` 出现 **8 次**（含 suspend-resume 后重编程）
  → 135 真生效，非「未跑到档位」的 confound
- DRM `card0-DSI-1/modes` 首档 `1280x2772x135vid`；SF `renderFrameRate=135.0`、
  `supportedRefreshRates=[135.0, 90.0, 60.000004]`
- `Command transfer failed` = **0**
- `failed to find mode` 58 条，全部集中在触发期，末条 t=435s 后 5 分钟零新增（与 v3.0 复现 21~59 同模式）
- 熄屏进入 Dozing 后正常唤醒，**两轮无黑屏**；设备 adb 全程在线

结论：同代码路径在 135/1250MHz 与 v3.0 行为一致，A/B 对照成立，**方法无误**；
oc144 首测黑屏归因于 1333.188MHz 超出面板 LP 路径裕量，非本方法的代码缺陷。
与 oc136b v3.0 唯一有意差异（DRM pixel clock 公式推导 526794 vs 手写 526737）实测亦无害。

与 oc136b v3.0 的唯一有意差异：DRM pixel clock 由时钟比例推导为 **526794 kHz**
（v3.0 手写 fps 比例值 526737，差 0.011%，仅影响 DRM 信息字段，不影响编程的 DSI 时序）。
`mode` 字段写入值（fps@0x2c=135、clk@0x30=1250000000、priv+0xf78=1250000000）与 v3.0 完全一致。

判据（A/B）：

- 若本 KO 行为与 v3.0 一致——单次触发后 `com.hm.fps` 读 135、`clk_rate=1250000000`、
  熄屏→AOD 关闭→开屏两轮存活——则 oc144 的 LP 黑屏归因于时钟裕量，代码路径无误；
- 若本 KO 在 1250MHz 也复现 LP 黑屏（而 v3.0 同参数安全），则本方法存在真实缺陷，
  需按差异逐项定位（唯一已知差异是 526794 那个信息字段）。

`profiles/onyx-135hz-oc135.json` 已在 verify 步骤后追加第二轮熄屏→开屏复测。
状态 experimental，待用户真机 A/B 结果。

## 旧内核 ab15511674 适配（HyperOS 3 / Android 16）

同一型号 onyx 在旧 ROM（如 HyperOS 3.0.305.0，Android 16）上运行
`6.6.118-android15-8-ge56cf6b09cca-ab15511674-4k`，用户态看到的「内核版本不匹配」
是 App 按 `kernelRelease` 精确匹配目录条目的结果。逐层核对结论：

### 内核加载 ABI（同一 android15-8 KMI）

- `CONFIG_MODVERSIONS=y` 时内核 `same_magic()` 只比较 vermagic 第一个空格之后的部分，
  release 串不参与比较（v3.0 KO 本身以 `vermagic=6.6.118-4k-ge148935a1d48-dirty …`
  在设备 `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` 上加载成功即是实证）；
- 从 OS3.0.305.0.WOLCNXM 全量包（8.39 GB，boot/vendor_dlkm/system_dlkm 分区按 payload
  的 XZ/BZ2 块经 HTTP Range 抽取）取出旧 ROM 490 个模块（vendor_dlkm 394 + system_dlkm 96）
  的 `__versions`：与 v3.0 KO 导入的 20 个符号逐一对照，19 个直接命中同 CRC（含
  `register_kprobe`/`unregister_kprobe`/`queue_work_on`/`system_wq`/`drm_kms_helper_hotplug_event`/
  `ksize`/`mutex_lock`/`__kmalloc` 等），余下 `copy_from_kernel_nofault` 未出现在厂商模块中，
  属同一 KMI 核心导出；
- 旧 ROM 厂商模块 `cleanup_module` 重定位偏移仍为 `0x5b8`（struct module 布局一致）；
- 旧 ROM boot 镜像内核串确认为 `6.6.118-android15-8-ge56cf6b09cca-ab15511674-4k`
  （kleaf@build-host，clang 18.0.0，2026-05-28）。

### 厂商驱动偏移（必须换 KO 的原因）

旧 ROM `vendor_dlkm` 的 `msm_drm.ko` 为 6,038,264 字节（SHA-256 `cf6730407bc09ac3…`），
新版为 6,088,512 字节（SHA-256 `7840b9394c00c2ff…`），两者均 vermagic
`6.6.57-android15-8-4k`。反汇编逐项对照：

| 字段 | 新 v3.0 | 旧 ab15511674 | 证据（旧 msm_drm.ko） |
| --- | --- | --- | --- |
| display->modes | `+0x318` | `+0x318` | `dsi_display_get_modes_helper` `f9418e74` |
| display->panel | `+0x108` | `+0x108` | `set_mode` `f9408408` 等 |
| panel mode count | `+0x5ac` | `+0x5ac` | `dsi_display_find_mode` `b945ad17` |
| mode stride | `0xd8` | `0xd8` | 多处 `mov w8,#0xd8` |
| mode fps / clk / priv | `0x2c / 0x30 / 0xd0` | `0x2c / 0x30 / 0xd0` | `set_mode` `b9402eb4` 等 |
| priv_info->clk_rate_hz | `+0xf78` | **`+0xf18`** | `set_mode` `1646ec` `ldr x4,[x9,#0xf18]`；`host_cfg` `176e1c` `add x8,x8,#0xf18`；`transfer_time` `1631d0/1631e4` `priv+0xf00/0xf0c`（新 `+0xf60/+0xf6c`） |
| priv 传输时间下限 | `+0xf64` | `+0xf04` | 同上 |
| display->connector | `+0x10` | `+0x10` | `dsi_display` 公开头文件字段顺序，面板/模式偏移同构佐证 |

差异根因：旧驱动 `dsi_panel_tx_cmd_set` 的 type 上界为 `cmp w1,#0x9f`（新 `#0xa3`），
`dsi_display_mode_priv_info` 的 `cmd_sets[]` 少 4 槽（4×0x18=0x60），其后所有字段前移 0x60。
因此旧内核**必须单独构建**带旧偏移的 KO；`oc136b-ab15511674.c` 按此改写，并额外把 priv
时钟校验升级为 fail-closed 硬门禁（不匹配直接中止，不写 mode 字段，避免新驱动上出现
「mode 1250MHz / priv 1110.99MHz」的中间态）。

面板时序数据同样一致：旧 ROM `dtbo`（fragment@93/94 的 o10u 两种面板配置）中
`qcom,dsi-supported-dfps-list = [120, 90, 60, 30]`、`timing@0` 的
`qcom,mdss-dsi-panel-framerate = 120`、`qcom,mdss-dsi-panel-clockrate = 1110990000`、
分辨率 1280×2772，与 KO 的 `count == 4`、`REC0 fps=120 / clk=1110990000` 门禁吻合。

### 静态核对（2027-01-02）

- `tools/verify_ko_abi.py` 全过：vermagic 逐字符一致、`.init.text` 首 word `a6c5b136`、
  `cleanup_module@0x5b8`、20 条 `__versions` 与基线一致、section 完整；
- 编译方式同 `scripts/build_ladder.sh`（clang-22 / ld.lld-22 / gki66_restore BTF_MODULES=1）；
- **未在该内核真机运行**：条目为 `experimental`，启用流程与 v3.0 相同；
  若加载后无 `OC136 IN-PLACE REWRITE` 或驱动日志出现 `priv clk not 1110MHz`，说明该 ROM
  的 vendor_dlkm 布局仍不同，KO 会 fail-closed 不写入，需抓取该机 `msm_drm.ko` 重新定位。

## 注意事项

- 仅适用于上述 `device` 与 `kernelRelease` 完全一致的设备；换内核或 OTA 后需重新编译匹配条目。
- 旧内核条目（`ab15511674`）尚未真机验证，仅静态核对通过；同型号不同 OTA 的 vendor_dlkm 可能再变，首次使用请查看 dmesg 中是否出现 `OC136 IN-PLACE REWRITE`。
- v3.0 运行时：`1035` 只触发一次后立即重启 HWC；**禁止连续多次触发**（改写后再次请求 120Hz 会触发 `failed to find mode` 风暴/闪屏）。v3.1 的 REC3 120Hz fallback 可避免该风暴。
- 写完 3 条 settings 后若 `com.hm.fps` 仍显示 120，做一次熄屏到 AOD 关闭（约 30s）再开屏解锁即可稳定读到 135。
- 关闭方式：`rmmod oc136b` + 恢复 settings + 重启 HWC 可结束模块作用；`rmmod` 不会回滚已就地改写的 mode / 时钟，彻底恢复原厂需重启手机（重启后内存改写自动失效）。
- 不改 `PREFERRED` 标志，不主动调用 vendor 复杂内核函数，避免 modeset 死锁。
- 不写入任何分区；使用前请自行评估风险。
