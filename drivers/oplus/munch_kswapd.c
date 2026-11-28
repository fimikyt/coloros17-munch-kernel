// SPDX-License-Identifier: GPL-2.0-only
/*
 * kswapd priority control adapted from OnePlusOSS kswapd_opt.c.
 * Copyright (C) 2023-2025 Oplus. All rights reserved.
 */
#include <linux/cred.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/rcupdate.h>
#include <linux/sched/signal.h>
#include <linux/sched/task.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

static struct task_struct *munch_get_kswapd(void)
{
	struct task_struct *task;
	struct task_struct *found = NULL;

	rcu_read_lock();
	for_each_process(task) {
		if (!(READ_ONCE(task->flags) & PF_KSWAPD) ||
		    strcmp(task->comm, "kswapd0"))
			continue;
		get_task_struct(task);
		found = task;
		break;
	}
	rcu_read_unlock();
	return found;
}

static int munch_kswapd_show(struct seq_file *seq, void *unused)
{
	struct task_struct *task = munch_get_kswapd();

	if (!task)
		return -ENODEV;
	seq_printf(seq, "pid=%d nice=%d\n", task_pid_vnr(task), task_nice(task));
	put_task_struct(task);
	return 0;
}

static int munch_kswapd_open(struct inode *inode, struct file *file)
{
	return single_open(file, munch_kswapd_show, NULL);
}

static ssize_t munch_kswapd_write(struct file *file, const char __user *buf,
				  size_t len, loff_t *pos)
{
	struct task_struct *task;
	int nice, ret;

	if (!uid_eq(current_euid(), GLOBAL_ROOT_UID))
		return -EPERM;
	if (!len || len > 8)
		return -EINVAL;
	ret = kstrtoint_from_user(buf, len, 10, &nice);
	if (ret)
		return ret;
	if (nice < -5 || nice > 5)
		return -ERANGE;

	task = munch_get_kswapd();
	if (!task)
		return -ENODEV;
	set_user_nice(task, nice);
	put_task_struct(task);
	return len;
}

const struct file_operations munch_kswapd_nice_fops = {
	.owner = THIS_MODULE,
	.open = munch_kswapd_open,
	.read = seq_read,
	.write = munch_kswapd_write,
	.llseek = seq_lseek,
	.release = single_release,
};
