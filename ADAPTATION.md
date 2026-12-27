# 适配指南：从一台新设备到可提交条目

本文讲**怎么适配**：给一台新设备（或同机型的新内核）做出可收录的 KO 与配套配方。
原理与利用链先读 [`PRINCIPLE.md`](PRINCIPLE.md)；收录标准与提交流程见
[`CONTRIBUTING.md`](CONTRIBUTING.md)。onyx 的完整参考实现与实测数据见
[`devices/onyx.md`](devices/onyx.md) 和 [`src/oc136b-v3.0.c`](src/oc136b-v3.0.c)。

## 0. 先判断可行性

动手前先确认下面几条，任何一条不满足就不要硬上：

- 设备有可用的 `su` 通道，且内核允许加载模块（`CONFIG_MODULES=y`、未强制拒绝第三方模块）；
- 能拿到或复现与目标内核**完全一致**的构建环境（内核源码、配置、编译器等），以做出 ABI 匹配的 KO；
- 系统使用高通 `msm_drm` 一类由 vendor 持有运行时可写模式表的显示驱动，且用户态刷新率设置可以改变选档；
- 面板 + DDIC + PHY 有可能承受目标刷新率 / 时钟（这是硬件能力，必须真机逐档验证）；
- 测试设备可恢复（重启能清掉内存改动），并接受任何内核模块都有黑屏 / 死机风险。

**同 SoC、同 Android 版本、同机型不同 OTA 都不能作为复用的理由**：KO 与内核构建一一绑定，
结构偏移也可能随内核版本 / 厂商定制变化。

## 1. 采集设备与内核身份

适配从取证开始，先把以下信息记录下来（后续写进 `devices/<device>.md`）：

```sh
adb shell getprop ro.product.device        # device，忽略大小写
adb shell getprop ro.build.fingerprint     # 验证时系统指纹
adb shell uname -r                         # kernelRelease，需逐字符一致
adb shell cat /proc/version                # 内核构建信息
adb shell su -c 'cat /proc/modules'        # 已加载模块、大小、依赖
adb shell su -c 'modinfo msm_drm.ko'       # 若可得：vermagic、version 等
adb shell su -c 'zcat /proc/config.gz | grep -E "CONFIG_(MODULES|MODVERSIONS|CFI_CLANG|KPROBES|DEBUG_INFO_BTF_MODULES)="'
```

还需要：目标内核源码（或至少有匹配的 `vmlinux` / `msm_drm.ko` 用于反汇编与 BTF 分析）、
构建所用 toolchain 版本、设备的 `/proc/config.gz`（或从内核镜像提取的配置）。
onyx 的设备、指纹、内核串与 `vermagic` 示例见 [`devices/onyx.md`](devices/onyx.md)。

## 2. 定位挂接点与结构偏移

这一步决定 KO 能不能工作，**不能照抄其他内核的偏移**。

1. **挂接点**：在目标 `msm_drm` 中找一个会传入 `dsi_display *` 或 `dsi_display_mode *`
   的调用点（onyx 用 `dsi_display_set_mode` 的 `x0` / `x1`），并确认：
   - arm64 调用约定下参数寄存器对应关系；
   - 该函数在用户态切刷新率 / 重枚举时会被调用；
   - 在 kprobe handler 里可以只做只读检查并 `schedule_work()`。
2. **结构偏移**：从目标内核源码、BTF（`pahole`）或 `msm_drm.ko` / `vmlinux` 反汇编推导：
   - `dsi_display` 中 modes 数组指针、panel 指针、DRM connector 指针的偏移；
   - panel 中模式数量字段的偏移；
   - `dsi_display_mode` 的记录步长，以及 fps、clk、priv_info、timing 区域的偏移；
   - `priv_info` 中真实时钟字段的偏移；
   - 需要同步 DRM 时，connector → `drm_device` → 模式链表的路径与 `drm_display_mode` 的 clock / name 偏移。
