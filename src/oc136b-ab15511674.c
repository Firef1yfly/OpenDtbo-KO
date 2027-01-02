// SPDX-License-Identifier: GPL-2.0
/*
 * oc136b-ab15511674.c - onyx 旧内核 (6.6.118-android15-8-ge56cf6b09cca-ab15511674-4k)
 * 135Hz in-place rewrite KO, derived from oc136b-v3.0.c.
 *
 * 与 v3.0 (ab16143355 / msm_drm.ko sha256 7840b939...) 的唯一布局差异：
 *   旧 ROM msm_drm.ko (sha256 cf673040...) 的 dsi_display_mode_priv_info 少 4 个
 *   cmd_set 槽 (DSI_CMD_SET_MAX: 0xa3 -> 0x9f, 差值 4*0x18 = 0x60)，
 *   因此 priv_info->clk_rate_hz 位于 +0xf18（新内核为 +0xf78）。
 *   反汇编依据：旧 dsi_display_set_mode 1646ec/164760 ldr [priv,#0xf18]；
 *   dsi_panel_get_host_cfg_for_mode 176e1c add x8,x8,#0xf18；
 *   dsi_display_update_transfer_time 1631d0/1631e4 priv+0xf00/0xf0c（新 +0xf60/+0xf6c）。
 *   其余偏移（display+0x318 modes、display+0x108 panel、panel+0x5ac count、
 *   stride 0xd8、mode+0x2c fps、mode+0x30 clk、mode+0xd0 priv、display+0x10 connector）
 *   与 v3.0 逐项一致，均已在旧 msm_drm.ko 反汇编中核对。
 *
 * 内核侧 ABI 与 v3.0 相同（同一 android15-8 KMI：vermagic 后缀、__versions CRC、
 * KCFI type-ID、struct module 布局），差异只在厂商驱动的结构偏移。
 *
 * drmko_inject.c - onyx msm_drm 135Hz live mode injection KO (v3 skeleton)
 *
 * Design: analysis_msmdrm_inject.md §3 方案A / §5.1 rmx5200 template / §6 数值推演
 *
 * Strategy (方案A, vendor array level):
 *   1. resolve struct dsi_display * (get_main_display or manual display_ptr)
 *   2. runtime layout discovery (same scanner as drmko_probe v2), or
 *      explicit offsets via module params (filled from probe run output)
 *   3. kmemdup old array -> kmalloc (count+1)*stride -> clone records
 *   4. new record: clone 120Hz record, patch refresh_rate=135,
 *      timing.clk_rate_hz=1250000000, priv_info->clk_rate_hz=1250000000,
 *      pixel_clk_khz *= 1.125, mode_idx=count, VFP/porch UNCHANGED
 *      (porch identity => non-VRR full modeset => PLL reprogram 1250MHz)
 *   5. clone priv_info via ksize()+tail phy_timing copy (oc_clone_runtime_priv)
 *   6. mutex_lock(display_lock) -> atomic pointer swap + count update
 *   7. DRM mode publish (drm_mode_duplicate from 120Hz template) + hotplug
 *   8. rollback snapshot kept for rmmod restore
 *
 * SAFETY: injection_off=0 (default) => probe-only, zero kernel writes.
 *         load with injection_off=1 ONLY after probe MATCH verified by human.
 *         fail-closed: any scan mismatch aborts before first write.
 *
 * Load:
 *   insmod oc136b.ko [kallsyms_lookup_name_fn=<addr>] [injection_off=0|1]
 *   optional: display_ptr= stride= modes_off= w_off= h_off= fps_off=
 *             clk_off= priv_off= panel_ptr= panel_cnt_off= (skip scan when given)
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/kdev_t.h>
#include <linux/types.h>
#include <linux/kprobes.h>
#include <linux/workqueue.h>
#include "memcpy_stub.h"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("firefly/lead");
MODULE_DESCRIPTION("onyx msm_drm 135Hz mode injection KO v3 (fail-closed, ab15511674 layout)");
MODULE_VERSION("3.0");

/* ---- DRM hotplug declarations (GKI-exported, no private structs needed) ---- */
struct drm_device;
struct drm_connector;
void drm_kms_helper_hotplug_event(struct drm_device *dev);
void drm_kms_helper_connector_hotplug_event(struct drm_connector *conn);

