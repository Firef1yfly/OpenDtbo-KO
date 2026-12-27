# 原理与利用链

给想适配新机型的人：先用本文弄明白「为什么可行、每一步在干什么」，再按
[`ADAPTATION.md`](ADAPTATION.md) 动手，按 [`CONTRIBUTING.md`](CONTRIBUTING.md) 提交。

> 下文出现的符号名、结构偏移、时钟数值、settings 键与验证步骤都来自 **onyx
> （Redmi Turbo 4 Pro，内核 6.6.118）的已验证实现**，是参考实现而不是通用常量。
> 换机型、换内核或同机型换 OTA 后，这些值**必须重新取证**。

## 1. 原理一句话

不写分区、不改内核镜像、不刷机：只在内核**运行内存**里，把高通 `msm_drm`
显示驱动持有的某个面板显示模式，从原来的刷新率 / 时钟**原地改写**成目标值；
再让用户态（厂商刷新率设置 + 重启 HWC / SurfaceFlinger 重新枚举）选中这个模式。
模块卸载或设备重启后改动消失。

## 2. 涉及的关键对象

| 对象 | 作用 | onyx 参考偏移 / 值 |
| --- | --- | --- |
| `dsi_display` | 主显示实例，`dsi_display_set_mode()` 的第一个参数 | — |
| `dsi_display.modes` | `dsi_display_mode` 数组指针 | `+0x318`（`u64`） |
| `dsi_display.panel` | 面板对象指针 | `+0x108`（`u64`） |
| `panel` 模式数量 | 数组里有效的模式条数 | `+0x5ac`（`u32`，onyx 为 `4`） |
| `dsi_display_mode` 数组 | 每个模式一条记录，步长 `0xd8` | REC0=120Hz、REC1=90Hz、REC2=60Hz、REC3=30Hz |
| `dsi_display_mode` timing/porch | 分辨率、HFP/HBP/VFP/VBP 等；超频时**保持不动** | `+0x00 .. +0x2b` |
| `mode.refresh_rate` | 刷新率（Hz，`u32`） | `+0x2c`，源值 `120` → 目标 `135` |
| `mode.clk_rate_hz` | 该模式的 DSI bit clock（`u64`） | `+0x30`，`1110990000` → `1250000000` |
| `mode.priv_info` | 该模式私有数据指针（含真实 PLL 时钟、`cmd_sets` 等） | `+0xd0`（`u64`） |
| `priv_info` 时钟 | 实际驱动 PLL 的时钟源（`u64`） | `+0xf78`，`1110990000` → `1250000000` |
| DRM 模式 `clock` | SurfaceFlinger 看到的像素时钟 | `468211` → `526737` kHz（×135/120） |
| DRM 模式 `name` | 模式名，DRM / SF 侧展示与匹配用 | `120vid` → `135vid` |

结构关系：

- 内核里真正决定「面板怎么出图」的是 `dsi_display.modes[]` 里的 `dsi_display_mode`：
  timing/porch + fps + DSI bit clock + `priv_info`；
- DRM / SurfaceFlinger 看到的是由 vendor 模式转换出来的 `drm_display_mode`
  （clock、name 等），两者必须同步改；
- 用户态选择链：厂商刷新率设置 → HWC / SurfaceFlinger 请求模式 →
  `dsi_display_set_mode(display, mode)` → 驱动按该模式的 timing / clk 配 DSI / PHY / PLL。

## 3. 利用链（onyx v3.0 已验证版本）

总链：

```text
root/su 通道 → insmod 匹配 ABI 的 KO（只改运行内存，重启失效）
  → register_kprobe(symbol_name="dsi_display_set_mode") 取得 dsi_display *
  → 在 kprobe pre_handler 中只读筛选源模式（fps==120 && clk==1110990000）
  → schedule_work() 推迟到进程上下文
  → fail-closed 二次校验（count / ksize / 指针合理）
  → 原地改写 REC0：fps 120→135、clk 1110.99→1250 MHz、priv_info 时钟同步
  → 更新 DRM mode（clock 468211→526737、name 120vid→135vid）+ hotplug
  → 用户态写厂商 settings、按 profile 触发一次模式切换并重启 HWC
  → SurfaceFlinger 选中 135Hz → 第三方 App 读 Display.getRefreshRate() 验收
```

