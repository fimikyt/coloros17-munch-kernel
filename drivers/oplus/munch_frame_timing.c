// SPDX-License-Identifier: GPL-2.0-only
/*
 * Oplus Frame Boost V1 timing ABI for munch.
 * Interface layout follows OnePlusOSS frame_ioctl.h (Oplus, 2022).
 */
#include <linux/compat.h>
#include <linux/atomic.h>
#include <linux/cred.h>
#include <linux/fs.h>
#include <linux/ioctl.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/oplus_munch_frame.h>
#include <linux/pid.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/seq_file.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/user_namespace.h>

#include "munch_compat.h"

#define ANDROID_SYSTEM_UID 1000
#define OFB_MAGIC 0xde
#define OFB_TRANS_START 214
#define OFB_SF_EXECUTE 216
#define IM_FLAG_RENDERENGINE 3
#define IM_FLAG_CLEAR 64

struct ofb_v1_control {
	s32 pid;
	s32 tid;
	s32 hwtid1;
	s32 hwtid2;
	s32 stage;
	u32 padding;
	s64 vsync_ns;
	s32 capacity_need;
	s32 related_width;
	s32 related_depth;
	u32 tail_padding;
};

#define OFB_SET_FPS _IOWR(OFB_MAGIC, 1, struct ofb_v1_control)
#define OFB_SET_SF_MSG_TRANS _IOWR(OFB_MAGIC, 8, struct ofb_v1_control)

static DEFINE_SPINLOCK(frame_lock);
static unsigned int panel_rate;
static unsigned int sf_vote;
static pid_t sf_pid;
static pid_t render_tid;
static pid_t sched_render_tid;
static u64 starts;
static u64 last_start_ns;
static u64 last_gap_ns;
static u64 slow_gaps;
static u64 execute_events;
static u64 sf_start_time;
static bool prefer_idle = true;
static atomic64_t idle_selections = ATOMIC64_INIT(0);
module_param_named(prefer_idle, prefer_idle, bool, 0600);

void munch_frame_note_idle_selection(void)
{
	atomic64_inc(&idle_selections);
}

bool munch_frame_prefer_idle(struct task_struct *task)
{
	unsigned long flags;
	bool active;

	if (!READ_ONCE(prefer_idle) || READ_ONCE(panel_rate) != 120 ||
	    task_tgid_vnr(task) != READ_ONCE(sf_pid))
		return false;
	spin_lock_irqsave(&frame_lock, flags);
	active = task_tgid_vnr(task) == sf_pid &&
		 task->group_leader->start_time == sf_start_time &&
		 (task_pid_vnr(task) == sf_pid ||
		  task_pid_vnr(task) == render_tid ||
		  task_pid_vnr(task) == sched_render_tid) &&
		 last_start_ns && ktime_get_ns() - last_start_ns < 8 * NSEC_PER_MSEC;
	spin_unlock_irqrestore(&frame_lock, flags);
	return active;
}

static bool panel_supports_rate(unsigned int fps)
{
	return fps == 60 || fps == 90 || fps == 120;
}

void oplus_munch_frame_set_panel_rate(unsigned int fps)
{
	unsigned long flags;

	if (!panel_supports_rate(fps) || READ_ONCE(panel_rate) == fps)
		return;

	spin_lock_irqsave(&frame_lock, flags);
	if (panel_rate != fps) {
		last_start_ns = 0;
		last_gap_ns = 0;
		WRITE_ONCE(panel_rate, fps);
	}
	spin_unlock_irqrestore(&frame_lock, flags);
}

unsigned int munch_frame_rate(unsigned int fallback)
{
	unsigned int fps = READ_ONCE(panel_rate);

	if (!fps)
		fps = READ_ONCE(sf_vote);
	return fps ? fps : fallback;
}

static unsigned int decode_vote(s64 period)
{
	static const unsigned int supported_rates[] = { 60, 90, 120 };
	unsigned int i;

	/* Use nominal modes and tolerate panel-clock variation. */
	for (i = 0; i < ARRAY_SIZE(supported_rates); i++) {
		unsigned int nominal = NSEC_PER_SEC / supported_rates[i];
		unsigned int margin = nominal / 33;

		if (period >= nominal - margin && period <= nominal + margin)
			return supported_rates[i];
	}

	return 0;
}

static bool from_surfaceflinger(void)
{
	char comm[TASK_COMM_LEN];

	if (!uid_eq(current_euid(), make_kuid(&init_user_ns, ANDROID_SYSTEM_UID)))
		return false;
	get_task_comm(comm, current->group_leader);
	return !strcmp(comm, "surfaceflinger");
}

static bool thread_in_caller(pid_t tid)
{
	struct task_struct *task;
	bool matches;

	rcu_read_lock();
	task = find_task_by_vpid(tid);
	matches = task && same_thread_group(task, current);
	rcu_read_unlock();
	return matches;
}

