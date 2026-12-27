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
| `verifyLog` | string | 内核日志成功标记，匹配 `^[A-Za-z0-9_./=: -]+$`（允许空格，如 `OC136 IN-PLACE REWRITE`；与 `tools/validate_catalog.py` 一致） |
| `notes` | string | 简短说明 |
| `profile` | object | 可选。档位描述文件引用 `{path, sha256, size}`，把启用配方从 App 代码搬到数据文件；详见下方「Profile 文件」 |

### 溯源与元数据（可选，适配收录仓库推荐填写）

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `status` | string | `verified` / `experimental` / `deprecated`；语义与标注要求见 [`CONTRIBUTING.md`](CONTRIBUTING.md)「状态语义」 |
| `fingerprint` | string | 验证时的 `ro.build.fingerprint` |
| `verifiedOn` | string | 验证日期 `YYYY-MM-DD` |
| `builtAt` | object | `{date, commit}`，KO 构建/提交时间与来源 commit，供 App 卡片展示与同机型排序 |
| `sourceRepo` | string | 源码/研究仓库 URL |
| `sourcePath` | string | 本仓库内源码路径，如 `src/oc136b.c` |
| `license` | string | SPDX 标识，如 `GPL-2.0-only` |
| `kernelVersion` | string | 构建所用内核版本（可与 `kernelRelease` 同源） |
| `moduleVersion` | string | 产品版本（用户视角，如 `3.1`；供 App 卡片展示与同机型排序）；重建 KO 时应同步源码 `MODULE_VERSION`，避免与 `modinfo version` 不一致 |
| `vermagic` | string | KO 的 `modinfo -F vermagic` 输出，**必填且与 KO 逐字符一致**（`tools/validate_catalog.py` 校验）；是加载 ABI 依据，与 `kernelRelease`（`uname -r`）不同且不要求相等 / 前缀关系：下载匹配用 `kernelRelease`，加载 ABI 用 `vermagic`，详见 [`ADAPTATION.md`](ADAPTATION.md) |
| `baseFps` | int | 改写前的原始刷新率 |
| `baseClockHz` | long | 改写前的原始时钟 |
| `strategy` | string | `in-place-rewrite` / `append-mode` 等 |
| `verifyMethod` | string | 真机验证方式与结果摘要 |

## Profile 文件（档位描述）

条目可带 `profile` 字段，指向仓库内的档位描述文件。App 按 profile 的 `steps` 通用解释执行启用流程，
不再把某一机型的启用步骤硬编码在代码里；无 `profile` 的条目保持旧行为。

```json
"profile": {
  "path": "profiles/onyx-135hz-v3.0.json",
  "sha256": "<该文件 SHA-256>",
  "size": 3153
}
```

- `path`：相对仓库根路径，不以 `/` 开头、不含 `..`、不含反斜杠
- `sha256` / `size`：profile 文件实际的 SHA-256（64 位小写十六进制）与字节数，
  `tools/validate_catalog.py` 会逐项核对

### Profile 顶层字段（`schemaVersion = 1`）

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `schemaVersion` | int | 固定 `1` |
| `id` | string | profile 唯一标识，建议 `<device>-<feature>-<variant>` |
| `title` | string | 展示名称 |
| `status` | string | `verified` / `experimental` / `deprecated`；语义与标注要求见 [`CONTRIBUTING.md`](CONTRIBUTING.md)「状态语义」 |
| `vendor` | string | 厂商定制层标识，如 `MIUI` |
| `targetFps` | int | 目标刷新率（Hz） |
| `targetClockHz` | long | 目标 DSI 时钟（Hz） |
| `moduleName` | string | 模块名，与条目 `moduleName` 一致 |
| `insmodParams` | string | `insmod` 参数，与条目 `insmodParams` 一致 |
| `notes` | string | 可选，补充说明（如未验证原因） |
| `requirements` | object | `{needsUnlock, needsForegroundApp, needsUserSpaceRestartWait}` 布尔前置条件 |
| `settings` | array | `{namespace, key, value, phase}`，`phase` 为 `pre`（加载前）或 `post`（用户态重启后） |
| `steps` | array | 有序步骤列表，见下方 op 表 |
| `verify` | object | `{checks: [...]}` 验收项列表，见下方校验类型 |
| `restore` | object | `{rmmod, restoreSettings, rebootRequired}` 恢复策略 |

### `steps[].op` 操作

| op | 字段 | 说明 |
| --- | --- | --- |
| `requireAwakeUnlocked` | `promptUnlock` | 要求屏幕点亮且已解锁，必要时提示用户解锁 |
| `keepAwake` | `enable` | 开关 stay-awake（`svc power stayon`） |
| `applySettings` | `phase`, `requireAwakeUnlockedForeground` | 按 phase 写入 profile `settings` 中对应条目 |
| `insmod` | — | 加载条目 `koPath`，参数取 profile `insmodParams` |
| `surfaceflingerModeTrigger` | `code`, `args`, `delaysMs`, `repeat`, `note` | 调用 `service call SurfaceFlinger <code>`；`repeat` 固定为 `1`，禁止循环触发 |
| `killProcess` | `process`, `signal`, `immediately` | 向指定进程发信号（如 SIGTERM）重启显示服务 |
| `waitUserSpaceRestart` | `minSec`, `maxSec`, `watch` | 等待用户态软重启完成，观察进程换新 PID |
| `verify` | — | 执行 `verify.checks` 全部验收项 |
| `screenOff` | `keyevent`, `waitAodOff`, `expectBacklight`, `timeoutSec` | 发送按键息屏，可选等待 AOD 关闭与背光读数 |
| `screenOn` | `keyevent` | 发送按键亮屏 |

### `verify.checks[].type` 校验类型

| type | 字段 | 说明 |
| --- | --- | --- |
| `moduleLoaded` | `module` | 模块已出现在 `/proc/modules` |
| `dmesgContains` | `pattern` | 内核日志包含指定文本 |
| `drmModesContain` | `expect` | DRM 模式名包含指定文本（如 `135vid`） |
| `dumpsysDisplayContains` | `pattern` | `dumpsys SurfaceFlinger`/显示信息包含指定文本 |
| `activeModeFps` | `expectFps` | SurfaceFlinger 当前 active mode 刷新率 |
| `baseModeRenderFps` | `expectFps` | baseMode render 刷新率 |
| `surfaceflingerFpsCur` | `expectFps` | SF `FPS cur` 读数 |
| `appText` | `package`, `pattern`, `expectFps`, `toleranceFps` | 第三方 App 界面刷新率读数 |
| `noCommandTransferFailed` | — | 无 `Command transfer failed` 计数 |
| `failedModeCountNotGrowing` | — | `failed to find mode` 计数不再增长 |

> App 不自动跳转第三方 App（无 `launchApp` 操作）；需要前台 App 读数时由用户自行进入。

## 匹配规则

App 按 `device`（忽略大小写）与 `kernelRelease.trim()` 精确匹配；任一不符返回「不支持」。
同一 `device` 可有多个条目（不同 `kernelRelease`，或同一内核的不同 KO 版本/构建）；`(device, kernelRelease, sha256)` 需唯一
组合只能有一条生效记录。

## 校验

```sh
python3 tools/validate_catalog.py
```
