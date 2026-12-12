/*
 * rapuyama_wdt.c — Linux watchdog driver for Nokia N8 (RapuYama D2800)
 *
 * Services all three watchdogs that must be petted to keep the phone alive:
 *
 *   1. SoC WDT (0x200336C4 area, 13s timeout)
 *      OMAP-style unlock sequence: 0xAAAA→wait→0x5555→wait
 *
 *   2. PMIC WDT (CBUS dev1 reg 0x17, 48s timeout)
 *      Simple register write to pet
 *
 *   3. PA_SWD (modem secure watchdog, 240s timeout)
 *      Requires ISI message to modem MCU firmware.
 *      Address is E6-specific (0xc6262b38); N8 address TBD on hardware.
 *      rapuyama-linux uses a Thumb trampoline in modem RAM space.
 *      We provide a placeholder that must be calibrated on real hardware.
 *
 * This driver starts a kernel thread that pets all watchdogs at 4s intervals
 * (safe margin for the 13s SoC timeout). It's loaded early in the boot
 * sequence via the device tree.
 *
 * Device tree binding (from n8.dts):
 *   rapuyama-watchdog {
 *       compatible = "nokia,rapuyama-wdt";
 *       reg = <0x200336C4 0x80>,   // SoC WDT
 *             <0x20030700 0x20>;    // PMIC CBUS
 *       pet-interval-ms = <4000>;
 *   };
 *
 * BUILD: Part of the WebbOS kernel, built as a module or built-in.
 *   obj-$(CONFIG_WATCHDOG_RAPUYAMA) += rapuyama_wdt.o
 *
 * This is NOT a standard /dev/watchdog driver — it's an always-on
 * background petter. The phone WILL reset if this stops.
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kthread.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>

#define DRIVER_NAME     "rapuyama-wdt"
#define PET_INTERVAL_MS 4000

/* SoC WDT register offsets (OMAP-style) */
#define WDT_WSPR        0x00    /* Start/stop register */
#define WDT_WWPS        (-0x14) /* Write-pending status (0x34 - 0x48 = -0x14 relative to WSPR) */

/* ponytail: register layout relative to WSPR at 0x200336C4.
 * WWPS is typically at base+0x34, WSPR at base+0x48.
 * So WWPS = WSPR - 0x14. Confirm on hardware. */

struct rapuyama_wdt {
    void __iomem        *soc_wspr;      /* SoC WDT WSPR register */
    void __iomem        *soc_wwps;      /* SoC WDT WWPS register */
    void __iomem        *pmic_base;     /* PMIC CBUS registers */
    struct task_struct  *pet_thread;
    unsigned int        pet_interval_ms;
    unsigned long       pet_count;
    bool                running;

    /* PA_SWD: physical address of the modem pet function (0 = unknown) */
    u32                 paswd_pet_addr;
};

/* ── SoC WDT pet ──────────────────────────────────────────────────── */
static void rapuyama_pet_soc(struct rapuyama_wdt *wdt)
{
    if (!wdt->soc_wspr)
        return;

    /* Unlock sequence: write 0xAAAA, wait for WWPS bit 4 to clear,
     * then write 0x5555, wait again. This resets the counter. */
    writel(0xAAAA, wdt->soc_wspr);
    while (readl(wdt->soc_wwps) & 0x10)
        cpu_relax();
    writel(0x5555, wdt->soc_wspr);
    while (readl(wdt->soc_wwps) & 0x10)
        cpu_relax();
}

/* ── PMIC WDT pet ─────────────────────────────────────────────────── */
static void rapuyama_pet_pmic(struct rapuyama_wdt *wdt)
{
    if (!wdt->pmic_base)
        return;

    /* Write 0x01 to register 0x17 within CBUS dev1 */
    writeb(0x01, wdt->pmic_base + 0x17);
}

/* ── PA_SWD pet (placeholder — needs HW calibration) ──────────────── */
static void rapuyama_pet_paswd(struct rapuyama_wdt *wdt)
{
    /*
     * The PA_SWD is the modem's secure watchdog. On E6, rapuyama-linux
     * redirects the modem's pet function at virtual 0xc6262b38 with a
     * Thumb trampoline that responds {1, 240|240<<16}.
     *
     * On N8, the address is different. To find it:
     *   1. Boot rapuyama-linux on real N8 hardware
     *   2. The kernel logs the ISASW message addresses
     *   3. Search for the pet function pattern in ISASW firmware
     *   4. Write the trampoline redirect at the found address
     *
     * For now: this is a no-op. The N8 will reset after ~240s without
     * the PA_SWD pet. Finding the address is the #1 hardware task.
     *
     * When the address is found, set it via:
     *   echo 0xNNNNNNNN > /sys/devices/platform/rapuyama-wdt/paswd_addr
     * and this function will write the trampoline.
     */
    if (wdt->paswd_pet_addr == 0)
        return;

    /* ponytail: PA_SWD trampoline write, implement when address known */
}

