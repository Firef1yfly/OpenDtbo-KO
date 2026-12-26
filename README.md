# OpenDtbo-KO

Open DTBO 的**临时屏幕超频内核模块适配仓库**。App 启动时从本仓库拉取 `catalog.json`，
按设备代号与内核版本匹配可用模块；匹配不到即显示「不支持」，不会下载或加载任何 KO。

所有模块仅在运行内存中临时生效（root `insmod`），**不写入任何分区、不安装 KSU 模块、重启即失效**。
本仓库只存放适配产物与元数据，不提供救砖保证；使用前请自行了解风险。

## 目录结构

- `catalog.json`：适配清单，包含设备代号、内核版本、KO 路径、SHA-256 与启用参数。
- `ko/<device>/<module>.ko`：按设备与内核版本编译的 KO 二进制，绑定具体内核 ABI。

## 新增适配

一个条目必须满足：

1. `device` 与 `ro.product.device` 一致；
2. `kernelRelease` 与 `uname -r` **完全一致**（KO 的 vermagic、KCFI、符号 CRC 均绑定具体内核构建）；
3. `sha256` 与 `koPath` 指向文件的实际 SHA-256 一致；
4. 启用/关闭逻辑与恢复设置已真机验证。

提交前请校验 SHA-256 与文件大小：

```sh
sha256sum ko/<device>/<module>.ko
```
