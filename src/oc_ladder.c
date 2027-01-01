// SPDX-License-Identifier: GPL-2.0
/*
 * oc_ladder.c - onyx msm_drm in-place overclock KO, ladder template.
 *
 * Build-time parameterized single source (same fail-closed in-place rewrite
 * core as oc144.c / oc135.c; hook point, offsets, gates and write order are
 * identical to the device-verified oc136b v3.0 lineage). Each ladder variant
 * is produced by scripts/build_ladder.sh with -D overrides:
 *   OC_MODNAME   kernel module name / file basename   e.g. "oc1272"
 *   OC_TAG       dmesg token (verifyLog)              e.g. "OCL1272"
 *   OC_DEF_FPS   baked default mode fps label         e.g. 137
 *   OC_DEF_CLK   baked default DSI bit clock Hz       e.g. 1272000000
 *   OC_DEF_VER   module version                       e.g. "1.0"
 * Both new_fps / new_clk_hz remain insmod-overridable for ad-hoc probes.
 *
 * Ladder rationale (2027-01-01 device evidence): 1250MHz passes two LP cycles
 * (oc135 verified A/B); 1333.188MHz is unstable via two distinct signatures
 * (LP command storm CTF x98; host timing-switch reject rc=-22 + underrun).
 * Stable ceiling lies in (1250, 1333); per-clock KOs isolate one variable per
 * boot with zero parameter typing on the device.
 *
 * Load: insmod oc<CLK>.ko inject=1     (default = baked ladder point)
 *       insmod oc<CLK>.ko              (observe only, zero writes)
 * rmmod does NOT roll back the rewrite; reboot restores.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/types.h>
#include <linux/kprobes.h>
#include <linux/workqueue.h>

/* ---- build-time ladder parameters (defaults = 1333MHz/144Hz reference) ---- */
#ifndef OC_MODNAME
#define OC_MODNAME "oc144"
#endif
#ifndef OC_TAG
#define OC_TAG "OC144"
#endif
#ifndef OC_DEF_FPS
#define OC_DEF_FPS 144
#endif
#ifndef OC_DEF_CLK
#define OC_DEF_CLK 1333188000UL
#endif
#ifndef OC_DEF_VER
#define OC_DEF_VER "1.0"
#endif

MODULE_LICENSE("GPL");
MODULE_AUTHOR("firefly");
MODULE_DESCRIPTION("onyx msm_drm in-place ladder overclock KO (fail-closed)");
MODULE_VERSION(OC_DEF_VER);

struct drm_device;
void drm_kms_helper_hotplug_event(struct drm_device *dev);

/* ---- onyx 6.6.118 source baseline (device-verified constants) ---- */
#define ONYX_DRM_NAME_PREFIX	"1280x2772x"	/* 10 chars, then 3 fps digits */
#define SRC_FPS			120
#define SRC_CLK			1110990000ULL	/* DSI bit clock @120Hz, u64 @+0x30 */
#define DRM_CLK_KHZ		468211		/* DRM mode clock field of 120Hz mode */
#define EXPECT_COUNT		4

/* vendor struct offsets, proven on device (devices/onyx.md / 6.6.118 report) */
#define DISP_MODES_OFF		0x318	/* dsi_display -> mode array ptr   */
#define DISP_PANEL_OFF		0x108	/* dsi_display -> dsi_panel ptr    */
#define PANEL_MODE_COUNT_OFF	0x5ac	/* dsi_panel -> mode count (u32)   */
#define MODE_STRIDE		0xd8
#define MODE_FPS_OFF		0x2c	/* u32 refresh_rate                */
#define MODE_CLK_OFF		0x30	/* u64 clk_rate_hz                 */
#define MODE_PRIV_OFF		0xd0	/* u64 priv_info ptr               */
#define PRIV_CLK_OFF		0xf78	/* u64 clk_rate_hz copy            */
#define DISP_CONNECTOR_OFF	0x10	/* dsi_display -> drm_connector    */
#define CONN_DRMDEV_OFF		0x00	/* connector -> drm_device         */
#define CONN_MODES_OFF		176	/* connector -> modes list_head    */
#define DRM_MODE_BASE_ADJ	(-64)	/* head@64: entry - 64 = mode base */
#define DRM_CLK_FIELD_OFF	0	/* clock (int kHz)                 */
#define DRM_CRTC_CLK_FIELD_OFF	28	/* vendor crtc_clock (int kHz)     */
#define DRM_NAME_FIELD_OFF	80	/* name, 17 bytes written          */
#define PRIV_MIN_SIZE		(PRIV_CLK_OFF + 8)