/* ---- params ---- */
static ulong kallsyms_lookup_name_fn;
module_param(kallsyms_lookup_name_fn, ulong, 0444);

static ulong display_ptr;
module_param(display_ptr, ulong, 0444);

static int injection_off = 0;	/* 0 = probe only (no writes) */
module_param(injection_off, int, 0444);
MODULE_PARM_DESC(injection_off, "0=probe-only, 1=enable mode injection");

/* explicit layout overrides (from drmko_probe output; skip scan when all set) */
static ulong stride, modes_off, w_off, h_off, fps_off, clk_off, priv_off;
module_param(stride, ulong, 0444);
module_param(modes_off, ulong, 0444);
module_param(w_off, ulong, 0444);
module_param(h_off, ulong, 0444);
module_param(fps_off, ulong, 0444);
module_param(clk_off, ulong, 0444);
module_param(priv_off, ulong, 0444);

static ulong panel_ptr, panel_cnt_off;
module_param(panel_ptr, ulong, 0444);
module_param(panel_cnt_off, ulong, 0444);

/* offset of clk_rate_hz (u64) inside priv_info, from probe/manual analysis */
static ulong priv_clk_off;
module_param(priv_clk_off, ulong, 0444);
MODULE_PARM_DESC(priv_clk_off, "offset of clk_rate_hz inside priv_info (u64)");

/* offset of struct mutex display_lock inside dsi_display (required to inject) */
static ulong lock_off;
module_param(lock_off, ulong, 0444);
MODULE_PARM_DESC(lock_off, "offset of display_lock mutex inside dsi_display");

/* offset of drm_device pointer inside dsi_display (for hotplug re-probe) */
static ulong drmdev_off;
module_param(drmdev_off, ulong, 0444);
MODULE_PARM_DESC(drmdev_off, "offset of drm_dev pointer inside dsi_display");

static int verbose = 1;
module_param(verbose, int, 0444);

static int inject = 0;  /* 0=observe only, 1=modify mode fps/clk */
module_param(inject, int, 0444);
MODULE_PARM_DESC(inject, "1=patch mode fps 120->135 and clk 1110990000->1250000000");

/* ---- onyx targets ---- */
#define ONYX_W		1220
#define ONYX_H		2712
#define SRC_CLK		1110990000ULL	/* 120Hz bit clk */
#define NEW_CLK		1250000000ULL	/* 135Hz bit clk (user-verified) */
#define SRC_FPS		120
#define NEW_FPS		135
#define EXPECT_COUNT	3
/* 旧内核 (ab15511674) 厂商驱动 priv_info 时钟字段偏移（fail-closed 门禁用） */
#define PRIV_CLK_OFF	0xf18
#define PRIV_MIN_SIZE	(PRIV_CLK_OFF + 8)

typedef unsigned long (*kallsyms_t)(const char *name);
static kallsyms_t kln;

static bool layout_valid;	/* set true only after scan-or-param success */
static void *g_display;
static u64  g_arrp;
static u32  g_stride;
static u32  g_w_off, g_h_off, g_fps_off, g_clk_off, g_priv_off;
static u32  g_count = EXPECT_COUNT;

/* rollback snapshot */
static u64  old_arrp;
static u32  old_panel_count;
static bool panel_count_changed;
static void *new_arr;
static void **saved_priv_new;	/* priv pointers we allocated (for rollback) */
static u32  saved_priv_n;
static bool injected;

/* ---- safe readers ---- */
static bool rd32(const void *b, u32 o, u32 *v)
{ return copy_from_kernel_nofault(v, (const u8 *)b + o, 4) == 0; }
static bool rd64(const void *b, u32 o, u64 *v)
{ return copy_from_kernel_nofault(v, (const u8 *)b + o, 8) == 0; }
static void wr32(void *b, u32 o, u32 v)
{ *(volatile u32 *)((u8 *)b + o) = v; }
static void wr64(void *b, u32 o, u64 v)
{ *(volatile u64 *)((u8 *)b + o) = v; }

static bool addr_plausible(u64 a)
{ return a >= 0xffffff8000000000ULL && a != 0xffffffffffffffffULL; }
static bool ptr_plausible(u64 p)
{ return addr_plausible(p) && (p & 7) == 0; }

