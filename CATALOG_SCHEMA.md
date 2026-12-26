# `catalog.json` 字段规范

`catalog.json` 是 Open_dtbo App 读取的唯一适配索引。当前 `schemaVersion = 1`，
App 使用 `ignoreUnknownKeys = true` 解析，因此可新增字段而不破坏旧版 App；
**不得修改或删除已有字段的语义**，破坏性变更需递增 `schemaVersion`。

## 顶层

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `schemaVersion` | int | 固定 `1` |
| `updatedAt` | string | 最近更新日期 `YYYY-MM-DD` |
| `repository` | string | 本仓库 URL |
| `entries` | array | 适配条目列表 |

## 条目（Entry）

### 匹配与产物（必填）

| 字段 | 类型 | 约束 |
| --- | --- | --- |
| `id` | string | 全局唯一，建议 `<device>-<feature>-<variant>` |
| `name` | string | 展示名称 |
| `device` | string | 与 `ro.product.device` 一致，忽略大小写 |
| `kernelRelease` | string | 与 `uname -r` **完全一致** |
| `moduleName` | string | 匹配 `^[A-Za-z0-9_.-]+$`，用于 `insmod`/`rmmod` 与中转文件名 |
| `koPath` | string | 相对仓库根路径，不以 `/` 开头、不含 `..`、以 `.ko` 结尾 |
| `sha256` | string | 64 位小写十六进制，KO 文件实际 SHA-256 |
| `size` | long | KO 文件字节数 |

### 运行时行为（可选）

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `insmodParams` | string | 空格分隔的参数，每项须匹配 `^[A-Za-z0-9_./=:-]+$` |
| `targetFps` | int | 目标刷新率（Hz），仅展示用 |
| `targetClockHz` | long | 目标 DSI 时钟（Hz），仅展示用 |
| `vendor` | string | 厂商定制层标识，如 `MIUI` |
| `settings` | array | `{namespace, key, value}`，namespace 仅 `system`/`secure`/`global`，key 与 value 匹配 `^[A-Za-z0-9_.-]+$` |
| `restartHwc` | string | 需热重启的显示服务名，匹配 `^[A-Za-z0-9_.-]+$` |
| `verifyLog` | string | 内核日志成功标记，匹配 `^[A-Za-z0-9_./=:-]+$` |
| `notes` | string | 简短说明 |

### 溯源与元数据（可选，适配收录仓库推荐填写）

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `status` | string | `verified` / `experimental` / `deprecated` |
| `fingerprint` | string | 验证时的 `ro.build.fingerprint` |
| `verifiedOn` | string | 验证日期 `YYYY-MM-DD` |
| `builtAt` | object | `{date, commit}`，KO 构建/提交时间与来源 commit，供 App 卡片展示与同机型排序 |
| `sourceRepo` | string | 源码/研究仓库 URL |
| `sourcePath` | string | 本仓库内源码路径，如 `src/oc136b.c` |
| `license` | string | SPDX 标识，如 `GPL-2.0-only` |
| `kernelVersion` | string | 构建所用内核版本（可与 `kernelRelease` 同源） |
| `moduleVersion` | string | 模块版本 |
| `vermagic` | string | `modinfo` 输出的 vermagic，用于人工核对 ABI |
| `baseFps` | int | 改写前的原始刷新率 |
| `baseClockHz` | long | 改写前的原始时钟 |
| `strategy` | string | `in-place-rewrite` / `append-mode` 等 |
| `verifyMethod` | string | 真机验证方式与结果摘要 |

## 匹配规则

App 按 `device`（忽略大小写）与 `kernelRelease.trim()` 精确匹配；任一不符返回「不支持」。
同一 `device` 可有多个条目（不同 `kernelRelease`，或同一内核的不同 KO 版本/构建）；`(device, kernelRelease, sha256)` 需唯一
组合只能有一条生效记录。

## 校验

```sh
python3 tools/validate_catalog.py
```