3. **真机核对**：先做**只读探针**（insmod 后只打印读到的值，不写任何字段），
   对照设备实际分辨率、模式列表、时钟值逐项确认偏移。参考源码里保留了早期的布局扫描 /
   模块参数覆盖代码，可作为取证辅助；但 onyx 已验证的就地改写路径用的是固定偏移，且每次
   写入前都会 fail-closed 核对源值。

## 3. 选目标时序与改写策略

- **目标值**：从目标面板的原生时序出发，保持 resolution / porch / VFP 不变，按比例提升
  pixel clock 与 DSI bit clock（onyx：120Hz/1110.99MHz → 135Hz/1250MHz，
  DRM pixel clock 468211→526737 kHz）。目标必须是面板实测能稳定的值；
  建议从小到大逐档试，每次只改一个变量，不要一步到位。
- **原地改写**（onyx 主线）：改写原最高刷新率那一档，避免系统按旧列表选回旧档或熄屏后回退。
- **是否保留 fallback**：如果想在另一个槽位保留源刷新率，注意该槽位**原生的 `priv_info` /
  `cmd_sets` 必须保留**，只拷 timing/porch；否则可能触发 `failed to find mode` 风暴。
  onyx v3.1 的 REC3 fallback 仍在「息屏→AOD 关闭→开屏」路径出现 S1 黑屏，属实验性，
  不要直接照搬。
- **DRM 同步**：确认目标内核的 DRM 模式是否从 vendor 模式转换而来；如果 SurfaceFlinger
  仍显示旧名称 / 旧时钟，需要更新对应 `drm_display_mode` 并触发 `drm_kms_helper_hotplug_event()`。
- **用户态**：确认厂商刷新率相关的 settings 键、显示服务（HWC）名称与触发方式，
  把实测可用的启用步骤写进 `profiles/<variant>.json`（见第 6 节与 `CATALOG_SCHEMA.md`）。

## 4. KO 实现约束（fail-closed）

- **kprobe handler 保持最小**：只做判断和 `schedule_work()`；不在原子 / 抢占关闭上下文
  分配内存、睡眠或注销 kprobe（`unregister_kprobe` 会 `synchronize_rcu()`，在 handler 内会 panic）。
- **所有可疑内核地址用 `copy_from_kernel_nofault()` 读**，读失败即中止；指针需做高地址、
  对齐等合理性检查；数组访问用 `ksize()` 等做上界校验。
- **每次写入前核对源值**：fps / clk / priv 时钟等原值不符就不写并记录原因；不要凭
  「读不到 / 没报错」判断生效。
- **一次性保护**：用原子标志 / done 标志防止重复调度或重复注入；不要连续触发模式切换。
- **只改必要的内存字段**：不改 DRM `PREFERRED`；不主动调用 vendor 复杂内核函数
  （曾导致 modeset 死锁）；只做 hook 与必要的内存改写。
- **不写分区、不开机自启、不做持久化**；`rmmod` / 重启应能结束影响（就地改写需重启才清内存，
  见第 8 节）。
- **参数白名单**：`insmodParams` 只能包含 App 允许的安全字符；模块参数尽量只读（0444），
  测试用的可变开关不要带到收录条目里。
- **源码可审计**：包含 `MODULE_LICENSE("GPL")`，许可与内核一致（GPL-2.0），
  并确保仓库内源码能独立编译（例如 onyx 的 `src/memcpy_stub.h`）。

## 5. ABI：精确匹配与构建

### 为什么必须精确匹配

Linux 内核模块加载时会逐项校验：

1. **`vermagic`**：内核版本字符串 + 配置标志 + 架构，与具体内核构建强绑定；
2. **符号 CRC（`CONFIG_MODVERSIONS`）**：每个引用的内核符号都有构建期 CRC，跨内核不可复用；
3. **KCFI type-ID（`CONFIG_CFI_CLANG`）**：`.init.text` 入口的 type-ID 前缀需与目标内核一致；
4. **`struct module` 布局**：受 `CONFIG_DEBUG_INFO_BTF_MODULES` 等配置影响，布局错位会在
   `mod_sysfs_setup` 阶段崩溃。

因此同 SoC、同 Android 版本、甚至同机型不同 OTA 的 KO 都不能混用。App 按
`device` + `uname -r` 精确匹配，仓库无条目即显示「不支持」，这是刻意的安全边界。