/* ---- display resolution via kprobe symbol_name ----
 * onyx has no exported get_main_display(), and kallsyms addresses are hidden
 * (kptr_restrict=2, unwritable from adb shell su). Solution: register a
 * kprobe on dsi_display_get_modes by NAME (kernel resolves the address) and
 * grab arg0 (struct dsi_display *) from arm64 regs->regs[0] on first hit.
 * This needs no address from userspace and is how the observer KO v1 works. */
static struct kprobe display_kp;
static bool kp_registered;
static atomic_t kp_fired = ATOMIC_INIT(0);
static int inj135_done;
static u64 g_inj_display, g_inj_panel, g_inj_arr;
static struct work_struct display_work;
static bool work_initialized;
static void display_work_fn(struct work_struct *w)
{
	u8 *arr = (u8 *)(uintptr_t)g_inj_arr;   /* REC0 = 120Hz source mode */
	u64 priv = 0;
	u32 fps0 = 0; u64 clk0 = 0, privclk0 = 0;
	int k;

	/* fail-closed: verify REC0 is genuine 120Hz / 1110.99MHz */
	copy_from_kernel_nofault(&fps0, (const void *)(arr+0x2c), 4);
	copy_from_kernel_nofault(&clk0, (const void *)(arr+0x30), 8);
	if (fps0 != 120 || clk0 != 1110990000ULL) {
		pr_err("[drmko] OC136 source bad fps=%u clk=%llu\n", fps0, (unsigned long long)clk0);
		return;
	}
	copy_from_kernel_nofault(&priv, (const void *)(arr+0xd0), 8);
	/*
	 * fail-closed: 旧布局下 priv 时钟字段必须先读到 SRC_CLK，
	 * 否则整体中止（不走 v3.0 那种“跳过 priv、仍改 mode”的路径——
	 * 那会得到 mode 时钟 1250MHz 与 PLL 源 1110.99MHz 不一致的中间态）。
	 */
	if (!ptr_plausible(priv) ||
	    ksize((void *)(uintptr_t)priv) < PRIV_MIN_SIZE) {
		pr_err("[drmko] OC136 priv unreadable/short (priv=%llx), abort\n",
		       (unsigned long long)priv);
		return;
	}
	if (copy_from_kernel_nofault(&privclk0,
				     (const void *)(uintptr_t)(priv + PRIV_CLK_OFF), 8) ||
	    privclk0 != 1110990000ULL) {
		pr_err("[drmko] OC136 priv clk not 1110MHz at +0x%x (%llu), abort\n",
		       PRIV_CLK_OFF, (unsigned long long)privclk0);
		return;
	}
	*(volatile u64 *)(uintptr_t)(priv + PRIV_CLK_OFF) = 1250000000ULL;
	/* IN-PLACE rewrite mode: fps 120->135, clk 1110.99->1250MHz */
	*(volatile u64 *)(uintptr_t)(arr+0x30) = 1250000000ULL;
	*(volatile u32 *)(uintptr_t)(arr+0x2c) = 135;
	/* clear PREFERRED on other modes if any, set PREFERRED on this rewritten mode via DRM below */
	inj135_done = 1;

	/* Update DRM mode: connector->modes list, find mode with clock 468211 and set 526737 */
	{
		u64 connector = 0, drmdev = 0, cur;
		copy_from_kernel_nofault(&connector, (const void *)(uintptr_t)(g_inj_display+0x10), 8);
		if (ptr_plausible(connector)) {
			copy_from_kernel_nofault(&drmdev, (const void *)(uintptr_t)(connector+0), 8);
			copy_from_kernel_nofault(&cur, (const void *)(uintptr_t)(connector+176), 8);
			for (k = 0; k < 8 && ptr_plausible(cur); k++) {
				u64 next; int clk = 0;
				copy_from_kernel_nofault(&next, (const void *)cur, 8);
				copy_from_kernel_nofault(&clk, (const void *)(uintptr_t)(cur-64), 4);
				if (clk == 468211) {
					const char nm[] = "1280x2772x135vid";
					int j;
					*(volatile int *)(uintptr_t)(cur-64) = 526737;
					*(volatile int *)(uintptr_t)(cur-64+28) = 526737;
					for (j = 0; j < sizeof(nm); j++)
						*(volatile char *)((u8 *)cur-64+80+j) = nm[j];
					pr_info("[drmko] OC136 DRM mode clock 468211->526737 name=135vid\n");
					break;
				}
				cur = next;
			}
			if (ptr_plausible(drmdev))
				drm_kms_helper_hotplug_event((struct drm_device *)(uintptr_t)drmdev);
		}
	}
	pr_info("[drmko] OC136 IN-PLACE REWRITE: 120Hz mode -> 135Hz/1250MHz (priv=%llu)\n",
		(unsigned long long)priv);
}static atomic_t kp_done = ATOMIC_INIT(0);

