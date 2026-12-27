# 原理与利用链

本文说明本仓库内核模块（KO）的工作机制、内存改写路径与适用边界。文中符号名、结构偏移、时钟参数、settings 键和操作步骤均取自 onyx（Redmi Turbo 4 Pro，内核 6.6.118）的已验证实现，仅对应这一内核构建；其他机型或内核版本需要重新确认。

## 1. 基本原理

本仓库通过修改内核中 `msm_drm` 显示驱动持有的面板模式表实现刷新率提升：将已有模式的刷新率、DSI 时钟及相关 PLL 时钟改为目标值，再由用户态刷新率设置和 HWC / SurfaceFlinger 的模式重枚举选用该模式。

改动只存在于内核运行内存，不写入分区，不修改内核镜像或 DTBO。模块卸载或设备重启后改动失效。

采用就地改写而非追加新模式的原因：系统 baseMode、刷新率设置和熄屏后的模式重载都基于原有模式列表进行选择。若保留原档并追加更高档，系统仍可能回退到原档；改写原有最高档可以避免该问题。

## 2. 数据结构

| 对象 / 字段 | onyx 偏移或取值 | 说明 |
| --- | --- | --- |
| `dsi_display.modes` | `+0x318`（`u64`） | `dsi_display_mode` 数组指针 |
| `dsi_display.panel` | `+0x108`（`u64`） | 面板对象指针 |
| `dsi_display.connector` | `+0x10`（`u64`） | DRM connector 指针 |
| panel 模式数量 | `+0x5ac`（`u32`） | onyx 为 `4` |
| `dsi_display_mode` 记录步长 | `0xd8` | onyx 四条记录依次为 120 / 90 / 60 / 30 Hz |
| `dsi_display_mode` timing / porch | `+0x00 .. +0x2b` | 分辨率与 HFP / HBP / VFP / VBP，改写时保持不变 |
| `mode.refresh_rate` | `+0x2c`（`u32`） | 刷新率（Hz），源值 `120`，目标 `135` |
| `mode.clk_rate_hz` | `+0x30`（`u64`） | DSI bit clock，`1110990000` → `1250000000` |
| `mode.priv_info` | `+0xd0`（`u64`） | 模式私有数据指针 |
| `priv_info` 时钟 | `+0xf78`（`u64`） | 实际驱动 PLL 的时钟源，`1110990000` → `1250000000` |
| DRM 模式 `clock` | `468211` → `526737` kHz | 像素时钟，按 135 / 120 换算 |
| DRM 模式 `name` | `120vid` → `135vid` | DRM / SurfaceFlinger 侧的模式名 |

模式选择与显示配置的路径如下：

- 内核根据 `dsi_display.modes[]` 中的 `dsi_display_mode` 配置 timing、刷新率、DSI bit clock 和 `priv_info`；
- DRM / SurfaceFlinger 使用由厂商模式转换得到的 `drm_display_mode`（clock、name 等），两组数据需要同步修改；
- 用户态依次通过厂商刷新率设置、HWC / SurfaceFlinger 请求模式，调用内核
  `dsi_display_set_mode(display, mode)`，由驱动按该模式配置 DSI、PHY 与 PLL。

## 3. 利用链

### 3.1 进入内核与捕获参数

App 通过设备上已有的 `su` 通道加载 KO。模块必须与目标内核 ABI 匹配（`vermagic`、符号 CRC、KCFI type-ID、`struct module` 布局），否则加载失败或导致内核异常；ABI 要求见 [`ADAPTATION.md`](ADAPTATION.md)。

onyx 上 `kptr_restrict=2`，kallsyms 地址不可见，因此模块不依赖符号地址，而是通过 `register_kprobe` 按符号名挂钩 `dsi_display_set_mode`，由内核解析地址。arm64 调用约定下：

- `regs->regs[0]`：`struct dsi_display *`
- `regs->regs[1]`：本次设置的 `struct dsi_display_mode *`

挂钩在系统执行模式切换时触发，例如切换刷新率、亮灭屏或重启 HWC。

### 3.2 只读筛选与延迟执行

kprobe pre_handler 先读取 `mode+0x2c` 的刷新率与 `mode+0x30` 的时钟，只有 `fps == 120` 且 `clk == 1110990000` 时才继续，否则直接返回，不执行写入。随后从 `display+0x318` 读取模式数组，从 `display+0x108` 读取 panel 并取得模式数量，校验数量、`ksize(arr)` 对数组的覆盖范围以及指针有效性（高地址、对齐）。任一条件不满足即中止注入。

实际改写不在 kprobe handler 中执行。handler 运行于抢占关闭上下文，不能分配内存、睡眠或注销 kprobe（`unregister_kprobe` 会调用 `synchronize_rcu`，在 handler 内会导致内核崩溃）。handler 只保存所需指针并调用 `schedule_work()`，改写由工作队列在进程上下文完成；原子标志保证只调度、注入一次。

读取可疑内核地址统一使用 `copy_from_kernel_nofault()`，读取失败即退出。每个待修改字段在写入前重新核对源值，不匹配则不写。

### 3.3 内存改写

修改的字段：

- `mode+0x2c`：`120` → `135`
- `mode+0x30`：`1110990000` → `1250000000`
- `mode+0xd0` 指向的 `priv_info`：核对 `+0xf78` 原值为 `1110990000` 后写入 `1250000000`
- 不修改分辨率、porch 与 VFP，仅提高时钟和刷新率
- 不修改 DRM `PREFERRED` 标志，避免模式选择和重启异常

