// SPDX-License-Identifier: GPL-2.0-only

#include <linux/capability.h>
#include <linux/cred.h>
#include <linux/init.h>
#include <linux/ktime.h>
#include <linux/mm.h>
#include <linux/oplus_munch_memory.h>
#include <linux/oom.h>
#include <linux/proc_fs.h>
#include <linux/sched/signal.h>
#include <linux/sched/cputime.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/swap.h>
#include <linux/user_namespace.h>

#define ANDROID_SYSTEM_UID 1000
#define FG_UID_UNSET (-555)
#define MAX_TASK_ROWS 512

static int foreground_uid = FG_UID_UNSET;

bool munch_uid_is_foreground(kuid_t uid)
{
	int current_foreground = READ_ONCE(foreground_uid);

	return current_foreground >= 0 &&
		uid_eq(uid, make_kuid(&init_user_ns, current_foreground));
}

static int fg_uids_show(struct seq_file *m, void *unused)
{
	seq_printf(m, "fg_uids: %d\n", READ_ONCE(foreground_uid));
	return 0;
}

static int fg_uids_open(struct inode *inode, struct file *file)
{
	return single_open(file, fg_uids_show, NULL);
}

static ssize_t fg_uids_write(struct file *file, const char __user *buf,
			     size_t count, loff_t *position)
{
	int uid, ret;

	if (!uid_eq(current_euid(), KUIDT_INIT(ANDROID_SYSTEM_UID)) &&
	    !ns_capable(&init_user_ns, CAP_SYS_ADMIN))
		return -EPERM;
	if (!count || count > 16)
		return -EINVAL;
	ret = kstrtoint_from_user(buf, count, 0, &uid);
	if (ret)
		return ret;
	if (uid < 0 && uid != FG_UID_UNSET && uid != -1)
		return -EINVAL;
	WRITE_ONCE(foreground_uid, uid < 0 ? FG_UID_UNSET : uid);
	return count;
}

static const struct file_operations fg_uids_fops = {
	.open = fg_uids_open,
	.read = seq_read,
	.write = fg_uids_write,
	.llseek = seq_lseek,
	.release = single_release,
};

struct kswapd_stats {
	u64 wakes;
	u64 sleeps;
	u64 active_start_ns;
	u64 active_ns;
};

static DEFINE_SPINLOCK(kswapd_lock);
static struct kswapd_stats kswapd_node_stats[MAX_NUMNODES];

void munch_kswapd_wake(int nid)
{
	struct kswapd_stats *stats = &kswapd_node_stats[nid];
	unsigned long flags;

	spin_lock_irqsave(&kswapd_lock, flags);
	stats->wakes++;
	if (!stats->active_start_ns)
		stats->active_start_ns = ktime_get_ns();
	spin_unlock_irqrestore(&kswapd_lock, flags);
}

void munch_kswapd_sleep(int nid)
{
	struct kswapd_stats *stats = &kswapd_node_stats[nid];
	unsigned long flags;

	spin_lock_irqsave(&kswapd_lock, flags);
	stats->sleeps++;
	if (stats->active_start_ns) {
		stats->active_ns += ktime_get_ns() - stats->active_start_ns;
		stats->active_start_ns = 0;
	}
	spin_unlock_irqrestore(&kswapd_lock, flags);
}

static int memory_health_show(struct seq_file *m, void *unused)
{
	struct sysinfo info;
	int nid;

	si_meminfo(&info);
	si_swapinfo(&info);
	seq_printf(m, "ram_total_kib %lu\nram_free_kib %lu\n",
		   info.totalram << (PAGE_SHIFT - 10),
		   info.freeram << (PAGE_SHIFT - 10));
	seq_printf(m, "ram_available_kib %lu\n",
		   si_mem_available() << (PAGE_SHIFT - 10));
	seq_printf(m, "swap_total_kib %lu\nswap_free_kib %lu\n",
		   info.totalswap << (PAGE_SHIFT - 10),
		   info.freeswap << (PAGE_SHIFT - 10));
	seq_printf(m, "foreground_uid %d\n", READ_ONCE(foreground_uid));
	seq_puts(m, "nid wake_events sleep_events wake_to_sleep_ns\n");
	for_each_online_node(nid) {
		struct kswapd_stats snapshot;
		unsigned long flags;

		spin_lock_irqsave(&kswapd_lock, flags);
		snapshot = kswapd_node_stats[nid];
		if (snapshot.active_start_ns)
			snapshot.active_ns += ktime_get_ns() - snapshot.active_start_ns;
		spin_unlock_irqrestore(&kswapd_lock, flags);
		seq_printf(m, "%d %llu %llu %llu\n", nid, snapshot.wakes,
			   snapshot.sleeps, snapshot.active_ns);
	}
	return 0;
}

