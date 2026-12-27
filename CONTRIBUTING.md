# 贡献指南：新增或更新 KO 适配

本仓库是**适配收录仓库**，不是通用 RPM/Deb 软件源。收录一个 KO 的前提是：
目标设备与内核版本已真机验证通过，且产物可追溯到源码与校验值。

## 收录流程

1. 在 `ko/<device>/` 放入编译好的 `.ko`，在 `src/` 放入对应源码（GPL 合规）。
2. 在 `catalog.json` 的 `entries` 中追加一条记录，字段说明见 [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)。
3. 若该条目有已验证的启用配方，在 `profiles/` 下新增档位描述文件（`schemaVersion` / `steps` / `verify` 等，见
   [`CATALOG_SCHEMA.md`](CATALOG_SCHEMA.md)），并在条目 `profile` 字段登记 `path`、`sha256`、`size`。
4. 新增或更新 `devices/<device>.md`，记录设备信息与真机验证证据。
5. 更新 `README.md` 的「已收录适配」表格。
6. 运行 `python3 tools/validate_catalog.py`，全部通过后再提交。

## 强制验收清单

- [ ] `device` 与真机 `getprop ro.product.device` 一致（忽略大小写）
- [ ] `kernelRelease` 与真机 `uname -r` **逐字符一致**（源码 `vermagic` 必须与内核相容）
- [ ] `sha256` 与 `size` 来自实际文件，`koPath` 不以 `/` 开头、不含 `..`、以 `.ko` 结尾
- [ ] `id`、`koPath`、`(device, kernelRelease, sha256)` 在仓库内唯一；`moduleName` 符合 `[A-Za-z0-9_.-]+`
- [ ] `insmodParams`、`settings`、`restartHwc` 均为 App 白名单允许的安全字符
- [ ] 条目带 `profile` 时，`profile.path` 存在且安全，`profile.sha256` / `profile.size` 与文件实际一致，profile JSON 合法且含 `schemaVersion` / `steps` / `verify`
- [ ] 源码包含 `MODULE_LICENSE("GPL")`，仓库内提供对应 `LICENSE`
- [ ] 真机验证：加载日志出现 `verifyLog` 标记，目标刷新率由第三方 App 读数确认
- [ ] 真机验证：熄屏约 20 秒后开屏不回退；关闭模块后系统恢复正常
- [ ] `devices/<device>.md` 已写明 ABI、关键参数、验证证据与风险提示

## 不收录的内容

- 仅凭同 SoC 或同 Android 版本推断可用、未在真机验证的 KO
- 无法提供源码或许可不明的二进制
- 写入分区、开机自启、绕过校验的持久化方案

## 测试与责任

提交者对所收录条目负责。内核模块直接运行在 ring 0，加载不当可能导致死机或重启，
请先在可恢复的测试环境验证，再更新索引。
