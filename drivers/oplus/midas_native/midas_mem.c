/*
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * Copyright (C) 2020-2021 Oplus. All rights reserved.
 */

#define pr_fmt(fmt) KBUILD_MODNAME " %s: " fmt, __func__

#include <linux/kernel.h>
#include <linux/uaccess.h>
#include <linux/mm.h>
#include <linux/mutex.h>
#include <linux/sched/signal.h>
#include <linux/sched/mm.h>
#include <linux/oom.h>
#include <linux/user_namespace.h>
#include "midas_mem.h"
#include "midas_cpu.h"
#include "midas_dev.h"

/* KGSL returns actual process GPU allocation bytes. */
extern unsigned long munch_midas_gpu_bytes(pid_t pid);

void midas_update_procmem(struct midas_priv_info *info)
{
	struct task_struct *task;
	struct mem_mmap_data *buf = info->mmap_addr;
	unsigned int count = 0, i;

	/* io_lock serializes ioctl updates. No sleeping operation under RCU. */
	rcu_read_lock();
	for_each_process(task) {
		struct task_struct *mm_task;
		struct procmem_entry *entry;
		if (count == ENTRY_MAX) break;
		mm_task = find_lock_task_mm(task);
		if (!mm_task) continue;
		entry = &buf->entrys[count];
		entry->id[MEM_TGID] = task_tgid_nr(task);
		entry->id[MEM_UID] = from_kuid_munged(&init_user_ns, task_uid(task));
		entry->rss = get_mm_rss(mm_task->mm) << (PAGE_SHIFT - 10);
		entry->oom_score_adj = READ_ONCE(task->signal->oom_score_adj);
		task_unlock(mm_task);
		get_task_comm(entry->comm, task);
		count++;
	}
	rcu_read_unlock();
	for (i = 0; i < count; i++)
		buf->entrys[i].gl_dev = munch_midas_gpu_bytes(buf->entrys[i].id[MEM_TGID]) >> 10;
	/* ABI units in this native implementation are KiB; consumer validation pending. */
	buf->cnt = count;
}

static void update_meminfo_locked(int index, unsigned long value, struct mem_mmap_data* buf)
{
	buf->meminfo_entrys[index].value = value;
}

/*
 * meminfo_list:
 * 0, "MemFree",
 * 1, "MemAvailable",
 * 2 - 9, reserved.
 */
enum {
	MI_MEMFREE = 0,
	MI_MEMAVAIL,
	MI_MAX,
};

static void midas_update_meminfo(struct midas_priv_info *info)
{
	struct sysinfo i;
	unsigned long available;
	unsigned long flags;

	si_meminfo(&i);
	available = (unsigned long)si_mem_available();

	spin_lock_irqsave(&info->lock, flags);

	update_meminfo_locked(MI_MEMFREE, (unsigned long)(i.freeram << (PAGE_SHIFT - 10)), info->mmap_addr);
	update_meminfo_locked(MI_MEMAVAIL, available << (PAGE_SHIFT - 10), info->mmap_addr);

	spin_unlock_irqrestore(&info->lock, flags);
}

int midas_ioctl_get_meminfo(void *kdata, void *priv_info)
{
	unsigned long flags;
	struct midas_priv_info *info = priv_info;

	if (IS_ERR_OR_NULL(info) ||
		IS_ERR_OR_NULL(info->mmap_addr))
		return -EINVAL;

	spin_lock_irqsave(&info->lock, flags);
	memset(info->mmap_addr, 0, sizeof(struct mem_mmap_data));
	spin_unlock_irqrestore(&info->lock, flags);

	midas_update_meminfo(info);
	midas_update_procmem(info);

	return 0;
}

int midas_ioctl_get_totalmem(void *kdata, void *priv_info)
{
	unsigned long *tmp = (unsigned long *)kdata;
	struct sysinfo i;

	si_meminfo(&i);
	*tmp = (unsigned long)(i.totalram << (PAGE_SHIFT - 10));
	return 0;
}