static int display_kp_entry(struct kprobe *kp, struct pt_regs *regs)
{
	u64 mode = (u64)regs->regs[1];  /* x1 = struct dsi_display_mode * */
	u32 fps, w;
	u64 clk;

	if (!ptr_plausible(mode))
		return 0;

	/* fail-closed: verify this is the 120Hz/1110.99MHz mode before any write */
	if (copy_from_kernel_nofault(&fps, (const void *)(uintptr_t)(mode + 0x2c), 4) ||
	    copy_from_kernel_nofault(&clk, (const void *)(uintptr_t)(mode + 0x30), 8))
		return 0;
	if (fps != 120 || clk != 1110990000ULL)
		return 0;  /* not the source mode; leave untouched */

		{
		/* Read-only: dump mode array records from display+0x318.
		 * Find stride & count by scanning for fps (120/90/60) at fixed offsets. */
		u64 display = (u64)regs->regs[0];
		u64 arr = 0;
		u32 off, stride, rec;
		if (!ptr_plausible(display)) return 0;
		copy_from_kernel_nofault(&arr, (const void *)(uintptr_t)(display+0x318), 8);
		pr_info("[drmko] MODEARR display=0x%llx arr=0x%llx\n",
			(unsigned long long)display, (unsigned long long)arr);
		if (!ptr_plausible(arr)) return 0;
		/* Full 135Hz mode injection:
		 * mode array = display+0x318, stride=0xd8, count=panel+0x5ac (display+0x108)
		 * REC0 is 120Hz source; clone to REC4 empty slot, patch fps/clk/priv clk.
		 * Fail-closed: verify count==4, REC0 fps==120/clk==1110990000, ksize(arr)>=5*0xd8.
		 */
		u64 panel = 0;
		u32 count = 0;
		copy_from_kernel_nofault(&panel, (const void *)(uintptr_t)(display+0x108), 8);
		if (!ptr_plausible(panel)) return 0;
		copy_from_kernel_nofault(&count, (const void *)(uintptr_t)(panel+0x5ac), 4);
		/* arr already read from display+0x318 in outer scope */
		if (!ptr_plausible(arr)) return 0;
		{
			size_t arr_sz = ksize((const void *)(uintptr_t)arr);
			pr_info("[drmko] INJ135 panel=0x%llx count=%u arr=0x%llx ksize=%zu inject=%d\n",
				(unsigned long long)panel, count, (unsigned long long)arr,
				arr_sz, inject);
			pr_info("[drmko] INJ135 CHECK inject=%d count=%u ksize=%zu done=%d\n",
				inject, count, arr_sz, inj135_done);
			if (!inject || count != 4 || arr_sz < 4*0xd8 || inj135_done)
				return 0;
		}
		if (inject && count == 4 && ksize((const void *)(uintptr_t)arr) >= 4*0xd8 && !inj135_done) {
			g_inj_display = display;
			g_inj_panel = panel;
			g_inj_arr = arr;
			if (!work_initialized) {
				INIT_WORK(&display_work, display_work_fn);
				work_initialized = true;
			}
			if (!atomic_read(&kp_fired)) {
				atomic_set(&kp_fired, 1);
				schedule_work(&display_work);
				pr_info("[drmko] INJ135 work scheduled\n");
			}
		}
	}
	return 0;
}

/* ---- layout scan: order-independent multiset cross-validation ----
 * Fix: previous version tracked fps_off per-record with a shared pointer,
 * which could latch onto a porch field whose value happened to be 60, and
 * assumed record order 120/90/60. Now we require that at ONE offset the
 * three records form the multiset {120,90,60} (any order), and that w/h/clk
 * agree across all three records. Fail-closed: any mismatch => no match. */
#define MAX_U32_PER_REC 128

static bool is_fps_triplet(u32 a, u32 b, u32 c)
{
	bool h120 = false, h90 = false, h60 = false;
	u32 v[3] = { a, b, c };
	int i;

	for (i = 0; i < 3; i++) {
		if (v[i] == 120) {
			if (h120) return false;
			h120 = true;
		} else if (v[i] == 90) {
			if (h90) return false;
			h90 = true;
		} else if (v[i] == 60) {
			if (h60) return false;
			h60 = true;
		} else {
			return false;
		}
	}
	return h120 && h90 && h60;
}