/* ── Pet thread ───────────────────────────────────────────────────── */
static int rapuyama_pet_thread(void *data)
{
    struct rapuyama_wdt *wdt = data;

    pr_info("[%s] Pet thread started (interval %u ms)\n",
            DRIVER_NAME, wdt->pet_interval_ms);

    while (!kthread_should_stop()) {
        rapuyama_pet_soc(wdt);
        rapuyama_pet_pmic(wdt);
        rapuyama_pet_paswd(wdt);

        wdt->pet_count++;
        if ((wdt->pet_count % 250) == 0)
            pr_info("[%s] Pet #%lu (uptime ~%lu s)\n",
                    DRIVER_NAME, wdt->pet_count,
                    (wdt->pet_count * wdt->pet_interval_ms) / 1000);

        msleep_interruptible(wdt->pet_interval_ms);
    }

    pr_warn("[%s] Pet thread STOPPED — phone will reset!\n", DRIVER_NAME);
    return 0;
}

/* ── Sysfs: show pet count ────────────────────────────────────────── */
static ssize_t pet_count_show(struct device *dev,
                               struct device_attribute *attr, char *buf)
{
    struct rapuyama_wdt *wdt = dev_get_drvdata(dev);
    return sprintf(buf, "%lu\n", wdt->pet_count);
}
static DEVICE_ATTR_RO(pet_count);

/* ── Sysfs: PA_SWD address (read/write) ───────────────────────────── */
static ssize_t paswd_addr_show(struct device *dev,
                                struct device_attribute *attr, char *buf)
{
    struct rapuyama_wdt *wdt = dev_get_drvdata(dev);
    return sprintf(buf, "0x%08x\n", wdt->paswd_pet_addr);
}

static ssize_t paswd_addr_store(struct device *dev,
                                 struct device_attribute *attr,
                                 const char *buf, size_t count)
{
    struct rapuyama_wdt *wdt = dev_get_drvdata(dev);
    u32 addr;

    if (kstrtou32(buf, 0, &addr))
        return -EINVAL;

    wdt->paswd_pet_addr = addr;
    pr_info("[%s] PA_SWD address set to 0x%08x\n", DRIVER_NAME, addr);
    return count;
}
static DEVICE_ATTR_RW(paswd_addr);

static struct attribute *rapuyama_wdt_attrs[] = {
    &dev_attr_pet_count.attr,
    &dev_attr_paswd_addr.attr,
    NULL,
};
ATTRIBUTE_GROUPS(rapuyama_wdt);

/* ── Platform driver ──────────────────────────────────────────────── */
static int rapuyama_wdt_probe(struct platform_device *pdev)
{
    struct rapuyama_wdt *wdt;
    struct resource *res;

    wdt = devm_kzalloc(&pdev->dev, sizeof(*wdt), GFP_KERNEL);
    if (!wdt)
        return -ENOMEM;

    wdt->pet_interval_ms = PET_INTERVAL_MS;
    wdt->running = false;

    /* Map SoC WDT registers */
    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (res) {
        wdt->soc_wspr = devm_ioremap(&pdev->dev, res->start, resource_size(res));
        if (wdt->soc_wspr) {
            /* WWPS is 0x14 bytes before WSPR */
            wdt->soc_wwps = wdt->soc_wspr + WDT_WWPS;
            pr_info("[%s] SoC WDT mapped at %pR\n", DRIVER_NAME, res);
        }
    }

    /* Map PMIC CBUS registers */
    res = platform_get_resource(pdev, IORESOURCE_MEM, 1);
    if (res) {
        wdt->pmic_base = devm_ioremap(&pdev->dev, res->start, resource_size(res));
        if (wdt->pmic_base)
            pr_info("[%s] PMIC CBUS mapped at %pR\n", DRIVER_NAME, res);
    }

    /* Optional: pet-interval-ms from DT */
    of_property_read_u32(pdev->dev.of_node, "pet-interval-ms",
                         &wdt->pet_interval_ms);

    platform_set_drvdata(pdev, wdt);

    /* Pet immediately (we might be close to timeout from handoff) */
    rapuyama_pet_soc(wdt);
    rapuyama_pet_pmic(wdt);

    /* Start pet thread */
    wdt->pet_thread = kthread_run(rapuyama_pet_thread, wdt,
                                   "rapuyama-wdt");
    if (IS_ERR(wdt->pet_thread)) {
        pr_err("[%s] Failed to start pet thread\n", DRIVER_NAME);
        return PTR_ERR(wdt->pet_thread);
    }

    wdt->running = true;
    pr_info("[%s] Nokia N8 watchdog driver loaded\n", DRIVER_NAME);

    return 0;
}

static int rapuyama_wdt_remove(struct platform_device *pdev)
{
    struct rapuyama_wdt *wdt = platform_get_drvdata(pdev);

    if (wdt->running && wdt->pet_thread) {
        kthread_stop(wdt->pet_thread);
        wdt->running = false;
    }

    pr_warn("[%s] Driver removed — phone WILL reset without watchdog!\n",
            DRIVER_NAME);
    return 0;
}

static const struct of_device_id rapuyama_wdt_of_match[] = {
    { .compatible = "nokia,rapuyama-wdt" },
    {},
};
MODULE_DEVICE_TABLE(of, rapuyama_wdt_of_match);

static struct platform_driver rapuyama_wdt_driver = {
    .probe  = rapuyama_wdt_probe,
    .remove = rapuyama_wdt_remove,
    .driver = {
        .name           = DRIVER_NAME,
        .of_match_table = rapuyama_wdt_of_match,
        .dev_groups     = rapuyama_wdt_groups,
    },
};
module_platform_driver(rapuyama_wdt_driver);

MODULE_AUTHOR("WebbOS Project");
MODULE_DESCRIPTION("Nokia N8 RapuYama triple watchdog driver");
MODULE_LICENSE("GPL v2");