### `vermagic` 与 `kernelRelease` 的分工

- `kernelRelease` 来自真机 `uname -r`，是 **App 下载匹配** 键；
- `vermagic` 是 KO 的 `modinfo -F vermagic` 输出，是 **加载 ABI** 校验依据；
  设备已加载 vendor ko 的 `.modinfo` 可作 ABI 基线参考；
- 两者**不是同一串，也不要求相等或前缀关系**（内核构建来源不同），
  不得用 `uname -r` 去推导 `vermagic`；
- `catalog.json` 里 `vermagic` 需与 KO 的 `modinfo -F vermagic` 输出一致，
  `tools/validate_catalog.py` 会核对；
- `moduleVersion` 是产品版本（供 App 展示与同机型排序），重建 KO 时应同步源码里的
  `MODULE_VERSION`，避免与 `modinfo -F version` 不一致。

### 构建要点（高通 GKI 6.6 / clang 示例）

- 使用与目标内核一致的源码树与 `clang-22` / `ld.lld-22`（以目标内核实际 toolchain 为准）；
- 以真机 `/proc/config.gz` 覆盖 `.config`，执行 `olddefconfig` 与 `modules_prepare`；
- 若目标内核开启 `CONFIG_DEBUG_INFO_BTF_MODULES=y`，而本地 `pahole` 版本不足导致该宏被丢弃，
  需在 `include/generated/autoconf.h` 中显式补回，保证 `struct module` 布局一致；
- 开启 `CONFIG_CFI_CLANG` 时使用 `-fsanitize=kcfi`（不加
  `-fsanitize-cfi-icall-experimental-normalize-integers`），保证 KCFI type-ID 一致；
- 以真机 `/proc/modules` 中 `msm_drm.ko` 的 CRC 与 `Module.symvers` 核对所有 `__versions` 条目；
- onyx 参考源码尾部包含手工构建的 ABI 元数据（`MODULE_INFO(vermagic, ...)`、
  `__this_module`、`__versions[]`）；适配时可沿用该方式，但所有 `vermagic`、
  symbol CRC 与 `moduleName` 必须换成目标内核自己的值。

## 6. 用户态配方（profile）

收录条目不再把某一机型的启用步骤硬编码在 App 里，而是由 `profile` 指向的 JSON 描述，
App 按通用 `steps` / `verify` 解释执行。新增机型时：

- 在 `profiles/` 下新增档位描述文件（字段规范见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)）；
- `settings` 分为 `pre`（加载前）与 `post`（用户态重启后）两阶段；
- `steps` 按顺序列出：要求亮屏解锁 → 保持唤醒 → 写前置 settings → `insmod` →
  触发模式切换（如单次 `surfaceflingerModeTrigger`）→ 重启 HWC → 等待用户态软重启 →
  唤醒解锁 → 再触发一次 → 写后置 settings → 运行 `verify` → 熄屏 / 亮屏复核；
- `verify.checks` 至少覆盖：模块已加载、dmesg 出现成功标记、DRM 含目标模式名、
  活跃模式刷新率、baseMode 刷新率、第三方 App 读数、无 `Command transfer failed`、
  `failed to find mode` 不增长；
- `restore` 写明 `rmmod`、恢复 settings 以及是否需要重启设备；
- App 不自动跳转第三方 App；需要前台 App 读数时由用户自行进入。

onyx 的可参考样例：`profiles/onyx-135hz-v3.0.json`（verified）与
`profiles/onyx-135hz-v3.1.json`（experimental）。

## 7. 真机验证与证据

按阶段推进，每阶段只增加一个变量，并保存证据：

1. **阶段 0（只读）**：加载探针版本，确认挂接点命中、偏移读值与设备实际一致；
2. **阶段 1（加载）**：加载 KO，确认模块出现在 `/proc/modules`、dmesg 出现预期日志；
3. **阶段 2（启用）**：按 profile 顺序执行，确认 dmesg 出现 `verifyLog`、
   DRM modes 出现目标模式、SurfaceFlinger 选中目标刷新率；