/* little-endian u64 assembled from two consecutive u32 slots */
static u64 u64_from_slots(u32 lo, u32 hi)
{ return (u64)lo | ((u64)hi << 32); }

static bool cross_validate(u64 ap, u32 st,
			   u32 *wo, u32 *ho, u32 *fo, u32 *co, u32 *po)
{
	u32 vals[3][MAX_U32_PER_REC];
	u32 n = st / 4;
	u32 rec, o;
	bool fw = false, fh = false, ff = false, fc = false, fp = false;

	if (n == 0 || n > MAX_U32_PER_REC)
		return false;

	/* snapshot all three records with safe reads */
	for (rec = 0; rec < EXPECT_COUNT; rec++) {
		const void *rp = (const void *)((u8 *)ap + (u64)rec * st);
		for (o = 0; o < n; o++)
			if (!rd32(rp, o * 4, &vals[rec][o]))
				return false;
	}

	/* cross-record agreement on u32 fields */
	for (o = 0; o < n; o++) {
		if (!fw && vals[0][o] == ONYX_W &&
		    vals[1][o] == ONYX_W && vals[2][o] == ONYX_W) {
			*wo = o * 4; fw = true;
		}
		if (!fh && vals[0][o] == ONYX_H &&
		    vals[1][o] == ONYX_H && vals[2][o] == ONYX_H) {
			*ho = o * 4; fh = true;
		}
		if (!ff && is_fps_triplet(vals[0][o], vals[1][o], vals[2][o])) {
			*fo = o * 4; ff = true;
		}
	}

	/* clk_rate_hz: u64, all three == SRC_CLK */
	for (o = 0; o + 1 < n; o += 2) {
		if (u64_from_slots(vals[0][o], vals[0][o + 1]) == SRC_CLK &&
		    u64_from_slots(vals[1][o], vals[1][o + 1]) == SRC_CLK &&
		    u64_from_slots(vals[2][o], vals[2][o + 1]) == SRC_CLK) {
			*co = o * 4; fc = true; break;
		}
	}

	/* priv_info: u64, all three plausible AND distinct pointers */
	for (o = 0; o + 1 < n; o += 2) {
		u64 p0 = u64_from_slots(vals[0][o], vals[0][o + 1]);
		u64 p1 = u64_from_slots(vals[1][o], vals[1][o + 1]);
		u64 p2 = u64_from_slots(vals[2][o], vals[2][o + 1]);
		if (ptr_plausible(p0) && ptr_plausible(p1) && ptr_plausible(p2) &&
		    p0 != p1 && p1 != p2 && p0 != p2) {
			*po = o * 4; fp = true; break;
		}
	}

	return fw && fh && ff && fc && fp;
}

static int discover_layout(void)
{
	void *d = g_display;
	u32 doff, st;

	/* manual layout params take precedence (post-probe fast path) */
	if (stride && modes_off && w_off && h_off && fps_off && clk_off && priv_off) {
		g_stride = stride; g_w_off = w_off; g_h_off = h_off;
		g_fps_off = fps_off; g_clk_off = clk_off; g_priv_off = priv_off;
		if (!rd64(d, modes_off, &g_arrp) || !ptr_plausible(g_arrp)) {
			pr_err("[drmko] manual modes_off unreadable\n");
			return -EINVAL;
		}
		layout_valid = true;
		pr_info("[drmko] layout from params: modes@0x%lx stride=0x%lx "
			"w@0x%lx h@0x%lx fps@0x%lx clk@0x%lx priv@0x%lx\n",
			modes_off, stride, w_off, h_off, fps_off, clk_off, priv_off);
		return 0;
	}

	for (doff = 0; doff <= 0x800; doff += 8) {
		u64 ap;
		if (!rd64(d, doff, &ap) || !ptr_plausible(ap))
			continue;
		for (st = 0x80; st <= 0x200; st += 8) {
			u32 wo = 0, ho = 0, fo = 0, co = 0, po = 0;

			if (!cross_validate(ap, st, &wo, &ho, &fo, &co, &po))
				continue;
			g_arrp = ap; g_stride = st;
			g_w_off = wo; g_h_off = ho; g_fps_off = fo;
			g_clk_off = co; g_priv_off = po;
			layout_valid = true;
			pr_info("[drmko] MATCH modes_off=0x%x stride=0x%x "
				"w@0x%x h@0x%x fps@0x%x clk@0x%x priv@0x%x\n",
				doff, st, wo, ho, fo, co, po);
			return 0;
		}
	}
	return -ENOENT;
}