static int tasks_memory_show(struct seq_file *m, void *unused)
{
	struct task_struct *task;
	unsigned int rows = 0;
	bool truncated = false;

	seq_puts(m, "pid uid oom_score_adj rss_kib anon_kib file_kib shmem_kib swap_kib comm\n");
	rcu_read_lock();
	for_each_process(task) {
		unsigned long anon, file, shmem, swap;
		char comm[TASK_COMM_LEN];
		struct task_struct *mm_task;
		struct mm_struct *mm;

		mm_task = find_lock_task_mm(task);
		if (!mm_task)
			continue;
		mm = mm_task->mm;
		if (rows == MAX_TASK_ROWS) {
			task_unlock(mm_task);
			truncated = true;
			break;
		}
		anon = get_mm_counter(mm, MM_ANONPAGES) << (PAGE_SHIFT - 10);
		file = get_mm_counter(mm, MM_FILEPAGES) << (PAGE_SHIFT - 10);
		shmem = get_mm_counter(mm, MM_SHMEMPAGES) << (PAGE_SHIFT - 10);
		swap = get_mm_counter(mm, MM_SWAPENTS) << (PAGE_SHIFT - 10);
		task_unlock(mm_task);
		get_task_comm(comm, task);

		seq_printf(m, "%d %u %d %lu %lu %lu %lu %lu ",
			   task_tgid_nr(task), __kuid_val(task_uid(task)),
			   READ_ONCE(task->signal->oom_score_adj),
			   anon + file + shmem, anon, file, shmem, swap);
		seq_escape(m, comm, "\\\n\t\r");
		seq_putc(m, '\n');
		rows++;
		if (seq_has_overflowed(m))
			break;
	}
	rcu_read_unlock();
	if (truncated)
		seq_puts(m, "# output limited to 512 processes\n");
	return 0;
}

static int task_cpu_show(struct seq_file *m, void *unused)
{
	struct task_struct *task;
	unsigned int rows = 0;

	seq_puts(m, "pid uid user_ns system_ns\n");
	rcu_read_lock();
	for_each_process(task) {
		u64 user, system;

		if (rows++ == MAX_TASK_ROWS) {
			seq_puts(m, "# output limited to 512 processes\n");
			break;
		}
		thread_group_cputime_adjusted(task, &user, &system);
		seq_printf(m, "%d %u %llu %llu\n", task_tgid_nr(task),
			   __kuid_val(task_uid(task)), user, system);
		if (seq_has_overflowed(m))
			break;
	}
	rcu_read_unlock();
	return 0;
}

static int __init munch_memory_info_init(void)
{
	struct proc_dir_entry *fg_dir, *health_dir, *fg, *tasks, *health;
	int ret;

	fg_dir = proc_mkdir("fg_info", NULL);
	if (!fg_dir)
		return -ENOMEM;
	health_dir = proc_mkdir("oplus_healthinfo", NULL);
	if (!health_dir) {
		ret = -ENOMEM;
		goto remove_fg_dir;
	}
	fg = proc_create("fg_uids", 0660, fg_dir, &fg_uids_fops);
	tasks = proc_create_single("oplus_mem/munch_tasks_memory", 0400, NULL,
				   tasks_memory_show);
	health = proc_create_single("munch_memory", 0400, health_dir,
				    memory_health_show);
	if (!fg || !tasks || !health) {
		ret = -ENOMEM;
		goto remove_entries;
	}
	if (!proc_create_single("munch_task_cpustats", 0400, health_dir,
				task_cpu_show)) {
		ret = -ENOMEM;
		goto remove_entries;
	}
	proc_set_user(fg, GLOBAL_ROOT_UID, KGIDT_INIT(ANDROID_SYSTEM_UID));

	return 0;

remove_entries:
	proc_remove(tasks);
	proc_remove(health_dir);
remove_fg_dir:
	proc_remove(fg_dir);
	return ret;
}
late_initcall(munch_memory_info_init);