void munch_frame_sched_hint(pid_t tid, int flag)
{
	unsigned long flags;

	if ((flag != IM_FLAG_RENDERENGINE &&
	     flag != IM_FLAG_CLEAR + IM_FLAG_RENDERENGINE) ||
	    !from_surfaceflinger() || tid == task_tgid_vnr(current) ||
	    !thread_in_caller(tid))
		return;

	spin_lock_irqsave(&frame_lock, flags);
	if (sf_pid == task_tgid_vnr(current) &&
	    sf_start_time == current->group_leader->start_time) {
		if (flag == IM_FLAG_RENDERENGINE)
			sched_render_tid = tid;
		else if (sched_render_tid == tid)
			sched_render_tid = 0;
	}
	spin_unlock_irqrestore(&frame_lock, flags);
}

static long frame_ioctl(unsigned int cmd, void __user *argument)
{
	struct ofb_v1_control data;
	pid_t tgid = task_tgid_vnr(current);
	unsigned int vote = 0;
	unsigned long flags;
	u64 now = 0;
	u64 gap;

	BUILD_BUG_ON(sizeof(data) != 48);
	BUILD_BUG_ON(offsetof(struct ofb_v1_control, vsync_ns) != 24);

	/* Keep the successful no-op response for unsupported donor features. */
	if ((cmd != OFB_SET_FPS && cmd != OFB_SET_SF_MSG_TRANS) ||
	    !from_surfaceflinger())
		return 0;
	if (copy_from_user(&data, argument, sizeof(data)))
		return -EFAULT;
	if (data.pid && data.pid != tgid)
		return 0;

	if (cmd == OFB_SET_FPS) {
		vote = decode_vote(data.vsync_ns);
		if (!vote)
			return 0;
	} else if (data.stage != OFB_TRANS_START &&
		   (data.stage != OFB_SF_EXECUTE || data.tid <= 0 ||
		    !thread_in_caller(data.tid))) {
		return 0;
	}

	spin_lock_irqsave(&frame_lock, flags);
	if (sf_pid != tgid || sf_start_time != current->group_leader->start_time) {
		sf_pid = tgid;
		sf_start_time = current->group_leader->start_time;
		render_tid = 0;
		sched_render_tid = 0;
		starts = 0;
		last_start_ns = 0;
		last_gap_ns = 0;
		slow_gaps = 0;
		execute_events = 0;
		WRITE_ONCE(sf_vote, 0);
	}
	if (vote) {
		WRITE_ONCE(sf_vote, vote);
	} else if (data.stage == OFB_TRANS_START) {
		unsigned int rate = munch_frame_rate(0);

		now = ktime_get_ns();
		gap = now - last_start_ns;
		last_gap_ns = last_start_ns && gap < NSEC_PER_SEC ? gap : 0;
		if (rate && last_gap_ns > (NSEC_PER_SEC / rate) * 3 / 2)
			slow_gaps++;
		last_start_ns = now;
		starts++;
	} else {
		execute_events++;
		if (data.tid != tgid)
			render_tid = data.tid;
	}
	spin_unlock_irqrestore(&frame_lock, flags);
	return 0;
}

long munch_frame_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	return frame_ioctl(cmd, (void __user *)arg);
}

#ifdef CONFIG_COMPAT
long munch_frame_compat_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	return frame_ioctl(cmd, compat_ptr(arg));
}
#endif

static int frame_status_show(struct seq_file *seq, void *unused)
{
	unsigned long flags;
	pid_t pid, tid, hint_tid;
	unsigned int vote;
	u64 count, gap, slow, executes;

	spin_lock_irqsave(&frame_lock, flags);
	pid = sf_pid;
	tid = render_tid;
	hint_tid = sched_render_tid;
	vote = sf_vote;
	count = starts;
	gap = last_gap_ns;
	slow = slow_gaps;
	executes = execute_events;
	spin_unlock_irqrestore(&frame_lock, flags);

	seq_printf(seq, "panel_fps %u\nsurfaceflinger_fps %u\npid %d\n"
		   "render_tid %d\ntransition_starts %llu\nlast_gap_ns %llu\n"
		   "slow_transition_gaps %llu\nsf_execute_events %llu\n",
		   READ_ONCE(panel_rate), vote, pid, tid, count, gap, slow, executes);
	seq_printf(seq, "sched_render_tid %d\n", hint_tid);
	seq_printf(seq, "idle_selections %lld\n",
		   atomic64_read(&idle_selections));
	return 0;
}

static int frame_status_open(struct inode *inode, struct file *file)
{
	return single_open(file, frame_status_show, NULL);
}

const struct file_operations munch_frame_status_fops = {
	.owner = THIS_MODULE,
	.open = frame_status_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};
