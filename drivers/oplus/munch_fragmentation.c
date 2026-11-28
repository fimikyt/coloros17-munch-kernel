// SPDX-License-Identifier: GPL-2.0-only
/*
 * Fragmentation scoring derived from OnePlusOSS proactive_compact.c.
 * Copyright (C) 2020-2022 Oplus. All rights reserved.
 */
#include <linux/fs.h>
#include <linux/atomic.h>
#include <linux/compaction.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/math64.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>

#include "munch_compat.h"

static unsigned int requested_order = 4;
static unsigned int proactiveness = 20;
static bool proactive_enabled;
static atomic64_t proactive_requests = ATOMIC64_INIT(0);

module_param_named(proactive_enabled, proactive_enabled, bool, 0400);
MODULE_PARM_DESC(proactive_enabled, "Allow periodic fragmentation-driven kcompactd wakeups");

static unsigned int zone_fragmentation(struct zone *zone, unsigned int order)
{
	unsigned long flags;
	u64 total = 0;
	u64 fragmented = 0;
	unsigned int i;

	spin_lock_irqsave(&zone->lock, flags);
	for (i = 0; i < MAX_ORDER; i++) {
		u64 pages = (u64)zone->free_area[i].nr_free << i;

		total += pages;
		if (i < order)
			fragmented += pages;
	}
	spin_unlock_irqrestore(&zone->lock, flags);

	return total ? div64_u64(fragmented * 100, total) : 0;
}

static unsigned int fragmentation_threshold(unsigned int policy)
{
	return min(max(100U - policy, 5U) + 10, 100U);
}

static void munch_compact_workfn(struct work_struct *work);
/* Let an idle CPU wake for its normal work before sampling fragmentation. */
static DECLARE_DEFERRABLE_WORK(munch_compact_work, munch_compact_workfn);

static void munch_compact_workfn(struct work_struct *work)
{
	unsigned int policy = READ_ONCE(proactiveness);
	unsigned int order = READ_ONCE(requested_order);
	struct zone *zone;

	if (policy && order) {
		int nid;

		for_each_online_node(nid) {
			pg_data_t *pgdat = NODE_DATA(nid);
			int idx;

			for (idx = MAX_NR_ZONES - 1; idx >= 0; idx--) {
				zone = &pgdat->node_zones[idx];
				if (populated_zone(zone) &&
				    zone_fragmentation(zone, order) >
				    fragmentation_threshold(policy)) {
					wakeup_kcompactd(pgdat, order, idx);
					atomic64_inc(&proactive_requests);
					break;
				}
			}
		}
	}
	queue_delayed_work(system_freezable_power_efficient_wq,
			   &munch_compact_work, 30 * HZ);
}

static int __init munch_compact_init(void)
{
	if (proactive_enabled)
		queue_delayed_work(system_freezable_power_efficient_wq,
				   &munch_compact_work, 30 * HZ);
	return 0;
}
late_initcall(munch_compact_init);

int munch_compaction_stats_show(struct seq_file *seq, void *unused)
{
	seq_printf(seq, "enabled %u\nrequests %lld\n",
		   proactive_enabled, atomic64_read(&proactive_requests));
	return 0;
}

static int fragmentation_show(struct seq_file *seq, void *unused)
{
	unsigned int order = READ_ONCE(requested_order);
	unsigned int policy = READ_ONCE(proactiveness);
	unsigned int threshold = fragmentation_threshold(policy);
	u64 weighted = 0, pages = 0;
	struct zone *zone;

	for_each_populated_zone(zone) {
		unsigned long present = READ_ONCE(zone->present_pages);

		weighted += (u64)zone_fragmentation(zone, order) * present;
		pages += present;
	}

	seq_printf(seq, "%u %u %u\n",
		   policy && pages && div64_u64(weighted, pages) > threshold,
		   order, policy);
	return 0;
}

static int fragmentation_open(struct inode *inode, struct file *file)
{
	return single_open(file, fragmentation_show, NULL);
}

static ssize_t fragmentation_write(struct file *file, const char __user *buf,
				    size_t len, loff_t *pos)
{
	char text[64];
	char *value;
	unsigned int parsed;

	if (!len || len >= sizeof(text))
		return -EINVAL;
	if (copy_from_user(text, buf, len))
		return -EFAULT;
	text[len] = '\0';
	value = strim(text);
	if (!strncmp(value, "compaction_hpage_order=", 23)) {
		if (kstrtouint(value + 23, 10, &parsed) || parsed >= MAX_ORDER)
			return -EINVAL;
		WRITE_ONCE(requested_order, parsed);
	} else if (!strncmp(value, "compaction_proactiveness=", 25)) {
		if (kstrtouint(value + 25, 10, &parsed) || parsed > 100)
			return -EINVAL;
		WRITE_ONCE(proactiveness, parsed);
	} else {
		return -EINVAL;
	}
	return len;
}

const struct file_operations munch_fragmentation_fops = {
	.owner = THIS_MODULE,
	.open = fragmentation_open,
	.read = seq_read,
	.write = fragmentation_write,
	.llseek = seq_lseek,
	.release = single_release,
};