4. **阶段 3（稳定性）**：熄屏到 AOD 关闭（onyx 约 20–30 秒）再开屏、解锁，
   重复多次；检查 `failed to find mode` / `Command transfer failed` 增长、
   亮度 / 黑屏 / 闪屏异常；
5. **阶段 4（恢复）**：`rmmod` + 恢复 settings + 重启 HWC，确认系统回到原状
   （就地改写需重启设备，见第 8 节）。

验证硬性要求：

- `uname -r` 与 `getprop ro.product.device` 与条目完全一致；
- `insmod <ko> <insmodParams>` 成功，模块出现在 `/proc/modules`，dmesg 出现 `verifyLog`；
- **以第三方刷新率 App 的 `Display.getRefreshRate()` 读数为准**，不以模块自身日志自证；
- 熄屏约 20 秒后开屏，刷新率不回退；关闭模块后系统恢复正常；
- 记录验证日期、系统指纹与证据摘要到 `devices/<device>.md`。

遇到黑屏、持续 `Command transfer failed` 增长、adb 失联等严重异常时：先保存证据
（dmesg 快照、最后状态读数），再重启恢复；**不要反复自动重试同一实验**。

## 8. 恢复与回滚

- **`rmmod` 只取消 kprobe / 工作队列**：就地改写路径没有保存旧值快照，不会还原已改写的
  mode、priv_info 时钟与 DRM mode（是否实现回滚取决于模块源码，不能假设）。
  **彻底恢复需要重启设备**（重启后内存改写自然失效）。
- 改过的厂商 settings 要按 `restore` / profile 记录恢复（否则重启后系统仍按 135Hz 选档）；
- 重启恢复后做一次只读核对：原模式列表（如 120vid）、原时钟、settings 基线。

## 9. 安全原则

- 不在内核模块中主动调用 vendor 复杂函数（曾导致 modeset 死锁）；只做 hook 与只读内存访问；
- 所有写入前 fail-closed 校验源值，条件不符直接拒绝注入；
- 不修改 DRM `PREFERRED` 标志，避免不可预期的重启与模式选择异常；
- 每份收录 KO 必须附带可审计源码，许可与内核一致（GPL-2.0）；
- 不写分区、不开机自启、不绕过系统校验；只接受真机验证过的 KO。

## 10. 常见坑（onyx 实测教训）

- **只改 mode 不改 `priv_info` 时钟**：fps / DRM 看起来变了，但 PLL 仍在旧时钟，表现是假 135 或显示异常；
- **只改 vendor 表不改 DRM / 不 hotplug**：SurfaceFlinger 仍按旧模式列表选档；
- **改写后再次请求 120Hz**：没有 fallback 时触发 `failed to find mode` 风暴 / 闪屏；
  v3.0 运行时必须「单次 `1035` 触发后立即重启 HWC」，禁止循环触发；
- **`rmmod` 以为恢复原状**：就地改写不回滚，重启才彻底恢复；
- **dmesg 没出现 `OC136 IN-PLACE REWRITE`**：不一定是加载失败，也可能是尚未触发到
  120Hz / 1110.99MHz 源模式，或已经注入过一次（一次性标志）；
- **把同 SoC 的偏移 / 时钟 / 设置键照搬到另一台设备**：内核结构偏移、ABI、面板时序与厂商
  用户态实现都可能不同，必须重新取证与实测；
- **只看模块自身日志 / 部分验证就标 verified**：验收以第三方 App 读数和 AOD / 息屏复测为准，
  已知存在黑屏路径的版本只能标 experimental。

## 参考实现

- 已验证：`src/oc136b-v3.0.c` + `ko/onyx/oc136b-v3.0.ko` + `profiles/onyx-135hz-v3.0.json`
- 实验性：`src/oc136b.c` + `ko/onyx/oc136b.ko` + `profiles/onyx-135hz-v3.1.json`
- 单机型记录：[`devices/onyx.md`](devices/onyx.md)
- 字段规范：[`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)
- 收录与提交：[`CONTRIBUTING.md`](CONTRIBUTING.md)