/* plausibility bounds for the parameters (fail-closed in init) */
#define FPS_MIN			121
#define FPS_MAX			165
#define CLK_MIN			(SRC_CLK + 1)
#define CLK_MAX			1500000000ULL

/* ---- module parameters ---- */
static int inject;			/* 0 = observe only, 1 = rewrite */
module_param(inject, int, 0444);
MODULE_PARM_DESC(inject, "1=rewrite the 120Hz top mode in place (default off)");

static int new_fps = OC_DEF_FPS;
module_param(new_fps, int, 0444);
MODULE_PARM_DESC(new_fps, "target refresh rate in Hz (build-time default)");

static ulong new_clk_hz = OC_DEF_CLK;
module_param(new_clk_hz, ulong, 0444);
MODULE_PARM_DESC(new_clk_hz, "target DSI bit clock in Hz (build-time default)");

/* ---- derived targets (computed in init, never re-evaluated in handlers) ---- */
static u32 g_fps;
static u64 g_clk;
static int g_drm_khz;
static char g_drm_name[17];		/* "1280x2772xNNNvid" + NUL */

/* ---- state ---- */
static struct kprobe display_kp;
static bool kp_registered;
static atomic_t kp_fired = ATOMIC_INIT(0);
static int rewrite_done;
static u64 g_inj_display;
static u64 g_inj_arr;
static struct work_struct display_work;
static bool work_initialized;

static bool ptr_plausible(u64 p)
{
	return p >= 0xffffff8000000000ULL && p != 0xffffffffffffffffULL &&
	       (p & 7) == 0;
}

/* pre-build the DRM mode name once in init ("1280x2772xNNNvid" + NUL);
 * byte loops only, no memcpy/snprintf, so the symbol set stays inside the
 * verified oc136b v3.0 CRC baseline. */
static void build_drm_name(void)
{
	const char *p = ONYX_DRM_NAME_PREFIX;
	char *d = g_drm_name;
	int j;

	for (j = 0; p[j]; j++)
		*d++ = p[j];
	*d++ = '0' + (char)((g_fps / 100) % 10);
	*d++ = '0' + (char)((g_fps / 10) % 10);
	*d++ = '0' + (char)(g_fps % 10);
	for (j = 0; j < 3; j++)
		*d++ = "vid"[j];
	*d = '\0';
}

