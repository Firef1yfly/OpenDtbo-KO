#!/usr/bin/env bash
# onyx LP-path 上限阶梯·单档测试。一次开机只测一个时钟（每轮一个变量）。
# 用法: bash ladder_level.sh <CLK_HZ> <FPS_LABEL>      例: bash ladder_level.sh 1320000000 143
# 前置: USB adb 已连 (SER=5d7b86fd)、/data/local/tmp/onyx144.ko 已推送、KernelSU root。
# 纪律: 干净开机 → insmod(参数化) → 单次 1035+立即 kill HWC → 真生效校验 →
#       熄屏→AOD off→开屏 两轮 → 黑屏(持续 Awake 且 BL<=1 或 adb 失联)记 FAIL →
#       清 stayon → 失败即 reboot 恢复(12-27 授权)，成功则留在运行态由调用方升降。
set -uo pipefail
SER="${SER:-5d7b86fd}"; CLK="${1:?CLK_HZ}"; FPS="${2:?FPS}"
KO="${KO:-/data/local/tmp/onyx144.ko}"
LOG="/home/firefly/文档/ladder-${CLK}.log"
A="adb -s $SER"; asu(){ $A shell "su -c '$1'" 2>/dev/null | tr -d '\r'; }
ash(){ $A shell "$1" 2>/dev/null | tr -d '\r'; }
say(){ echo "[$(date +%H:%M:%S)] $*"; echo "$*" >>"$LOG"; }
: >"$LOG"; say "=== LEVEL clk=$CLK fps=$FPS ==="

wait_boot(){ local i; for i in $(seq 1 40); do sleep 6; [ "$(ash getprop sys.boot_completed)" = 1 ] && return 0; done; return 1; }
bl(){ asu "cat /sys/class/backlight/*/brightness 2>/dev/null | head -1"; }
# 真黑屏判据：Awake 且亮度读数 <=1 持续 >=2s（不测试时不保持亮屏；此处是测试窗口，允许 keepAwake）
is_black(){ local w b n=0; while [ $n -lt 4 ]; do w=$(ash "dumpsys power | grep -m1 -o 'mWakefulness=[A-Za-z]*'"); b=$(bl); [ -z "$b" ] && { echo "adblink"; return 0; }; if [ "$w" = "mWakefulness=Awake" ] && [ "${b:-99}" -le 1 ]; then n=$((n+1)); else return 1; fi; sleep 2; done; return 0; }

# 0. 干净开机
ash reboot >/dev/null 2>&1; asu "reboot" >/dev/null 2>&1; sleep 8; wait_boot || { say "BOOT_TIMEOUT"; exit 2; }
sleep 6
say "clean: uptime=$(ash 'cat /proc/uptime|cut -d. -f1')s oc144=$(asu 'grep -c oc144 /proc/modules') mode0=$(ash 'cat /sys/class/drm/card0-DSI-1/modes 2>/dev/null|head -1') CTF=$(asu 'dmesg|grep -c \"Command transfer failed\"')"

# 1. 预置 settings(pre) + keepAwake + insmod + 单次触发
ash "settings put system peak_refresh_rate 144; settings put system min_refresh_rate 144; settings put global user_preferred_refresh_rate 144; settings put secure user_refresh_rate 120" >/dev/null
ash "svc power stayon true" >/dev/null
asu "input keyevent 224"; sleep 1; ash "input keyevent 82" >/dev/null 2>&1; sleep 1
asu "insmod $KO inject=1 new_fps=$FPS new_clk_hz=$CLK"; IRC=$?
sleep 1; say "insmod rc=$IRC present=$(asu 'grep -c oc144 /proc/modules') OC144=$(asu 'dmesg|grep -c \"OC144 IN-PLACE REWRITE\"')"
# 触发：2 只到 fallback/枚举，0 选定；只一次
ash "service call SurfaceFlinger 1035 i32 2" >/dev/null; sleep 1; ash "service call SurfaceFlinger 1035 i32 0" >/dev/null; sleep 2
ash "pkill -TERM -f vendor.qti.hardware.display.composer-service" >/dev/null; say "HWC killed"
for i in $(seq 1 12); do sleep 5; [ -n "$(ash 'pidof vendor.qti.hardware.display.composer-service')" ] && break; done
ash "input keyevent 224" >/dev/null; sleep 2; ash "input keyevent 82" >/dev/null; sleep 1
ash "service call SurfaceFlinger 1035 i32 0" >/dev/null
ash "settings put secure miui_refresh_rate $FPS; settings put secure user_refresh_rate $FPS; settings put system is_smart_fps 0" >/dev/null; sleep 4

# 2. 真生效校验
CR=$(asu "dmesg | grep -c \"clk_rate=$CLK\""); SUP=$(ash "dumpsys display | grep -m1 -o 'supportedRefreshRates \[[^]]*]'")
AF=$(ash "dumpsys display | grep -m1 -o 'renderFrameRate [0-9.]*'"); CTF=$(asu "dmesg|grep -c 'Command transfer failed'"); FT=$(asu "dmesg|grep -c 'failed to find mode'")
say "ACTIVE clk_rate_hits=$CR | $AF | $SUP | CTF=$CTF FTFM=$FT"

# 3. 两轮熄屏→AOD off→开屏
lp(){ local r=$1; ash "input keyevent 26" >/dev/null; sleep 34; ash "input keyevent 26" >/dev/null; sleep 3; ash "input keyevent 82" >/dev/null; sleep 4
  if is_black; then say "LP$r BLACK (BL=$(bl) wake=$(ash 'dumpsys power|grep -m1 -o \"mWakefulness=[A-Za-z]*\"'))"; return 1; fi
  say "LP$r ok BL=$(bl) clk_rate_hits=$(asu "dmesg|grep -c \"clk_rate=$CLK\"") CTF=$(asu "dmesg|grep -c 'Command transfer failed'")"; return 0; }
RES=PASS; lp r1 && lp r2 || RES=FAIL

if [ "$RES" = FAIL ]; then say "RESULT FAIL clk=$CLK -> reboot recover"; ash reboot >/dev/null 2>&1; asu reboot >/dev/null 2>&1; else say "RESULT PASS clk=$CLK (runtime, caller decides next)"; fi
ash "svc power stayon false; settings delete global stay_on_while_plugged_in" >/dev/null 2>&1
echo "$LOG:"; tail -3 "$LOG"
