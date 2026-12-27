#!/usr/bin/env python3
"""Validate catalog.json against every KO binary and documented schema constraint."""

from __future__ import annotations

import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CATALOG = ROOT / "catalog.json"

SAFE_TOKEN = re.compile(r"^[A-Za-z0-9_./=:-]+$")
SAFE_SETTING = re.compile(r"^[A-Za-z0-9_.-]+$")
# 内核日志标记可含空格（如 "OC136 IN-PLACE REWRITE"）；与 CATALOG_SCHEMA.md 保持一致。
SAFE_VERIFY_LOG = re.compile(r"^[A-Za-z0-9_./=: -]+$")
SHA256 = re.compile(r"^[0-9a-f]{64}$")
NAMESPACES = {"system", "secure", "global"}


def fail(errors: list[str], msg: str) -> None:
    errors.append(msg)


def check_ko_abi(ko: Path, entry: dict, errors: list[str]) -> None:
    """Strictly compare KO modinfo vermagic with the entry's vermagic field.

    vermagic is the loading ABI baseline (from the target kernel / vendor ko),
    while kernelRelease is the App download-match key (uname -r). They are not
    the same string and need not be equal or prefix-related.
    """
    try:
        out = subprocess.check_output(["modinfo", "-F", "vermagic", str(ko)], text=True, stderr=subprocess.DEVNULL).strip()
    except (OSError, subprocess.CalledProcessError) as exc:
        fail(errors, f"{entry['id']}: 无法读取 KO 的 modinfo vermagic：{exc}")
        return
    expected = entry.get("vermagic")
    if not isinstance(expected, str) or not expected.strip():
        fail(errors, f"{entry['id']}: 缺少 vermagic 字段（ABI 基线必填）")
        return
    if out != expected.strip():
        fail(errors, f"{entry['id']}: vermagic 不匹配：catalog='{expected.strip()}'，KO='{out}'")


def check_profile(entry: dict, tag: str, errors: list[str]) -> None:
    """Validate the optional runtime profile referenced by an entry."""
    profile = entry.get("profile")
    if profile is None:
        return
    if not isinstance(profile, dict):
        fail(errors, f"{tag}: profile 必须是对象")
        return

    path = profile.get("path")
    if (
        not isinstance(path, str)
        or not path
        or path.startswith("/")
        or ".." in Path(path).parts
        or "\\" in path
    ):
        fail(errors, f"{tag}: profile.path 不合法：{path!r}")
        return
    profile_path = ROOT / path
    if not profile_path.is_file():
        fail(errors, f"{tag}: profile 文件不存在：{path}")
        return

    expected_sha = profile.get("sha256")
    if not isinstance(expected_sha, str) or not SHA256.match(expected_sha):
        fail(errors, f"{tag}: profile.sha256 必须是 64 位小写十六进制")
    else:
        actual = hashlib.sha256(profile_path.read_bytes()).hexdigest()
        if actual != expected_sha:
            fail(errors, f"{tag}: profile SHA-256 不匹配：期望 {expected_sha}，实际 {actual}")

    expected_size = profile.get("size")
    if not isinstance(expected_size, int) or expected_size <= 0:
        fail(errors, f"{tag}: profile.size 必须是正整数")
    elif profile_path.stat().st_size != expected_size:
        fail(errors, f"{tag}: profile 大小不匹配：期望 {expected_size}，实际 {profile_path.stat().st_size}")

    try:
        profile_doc = json.loads(profile_path.read_text(encoding="utf-8"))
    except (ValueError, OSError) as exc:
        fail(errors, f"{tag}: profile JSON 解析失败：{exc}")
        return
    if not isinstance(profile_doc, dict):
        fail(errors, f"{tag}: profile 顶层必须是对象")
        return
    for field in ("schemaVersion", "steps", "verify"):
        if field not in profile_doc:
            fail(errors, f"{tag}: profile 缺少字段 {field}")
    if "schemaVersion" in profile_doc and profile_doc.get("schemaVersion") != 1:
        fail(errors, f"{tag}: profile.schemaVersion 必须是 1，实际 {profile_doc.get('schemaVersion')!r}")
    if "steps" in profile_doc and not isinstance(profile_doc.get("steps"), list):
        fail(errors, f"{tag}: profile.steps 必须是数组")
    if "verify" in profile_doc and not isinstance(profile_doc.get("verify"), dict):
        fail(errors, f"{tag}: profile.verify 必须是对象")


