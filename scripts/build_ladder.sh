#!/usr/bin/env bash
# OpenDtbo-KO onyx LP 上限阶梯：从 src/oc_ladder.c 批量构建单时钟 KO。
# 用法: bash scripts/build_ladder.sh [clk_hz:fps ...]     缺省为 5 档标准阶梯
# 依赖: clang-22、/tmp/llvmbin/ld.lld、gki66_restore（BTF_MODULES=1，见 ADAPTATION §6.3）、
#       tools/verify_ko_abi.py、真机验证基线 v3.0 ko 与 msm_drm Module.symvers。
# 产物: ko/onyx/onyx<fps>.ko + out/ladder/<name>.{ko,json}
# fail-closed: 任一门禁失败即整体退出非零，不产出半验证 KO。
set -euo pipefail
cd "$(dirname "$0")/.."
T=/home/firefly/文档/Open_dtbo/screen_oc/gki66_restore
LLD="${LLD:-/tmp/llvmbin/ld.lld}"
CLANG="${CLANG:-clang-22}"
BASE_V30="${BASE_V30:-/tmp/online-v30.ko}"
SYMVERS="${SYMVERS:-../onyx-135hz-oc-research/abi/Module.symvers}"
VERMAGIC="6.6.118-4k-ge148935a1d48-dirty SMP preempt mod_unload modversions aarch64"
LEVELS=("${@:-1272000000:137 1290000000:139 1305000000:141 1320000000:143 1330000000:144}")
mkdir -p out/ladder ko/onyx

for L in $LEVELS; do
  CLK="${L%%:*}"; FPS="${L##*:}"; MHZ=$((CLK/1000000)); NAME="oc${MHZ}"; TAG="OCL${MHZ}"
  # 产物文件名规范：onyx<fps>.ko（同 fps 的备选时钟档加 -<MHz> 后缀），
  # 内部模块名（NAME）仍为 oc<MHz>，保持与 catalog.moduleName / profile 一致。
  case "$MHZ:$FPS" in
    1272:137) KOFILE="onyx137-1272.ko" ;;
    1330:144) KOFILE="onyx144-1330.ko" ;;
    *) KOFILE="onyx${FPS}.ko" ;;
  esac
  SRC=src/oc_ladder.c
  STG="out/ladder/$NAME.ko"
  echo "== $NAME ($MHZ MHz / ${FPS}Hz) =="
  $CLANG --target=aarch64-linux-gnu -E -P -x assembler-with-cpp -D__KERNEL__ -D__ASSEMBLY__ \
    -include "$T/include/linux/compiler-version.h" -include "$T/include/linux/kconfig.h" \
    -I"$T/arch/arm64/include" -I"$T/arch/arm64/include/generated" -I"$T/include" \
    -I"$T/arch/arm64/include/uapi" -I"$T/arch/arm64/include/generated/uapi" \
    -I"$T/include/uapi" -I"$T/include/generated/uapi" \
    "$T/scripts/module.lds.S" -o "out/ladder/$NAME.lds"
  $CLANG --target=aarch64-linux-gnu -std=gnu11 -O2 \
    -D__KERNEL__ -DMODULE -DKBUILD_MODNAME="\"$NAME\"" -DKBUILD_BASENAME="\"$NAME\"" \
    -DOC_MODNAME="\"$NAME\"" -DOC_TAG="\"$TAG\"" -DOC_DEF_FPS=$FPS -DOC_DEF_CLK=${CLK}UL -DOC_DEF_VER='"1.0"' \
    -include "$T/include/linux/compiler-version.h" -include "$T/include/linux/kconfig.h" \
    -I"$T/arch/arm64/include" -I"$T/arch/arm64/include/generated" -I"$T/include" \
    -I"$T/arch/arm64/include/uapi" -I"$T/arch/arm64/include/generated/uapi" \
    -I"$T/include/uapi" -I"$T/include/generated/uapi" \
    -fno-pic -fno-PIE -fno-common -fno-builtin -fno-stack-protector \
    -fno-asynchronous-unwind-tables -fno-delete-null-pointer-checks \
    -fno-strict-overflow -fno-optimize-sibling-calls -fno-omit-frame-pointer \
    -ffixed-x18 -fsanitize=kcfi -mbranch-protection=pac-ret \
    -mgeneral-regs-only -mstrict-align -mno-outline-atomics -mcmodel=large \
    -c "$SRC" -o "out/ladder/$NAME.o"
  $LLD -r -m aarch64elf -z noexecstack --build-id=sha1 -T "out/ladder/$NAME.lds" -o "$STG" "out/ladder/$NAME.o"
  PREF=$(llvm-readelf -x .init.text "$STG" | grep -m1 '^0x00000000' | awk '{print $2}')
  [ "$PREF" = "a6c5b136" ] || { echo "FAIL: $NAME KCFI prefix $PREF"; exit 1; }
  python3 tools/verify_ko_abi.py "$STG" --baseline-ko "$BASE_V30" --baseline-symvers "$SYMVERS" --vermagic "$VERMAGIC" | tail -1
  cp "$STG" "ko/onyx/$KOFILE"
  SHA=$(sha256sum "ko/onyx/$KOFILE" | cut -d' ' -f1)
  SZ=$(stat -c%s "ko/onyx/$KOFILE")
  cat > "out/ladder/$NAME.json" <<EOF
{"name":"$NAME","tag":"$TAG","clkHz":$CLK,"fps":$FPS,"sha256":"$SHA","size":$SZ}
EOF
  echo "$NAME sha=$SHA size=$SZ"
done
echo "ALL LEVELS BUILT & VERIFIED"
