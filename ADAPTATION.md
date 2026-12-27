# KO 适配与 ABI 约束

本仓库收录的 KO 均绑定**具体设备的具体内核构建**。理解下列约束后再尝试新增机型适配。

## 为什么必须精确匹配

Linux 内核模块加载时会逐项校验：

1. **`vermagic`**：内核版本字符串 + 配置标志 + 架构，与 `uname -r` 及构建配置强绑定；
2. **符号 CRC（`CONFIG_MODVERSIONS`）**：每个引用的内核符号都有构建期 CRC，跨内核不可复用；
3. **KCFI type-ID（`CONFIG_CFI_CLANG`）**：`.init.text` 入口的 type-ID 前缀需与目标内核一致；
4. **`struct module` 布局**：受 `CONFIG_DEBUG_INFO_BTF_MODULES` 等配置影响，布局错位会在
   `mod_sysfs_setup` 阶段崩溃。

因此同 SoC、同 Android 版本、甚至同机型不同 OTA 的 KO 都不能混用。App 按
`device` + `uname -r` 精确匹配，仓库无条目即显示「不支持」，这是刻意的安全边界。

## 适配主线：临时屏幕超频

当前收录条目基于高通 `msm_drm` 的运行时 mode 就地改写：

- 通过 kprobe 捕获 `dsi_display_set_mode` / `dsi_display_set_backlight` 的 `x0` 取得 `struct dsi_display *`；
- 在 workqueue 进程上下文中完成模式改写，不在原子上下文分配内存；
- 改写运行内存中的 mode 数组与 `priv_info` 时钟，**不写分区、重启失效**；
- 就地改写原最高刷新率档位（而非追加新档），使系统 baseMode 与熄屏重载保持一致；
- 配套厂商刷新率设置与 HWC 热重启，使 SurfaceFlinger 采纳新档位。

onyx 的具体结构偏移与验证记录见 [`devices/onyx.md`](devices/onyx.md)，源码见 [`src/oc136b.c`](src/oc136b.c)。

## 构建要点（高通 GKI 6.6 / clang）

- 使用与目标内核一致的源码树与 `clang-22` / `ld.lld-22`；
- 以真机 `/proc/config.gz` 覆盖 `.config`，执行 `olddefconfig` 与 `modules_prepare`；
- 若目标内核开启 `CONFIG_DEBUG_INFO_BTF_MODULES=y`，而本地 `pahole` 版本不足导致该宏被丢弃，
  需在 `include/generated/autoconf.h` 中显式补回，保证 `struct module` 布局一致；
- 开启 `CONFIG_CFI_CLANG` 时使用 `-fsanitize=kcfi`（不加
  `-fsanitize-cfi-icall-experimental-normalize-integers`），保证 KCFI type-ID 一致；
- 以真机 `/proc/modules` 中 `msm_drm.ko` 的 CRC 与 `Module.symvers` 核对所有 `__versions` 条目。

## 真机验证清单

1. `uname -r` 与 `getprop ro.product.device` 与条目完全一致；
2. `insmod <ko> <insmodParams>` 成功，模块出现在 `/proc/modules`，`dmesg` 出现 `verifyLog`；
3. **以第三方刷新率 App 的 `Display.getRefreshRate()` 读数为准**，不以模块自身日志自证；
4. 熄屏约 20 秒后开屏，刷新率不回退；
5. `rmmod` + 清理 settings + 重启 HWC 后系统恢复正常；
6. 记录验证日期、系统指纹与证据摘要到 `devices/<device>.md`。
7. 把验证成功的启用配方（分阶段 settings、分步操作、验收项与恢复策略）写入 `profiles/` 档位描述文件，
   在条目 `profile` 字段登记 `path` / `sha256` / `size`，避免把机型专用流程硬编码进 App。

## 安全原则

- 不在内核模块中主动调用 vendor 复杂函数（曾导致 modeset 死锁）；只做 hook 与只读内存访问；
- 所有写入前 fail-closed 校验源值，条件不符直接拒绝注入；
- 不修改 DRM `PREFERRED` 标志，避免不可预期的重启与模式选择异常；
- 每份收录 KO 必须附带可审计源码，许可与内核一致（GPL-2.0）。
