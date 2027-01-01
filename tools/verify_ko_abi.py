#!/usr/bin/env python3
"""OpenDtbo-KO 产物 ABI 静态核对（fail-closed）。

基准来源（按优先级）：
  1. 真机验证过的 oc136b v3.0 产物 __versions（设备已接受的 CRC 集合）；
  2. 设备已加载 msm_drm.ko 的 __versions（onyx-135hz-oc-research/abi，
     该二进制与设备文件逐字节一致）。
核对项：
  A. vermagic 逐字符等于 catalog 声明；
  B. .init.text 首 4 字节 == a6 c5 b1 36（KCFI init_module type-ID）；
  C. cleanup_module 在 __this_module 内偏移 == 0x5b8（struct module 布局）；
  D. 每个未定义符号都有 __versions 条目，且 CRC 与基准一致；
  E. 每条 __versions 的 CRC 与基准一致（防手抄错误）；
  F. 段存在性与基准一致（__versions / .note.gnu.build-id 等）。

用法: verify_ko_abi.py <candidate.ko> --baseline-ko <v3.0.ko>
        --baseline-symvers <abi/Module.symvers> --vermagic <string>
"""
import argparse
import re
import struct
import subprocess
import sys


def readelf(section_cmd, ko):
    return subprocess.check_output(["llvm-readelf"] + section_cmd + [ko], text=True)


def parse_versions(ko):
    out = readelf(["-x", "__versions"], ko)
    data = bytearray()
    for line in out.splitlines():
        # llvm-readelf -x prints raw memory-order bytes per hex group;
        # do NOT reinterpret the groups as little-endian words.
        m = re.match(r"^\s*0x([0-9a-fA-F]+)\s+((?:[0-9a-fA-F]{2,8}\s+)+)", line)
        if m:
            for w in m.group(2).split():
                data += bytes.fromhex(w)
    entries = {}
    for i in range(0, len(data) - 63, 64):
        crc = struct.unpack_from("<I", data, i)[0]
        name = bytes(data[i + 8 : i + 64]).split(b"\x00")[0].decode("ascii")
        if name:
            entries[name] = crc
    return entries


def parse_symvers(path):
    table = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r"^(0x[0-9a-fA-F]+)\t([A-Za-z0-9_.]+)\t", line)
            if m:
                table[m.group(2)] = int(m.group(1), 16)
    return table


def modinfo(ko, key):
    out = readelf(["-p", ".modinfo"], ko)
    m = re.search(rf"{key}=([^\]\n]+)", out)
    return m.group(1).strip() if m else ""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ko")
    ap.add_argument("--baseline-ko", required=True)
    ap.add_argument("--baseline-symvers", required=True)
    ap.add_argument("--vermagic", required=True)
    args = ap.parse_args()

    fails = []
    v = modinfo(args.ko, "vermagic")
    print(f"vermagic       : {v}")
    if v != args.vermagic:
        fails.append(f"vermagic mismatch, expected {args.vermagic}")

    init = readelf(["-x", ".init.text"], args.ko)
    m = re.search(r"^0x00000000\s+([0-9a-f]{8})", init, re.M)
    first = m.group(1) if m else ""
    print(f".init.text[0]  : {first} (expect a6c5b136)")
    if first != "a6c5b136":
        fails.append("KCFI init_module type-ID prefix mismatch")

    rel = readelf(["-r"], args.ko)
    off = None
    inside = False
    for line in rel.splitlines():
        if "gnu.linkonce.this_module" in line:
            inside = True
        elif inside and "cleanup_module" in line:
            mm = re.match(r"^\s*([0-9a-f]{8,16})\s", line)
            if mm:
                off = int(mm.group(1), 16)
            break
    print(f"cleanup offset : {off:#x} (expect 0x5b8)" if off is not None else "cleanup offset : NOT FOUND")
    if off != 0x5B8:
        fails.append("struct module layout mismatch (cleanup_module offset)")

    mine = parse_versions(args.ko)
    base_v30 = parse_versions(args.baseline_ko)
    base_sym = parse_symvers(args.baseline_symvers)
    baseline = dict(base_sym)
    baseline.update(base_v30)  # v3.0 (device-accepted) wins
    print(f"__versions     : {len(mine)} entries")

    undefined = re.findall(r"^\s+U (\S+)$", subprocess.check_output(
        ["llvm-nm", "-u", args.ko], text=True), re.M)
    for s in undefined + ["module_layout"]:
        if s not in mine:
            fails.append(f"undefined symbol {s} missing from __versions")
        elif s not in baseline:
            fails.append(f"symbol {s} absent from both CRC baselines")
    for s, crc in sorted(mine.items()):
        if s in baseline and baseline[s] != crc:
            fails.append(f"CRC mismatch {s}: {crc:#010x} vs baseline {baseline[s]:#010x}")
        elif s not in baseline:
            fails.append(f"__versions entry {s} not in baselines")

    # F: ABI-relevant sections present (same set as the device-accepted baseline)
    want = ["__versions", ".modinfo", ".init.text", ".note.gnu.build-id"]
    names_c = set(re.findall(r"\[\s*\d+\]\s+(\S+)", subprocess.check_output(
        ["llvm-readelf", "-S", args.ko], text=True)))
    for s in want:
        if s not in names_c:
            fails.append(f"section {s} missing in candidate")
    print(f"sections       : {sorted(n for n in names_c if n in want)}")

    if fails:
        print("\nFAIL:")
        for f in fails:
            print("  - " + f)
        return 1
    print("OK: all ABI static checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