### 3.4 DRM 同步与用户态重枚举

从 `display+0x10` 取得 DRM connector，从 connector 取得 `drm_device`，在 connector 的 DRM mode 链表中查找 clock 为 `468211` kHz 的模式，将其 clock 改为 `526737` kHz、name 改为 `1280x2772x135vid`，然后调用 `drm_kms_helper_hotplug_event(drm_dev)` 通知 DRM 重新上报模式。

用户态按已验证的 [`profiles/onyx-135hz-v3.0.json`](profiles/onyx-135hz-v3.0.json) 执行：写入 6 条厂商刷新率 settings（见 `catalog.json`），前置 settings → `insmod` → 单次调用 SurfaceFlinger `1035` 选择模式 → 立即以 SIGTERM 重启 HWC → 等待用户态软重启（zygote64 / SurfaceFlinger / system_server 切换为新 PID，约 30–90 秒）→ 唤醒解锁后再次调用 `1035` 选择 mode0 → 写入后置 settings → 执行 verify 检查 → 熄屏至 AOD 关闭再开屏复核。

SurfaceFlinger `1035` 只能触发一次，不能循环调用。v3.0 在改写后再次请求 120Hz 会触发 `failed to find mode` 风暴，表现为闪屏或黑屏。上述流程由 profile JSON 描述，由 App 通用解释执行，不硬编码在 App 中；字段定义见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)。

### 3.5 验证

以第三方 App（如 `com.hm.fps` 读取 `Display.getRefreshRate()`）的读数为准，模块自身日志不作为生效依据。onyx 同时核对以下项目：

- dmesg 出现 `OC136 IN-PLACE REWRITE` 与 `set_mode ... clk_rate=1250000000`
- DRM modes 包含 `135vid`
- `dumpsys SurfaceFlinger` 的 `activeMode` 与 `baseMode render` 为 135
- `failed to find mode` 计数不再增长，`Command transfer failed` 为 0

完整证据见 [`devices/onyx.md`](devices/onyx.md)。

## 4. v3.1 变体

v3.1（条目 `onyx-135hz-oc136b`，状态 `experimental`）在 REC3（原 30Hz 槽位）保留 120Hz / 1110.99MHz 的 fallback：将 REC0 的 timing / porch（`0x00..0x2b`）复制到 REC3，保留 REC3 原生的 `priv_info` / `cmd_sets`，使 `dsi_display_find_mode(fps=120)` 能够命中，避免运行时 120Hz 请求引发 `failed to find mode` 风暴。

该版本在 2026-12-27 复测中于「息屏 → AOD 关闭 → 开屏」路径出现 S1 黑屏（`Command transfer failed` 从 0 增至 28），因此标为实验性，默认推荐版本仍为 v3.0。该结果表明：fallback 槽位的私有命令序列与时钟必须与模式本身匹配，仅复制 timing 不能保证低功耗路径安全；新机型不应直接套用此 fallback 设计。

## 5. 适用条件与边界

- 设备可通过 `su` 加载第三方内核模块，且 KO 与目标内核 ABI 精确匹配；
- 驱动将面板模式表保存在可写的运行内存中，用户态设置能够改变其选档行为；
- 面板、DDIC 与 PHY 能稳定承受目标时序与时钟。目标值取决于硬件能力，需要真机逐档验证，onyx 的 1250MHz / 135Hz 不适用于其他面板；
- 改动不持久化，重启后恢复；被修改的厂商 settings 需按 profile 记录的方式恢复；
- 风险：内核模块运行在 ring 0，偏移错误、竞态或时序超限均可能导致黑屏、死机或重启。验证应在可恢复的设备上进行，并遵守 [`ADAPTATION.md`](ADAPTATION.md) 的安全约束。

## 6. 移植时需要替换的内容

| 类别 | onyx 参考实现 | 新机型 / 新内核需要确认的内容 |
| --- | --- | --- |
| 挂接点 | kprobe `dsi_display_set_mode`，`x0=display`、`x1=mode` | 在目标 `msm_drm` 中选择带 `dsi_display *` 或 mode 指针的调用点，并核对参数寄存器 |
| 结构偏移 / 步长 | `modes@+0x318`、`panel@+0x108`、`count@panel+0x5ac`、步长 `0xd8`、`priv_clk@+0xf78` 等 | 依据目标内核源码 / BTF / 反汇编重新推导，并用只读探针在真机核对 |
| 源 / 目标时序 | 120Hz / 1110.99MHz → 135Hz / 1250MHz | 按目标面板能力选值，并逐档验证稳定性 |
| DRM 同步 | clock `468211`→`526737` kHz、name `120vid`→`135vid` | 确认目标内核是否需要更新 DRM mode / hotplug，并重新计算 clock |
| 用户态配方 | 6 条 settings、HWC 服务、单次 `1035` 触发等（profile） | 实测目标系统的设置键、服务名与触发方式，写入 `profiles/*.json` |
| fallback / 恢复 | 重启清除内存改写；rmmod 不还原就地改写 | 按目标内核行为设计回滚方式，并记录到 `devices/<device>.md` |

适配流程、构建要求、真机验证与已知问题见 [`ADAPTATION.md`](ADAPTATION.md)；收录与提交要求见 [`CONTRIBUTING.md`](CONTRIBUTING.md)。
