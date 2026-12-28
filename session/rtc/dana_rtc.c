// SPDX-License-Identifier: GPL-2.0-only
/*
 * Q35 without HPET delivers the CMOS alarm on IRQ8 during s2idle, but
 * Linux rtc-cmos uses the ACPI fixed event for wake on this machine.
 * Leave alarm programming and IRQ ownership entirely to the RTC driver.
 */
#include <linux/dmi.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/suspend.h>
#include <asm/cpufeature.h>

#define CMOS_IRQ 8
static struct platform_device *bridge;
static bool armed;

static int dana_suspend(struct device *dev)
{
	int ret;

	if (pm_suspend_target_state != PM_SUSPEND_TO_IDLE || armed)
		return 0;
	ret = enable_irq_wake(CMOS_IRQ);
	if (ret) {
		dev_err(dev, "Cannot enable RTC wake: %d\n", ret);
		return ret;
	}
	armed = true;
	return 0;
}

static int dana_resume(struct device *dev)
{
	int ret;

	if (!armed)
		return 0;
	ret = disable_irq_wake(CMOS_IRQ);
	if (!ret)
		armed = false;
	else
		dev_err(dev, "Cannot balance RTC wake: %d\n", ret);
	return ret;
}

static const struct dev_pm_ops dana_pm = {
	.suspend = dana_suspend,
	.resume = dana_resume,
};

static struct platform_driver dana_driver = {
	.driver = {
		.name = "dana-qemu-rtc",
		.pm = &dana_pm,
		.suppress_bind_attrs = true,
	},
};

static int __init dana_probe(struct platform_device *pdev)
{
	return 0;
}

static int __init dana_init(void)
{
	if (!boot_cpu_has(X86_FEATURE_HYPERVISOR) ||
	    !dmi_match(DMI_SYS_VENDOR, "QEMU") || !irq_has_action(CMOS_IRQ))
		return -ENODEV;
	bridge = platform_create_bundle(&dana_driver, dana_probe, NULL, 0, NULL, 0);
	return PTR_ERR_OR_ZERO(bridge);
}

static void __exit dana_exit(void)
{
	platform_device_unregister(bridge);
	platform_driver_unregister(&dana_driver);
}

module_init(dana_init);
module_exit(dana_exit);
MODULE_DESCRIPTION("DanaOS QEMU CMOS wake routing for suspend-to-idle");
MODULE_LICENSE("GPL");
