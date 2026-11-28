// SPDX-License-Identifier: GPL-2.0-only
/*
 * Same-app SIGKILL history, adapted from Oplus sigkill_diagnosis
 * (Copyright (C) 2022 Oplus).
 */
#include <linux/cred.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/pid.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/oplus_munch_memory.h>

#define SIGKILL_HISTORY_SIZE 20
#define ANDROID_SYSTEM_UID 1000
#define ANDROID_FIRST_APP_UID 10000

struct munch_sigkill_entry {
	pid_t target;
	uid_t target_uid;
	pid_t sender;
	uid_t sender_uid;
};

static DEFINE_SPINLOCK(history_lock);
static struct munch_sigkill_entry history[SIGKILL_HISTORY_SIZE];
static unsigned int history_next;
static unsigned int history_count;

void munch_record_sigkill(struct task_struct *task)
{
	struct munch_sigkill_entry entry;
	unsigned long flags;

	entry.target = task_tgid_nr(task);
	entry.sender = task_tgid_nr(current);
	entry.target_uid = __kuid_val(task_uid(task));
	entry.sender_uid = __kuid_val(current_uid());

	if (entry.target_uid < ANDROID_SYSTEM_UID ||
	    (entry.target != entry.sender &&
	     (entry.target_uid < ANDROID_FIRST_APP_UID ||
	      entry.target_uid != entry.sender_uid)))
		return;

	spin_lock_irqsave(&history_lock, flags);
	history[history_next] = entry;
	history_next = (history_next + 1) % SIGKILL_HISTORY_SIZE;
	if (history_count < SIGKILL_HISTORY_SIZE)
		history_count++;
	spin_unlock_irqrestore(&history_lock, flags);
}

static int history_show(struct seq_file *seq, void *unused)
{
	struct munch_sigkill_entry snapshot[SIGKILL_HISTORY_SIZE];
	unsigned long flags;
	unsigned int count, next, i;

	spin_lock_irqsave(&history_lock, flags);
	memcpy(snapshot, history, sizeof(snapshot));
	count = history_count;
	next = history_next;
	spin_unlock_irqrestore(&history_lock, flags);

	for (i = 0; i < count; i++) {
		const struct munch_sigkill_entry *entry;

		next = (next + SIGKILL_HISTORY_SIZE - 1) % SIGKILL_HISTORY_SIZE;
		entry = &snapshot[next];
		seq_printf(seq, "%d,%u,%d,%u\n", entry->target,
			   entry->target_uid, entry->sender, entry->sender_uid);
	}
	return 0;
}

static int history_open(struct inode *inode, struct file *file)
{
	return single_open(file, history_show, NULL);
}

static const struct file_operations history_fops = {
	.owner = THIS_MODULE,
	.open = history_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int __init munch_sigkill_init(void)
{
	struct proc_dir_entry *entry;

	entry = proc_create("oplus_mem/sigkill_reason", 0400, NULL, &history_fops);
	if (!entry)
		return -ENOMEM;

	return 0;
}
late_initcall(munch_sigkill_init);
