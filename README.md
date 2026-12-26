# OpenDtbo-KO

[Open DTBO](https://github.com/Firef1yfly/Open_dtbo) 的临时屏幕超频 KO 适配仓库。App 拉取 `catalog.json`，按设备代号与 `uname -r` 精确匹配 KO 并校验 SHA-256；没有对应条目即显示「不支持」。KO 仅通过 `insmod` 临时生效，不写分区，重启失效。

## 目录结构

- `catalog.json`：适配清单
- `ko/<device>/<module>.ko`：对应设备与内核 ABI 的 KO 二进制

## 新增适配

1. `device` 与 `ro.product.device` 一致；
2. `kernelRelease` 与 `uname -r` 完全一致（vermagic、KCFI、符号 CRC 绑定具体内核构建）；
3. `sha256`、`size` 与 KO 文件实际值一致；
4. 启用与关闭已真机验证。

```sh
sha256sum ko/<device>/<module>.ko
```