def main() -> int:
    errors: list[str] = []
    if not CATALOG.is_file():
        print("catalog.json 不存在", file=sys.stderr)
        return 1

    try:
        data = json.loads(CATALOG.read_text(encoding="utf-8"))
    except (ValueError, OSError) as exc:
        print(f"catalog.json 解析失败：{exc}", file=sys.stderr)
        return 1

    if data.get("schemaVersion") != 1:
        fail(errors, f"schemaVersion 必须是 1，实际 {data.get('schemaVersion')!r}")
    if not isinstance(data.get("entries"), list):
        fail(errors, "entries 必须是数组")
        return report(errors)

    seen_ids: set[str] = set()
    seen_ko: set[str] = set()
    seen_key: set[tuple[str, str]] = set()

    for i, entry in enumerate(data["entries"]):
        tag = entry.get("id") or f"entries[{i}]"
        required = ["id", "name", "device", "kernelRelease", "moduleName", "koPath", "sha256", "size"]
        for key in required:
            if key not in entry:
                fail(errors, f"{tag}: 缺少必填字段 {key}")
        if any(key not in entry for key in required):
            continue

        if entry["id"] in seen_ids:
            fail(errors, f"{tag}: id 重复")
        seen_ids.add(entry["id"])

        key = (str(entry["device"]).lower(), entry["kernelRelease"].strip(), entry["sha256"])
        if key in seen_key:
            fail(errors, f"{tag}: (device, kernelRelease, sha256) 重复：{key}")
        seen_key.add(key)

        if not SAFE_SETTING.match(entry["moduleName"]):
            fail(errors, f"{tag}: moduleName 不合法")
        if not isinstance(entry["size"], int) or entry["size"] <= 0:
            fail(errors, f"{tag}: size 必须是正整数")
        if not SHA256.match(entry["sha256"]):
            fail(errors, f"{tag}: sha256 必须是 64 位小写十六进制")

        path = entry["koPath"]
        if (
            not isinstance(path, str)
            or path.startswith("/")
            or ".." in Path(path).parts
            or not path.endswith(".ko")
            or "\\" in path
        ):
            fail(errors, f"{tag}: koPath 不合法：{path!r}")
            continue
        if path in seen_ko:
            fail(errors, f"{tag}: koPath 重复：{path}")
        seen_ko.add(path)
        if not path.startswith(f"ko/{entry['device'].lower()}/"):
            fail(errors, f"{tag}: koPath 应位于 ko/{entry['device'].lower()}/ 下")

        ko = ROOT / path
        if not ko.is_file():
            fail(errors, f"{tag}: KO 文件不存在：{path}")
            continue
        actual = hashlib.sha256(ko.read_bytes()).hexdigest()
        if actual != entry["sha256"]:
            fail(errors, f"{tag}: SHA-256 不匹配：期望 {entry['sha256']}，实际 {actual}")
        if ko.stat().st_size != entry["size"]:
            fail(errors, f"{tag}: 大小不匹配：期望 {entry['size']}，实际 {ko.stat().st_size}")

        source = entry.get("sourcePath")
        if source:
            if source.startswith("/") or ".." in Path(source).parts or not (ROOT / source).is_file():
                fail(errors, f"{tag}: sourcePath 指向的文件不存在或不安全：{source}")

        for device_doc in (ROOT / "devices" / f"{entry['device']}.md",):
            if not device_doc.is_file():
                fail(errors, f"{tag}: 缺少适配说明 devices/{entry['device']}.md")

        params = entry.get("insmodParams", "")
        if params and not all(SAFE_TOKEN.match(p) for p in params.split()):
            fail(errors, f"{tag}: insmodParams 含非法字符")
        hwc = entry.get("restartHwc")
        if hwc and not SAFE_SETTING.match(hwc):
            fail(errors, f"{tag}: restartHwc 不合法")
        vlog = entry.get("verifyLog")
        if vlog and not SAFE_VERIFY_LOG.match(vlog):
            fail(errors, f"{tag}: verifyLog 不合法")
        for s in entry.get("settings", []):
            if s.get("namespace") not in NAMESPACES or not SAFE_SETTING.match(str(s.get("key", ""))) or not SAFE_SETTING.match(str(s.get("value", ""))):
                fail(errors, f"{tag}: settings 条目不合法：{s}")

        check_profile(entry, tag, errors)

        check_ko_abi(ko, entry, errors)

    return report(errors)


def report(errors: list[str]) -> int:
    if errors:
        print("校验失败：", file=sys.stderr)
        for e in errors:
            print(f"  - {e}", file=sys.stderr)
        return 1
    print(f"校验通过：{len(json.loads(CATALOG.read_text(encoding='utf-8')).get('entries', []))} 条适配")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
