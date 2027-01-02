# 适配流程

本文说明如何为新机型或新内核构建完成 KO 适配并达到收录要求。工作原理见
[`PRINCIPLE.md`](PRINCIPLE.md)，收录与提交要求见 [`CONTRIBUTING.md`](CONTRIBUTING.md)。
onyx 的完整实现与实测数据见 [`devices/onyx.md`](devices/onyx.md) 及
[`src/oc136b-v3.0.c`](src/oc136b-v3.0.c)。

## 1. 可行性评估

在实现前确认以下条件：

- 设备具备可用的 `su` 通道，内核允许加载模块（`CONFIG_MODULES=y`，且未强制拒绝第三方模块）；
- 能够获取或复现与目标内核完全一致的构建环境（内核源码、配置、工具链），以生成 ABI 匹配的 KO；
- 显示驱动为 `msm_drm` 一类在运行时可修改模式表的实现，用户态刷新率设置能够改变选档结果；
- 面板、DDIC 与 PHY 可能承受目标刷新率与时钟；该条件需通过真机逐档验证确认；
- 测试设备可通过重启恢复，且可接受内核模块带来的黑屏、死机或重启风险。

同 SoC、同 Android 版本或同机型不同 OTA 均不能作为复用依据：KO 与具体内核构建绑定，结构偏移也可能随内核版本或厂商定制变化。上述条件无法满足时，不应进入实现阶段。

## 2. 设备与内核信息采集

适配从采集设备身份与内核信息开始，结果用于填写 `devices/<device>.md`：

```sh
adb shell getprop ro.product.device        # device，忽略大小写
adb shell getprop ro.build.fingerprint     # 验证时的系统指纹
adb shell uname -r                         # kernelRelease，需逐字符一致
adb shell cat /proc/version                # 内核构建信息
adb shell su -c 'cat /proc/modules'        # 已加载模块、大小与依赖
adb shell su -c 'modinfo msm_drm.ko'       # 若可得：vermagic、version 等
adb shell su -c 'zcat /proc/config.gz | grep -E "CONFIG_(MODULES|MODVERSIONS|CFI_CLANG|KPROBES|DEBUG_INFO_BTF_MODULES)="'
```

此外需要准备：目标内核源码（或用于反汇编与 BTF 分析的 `vmlinux` / `msm_drm.ko`）、
构建所用工具链版本、设备 `/proc/config.gz` 或从内核镜像提取的配置。
onyx 的设备、指纹、内核串与 `vermagic` 示例见 [`devices/onyx.md`](devices/onyx.md)。

## 3. 挂接点与结构偏移确认

内核结构偏移不可从其他内核构建直接复用，需按以下步骤确认。

1. **挂接点**：在目标 `msm_drm` 中选择接收 `dsi_display *` 或 `dsi_display_mode *` 的调用点
   （onyx 使用 `dsi_display_set_mode` 的 `x0` / `x1`），并确认：
   - arm64 调用约定下的参数寄存器；
   - 用户态切换刷新率或重新枚举模式时会执行该函数；
   - kprobe handler 中只进行只读检查并调用 `schedule_work()`。
2. **结构偏移**：依据目标内核源码、BTF（`pahole`）或 `msm_drm.ko` / `vmlinux` 反汇编确定：
   - `dsi_display` 中模式数组指针、panel 指针与 DRM connector 指针的偏移；
   - panel 中模式数量字段的偏移；
   - `dsi_display_mode` 的记录步长，以及刷新率、时钟、`priv_info`、timing 字段的偏移；
   - `priv_info` 中时钟字段的偏移；
   - 需要同步 DRM 时，connector → `drm_device` → 模式链表的路径及 `drm_display_mode` 的 clock / name 偏移。
3. **真机核对**：先实现只读探针版本，加载后仅输出读取值、不写入任何字段，
   再与设备实际分辨率、模式列表和时钟值逐项比对。参考源码保留了早期的布局扫描与模块参数覆盖代码，
   可用于辅助定位；onyx 已验证的就地改写路径使用固定偏移，并在每次写入前核对源值。