逐段说明：

1. **入口**：App 通过设备上用户已授予的 `su` 通道临时 `insmod` 本仓库 KO。
   KO 必须与目标内核 ABI 精确匹配（`vermagic`、符号 CRC、KCFI type-ID、
   `struct module` 布局），否则加载失败或直接崩溃，详见
   [`ADAPTATION.md`](ADAPTATION.md)。
2. **拿 `dsi_display *` 与当前模式**：onyx 上 `kptr_restrict=2`，kallsyms 地址不可见，
   因此不依赖导出符号地址，而是 `register_kprobe` 按**符号名**挂钩
   `dsi_display_set_mode`（内核解析地址）；arm64 ABI 下：
   - `regs->regs[0]` = `struct dsi_display *`
   - `regs->regs[1]` = 本次要设置的 `struct dsi_display_mode *`

   触发条件是系统发生一次模式切换（切换刷新率 / 亮灭屏 / 重启 HWC 等）。
3. **只读筛选（fail-closed）**：pre_handler 先读取 `mode+0x2c` 的 fps 与 `mode+0x30`
   的 clk，只有 `fps==120` 且 `clk==1110990000` 才继续；否则直接 `return 0`，不做任何写入。
   再从 `display+0x318` 取 modes 数组、`display+0x108` 取 panel 并读出模式数量，
   校验数量与 `ksize(arr)` 足够覆盖记录数组、指针高地址且对齐。任何一项不符就放弃注入。
4. **推迟到进程上下文**：kprobe handler 处于抢占关闭上下文，不能在那里分配内存、睡眠或
   注销 kprobe（`unregister_kprobe` 会 `synchronize_rcu`，在 handler 里会 panic）。
   handler 只记录需要的指针并用 `schedule_work()` 排队；真正改写放在 workqueue 里，
   并用原子标志保证只调度/注入一次。
5. **安全读**：读取任何可疑内核指针都用 `copy_from_kernel_nofault()`，读失败即退出；
   每个要改的字段在写入前都重新核对源值，不匹配就不写。
6. **原地改写 REC0**（in-place rewrite）：
   - `mode+0x2c`：`120` → `135`
   - `mode+0x30`：`1110990000` → `1250000000`
   - `mode+0xd0` 指向的 `priv_info`，其 `+0xf78` 先核对原值 `1110990000`，再写 `1250000000`
   - 不改 resolution / porch / VFP（保持 timing 不变，只提升时钟和刷新率）；
   - 不改 DRM `PREFERRED` 标志（改它会引发不可预期的模式选择和重启异常）。

   为什么**原地改写**而不是追加一条新档：系统的 baseMode、用户刷新率设置、熄屏重载
   都会按原有模式列表重新选档；若原 120Hz 档还在，追加的 135Hz 档容易被忽略或回退到 120Hz。
   把原来那一档就地改成目标档，系统才会「以为」它还是原来那档并真正锁住它。
   （onyx v3.1 另外尝试用 REC3 保留 120Hz fallback，见第 4 节与 `devices/onyx.md`。）
7. **同步 DRM 侧并通知重新枚举**：从 `display+0x10` 取 DRM connector、其 `+0` 取
   `drm_device`，遍历 connector 上的 DRM mode 链表，找到 clock 为 `468211` kHz 的项，
   把 clock 改为 `526737` kHz、name 改为 `1280x2772x135vid`，再调用
   `drm_kms_helper_hotplug_event(drm_dev)` 让 DRM 重新上报模式。
8. **用户态选中**：写厂商刷新率设置（onyx 的 6 条 settings 见
   [`catalog.json`](catalog.json)），再按已验证的
   [`profiles/onyx-135hz-v3.0.json`](profiles/onyx-135hz-v3.0.json) 执行：
   前置 settings → `insmod` → **单次**调用 SurfaceFlinger `1035` 选择模式 →
   立刻 SIGTERM 重启 HWC → 等待用户态软重启（zygote64 / SurfaceFlinger / system_server
   换新 PID，约 30–90 秒）→ 唤醒解锁后再调用一次 `1035` 选 mode0 → 写后置 settings →
   跑 verify 检查项 → 熄屏等 AOD 关闭再开屏复核。
   - **`1035` 只触发一次，禁止循环触发**：v3.0 改写后再次请求 120Hz 会触发
     `failed to find mode` 风暴，表现为闪屏/黑屏。
   - 这些步骤写在 profile JSON 里由 App 通用解释执行，不要硬编码进 App；
     字段规范见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)。
