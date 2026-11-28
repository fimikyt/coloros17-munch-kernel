// SPDX-License-Identifier: GPL-2.0-only
/*
 * Midas v2 RASM suspend/resume notification for Xiaomi munch.
 * Event names follow the Oplus Midas v2 donor in midas_dev.c.
 */
#include <linux/init.h>
#include <linux/kobject.h>
#include <linux/platform_device.h>
#include <linux/timekeeping.h>

static struct timespec64 midas_suspended_at;
static bool midas_has_suspend;

static s64 midas_milliseconds(const struct timespec64 *time)
{
	return time->tv_sec * MSEC_PER_SEC + time->tv_nsec / NSEC_PER_MSEC;
}

static int midas_rasm_suspend(struct device *dev)
{
	ktime_get_real_ts64(&midas_suspended_at);
	midas_has_suspend = true;
	return 0;
}

static int midas_rasm_resume(struct device *dev)
{
	struct timespec64 resumed_at, boot_time;
	char name[] = "NAME=rasm";
	char suspended[40], resumed[40], resumed_boot[40];
	char resume_ms[40], suspend_ms[40];
	char *env[] = {
		name, suspended, resumed, resumed_boot,
		resume_ms, suspend_ms, NULL,
	};

	if (!midas_has_suspend)
		return 0;
	midas_has_suspend = false;

	ktime_get_real_ts64(&resumed_at);
	ktime_get_boottime_ts64(&boot_time);

	snprintf(suspended, sizeof(suspended), "suspend=%lld",
		 (long long)midas_suspended_at.tv_sec);
	snprintf(resumed, sizeof(resumed), "resume=%lld",
		 (long long)resumed_at.tv_sec);
	snprintf(resumed_boot, sizeof(resumed_boot), "resume_boot=%lld",
		 (long long)midas_milliseconds(&boot_time));
	snprintf(resume_ms, sizeof(resume_ms), "resume_millsec=%lld",
		 (long long)midas_milliseconds(&resumed_at));
	snprintf(suspend_ms, sizeof(suspend_ms), "suspend_millsec=%lld",
		 (long long)midas_milliseconds(&midas_suspended_at));

	/* A failed notification must not block system resume. */
	kobject_uevent_env(&dev->kobj, KOBJ_CHANGE, env);
	return 0;
}

static const struct dev_pm_ops midas_rasm_pm_ops = {
	.suspend = midas_rasm_suspend,
	.resume = midas_rasm_resume,
};

static int midas_rasm_probe(struct platform_device *pdev)
{
	return 0;
}

static struct platform_driver midas_rasm_driver = {
	.probe = midas_rasm_probe,
	.driver = {
		.name = "midas-pdev",
		.pm = &midas_rasm_pm_ops,
	},
};

static int __init midas_rasm_init(void)
{
	struct platform_device *pdev;
	int ret;

	ret = platform_driver_register(&midas_rasm_driver);
	if (ret)
		return ret;

	pdev = platform_device_register_simple("midas-pdev",
					       PLATFORM_DEVID_NONE,
					       NULL, 0);
	if (IS_ERR(pdev)) {
		platform_driver_unregister(&midas_rasm_driver);
		return PTR_ERR(pdev);
	}

	return 0;
}
device_initcall(midas_rasm_init);