## 4. 目标时序与改写策略

- **目标值**：基于目标面板的原生时序，保持分辨率、porch 与 VFP 不变，
  按比例调整像素时钟与 DSI bit clock（onyx 由 120Hz / 1110.99MHz 调整为 135Hz / 1250MHz，
  DRM 像素时钟由 468211 kHz 调整为 526737 kHz）。目标值必须是面板可稳定运行的值，
  建议逐档递增、每次只改变一个参数。
- **就地改写**：改写原有最高刷新率模式，避免系统按旧模式列表选回旧档或在熄屏后回退。
- **fallback 槽位**：若需要在其他槽位保留源刷新率，该槽位原生的 `priv_info` / `cmd_sets`
  必须保留，仅复制 timing / porch。onyx v3.1 在 REC3 建立 fallback 后仍在
  「息屏 → AOD 关闭 → 开屏」路径出现 S1 黑屏，该实现为实验性，不能直接照搬。
- **DRM 同步**：确认目标内核的 DRM 模式是否由厂商模式转换。若 SurfaceFlinger 仍显示旧名称或旧时钟，
  需要修改对应 `drm_display_mode` 并调用 `drm_kms_helper_hotplug_event()`。
- **用户态**：确认厂商刷新率相关 settings 键、显示服务（HWC）名称与触发方式，
  将实测可用的启用流程写入 `profiles/<variant>.json`（见第 7 节与 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)）。

## 5. 内核模块实现约束

模块采用 fail-closed 策略，需满足以下约束：

- kprobe handler 只做判断与 `schedule_work()`，不在原子或抢占关闭上下文分配内存、睡眠或注销 kprobe
  （`unregister_kprobe()` 调用 `synchronize_rcu()`，在 handler 内执行会导致内核崩溃）；
- 读取可疑内核地址使用 `copy_from_kernel_nofault()`，读取失败即中止；
  指针需校验高地址与对齐，数组访问使用 `ksize()` 等做上界检查；
- 每个字段写入前核对源值，不匹配时中止并输出原因；
- 使用原子标志或 done 标志防止重复调度与重复注入，避免连续触发模式切换；
- 仅修改必需的字段，不修改 DRM `PREFERRED`，不主动调用厂商复杂内核函数
  （存在 modeset 死锁风险）；
- 不写分区，不设置开机自启，不实现持久化；`rmmod` 或重启应结束模块作用
  （就地改写需重启后才清除内存改动，见第 9 节）；
- `insmodParams` 仅使用 App 白名单允许的字符；模块参数尽量设为只读（0444），
  测试用开关不进入收录条目；
- 源码包含 `MODULE_LICENSE("GPL")`，许可与内核一致（GPL-2.0），
  且仓库内源码应能独立编译（如 onyx 的 `src/memcpy_stub.h`）。

## 6. ABI 匹配与构建

### 6.1 加载时校验

Linux 内核加载模块时逐项校验：

1. `vermagic`：开启 `CONFIG_MODVERSIONS` 且模块带 `__versions` 时，`same_magic()` 跳过第一个
   空格前的 release 串，只比较配置标志与架构（`SMP preempt mod_unload modversions aarch64`）；
2. 符号 CRC（`CONFIG_MODVERSIONS`）：同一 KMI 代际（如 `android15-8`）内 CRC 固定，跨 KMI 代际不可复用；
3. KCFI type-ID（`CONFIG_CFI_CLANG`）：`.init.text` 入口的 type-ID 前缀必须与目标内核一致；
4. `struct module` 布局：受 `CONFIG_DEBUG_INFO_BTF_MODULES` 等配置影响，同 KMI 布局一致，
   布局不一致会在 `mod_sysfs_setup` 阶段崩溃。

以上是内核加载 ABI；KO 是否正确修改厂商驱动还取决于该 ROM 的厂商模块
（如 onyx 的 `msm_drm.ko`）内部结构偏移，这些偏移不属 KMI 保证范围，可能随 OTA 变化
（见 `devices/onyx.md` 中 `ab16143355` 与 `ab15511674` 的 `priv_info` 偏移差异）。
App 按 `device` 与 `uname -r` 精确匹配条目，仓库无对应条目时显示「不支持」，这是有意的限制。