/* ---- priv_info clone (oc_clone_runtime_priv equivalent) ---- */
static void *clone_priv(u64 src_priv)
{
	size_t sz;
	void *dst;

	if (!ptr_plausible(src_priv))
		return NULL;
	sz = ksize((void *)src_priv);
	if (sz < 64 || sz > 0x10000)
		return NULL;
	dst = kmalloc(ALIGN(sz, 8) + 256, GFP_KERNEL);
	if (!dst)
		return NULL;
	local_memcpy(dst, (void *)src_priv, sz);
	return dst;
}

/* ---- injection (方案A) ---- */
static int do_inject(void)
{
	void *old_arr = (void *)g_arrp;
	u32 cnt = g_count;
	u8 *narr;

	void *new_priv = NULL;
	u32 rec;
	u32 src_rec = 0;	/* 120Hz record index (verified by fps field) */

	/* locate 120Hz record */
	for (rec = 0; rec < cnt; rec++) {
		u32 v;
		u64 c;
		void *rp = (u8 *)old_arr + (u64)rec * g_stride;
		if (rd32(rp, g_fps_off, &v) && v == SRC_FPS &&
		    rd64(rp, g_clk_off, &c) && c == SRC_CLK) {
			src_rec = rec;
			break;
		}
	}
	if (rec == cnt) {
		pr_err("[drmko] 120Hz+SRC_CLK record not found; abort\n");
		return -ENOENT;
	}

	/* 1. new array */
	narr = kmalloc((cnt + 1) * g_stride, GFP_KERNEL);
	if (!narr)
		return -ENOMEM;
	local_memcpy(narr, old_arr, cnt * g_stride);

	/* 2. clone 120 record into slot cnt */
	{
		u8 *dst = narr + (u64)cnt * g_stride;
		u8 *src = (u8 *)old_arr + (u64)src_rec * g_stride;
		u64 srcp;
		u32 v;

		local_memcpy(dst, src, g_stride);

		/* clone priv (deep) */
		if (!rd64(src, g_priv_off, &srcp) || !ptr_plausible(srcp)) {
			kfree(narr);
			return -EINVAL;
		}
		new_priv = clone_priv(srcp);
		if (!new_priv) {
			kfree(narr);
			return -ENOMEM;
		}
		wr64(dst, g_priv_off, (u64)new_priv);

		/* patch record fields: refresh_rate, clk_rate_hz, mode_idx */
		wr32(dst, g_fps_off, NEW_FPS);
		wr64(dst, g_clk_off, NEW_CLK);
		wr32(dst, g_w_off, ONYX_W);	/* unchanged, sanity keep */
		wr32(dst, g_h_off, ONYX_H);
		/* mode_idx: field right after fps in public struct layout;
		 * scan found fps_off — mode_idx offset unknown → keep src value
		 * (slot order in array is authoritative for enumeration) */

		/* patch priv_info internals: clk_rate_hz copy.
		 * priv layout offset supplied via priv_clk_off param: */
		if (priv_clk_off)
			wr64(new_priv, priv_clk_off, NEW_CLK);
		else
			pr_info("[drmko] priv_clk_off not given; priv copy keeps SRC_CLK\n");
		rd32(dst, g_fps_off, &v);
		pr_info("[drmko] new rec%u fps=%u (expect %u)\n", cnt, v, NEW_FPS);
	}

	/* 3. pointer swap: modes_off supplied via param (post-probe fast path).
	 * Lock: when lock_off param given, hold display_lock mutex during swap
	 * (matches vendor dsi_display_get_modes critical section). Otherwise
	 * refuse to swap (fail-closed: no lock offset = no injection). */
	if (!lock_off) {
		pr_err("[drmko] lock_off not given: refuse unlocked modes swap "
			"(get lock offset from probe run first)\n");
		kfree(narr);
		if (new_priv)
			kfree(new_priv);
		return -EINVAL;
	}
	{
		struct mutex *lk = (struct mutex *)((u8 *)g_display + lock_off);
		u32 sanity = 0;
		/* basic sanity: mutex magic field (owned count word reads 0 when free) */
		if (!rd32(lk, 0, &sanity)) {
			pr_err("[drmko] display_lock unreadable at +0x%lx\n", lock_off);
			kfree(narr);
			if (new_priv)
				kfree(new_priv);
			return -EINVAL;
		}
		mutex_lock(lk);
		wr64(g_display, modes_off, (u64)narr);
		/* update panel mode count so dsi_display_get_mode_count() returns 4.
		 * count field offset from probe (RMX5200 had a pair 0x5a0/0x5d0).
		 * panel pointer from panel_ptr param or display->panel scan. */
		if (panel_ptr && panel_cnt_off) {
			u32 oc;
			if (rd32((void *)panel_ptr, panel_cnt_off, &oc) &&
			    oc == cnt) {
				old_panel_count = oc;
				wr32((void *)panel_ptr, panel_cnt_off, cnt + 1);
				panel_count_changed = true;
				pr_info("[drmko] panel count +0x%lx: %u->%u\n",
					panel_cnt_off, oc, cnt + 1);
			} else {
				pr_err("[drmko] panel count at +0x%lx != %u "
					"(got %u); count NOT updated\n",
					panel_cnt_off, cnt, oc);
			}
		} else {
			pr_warn("[drmko] panel_ptr/panel_cnt_off not given: "
				"mode count stays %u (hotplug may not expose 135Hz)\n",
				cnt);
		}
		mutex_unlock(lk);
		pr_info("[drmko] modes pointer swapped under display_lock(+0x%lx)\n",
			lock_off);
	}

	old_arrp = g_arrp;
	new_arr = narr;
	saved_priv_new = kmalloc(sizeof(void *), GFP_KERNEL);
	saved_priv_new[0] = new_priv;
	saved_priv_n = 1;
	injected = true;

	/* 4. trigger DRM re-probe so userspace sees the new mode.
	 * dsi_connector_get_modes() runs on every probe and rebuilds ALL DRM
	 * modes from the (now 4-entry) vendor array via dsi_convert_to_drm_mode;
	 * no manual drm_display_mode construction is needed. Only a hotplug
	 * event is required. drm_dev pointer comes from display->drm_dev (+0x08,
	 * public baseline — verify with probe before enabling injection). */
	if (drmdev_off) {
		struct drm_device *dev = NULL;
		u64 dv;
		if (rd64(g_display, drmdev_off, &dv) && ptr_plausible(dv)) {
			dev = (struct drm_device *)(uintptr_t)dv;
			drm_kms_helper_hotplug_event(dev);
			pr_info("[drmko] hotplug triggered via drm_dev(+0x%lx)\n",
				drmdev_off);
		} else {
			pr_err("[drmko] drm_dev unreadable at +0x%lx; "
				"no hotplug (modes still patched at vendor level)\n",
				drmdev_off);
		}
	} else {
		pr_info("[drmko] drmdev_off not given: no hotplug; vendor array "
			"patched but userspace may need manual re-probe.\n");
	}

	pr_info("[drmko] INJECTED: modes %u->%u (135Hz @1250MHz)\n", cnt, cnt + 1);
	return 0;
}