/* ---- workqueue body: the only place that writes ---- */
static void display_work_fn(struct work_struct *w)
{
	u8 *arr = (u8 *)(uintptr_t)g_inj_arr;	/* REC0 = 120Hz source mode */
	u64 priv = 0, privclk0 = 0;
	u32 fps0 = 0;
	u64 clk0 = 0;
	size_t priv_sz;
	int k;

	/* fail-closed: REC0 must still be the genuine 120Hz/1110.99MHz record */
	if (copy_from_kernel_nofault(&fps0, (const void *)(arr + MODE_FPS_OFF), 4) ||
	    copy_from_kernel_nofault(&clk0, (const void *)(arr + MODE_CLK_OFF), 8)) {
		pr_err("[drmko] " OC_TAG " source record unreadable, abort\n");
		return;
	}
	if (fps0 != SRC_FPS || clk0 != SRC_CLK) {
		pr_err("[drmko] " OC_TAG " source bad fps=%u clk=%llu, abort\n",
		       fps0, (unsigned long long)clk0);
		return;
	}

	/* priv_info clock copy: rewrite only while it still holds the source */
	if (copy_from_kernel_nofault(&priv, (const void *)(arr + MODE_PRIV_OFF), 8) == 0 &&
	    ptr_plausible(priv)) {
		priv_sz = ksize((void *)(uintptr_t)priv);
		if (priv_sz < PRIV_MIN_SIZE) {
			pr_warn("[drmko] " OC_TAG " priv ksize=%zu < %d, skip priv\n",
				priv_sz, PRIV_MIN_SIZE);
		} else if (copy_from_kernel_nofault(&privclk0,
					     (const void *)(priv + PRIV_CLK_OFF), 8) == 0) {
			if (privclk0 == SRC_CLK)
				*(volatile u64 *)(uintptr_t)(priv + PRIV_CLK_OFF) = g_clk;
			else
				pr_warn("[drmko] " OC_TAG " priv clk not %llu (%llu), skip priv\n",
					SRC_CLK, (unsigned long long)privclk0);
		}
	}

	/* in-place rewrite of the vendor mode record */
	*(volatile u64 *)(uintptr_t)(arr + MODE_CLK_OFF) = g_clk;
	*(volatile u32 *)(uintptr_t)(arr + MODE_FPS_OFF) = g_fps;
	rewrite_done = 1;

	/* sync the DRM connector mode list (clock, twin word, name) + hotplug */
	{
		u64 connector = 0, drmdev = 0, cur = 0;

		if (copy_from_kernel_nofault(&connector,
					     (const void *)(uintptr_t)(g_inj_display + DISP_CONNECTOR_OFF),
					     8) == 0 && ptr_plausible(connector)) {
			copy_from_kernel_nofault(&drmdev,
						 (const void *)(uintptr_t)(connector + CONN_DRMDEV_OFF), 8);
			copy_from_kernel_nofault(&cur,
						 (const void *)(uintptr_t)(connector + CONN_MODES_OFF), 8);
			for (k = 0; k < 8 && ptr_plausible(cur); k++) {
				u64 next = 0;
				int clk = 0;
				u64 base = (u64)cur + DRM_MODE_BASE_ADJ;

				copy_from_kernel_nofault(&next, (const void *)cur, 8);
				copy_from_kernel_nofault(&clk,
							 (const void *)(uintptr_t)(base + DRM_CLK_FIELD_OFF), 4);
				if (clk == DRM_CLK_KHZ) {
					int j;

					*(volatile int *)(uintptr_t)(base + DRM_CLK_FIELD_OFF) = g_drm_khz;
					*(volatile int *)(uintptr_t)(base + DRM_CRTC_CLK_FIELD_OFF) = g_drm_khz;
					/* 17 bytes: name incl. NUL, same as verified lineage */
					for (j = 0; j < (int)sizeof(g_drm_name); j++)
						*(volatile char *)(uintptr_t)(base + DRM_NAME_FIELD_OFF + j) =
							g_drm_name[j];
					pr_info("[drmko] " OC_TAG " DRM mode clock %d->%d name=%s\n",
						DRM_CLK_KHZ, g_drm_khz, g_drm_name);
					break;
				}
				cur = next;
			}
			if (ptr_plausible(drmdev))
				drm_kms_helper_hotplug_event((struct drm_device *)(uintptr_t)drmdev);
			else
				pr_warn("[drmko] " OC_TAG " drmdev unreadable, no hotplug\n");
		} else {
			pr_warn("[drmko] " OC_TAG " connector unreadable, DRM not synced\n");
		}
	}

	pr_info("[drmko] " OC_TAG " IN-PLACE REWRITE: %dHz -> %uHz/%lluHz (priv=%llx)\n",
		SRC_FPS, g_fps, (unsigned long long)g_clk, (unsigned long long)priv);
}

/* ---- kprobe entry: read-only, schedules the work exactly once ---- */
static int display_kp_entry(struct kprobe *kp, struct pt_regs *regs)
{
	u64 mode = (u64)regs->regs[1];	/* x1 = struct dsi_display_mode * */
	u32 fps;
	u64 clk;
	u64 display, arr = 0, panel = 0;
	u32 count = 0;
	size_t arr_sz;

	if (!ptr_plausible(mode))
		return 0;

	/* fail-closed: only the 120Hz/1110.99MHz source mode triggers us */
	if (copy_from_kernel_nofault(&fps, (const void *)(uintptr_t)(mode + MODE_FPS_OFF), 4) ||
	    copy_from_kernel_nofault(&clk, (const void *)(uintptr_t)(mode + MODE_CLK_OFF), 8))
		return 0;
	if (fps != SRC_FPS || clk != SRC_CLK)
		return 0;

	if (!inject || rewrite_done)
		return 0;

	display = (u64)regs->regs[0];	/* x0 = struct dsi_display * */
	if (!ptr_plausible(display))
		return 0;
	copy_from_kernel_nofault(&arr, (const void *)(uintptr_t)(display + DISP_MODES_OFF), 8);
	if (!ptr_plausible(arr))
		return 0;
	copy_from_kernel_nofault(&panel, (const void *)(uintptr_t)(display + DISP_PANEL_OFF), 8);
	if (!ptr_plausible(panel))
		return 0;
	copy_from_kernel_nofault(&count, (const void *)(uintptr_t)(panel + PANEL_MODE_COUNT_OFF), 4);
	if (count != EXPECT_COUNT) {
		pr_warn("[drmko] " OC_TAG " unexpected mode count=%u (expect %d), no write\n",
			count, EXPECT_COUNT);
		return 0;
	}
	arr_sz = ksize((const void *)(uintptr_t)arr);
	if (arr_sz < EXPECT_COUNT * MODE_STRIDE) {
		pr_warn("[drmko] " OC_TAG " mode array ksize=%zu too small, no write\n", arr_sz);
		return 0;
	}

	/* positive proof of the trigger path even when we only schedule */
	pr_info("[drmko] " OC_TAG " TRIGGER display=%llx arr=%llx count=%u target=%uHz/%lluHz\n",
		(unsigned long long)display, (unsigned long long)arr, count,
		g_fps, (unsigned long long)g_clk);

	if (atomic_cmpxchg(&kp_fired, 0, 1) == 0) {
		g_inj_display = display;
		g_inj_arr = arr;
		schedule_work(&display_work);
	}
	return 0;
}