9. **验收**：以第三方 App（如 `com.hm.fps` 读取 `Display.getRefreshRate()`）读数为准，
   不以模块自身日志自证。onyx 实测同时核对：dmesg 出现 `OC136 IN-PLACE REWRITE`
   与 `set_mode ... clk_rate=1250000000`、DRM modes 含 `135vid`、
   `dumpsys SurfaceFlinger` 的 `activeMode` / `baseMode render` 为 135、
   `failed to find mode` 不增长、`Command transfer failed` 为 0；
   完整证据与数值见 [`devices/onyx.md`](devices/onyx.md)。

## 4. v3.1 的差异（实验性，勿照抄为默认）

v3.1（`onyx-135hz-oc136b`，状态 `experimental`）在 REC3（原 30Hz 槽）保留一个
120Hz / 1110.99MHz fallback：只把 REC0 的 timing/porch（`0x00..0x2b`）拷进 REC3，
保留 REC3 **原生的 `priv_info` / `cmd_sets`**，使 `dsi_display_find_mode(fps=120)` 能命中，
避免运行时 120Hz 请求触发 `failed to find mode` 风暴。

它 2026-12-27 复测在「息屏 → AOD 关闭 → 开屏」路径出现 S1 黑屏
（`Command transfer failed` 0→28），因此标为实验性，默认推荐仍是 v3.0。
这说明：**fallback 槽位的私有命令序列与时钟必须与模式自身一致**，只拷 timing 并不意味着
低功耗（LP）命令路径安全；新机型不要直接套用这个 fallback 设计。

## 5. 这条利用链成立的前提与边界

- 设备可加载第三方内核模块（`su` + `insmod` 可用），且 KO 与目标内核 ABI 精确匹配；
- 驱动把面板模式表放在可写的运行内存里，且用户态设置能改变其选档行为；
- 面板 + DDIC + PHY 能稳定承受目标时序与时钟——目标值是硬件能力问题，必须真机逐档验证，
  不能把 onyx 的 1250MHz / 135Hz 当作通用值；
- 不持久化：改动只在运行内存中，重启后恢复；会改动的厂商 settings 需按 profile 记录恢复方式；
- 风险：内核模块运行在 ring 0，偏移错误、竞态或时序超限都可能导致黑屏、死机或重启。
  只在可恢复的设备上验证，并遵守 [`ADAPTATION.md`](ADAPTATION.md) 的安全约束。

## 6. 适配者需要替换的内容

| 类别 | onyx 参考 | 换机型/内核时要做什么 |
| --- | --- | --- |
| 挂接点 | kprobe `dsi_display_set_mode`，`x0=display`、`x1=mode` | 在目标 `msm_drm` 中重新选一个带 `dsi_display *` / mode 指针的调用点并核对 ABI |
| 结构偏移/步长 | `modes@+0x318`、`panel@+0x108`、`count@panel+0x5ac`、步长 `0xd8`、`priv_clk@+0xf78` 等 | 用目标内核源码/BTF/反汇编重新推导，并在真机用只读探针核对 |
| 源/目标时序 | 120Hz / 1110.99MHz → 135Hz / 1250MHz | 依据目标面板能力重新选值并逐档验证稳定性 |
| DRM 同步 | clock `468211`→`526737` kHz、name `120vid`→`135vid` | 确认目标内核是否需要更新 DRM mode / hotplug，并重算 clock |
| 用户态配方 | 6 条 settings + HWC 服务 + 单次 `1035` 触发等（profile） | 实测目标系统的设置键、服务和触发方式，写入 `profiles/*.json` |
| fallback/恢复 | 重启清除内存改写；rmmod 只取消 hook | 按目标内核行为设计回滚方式，并在 `devices/<device>.md` 写明 |

动手步骤、构建要求、真机验证与常见坑见 [`ADAPTATION.md`](ADAPTATION.md)；
收录与提交标准见 [`CONTRIBUTING.md`](CONTRIBUTING.md)。