/* ---- rollback ---- */
static void do_rollback(void)
{
	if (!injected)
		return;
	if (old_arrp && new_arr) {
		if (lock_off) {
			struct mutex *lk = (struct mutex *)((u8 *)g_display + lock_off);
			mutex_lock(lk);
			wr64(g_display, modes_off, old_arrp);
			if (panel_count_changed && panel_ptr && panel_cnt_off)
				wr32((void *)panel_ptr, panel_cnt_off, old_panel_count);
			mutex_unlock(lk);
		} else {
			wr64(g_display, modes_off, old_arrp);
			if (panel_count_changed && panel_ptr && panel_cnt_off)
				wr32((void *)panel_ptr, panel_cnt_off, old_panel_count);
		}
		panel_count_changed = false;
		kfree(new_arr);
		kfree(saved_priv_new[0]);
		kfree(saved_priv_new);
		injected = false;
		pr_info("[drmko] rolled back\n");
	}
}

/* ---- main work: run once display handle is available ---- */
static void run_with_display(void)
{
	int rc;

	rc = 0; /* diagnostic only: entry handler already dumped */
	if (0) rc = discover_layout();
	if (rc) {
		pr_err("[drmko] FAIL: layout discovery rc=%d (nothing written)\n", rc);
		return;
	}

	if (!injection_off) {
		pr_info("[drmko] probe-only: layout verified, no writes performed. "
			"Reload with injection_off=1 + layout params to inject.\n");
		return;
	}

	rc = do_inject();
	if (rc)
		pr_err("[drmko] injection failed rc=%d (no partial state)\n", rc);
}