### 6.2 vermagic 与 kernelRelease

- `kernelRelease` 来自设备 `uname -r`，是 App 下载匹配键；
- `vermagic` 是 KO 的 `modinfo -F vermagic` 输出，是加载 ABI 校验依据；
- 两者来源不同，不要求相等或存在前缀关系，不能用 `uname -r` 推导 `vermagic`；
- `catalog.json` 中的 `vermagic` 必须与 KO 的 `modinfo -F vermagic` 输出一致，
  `tools/validate_catalog.py` 会逐字符校验；
- `moduleVersion` 是产品版本，用于 App 展示与同机型排序；重建 KO 时应同步源码中的
  `MODULE_VERSION`，避免与 `modinfo -F version` 不一致。

### 6.3 构建步骤

以高通 GKI 6.6 / clang 为例：

- 使用与目标内核一致的源码树及对应工具链（onyx 为 `clang-22` / `ld.lld-22`）；
- 使用设备 `/proc/config.gz` 覆盖 `.config`，执行 `olddefconfig` 与 `modules_prepare`；
- 若目标内核启用 `CONFIG_DEBUG_INFO_BTF_MODULES=y`，而本地 `pahole` 版本不足导致该宏被丢弃，
  需要在 `include/generated/autoconf.h` 中显式补回，以保持 `struct module` 布局一致；
- 启用 `CONFIG_CFI_CLANG` 时使用 `-fsanitize=kcfi`，不添加
  `-fsanitize-cfi-icall-experimental-normalize-integers`，以保持 KCFI type-ID 一致；
- 使用设备 `/proc/modules` 中 `msm_drm.ko` 的 CRC 与 `Module.symvers` 核对所有 `__versions` 条目。

onyx 参考源码尾部包含手工构建的 ABI 元数据（`MODULE_INFO(vermagic, ...)`、`__this_module`、
`__versions[]`）。适配时可沿用该方式，但 `vermagic`、符号 CRC 与 `moduleName` 必须替换为目标内核对应的值。

## 7. 用户态配方（profile）

收录条目不在 App 中硬编码启用步骤，而是由条目的 `profile` 字段指向 JSON 配方文件，
App 按通用的 `steps` / `verify` 解释执行。新增适配时需要：

- 在 `profiles/` 下新增配方文件，字段规范见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)；
- `settings` 分为 `pre`（加载前）和 `post`（用户态重启后）两个阶段；
- `steps` 依次描述：要求亮屏解锁 → 保持唤醒 → 写入前置 settings → `insmod` →
  触发模式切换（如单次 `surfaceflingerModeTrigger`）→ 重启 HWC → 等待用户态软重启 →
  唤醒解锁 → 再次触发 → 写入后置 settings → 执行 `verify` → 熄屏与亮屏复核；
- `verify.checks` 至少覆盖：模块已加载、dmesg 出现成功标记、DRM 包含目标模式名、
  活跃模式刷新率、baseMode 刷新率、第三方 App 读数、无 `Command transfer failed`、
  `failed to find mode` 计数不增长；
- `restore` 写明 `rmmod`、恢复 settings 以及是否需要重启设备；
- App 不自动跳转第三方 App；需要前台 App 读数时由用户手动进入。

onyx 的参考文件：`profiles/onyx-135hz-v3.0.json`（verified）与
`profiles/onyx-135hz-v3.1.json`（experimental）。

## 8. 真机验证

按阶段推进，每阶段只增加一个变量，并保存证据：

1. **只读阶段**：加载探针版本，确认挂接点触发、偏移读值与设备实际一致；
2. **加载阶段**：加载 KO，确认模块出现在 `/proc/modules`，dmesg 出现预期日志；
3. **启用阶段**：按 profile 顺序执行，确认 dmesg 出现 `verifyLog`、DRM modes 出现目标模式、
   SurfaceFlinger 选中目标刷新率；
