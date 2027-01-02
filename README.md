# OpenDtbo-KO

[Open DTBO](https://github.com/Firef1yfly/Open_dtbo) 的**临时屏幕超频内核模块（KO）适配收录仓库**。

主程序在运行时从本仓库拉取 `catalog.json`，按 **`ro.product.device` + `uname -r`** 精确匹配适配条目，
下载后校验 SHA-256 与文件大小，再通过设备已有的 `su` 通道临时 `insmod` 加载。
仓库中没有对应设备与内核版本的条目时，App 直接显示「不支持」，不会下载或加载任何模块。

所有 KO 仅在内核运行内存中临时生效，**不写入任何分区、重启后失效**，不提供救砖保证。

## 文档

| 文档 | 内容 |
| --- | --- |
| [`PRINCIPLE.md`](PRINCIPLE.md) | 原理与利用链：模式表结构、kprobe 入口、内存改写、DRM 同步与适用条件 |
| [`ADAPTATION.md`](ADAPTATION.md) | 适配流程：信息采集、偏移确认、时序选择、构建、真机验证与恢复 |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | 收录要求、提交流程、PR 模板与验收清单 |
| [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md) | `catalog.json` 与 profile 的字段规范 |
| [`devices/onyx.md`](devices/onyx.md) | onyx 单机型记录与实测证据 |

## 已收录适配

| 设备 | 代号 | 内核版本 (`uname -r`) | 目标刷新率 / 时钟 | 状态 | 条目 |
| --- | --- | --- | --- | --- | --- |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 135 Hz / 1250 MHz（就地改写 120 Hz 档） | 已验证 | [`onyx-135hz-oc136b-v3.0`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 135 Hz / 1250 MHz（就地改写 120 Hz 档，REC3 120Hz fallback） | 实验性（未验证） | [`onyx-135hz-oc136b`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 144 Hz / 1333.188 MHz（就地改写 120 Hz 档，目标参数化） | 实验性（首测：活跃期真 144，LP 第二循环黑屏） | [`onyx-144hz-oc144`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 135 Hz / 1250 MHz（oc144 方法对照构建，A/B 已验证） | 已验证 | [`onyx-135hz-oc135`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 137 Hz / 1272 MHz（LP 阶梯单档，编译期固化） | 实验性（未真机） | [`onyx-137hz-oc1272`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 137 Hz / 1265 MHz（LP 阶梯单档，编译期固化） | 实验性（未真机） | [`onyx-137hz-oc1265`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 139 Hz / 1290 MHz（LP 阶梯单档，编译期固化） | 实验性（未真机） | [`onyx-139hz-oc1290`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 141 Hz / 1305 MHz（LP 阶梯单档，编译期固化） | 实验性（未真机） | [`onyx-141hz-oc1305`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 143 Hz / 1320 MHz（LP 阶梯单档，编译期固化） | 实验性（未真机） | [`onyx-143hz-oc1320`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-g0908354dac1b-ab16143355-4k` | 144 Hz / 1330 MHz（LP 阶梯单档，编译期固化） | 实验性（未真机） | [`onyx-144hz-oc1330`](devices/onyx.md) |
| Redmi Turbo 4 Pro (25053RT47C) | `onyx` | `6.6.118-android15-8-ge56cf6b09cca-ab15511674-4k` | 135 Hz / 1250 MHz（旧内核适配：priv 时钟 +0xf18） | 实验性（未真机） | [`onyx-135hz-oc136b-v3.0-ab15511674`](devices/onyx.md) |

更新时间见 [`catalog.json`](catalog.json) 的 `updatedAt` 字段。

## 匹配与加载约定

1. `device` 必须与 `ro.product.device` 一致（忽略大小写）。
2. `kernelRelease` 必须与 `uname -r` **完全一致**。内核加载 ABI（vermagic 后缀、KCFI type-ID、
   `android15-8` KMI 符号 CRC、`struct module` 布局）按 KMI 代际保持稳定，但厂商驱动结构偏移
   可能随 OTA 变化（如 onyx 旧内核 `ab15511674` 的 `priv_info` 时钟偏移为 `+0xf18`，新内核为
   `+0xf78`），因此仍需按 `device + kernelRelease` 逐条提供并校验对应 KO。
3. `koPath` 指向的二进制必须满足 `sha256` 与 `size` 双重校验；App 先写临时文件，校验通过后才缓存使用。
   KO 文件名统一为 `onyx<fps>.ko`（如 `onyx135.ko`）；同一刷新率存在备选时钟档或其他变体时
   追加 `-<MHz>`、用途或内核后缀（如 `onyx137-1272.ko`、`onyx135-ab15511674.ko`），
   不再使用版本号命名。
4. 条目可带 `profile` 字段引用 `profiles/` 下的档位描述文件（启用配方：分阶段 settings、有序操作步骤、验收项与恢复策略）；
   App 按 profile 通用解释执行，不再硬编码某一机型的启用流程。无 `profile` 时回退旧的 `settings` / `restartHwc` 行为。
5. `insmodParams` 仅允许白名单字符；App 侧对全部命令参数做严格校验。

## 目录结构

```text
catalog.json            适配索引（App 唯一读取入口）
profiles/<variant>.json 档位描述文件：已验证的启用配方（分阶段 settings、操作步骤、验收项、恢复策略）
ko/<device>/<module>.ko 按设备与内核 ABI 编译的 KO 二进制
src/<module>.c          对应 KO 源码（GPL 合规，便于审计与复核）
src/memcpy_stub.h       内联 local_memcpy 实现（使 src 可独立编译）
devices/<device>.md     单机型适配记录：设备信息、ABI、验证证据、注意事项
tools/validate_catalog.py  索引与二进制一致性校验脚本
PRINCIPLE.md            原理与利用链（适配者先读）
ADAPTATION.md           适配流程：ABI 约束、取证、构建与真机验证指南
CONTRIBUTING.md         收录要求、提交流程与验收清单
CATALOG_SCHEMA.md       catalog.json 与 profile 的字段规范
LICENSE                 GPL-2.0
```

## 校验

提交前在本地运行：

```sh
python3 tools/validate_catalog.py
```

该脚本检查 `schemaVersion`、必填字段、条目与 KO 路径唯一性、路径安全、
`sha256` / `size` 与文件实际值一致、profile 文件与 `profile.sha256` / `profile.size` 一致、
以及 KO 的 `modinfo vermagic` 与条目 `vermagic` 逐字符一致
（`vermagic` 与 `kernelRelease` 来源不同、不要求相等，分工见 [`ADAPTATION.md`](ADAPTATION.md)）。
GitHub Actions 在每次 push / PR 时也会执行同一校验。

## 相关项目

- [Open_dtbo](https://github.com/Firef1yfly/Open_dtbo) — 主程序（DTBO 分区工具 + 临时屏幕超频）
- [onyx-135hz-oc-research](https://github.com/Firef1yfly/onyx-135hz-oc-research) — onyx 135Hz 临时提权超频研究记录（私有）

## 许可

仓库内源码与 KO 采用 [GPL-2.0](LICENSE) 许可；二进制由对应源码编译而来。