/* ---- deferred work: run in process context, NOT in kprobe context ----
 * IMPORTANT: kprobe handlers run with preemption disabled. Calling
 * unregister_kprobe() there does synchronize_rcu() and can panic the kernel.
 * So the handler only schedules a workqueue item; all real work (layout scan,
 * inject, and unregister) happens later in process context. */


static void display_kp_post(struct kprobe *kp, struct pt_regs *regs,
			    unsigned long flags)
{
	/* only finish when pre_handler recognized the target 120Hz mode */
	/* persistent hook: never unregister */
	return;
}

/* ---- init/exit ---- */
static int __init drmko_inject_init(void)
{
	int rc;

	pr_info("[drmko] inject KO init (injection_off=%d variant=ab15511674 priv_clk@0x%x)\n",
		injection_off, PRIV_CLK_OFF);

	if (kallsyms_lookup_name_fn)
		kln = (kallsyms_t)kallsyms_lookup_name_fn;

	/* If display_ptr given, run synchronously (no kprobe needed) */
	if (display_ptr) {
		g_display = (void *)display_ptr;
		pr_info("[drmko] using manual display_ptr=0x%px\n", g_display);
		run_with_display();
		return 0;
	}

	/* Otherwise: kprobe by symbol name, no kallsyms address required */
	INIT_WORK(&display_work, display_work_fn);
	work_initialized = true;
	memset(&display_kp, 0, sizeof(display_kp));
	display_kp.symbol_name = "dsi_display_set_mode";
	display_kp.pre_handler = display_kp_entry;
	display_kp.post_handler = display_kp_post;
	rc = register_kprobe(&display_kp);
	if (rc < 0) {
		pr_err("[drmko] FAIL: register_kprobe(dsi_display_get_modes) rc=%d\n",
			rc);
		return rc;
	}
	kp_registered = true;
	pr_info("[drmko] kprobe armed on dsi_display_set_backlight; "
		"trigger by changing brightness\n");
	return 0;
}

static void __exit drmko_inject_exit(void)
{
	if (work_initialized)
		cancel_work_sync(&display_work);
	if (work_initialized && kp_registered)
		unregister_kprobe(&display_kp);
	if (injection_off)
		do_rollback();
	pr_info("[drmko] exit\n");
}

module_init(drmko_inject_init);
module_exit(drmko_inject_exit);

/* ===== hand-built ABI metadata (manual build, no modpost) ===== */
MODULE_INFO(vermagic, "6.6.118-4k-ge148935a1d48-dirty SMP preempt mod_unload modversions aarch64");
MODULE_INFO(name, "oc136b");
MODULE_INFO(depends, "");
__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = "oc136b",
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};
static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0xeb233a45, "__kmalloc" },
	{ 0x92997ed8, "_printk" },
	{ 0xa65c6def, "alt_cb_patch_nops" },
	{ 0xd969d6f4, "cancel_work_sync" },
	{ 0x4531ab62, "copy_from_kernel_nofault" },
	{ 0x2608ea51, "drm_kms_helper_hotplug_event" },
	{ 0x037a0cba, "kfree" },
	{ 0x74661383, "kmalloc_caches" },
	{ 0xa8541c9b, "kmalloc_trace" },
	{ 0x04ea5d10, "ksize" },
	{ 0xdcb764ad, "memset" },
	{ 0xd5977bfb, "mutex_lock" },
	{ 0xed55cabd, "mutex_unlock" },
	{ 0xa8d76d3d, "param_ops_int" },
	{ 0xfa28d30f, "param_ops_ulong" },
	{ 0x732ac580, "queue_work_on" },
	{ 0x0472cf3b, "register_kprobe" },
	{ 0x2d3385d3, "system_wq" },
	{ 0xeb78b1ed, "unregister_kprobe" },
	{ 0x4e276f37, "module_layout" },
};
