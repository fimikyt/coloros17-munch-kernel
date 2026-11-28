// SPDX-License-Identifier: GPL-2.0-only
/*
 * Oplus Horae shell-temperature input on munch.
 * The slot and millidegree ABI follows OnePlusOSS horae_shell_temp.c.
 */
#include <linux/cred.h>
#include <linux/ctype.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/thermal.h>
#include <linux/uaccess.h>
#include <linux/user_namespace.h>

#include "munch_compat.h"

#define ANDROID_SYSTEM_UID 1000
#define SHELL_VALID_NS (60ULL * NSEC_PER_SEC)

enum shell_slot {
	SHELL_FRONT,
	SHELL_FRAME,
	SHELL_BACK,
	SHELL_COUNT,
};

struct shell_sample {
	int millidegrees;
	u64 expires_ns;
};

static DEFINE_SPINLOCK(shell_lock);
static struct shell_sample samples[SHELL_COUNT];

static ssize_t shell_write(struct file *file, const char __user *buf,
			   size_t len, loff_t *pos)
{
	char text[32];
	char *index;
	char *temperature;
	unsigned int slot;
	unsigned long flags;
	int millidegrees;
	kuid_t uid = current_euid();

	if (!uid_eq(uid, GLOBAL_ROOT_UID) &&
	    !uid_eq(uid, make_kuid(&init_user_ns, ANDROID_SYSTEM_UID)))
		return -EPERM;
	if (!len)
		return 0;
	if (len >= sizeof(text))
		return -E2BIG;
	if (copy_from_user(text, buf, len))
		return -EFAULT;
	if (memchr(text, '\0', len))
		return -EINVAL;
	text[len] = '\0';

	index = skip_spaces(text);
	temperature = strpbrk(index, " \t");
	if (!temperature)
		return -EINVAL;
	*temperature++ = '\0';
	temperature = strim(temperature);
	if (kstrtouint(index, 10, &slot) || slot >= SHELL_COUNT ||
	    kstrtoint(temperature, 10, &millidegrees) ||
	    millidegrees < -40000 || millidegrees > 125000)
		return -EINVAL;

	spin_lock_irqsave(&shell_lock, flags);
	samples[slot].millidegrees = millidegrees;
	samples[slot].expires_ns = ktime_get_boottime_ns() + SHELL_VALID_NS;
	spin_unlock_irqrestore(&shell_lock, flags);
	return len;
}

static int shell_show(struct seq_file *seq, void *unused)
{
	unsigned long flags;
	u64 now;
	int temperature = INT_MIN;
	int i;

	spin_lock_irqsave(&shell_lock, flags);
	now = ktime_get_boottime_ns();
	for (i = 0; i < SHELL_COUNT; i++) {
		if (samples[i].expires_ns > now)
			temperature = max(temperature, samples[i].millidegrees);
	}
	spin_unlock_irqrestore(&shell_lock, flags);

	if (temperature == INT_MIN)
		return -ENODATA;
	seq_printf(seq, "%d\n", temperature);
	return 0;
}

static int shell_open(struct inode *inode, struct file *file)
{
	return single_open(file, shell_show, NULL);
}

const struct file_operations munch_horae_shell_fops = {
	.owner = THIS_MODULE,
	.open = shell_open,
	.read = seq_read,
	.write = shell_write,
	.llseek = seq_lseek,
	.release = single_release,
};

static int shell_ids[] = { SHELL_FRONT, SHELL_FRAME, SHELL_BACK };
static const char *const shell_names[] = { "shell_front", "shell_frame", "shell_back" };

static int shell_zone_get_temp(struct thermal_zone_device *zone, int *temp)
{
	const int slot = *(int *)zone->devdata;
	unsigned long flags;
	int ret = -ENODATA;

	spin_lock_irqsave(&shell_lock, flags);
	if (samples[slot].expires_ns > ktime_get_boottime_ns()) {
		*temp = samples[slot].millidegrees;
		ret = 0;
	}
	spin_unlock_irqrestore(&shell_lock, flags);
	return ret;
}

static struct thermal_zone_device_ops shell_zone_ops = {
	.get_temp = shell_zone_get_temp,
};

static int __init munch_horae_shell_init(void)
{
	struct thermal_zone_device *zones[SHELL_COUNT];
	int i, ret;

	for (i = 0; i < SHELL_COUNT; i++) {
		zones[i] = thermal_zone_device_register(shell_names[i], 0, 0,
							&shell_ids[i], &shell_zone_ops,
							NULL, 0, 0);
		if (IS_ERR(zones[i])) {
			ret = PTR_ERR(zones[i]);
			while (i > 0)
				thermal_zone_device_unregister(zones[--i]);
			return ret;
		}
	}
	return 0;
}
late_initcall(munch_horae_shell_init);
