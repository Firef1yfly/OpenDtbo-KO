# 贡献指南：新增或更新 KO 适配

本仓库是**适配收录仓库**，不是通用 RPM/Deb 软件源。收录一个 KO 的前提是：
目标设备与内核版本已真机验证通过，且产物可追溯到源码与校验值。

- 原理与利用链：[`PRINCIPLE.md`](PRINCIPLE.md)
- 怎么适配（取证、偏移、构建、验证）：[`ADAPTATION.md`](ADAPTATION.md)
- 字段规范与 profile 格式：[`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)

## 收录标准（硬性要求）

### 身份与 ABI

- `device` 与真机 `getprop ro.product.device` 一致（匹配忽略大小写）；
- `kernelRelease` 与真机 `uname -r` **逐字符一致**；
- `vermagic` 与 KO 的 `modinfo -F vermagic` 输出一致，且 KO 确实能加载到该内核；
  `vermagic` 与 `kernelRelease` 不是同一串，不要求相等或前缀关系；
- `moduleVersion` 为产品版本；重建 KO 时应同步源码 `MODULE_VERSION`，避免与
  `modinfo -F version` 不一致；
- 同 SoC / 同 Android 版本 / 同机型不同 OTA 不能作为可复用依据；必须是该内核构建的实测产物。

### 产物与索引

- `ko/<device>/<module>.ko` 是实际编译产物；`src/` 提供可审计、可独立编译的对应源码；
- 条目必填字段齐全（`id`、`name`、`device`、`kernelRelease`、`moduleName`、`koPath`、`sha256`、`size`），
  其余字段遵循 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)；
- `sha256` 与 `size` 来自实际文件（64 位小写十六进制 / 字节数）；
- `koPath` 位于 `ko/<device>/` 下、不以 `/` 开头、不含 `..`、不含反斜杠、以 `.ko` 结尾；
- `id`、`koPath`、`(device, kernelRelease, sha256)` 在仓库内唯一；`moduleName` 符合 `[A-Za-z0-9_.-]+`；
- `insmodParams`、`settings`、`restartHwc`、`verifyLog` 均为 App 白名单允许的安全字符
  （`settings.namespace` 仅 `system` / `secure` / `global`）；
- `sourcePath`、`profile.path` 指向仓库内真实文件且路径安全（相对路径、不含 `..`、不含反斜杠）。

### 用户态配方（profile）

- 已验证条目必须提供 `profiles/<variant>.json`，并在条目的 `profile` 字段登记
  `path` / `sha256` / `size`（与文件实际一致）；
- profile 至少包含 `schemaVersion` / `steps` / `verify`，且 `schemaVersion = 1`；
- `verify.checks` 覆盖模块加载、内核成功日志、目标模式存在、活跃 / baseMode 刷新率、
  第三方 App 读数、无 `Command transfer failed`、`failed to find mode` 不增长；
- `restore` 写明 `rmmod`、恢复 settings、是否需要重启设备；
- profile 里只使用 App 已实现的 `steps[].op` 与 `verify.checks[].type`（见 `CATALOG_SCHEMA.md`）。

### 源码与许可

- 源码包含 `MODULE_LICENSE("GPL")`，仓库内提供对应 `LICENSE`（GPL-2.0）；
- KO 由仓库内 `sourcePath` 指向的源码编译而来，可追溯；
- 不接受无法提供源码或许可不明的二进制。

### 状态语义

- `verified`：真机完整验证通过（含熄屏 / AOD 复测与恢复），可作为默认推荐；
- `experimental`：能加载或部分验证，但存在未验证路径或已知异常；`notes` 必须写明
  未验证 / 失败的具体条件，App 启用时应二次确认（如 onyx v3.1 的 S1 黑屏路径）；
- `deprecated`：仅保留作对照或回滚，不再推荐；
- 只能基于实际证据标注，不得把部分验证、仅日志成功或未复测的版本标为 `verified`；
- 只有 `verified` 的版本才能标为「首选」；同机型多个条目时按 App 的排序规则处理。

### 安全红线

- 不写分区、不刷镜像、不开机自启、不做持久化方案；
- 不收录绕过系统校验、注入 / 提权无关功能、损坏系统稳定性的模块；
- 内核模块只做 hook 与必要的内存改写，遵守 [`ADAPTATION.md`](ADAPTATION.md) 的 fail-closed 约束；
- 不接受开机自启模块封装（含模块 zip、自启脚本等）形态的产物或脚本；本仓库只收录 `.ko` 与配方。

### 文档与证据

- 新增或更新 `devices/<device>.md`：设备与 ABI 表、条目清单、实现策略、验证证据、
  风险与恢复方式、已知限制；
- 更新 `README.md` 的「已收录适配」表格（状态与条目对应）；
- 验证证据需可复核：验证日期、系统指纹、KO 的 SHA-256 / size、实际操作步骤与关键读数
  （dmesg、DRM modes、SurfaceFlinger、第三方 App）。

## 收录流程

1. 在 `ko/<device>/` 放入编译好的 `.ko`，在 `src/` 放入对应源码（GPL 合规）。
2. 在 `catalog.json` 的 `entries` 中追加一条记录，字段说明见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)。
3. 若该条目有已验证的启用配方，在 `profiles/` 下新增档位描述文件，并在条目 `profile` 字段
   登记 `path`、`sha256`、`size`。
4. 新增或更新 `devices/<device>.md`，记录设备信息与真机验证证据。
5. 更新 `README.md` 的「已收录适配」表格。
6. 运行 `python3 tools/validate_catalog.py`，全部通过后再提交。

提交方式：fork 本仓库 → 新建分支 → 按上述清单改动 → 本地跑校验 →
提交 Pull Request。CI（GitHub Actions，`.github/workflows/validate.yml`）会在 push / PR 时
重新运行同一校验脚本，检查不通过不会合并。

本地校对常用命令：

```sh
sha256sum ko/<device>/<module>.ko      # 对应 catalog.json 的 sha256
stat -c %s ko/<device>/<module>.ko     # 对应 size
modinfo -F vermagic ko/<device>/<module>.ko
modinfo -F version  ko/<device>/<module>.ko
sha256sum profiles/<variant>.json      # 对应 profile.sha256
python3 tools/validate_catalog.py
```

## PR 说明模板

建议 PR 描述包含以下内容（便于维护者与后续适配者复核）：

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

## 强制验收清单

- [ ] `device` 与真机 `getprop ro.product.device` 一致（忽略大小写）
- [ ] `kernelRelease` 与真机 `uname -r` **逐字符一致**
- [ ] `vermagic` 与 KO 的 `modinfo -F vermagic` 一致（与 `uname -r` 不同属正常，见 `ADAPTATION.md`）
- [ ] `sha256` 与 `size` 来自实际文件，`koPath` 不以 `/` 开头、不含 `..`、以 `.ko` 结尾
- [ ] `id`、`koPath`、`(device, kernelRelease, sha256)` 在仓库内唯一；`moduleName` 符合 `[A-Za-z0-9_.-]+`
- [ ] `insmodParams`、`settings`、`restartHwc`、`verifyLog` 均为 App 白名单允许的安全字符
- [ ] 条目带 `profile` 时，`profile.path` 存在且安全，`profile.sha256` / `profile.size` 与文件实际一致，
      profile JSON 合法且含 `schemaVersion` / `steps` / `verify`
- [ ] 源码包含 `MODULE_LICENSE("GPL")`，仓库内提供对应 `LICENSE`，`sourcePath` 存在且可用
- [ ] 真机验证：加载日志出现 `verifyLog` 标记，目标刷新率由第三方 App 读数确认
- [ ] 真机验证：熄屏约 20 秒后开屏不回退；关闭模块后系统恢复正常（就地改写需重启清除）
- [ ] `status` 与实际验证范围相符；`experimental` 的 `notes` 已写明未验证 / 失败条件
- [ ] `devices/<device>.md` 已写明 ABI、关键参数、验证证据与风险提示
- [ ] `README.md` 的「已收录适配」表格已更新
- [ ] `python3 tools/validate_catalog.py` 通过

## 不收录的内容

- 仅凭同 SoC 或同 Android 版本推断可用、未在真机验证的 KO；
- 无法提供源码或许可不明的二进制；
- 写入分区、开机自启、绕过校验的持久化方案；
- 开机自启模块封装（模块 zip、自启脚本等）形态的产物或脚本；
- 已知会导致无法恢复的系统异常且未在条目 / `notes` 中如实标注的版本（严重黑屏路径只可作为
  `experimental` 或 `deprecated` 保留，并写明触发条件）。

## 测试与责任

提交者对所收录条目负责。内核模块直接运行在 ring 0，加载不当可能导致死机或重启，
请先在可恢复的测试环境验证，再更新索引。