static int __init oc_ladder_init(void)
{
	int rc;

	/* parameter gate (fail-closed): reject nonsense before any hook exists */
	if (new_fps < FPS_MIN || new_fps > FPS_MAX) {
		pr_err("[drmko] " OC_TAG " new_fps=%d out of [%d,%d], refusing to load\n",
		       new_fps, FPS_MIN, FPS_MAX);
		return -EINVAL;
	}
	if ((u64)new_clk_hz <= SRC_CLK || (u64)new_clk_hz > CLK_MAX) {
		pr_err("[drmko] " OC_TAG " new_clk_hz=%lu out of (%llu,%llu], refusing\n",
		       new_clk_hz, SRC_CLK, CLK_MAX);
		return -EINVAL;
	}
	g_fps = (u32)new_fps;
	g_clk = (u64)new_clk_hz;
	g_drm_khz = (int)(((u64)DRM_CLK_KHZ * g_clk) / SRC_CLK);
	build_drm_name();

	pr_info("[drmko] " OC_TAG " init inject=%d target=%uHz/%lluHz drm=%dkHz name=%s ratio_permille=%u\n",
		inject, g_fps, (unsigned long long)g_clk, g_drm_khz, g_drm_name,
		(unsigned int)((g_clk * 1000) / SRC_CLK));

	INIT_WORK(&display_work, display_work_fn);
	work_initialized = true;
	memset(&display_kp, 0, sizeof(display_kp));
	display_kp.symbol_name = "dsi_display_set_mode";
	display_kp.pre_handler = display_kp_entry;
	rc = register_kprobe(&display_kp);
	if (rc < 0) {
		pr_err("[drmko] " OC_TAG " FAIL register_kprobe(dsi_display_set_mode) rc=%d\n", rc);
		cancel_work_sync(&display_work);
		work_initialized = false;
		return rc;
	}
	kp_registered = true;
	pr_info("[drmko] " OC_TAG " armed on dsi_display_set_mode; trigger by mode switch\n");
	return 0;
}

static void __exit oc_ladder_exit(void)
{
	if (work_initialized)
		cancel_work_sync(&display_work);
	if (kp_registered)
		unregister_kprobe(&display_kp);
	pr_info("[drmko] " OC_TAG " exit (memory rewrite persists until reboot)\n");
}

module_init(oc_ladder_init);
module_exit(oc_ladder_exit);

/* ===== hand-built ABI metadata (manual build, no modpost) =====
 * vermagic / CRCs: onyx 6.6.118-ab16143355-4k, extracted from the device-loaded
 * msm_drm.ko lineage; identical baseline to the verified oc136b v3.0 binary.
 */
MODULE_INFO(vermagic, "6.6.118-4k-ge148935a1d48-dirty SMP preempt mod_unload modversions aarch64");
MODULE_INFO(name, OC_MODNAME);
MODULE_INFO(depends, "");
__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = OC_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};
static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0x92997ed8, "_printk" },
	{ 0xa65c6def, "alt_cb_patch_nops" },
	{ 0xd969d6f4, "cancel_work_sync" },
	{ 0x4531ab62, "copy_from_kernel_nofault" },
	{ 0x2608ea51, "drm_kms_helper_hotplug_event" },
	{ 0x04ea5d10, "ksize" },
	{ 0xdcb764ad, "memset" },
	{ 0xa8d76d3d, "param_ops_int" },
	{ 0xfa28d30f, "param_ops_ulong" },
	{ 0x732ac580, "queue_work_on" },
	{ 0x0472cf3b, "register_kprobe" },
	{ 0x2d3385d3, "system_wq" },
	{ 0xeb78b1ed, "unregister_kprobe" },
	{ 0x4e276f37, "module_layout" },
};
