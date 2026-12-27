# 贡献指南：新增或更新 KO 适配

本仓库是 KO 适配收录仓库，不是通用软件源。收录条件为：目标设备与内核版本已完成真机验证，
且产物可追溯至源码与校验值。

相关文档：

- 原理与利用链：[`PRINCIPLE.md`](PRINCIPLE.md)
- 适配流程：[`ADAPTATION.md`](ADAPTATION.md)
- 字段规范与 profile 格式：[`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)

## 一、收录要求

### 1. 设备与 ABI

- `device` 与设备 `getprop ro.product.device` 一致（匹配忽略大小写）；
- `kernelRelease` 与 `uname -r` 逐字符一致；
- `vermagic` 与 KO 的 `modinfo -F vermagic` 输出一致，且 KO 已在该内核上实际加载；
  `vermagic` 与 `kernelRelease` 来源不同，不要求相等或前缀关系；
- `moduleVersion` 为产品版本；重建 KO 时应同步源码 `MODULE_VERSION`，避免与 `modinfo -F version` 不一致；
- 同 SoC、同 Android 版本或同机型不同 OTA 均不能作为可复用依据。

### 2. 产物与索引

- `ko/<device>/<module>.ko` 为实际编译产物；`src/` 提供可审计、可独立编译的对应源码；
- 条目必填字段：`id`、`name`、`device`、`kernelRelease`、`moduleName`、`koPath`、`sha256`、`size`；
  其他字段见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)；
- `sha256` 为 KO 文件 SHA-256（64 位小写十六进制），`size` 为文件字节数；
- `koPath` 位于 `ko/<device>/` 下，不以 `/` 开头，不含 `..` 与反斜杠，以 `.ko` 结尾；
- `id`、`koPath`、`(device, kernelRelease, sha256)` 在仓库内唯一；`moduleName` 匹配 `[A-Za-z0-9_.-]+`；
- `insmodParams`、`settings`、`restartHwc`、`verifyLog` 使用 App 白名单允许的字符，
  `settings.namespace` 仅允许 `system`、`secure`、`global`；
- `sourcePath`、`profile.path` 指向仓库内文件且路径安全（相对路径，不含 `..` 与反斜杠）。

### 3. 用户态配方（profile）

- `verified` 条目必须提供 `profiles/<variant>.json`，并在条目 `profile` 字段登记 `path`、`sha256`、`size`，
  其值须与文件一致；
- profile 至少包含 `schemaVersion`、`steps`、`verify`，且 `schemaVersion = 1`；
- `verify.checks` 覆盖模块加载、内核成功日志、目标模式存在、活跃与 baseMode 刷新率、
  第三方 App 读数、无 `Command transfer failed`、`failed to find mode` 不增长；
- `restore` 写明 `rmmod`、恢复 settings 以及是否需要重启设备；
- 仅使用 App 已实现的 `steps[].op` 与 `verify.checks[].type`（见 `CATALOG_SCHEMA.md`）。

### 4. 源码与许可

- 源码包含 `MODULE_LICENSE("GPL")`，仓库内提供对应 `LICENSE`（GPL-2.0）；
- KO 由仓库内 `sourcePath` 指向的源码编译，能够追溯；
- 不接受无法提供源码或许可不明的二进制。

### 5. 状态定义

- `verified`：真机完整验证通过（含熄屏 / AOD 复测与恢复），可作为默认推荐；
- `experimental`：可加载或部分验证，但存在未验证路径或已知异常；`notes` 必须写明未验证 / 失败条件，
  App 启用时应二次确认（如 onyx v3.1 的 S1 黑屏路径）；
- `deprecated`：仅保留作对照或回滚，不再推荐；
- 状态只能依据实际证据标注，不得将部分验证、仅日志成功或未复测的版本标为 `verified`；
- 只有 `verified` 版本可以标为「首选」。

### 6. 安全要求

- 不写分区、不刷镜像、不设置开机自启、不实现持久化方案；
- 不收录绕过系统校验、与提权无关或影响系统稳定性的模块；
- 内核模块只做 hook 与必要的内存改写，遵守 [`ADAPTATION.md`](ADAPTATION.md) 中的 fail-closed 约束；
- 不接受开机自启模块封装（模块 zip、自启脚本等）形式的产物或脚本；本仓库只收录 `.ko` 与配方。

### 7. 文档与证据

- 新增或更新 `devices/<device>.md`：设备与 ABI 表、条目清单、实现策略、验证证据、
  风险与恢复方式、已知限制；
- 更新 `README.md` 中的「已收录适配」表格，状态与 `catalog.json` 保持一致；
- 验证证据需可复核：验证日期、系统指纹、KO 的 SHA-256 与 size、操作步骤及关键读数
  （dmesg、DRM modes、SurfaceFlinger、第三方 App）。

## 二、收录流程

1. 将编译好的 `.ko` 放入 `ko/<device>/`，对应源码放入 `src/`（GPL 合规）。
2. 在 `catalog.json` 的 `entries` 中追加条目，字段见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)。
3. 若条目有已验证的启用配方，在 `profiles/` 下新增配方文件，并在条目 `profile` 字段登记
   `path`、`sha256`、`size`。
4. 新增或更新 `devices/<device>.md`，记录设备信息与真机验证证据。
5. 更新 `README.md` 中的「已收录适配」表格。
6. 运行 `python3 tools/validate_catalog.py`，全部通过后提交。

提交方式：fork 仓库，新建分支并完成上述改动，本地执行校验后提交 Pull Request。
CI（`.github/workflows/validate.yml`）在 push / PR 时重新执行同一校验脚本，未通过时不合并。

本地核对命令：

```sh
sha256sum ko/<device>/<module>.ko      # 对应 catalog.json 的 sha256
stat -c %s ko/<device>/<module>.ko     # 对应 size
modinfo -F vermagic ko/<device>/<module>.ko
modinfo -F version  ko/<device>/<module>.ko
sha256sum profiles/<variant>.json      # 对应 profile.sha256
python3 tools/validate_catalog.py
```

## 三、PR 说明模板

PR 描述建议包含以下信息：

```text
设备 / 内核：<device> / <uname -r>
功能与版本：<feature> <version>
条目 ID：<id>        KO：ko/<device>/<module>.ko（<size> 字节，<sha256>）
实现方式：<strategy>，关键偏移与时钟：
验证环境：<fingerprint>，验证日期 <YYYY-MM-DD>
验证结果：<第三方 App 读数 / DRM / SurfaceFlinger / dmesg 摘要 / 熄屏 AOD 复测>
已知限制与风险：<...>
恢复方式：<rmmod / 恢复 settings / 是否需要重启>
```

## 四、验收清单

- [ ] `device` 与设备 `getprop ro.product.device` 一致（忽略大小写）
- [ ] `kernelRelease` 与 `uname -r` 逐字符一致
- [ ] `vermagic` 与 KO 的 `modinfo -F vermagic` 一致（与 `uname -r` 不同属正常，见 `ADAPTATION.md`）
- [ ] `sha256` 与 `size` 来自实际文件，`koPath` 不以 `/` 开头、不含 `..`、以 `.ko` 结尾
- [ ] `id`、`koPath`、`(device, kernelRelease, sha256)` 在仓库内唯一；`moduleName` 符合 `[A-Za-z0-9_.-]+`
- [ ] `insmodParams`、`settings`、`restartHwc`、`verifyLog` 均为 App 白名单允许的字符
- [ ] 条目带 `profile` 时，`profile.path` 存在且路径安全，`profile.sha256` / `profile.size` 与文件一致，
      profile JSON 合法且包含 `schemaVersion` / `steps` / `verify`
- [ ] 源码包含 `MODULE_LICENSE("GPL")`，仓库内提供对应 `LICENSE`，`sourcePath` 存在且可编译
- [ ] 真机验证：加载日志出现 `verifyLog` 标记，目标刷新率由第三方 App 读数确认
- [ ] 真机验证：熄屏约 20 秒后开屏不回退；关闭模块后系统恢复正常（就地改写需重启清除）
- [ ] `status` 与实际验证范围一致；`experimental` 的 `notes` 写明未验证 / 失败条件
- [ ] `devices/<device>.md` 已写明 ABI、关键参数、验证证据与风险提示
- [ ] `README.md` 的「已收录适配」表格已更新
- [ ] `python3 tools/validate_catalog.py` 通过

## 五、不予收录的情况

- 仅凭同 SoC 或同 Android 版本推断可用、未在真机验证的 KO；
- 无法提供源码或许可不明的二进制；
- 写入分区、开机自启、绕过校验的持久化方案；
- 开机自启模块封装（模块 zip、自启脚本等）形式的产物或脚本；
- 已知会导致无法恢复的系统异常、且未在条目或 `notes` 中如实说明的版本
  （严重黑屏路径仅可作为 `experimental` 或 `deprecated` 保留，并注明触发条件）。

## 六、责任

提交者对所收录条目负责。内核模块运行在 ring 0，加载不当可能导致死机或重启，
请先在可恢复的测试环境验证，再更新索引。