4. **稳定性阶段**：熄屏至 AOD 关闭（onyx 约 20–30 秒）后开屏、解锁，重复多次；
   检查 `failed to find mode` / `Command transfer failed` 计数、亮度异常、黑屏或闪屏；
5. **恢复阶段**：`rmmod`、恢复 settings、重启 HWC，确认系统恢复原状
   （就地改写需重启设备，见第 9 节）。

验证要求：

- `uname -r` 与 `getprop ro.product.device` 与条目一致；
- `insmod <ko> <insmodParams>` 成功，模块出现在 `/proc/modules`，dmesg 出现 `verifyLog`；
- 以第三方刷新率 App 的 `Display.getRefreshRate()` 读数为准，不以模块日志作为生效依据；
- 熄屏约 20 秒后开屏，刷新率不回退；关闭模块后系统恢复正常；
- 将验证日期、系统指纹与证据摘要写入 `devices/<device>.md`。

出现黑屏、`Command transfer failed` 持续增长、adb 失联等严重异常时，先保存证据
（dmesg 快照与最后状态读数），再重启恢复，不重复自动执行同一实验。

## 9. 恢复与回滚

- `rmmod` 只取消 kprobe 与工作队列，不会还原就地改写后的 mode、`priv_info` 时钟与 DRM mode
  （是否实现回滚取决于模块源码，不能假设）。彻底恢复需要重启设备，重启后内存改写失效。
- 修改过的厂商 settings 需按 `restore` / profile 记录的方式恢复，否则重启后系统仍可能选择目标刷新率。
- 重启恢复后进行一次只读核对：原模式列表（如 `120vid`）、原始时钟与 settings 基线。

## 10. 安全原则

- 不在内核模块中主动调用厂商复杂函数（存在 modeset 死锁风险），仅做 hook 与必要的只读内存访问；
- 所有写入前以 fail-closed 方式校验源值，条件不满足即拒绝注入；
- 不修改 DRM `PREFERRED` 标志，避免不可预期的模式选择与重启异常；
- 每份收录 KO 必须附带可审计源码，许可与内核一致（GPL-2.0）；
- 不写分区、不设置开机自启、不绕过系统校验；只接受在真机上验证过的 KO。

## 11. 已知问题（onyx 实测）

- 只修改 mode 而不修改 `priv_info` 时钟时，刷新率与 DRM 显示值会变化，但 PLL 仍使用旧时钟，
  表现为显示值不真实或显示异常；
- 只修改厂商模式表而不更新 DRM 模式、不触发 hotplug 时，SurfaceFlinger 仍使用旧模式列表；
- 改写后再次请求 120Hz 时，若没有 fallback，会触发 `failed to find mode` 风暴；
  v3.0 在运行时必须单次调用 `1035` 后立即重启 HWC，不能循环触发；
- `rmmod` 不会回滚就地改写，需要重启设备才能彻底恢复；
- dmesg 未出现 `OC136 IN-PLACE REWRITE` 不一定是加载失败，也可能是尚未触发 120Hz / 1110.99MHz
  源模式，或已执行过一次注入（一次性标志）；
- 同 SoC 设备的偏移、时钟与 settings 键可能不同，不能直接复用，需重新取证与实测；
- 仅依据模块日志或部分验证即标记为 verified 不满足要求：验收以第三方 App 读数及 AOD / 息屏复测为准，
  存在已知黑屏路径的版本只能标记为 experimental。

## 12. 参考实现

- 已验证：`src/oc136b-v3.0.c`、`ko/onyx/onyx135-legacy.ko`、`profiles/onyx-135hz-v3.0.json`
- 实验性：`src/oc136b.c`、`ko/onyx/onyx135-fallback.ko`、`profiles/onyx-135hz-v3.1.json`
- 单机型记录：[`devices/onyx.md`](devices/onyx.md)
- 字段规范：[`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)
- 收录与提交：[`CONTRIBUTING.md`](CONTRIBUTING.md)
