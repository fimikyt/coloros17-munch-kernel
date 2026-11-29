// SPDX-License-Identifier: GPL-2.0-only
/* HANS v1 generic netlink loopback ABI from the OnePlus SM8550 tree. */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/atomic.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/sched/signal.h>
#include <linux/cred.h>
#include <linux/oplus_munch_hans.h>
#include "hans_network_abi.h"
#include <linux/freezer.h>
#include <linux/cgroup.h>
#include <trace/events/signal.h>
#include "../../kernel/sched/sched.h"
#include <net/net_namespace.h>
#include <net/genetlink.h>

#define HANS_MSG 1
#define HANS_LOOPBACK 8

struct munch_hans_message {
	s32 type, port, caller_uid, caller_pid, target_pid, target_uid;
	s32 pkg_cmd, code;
	char rpc_name[140];
	s32 persistent;
};

static bool enable_hans_loopback;
module_param_named(enable_loopback, enable_hans_loopback, bool, 0400);

static struct genl_family munch_hans_family;
static atomic64_t hans_received = ATOMIC64_INIT(0);
static atomic64_t hans_bad_length = ATOMIC64_INIT(0);
static atomic64_t hans_unsupported = ATOMIC64_INIT(0);
static atomic64_t hans_replied = ATOMIC64_INIT(0);
static DEFINE_SPINLOCK(hans_peer_lock);
static u32 hans_peer_port;
static atomic64_t hans_peer_generation = ATOMIC64_INIT(0);
static atomic64_t hans_peer_disconnects = ATOMIC64_INIT(0);

static int munch_hans_netlink_notify(struct notifier_block *nb,
		unsigned long event, void *data)
{
	struct netlink_notify *notify = data;
	unsigned long flags;

	if (event != NETLINK_URELEASE || notify->protocol != NETLINK_GENERIC ||
	    !net_eq(notify->net, &init_net))
		return NOTIFY_DONE;
	spin_lock_irqsave(&hans_peer_lock, flags);
	if (hans_peer_port && hans_peer_port == notify->portid) {
		hans_peer_port = 0;
		atomic64_inc(&hans_peer_generation);
		atomic64_inc(&hans_peer_disconnects);
	}
	spin_unlock_irqrestore(&hans_peer_lock, flags);
	return NOTIFY_OK;
}
/* Deferred bounded queue: Binder calls this while holding internal locks. */
#define HANS_EVENT_LIMIT 64
struct hans_event {
	struct list_head node;
	struct munch_hans_message message;
	u32 peer;
	u64 generation;
};
static LIST_HEAD(hans_events);
static DEFINE_SPINLOCK(hans_event_lock);
static unsigned int hans_event_count;
static atomic64_t hans_dropped = ATOMIC64_INIT(0);
static atomic64_t hans_delivered = ATOMIC64_INIT(0);

static void munch_hans_event_worker(struct work_struct *work)
{
	for (;;) {
		struct hans_event *event;
		struct sk_buff *skb;
		void *header;
		unsigned long flags;
		int ret = -ENOTCONN;
		spin_lock_irqsave(&hans_event_lock, flags);
		if (list_empty(&hans_events)) {
			spin_unlock_irqrestore(&hans_event_lock, flags);
			break;
		}
		event = list_first_entry(&hans_events, struct hans_event, node);
		list_del(&event->node); hans_event_count--;
		spin_unlock_irqrestore(&hans_event_lock, flags);
		if (READ_ONCE(hans_peer_port) != event->peer ||
		    atomic64_read(&hans_peer_generation) != event->generation) goto done;
		skb = genlmsg_new(nla_total_size(sizeof(event->message)), GFP_KERNEL);
		if (!skb) goto done;
		header = genlmsg_put(skb, 0, 0, &munch_hans_family, 0, HANS_MSG);
		if (!header || nla_put(skb, HANS_MSG, sizeof(event->message), &event->message)) {
			nlmsg_free(skb); goto done;
		}
		genlmsg_end(skb, header);
		ret = genlmsg_unicast(&init_net, skb, event->peer);
 done:
		if (ret) atomic64_inc(&hans_dropped);
		else atomic64_inc(&hans_delivered);
		kfree(event);
	}
}
static DECLARE_WORK(hans_event_work, munch_hans_event_worker);

int hans_report(int type, int caller_pid, int caller_uid, int target_pid,
		int target_uid, const char *rpc_name, int code)
{
	struct hans_event *event;
	unsigned long flags;
	if (!READ_ONCE(hans_peer_port)) return -ENOTCONN;
	event = kzalloc(sizeof(*event), GFP_ATOMIC);
	if (!event) { atomic64_inc(&hans_dropped); return -ENOMEM; }
	spin_lock_irqsave(&hans_peer_lock, flags);
	event->peer = hans_peer_port;
	event->generation = atomic64_read(&hans_peer_generation);
	spin_unlock_irqrestore(&hans_peer_lock, flags);
	if (!event->peer) { kfree(event); return -ENOTCONN; }
	event->message.type=type; event->message.port=0x15356;
	event->message.caller_pid=caller_pid; event->message.caller_uid=caller_uid;
	event->message.target_pid=target_pid; event->message.target_uid=target_uid;
	event->message.code=code;
	strlcpy(event->message.rpc_name, rpc_name, sizeof(event->message.rpc_name));
	spin_lock_irqsave(&hans_event_lock, flags);
	if (hans_event_count >= HANS_EVENT_LIMIT) {
		spin_unlock_irqrestore(&hans_event_lock, flags);
		atomic64_inc(&hans_dropped); kfree(event); return -ENOSPC;
	}
	list_add_tail(&event->node, &hans_events); hans_event_count++;
	spin_unlock_irqrestore(&hans_event_lock, flags);
	schedule_work(&hans_event_work);
	return 0;
}
bool munch_hans_has_peer(void) { return READ_ONCE(hans_peer_port) != 0; }
void munch_hans_frozen_binder(struct task_struct *target, bool oneway, unsigned int code, const char *rpc)
{
	int caller_uid, target_uid;
	if (!READ_ONCE(hans_peer_port) || !target) return;
	rcu_read_lock();
	caller_uid=__kuid_val(task_uid(current)); target_uid=__kuid_val(task_uid(target));
	rcu_read_unlock();
	if (target_uid <= 10000 || task_tgid_nr(current) == task_tgid_nr(target)) return;
	hans_report(oneway ? 0 : 1, task_tgid_nr(current), caller_uid,
		task_tgid_nr(target), target_uid,
		oneway ? rpc : "SYNC_BINDER", code);
}

static bool munch_hans_cpuctl_limited(struct task_struct *task)
{
	bool limited = false;
#ifdef CONFIG_CFS_BANDWIDTH
	struct task_group *group;
	rcu_read_lock();
	group = READ_ONCE(task->sched_task_group);
	if (group)
		limited = READ_ONCE(group->cfs_bandwidth.quota) != RUNTIME_INF;
	rcu_read_unlock();
#endif
	return limited;
}
void munch_hans_cpuctl_binder(struct task_struct *target, bool oneway)
{
	int from_uid, to_uid;
	if (oneway || !target || !munch_hans_has_peer() || !munch_hans_cpuctl_limited(target)) return;
	rcu_read_lock();
	from_uid=__kuid_val(task_uid(current)); to_uid=__kuid_val(task_uid(target));
	rcu_read_unlock();
	if (to_uid > 10000 || to_uid == 1000)
		hans_report(5, task_tgid_nr(current), from_uid, task_tgid_nr(target), to_uid, "SYNC_BINDER_CPUCTL", -1);
}
static void munch_hans_signal(void *unused, int sig, struct siginfo *info,
		struct task_struct *target, int group, int result)
{
	int from_uid, to_uid;
	bool fatal, frozen_target, limited;
	if (!munch_hans_has_peer() || !target) return;
	fatal = sig == SIGKILL || sig == SIGTERM || sig == SIGABRT || sig == SIGQUIT;
	if (!fatal && sig != SIGIO) return;
	frozen_target = cgroup_task_frozen(target) || frozen(target) || freezing(target->group_leader);
	limited = munch_hans_cpuctl_limited(target);
	if (!(fatal && frozen_target) && !limited) return;
	rcu_read_lock();
	from_uid=__kuid_val(task_uid(current)); to_uid=__kuid_val(task_uid(target));
	rcu_read_unlock();
	/* Donor reports SIGNAL for both freezer and cpuctl cases. */
	hans_report(3, task_tgid_nr(current), from_uid, task_tgid_nr(target), to_uid, "signal", sig);
}

static struct notifier_block hans_netlink_notifier = {
	.notifier_call = munch_hans_netlink_notify,
};


static int munch_hans_stats_show(struct seq_file *m, void *unused)
{
	seq_printf(m, "loopback_enabled %u\nreceived %lld\nbad_length %lld\nunsupported %lld\nreplied %lld\n",
		enable_hans_loopback,
		(long long)atomic64_read(&hans_received),
		(long long)atomic64_read(&hans_bad_length),
		(long long)atomic64_read(&hans_unsupported),
		(long long)atomic64_read(&hans_replied));
	seq_printf(m, "peer_port %u\npeer_disconnects %lld\n",
		READ_ONCE(hans_peer_port),
		(long long)atomic64_read(&hans_peer_disconnects));
	return 0;
}


static int munch_hans_receive(struct sk_buff *skb, struct genl_info *info)
{
	struct munch_hans_message request = {};
	struct munch_hans_message reply = {
		.type = HANS_LOOPBACK,
		.port = 0x15356,
		.caller_uid = -1,
		.caller_pid = -1,
		.target_pid = -1,
		.target_uid = -1,
		.pkg_cmd = -1,
		.code = 2,
		.rpc_name = "loop back",
	};
	struct nlattr *attr = info->attrs[HANS_MSG];
	struct sk_buff *response;
	void *header;
	int len;

	atomic64_inc(&hans_received);
	if (!attr) {
		atomic64_inc(&hans_bad_length);
		return -EINVAL;
	}
	len = nla_len(attr);
	if (len != sizeof(request) && len != offsetof(struct munch_hans_message, persistent)) {
		atomic64_inc(&hans_bad_length);
		return -EINVAL;
	}
	memcpy(&request, nla_data(attr), len);
	/* Bind identity to the authenticated initial-netns socket, never payload. */
	if (!net_eq(genl_info_net(info), &init_net))
		return -EOPNOTSUPP;
	if (!info->snd_portid || request.port < 0 ||
	    (u32)request.port != info->snd_portid)
		return -EINVAL;

	if (request.type == 2 || request.type == 7) {
		if (READ_ONCE(hans_peer_port) != info->snd_portid)
			return -ENOTCONN;
		/* Donor modes: 0=ordinary, 2=detailed. */
		if (request.persistent != 0 && request.persistent != 2)
			return -EOPNOTSUPP;
		return munch_hans_query_uid(request.target_uid, request.type, request.persistent == 2);
	}
	if (request.type == PKG) {
		if (READ_ONCE(hans_peer_port) != info->snd_portid)
			return -ENOTCONN;
		if (request.pkg_cmd < ADD_ONE_UID || request.pkg_cmd >= PKG_CMD_MAX ||
		    request.persistent < 0 || request.persistent > 2 ||
		    (request.pkg_cmd != DEL_ALL_UID && request.target_uid < MIN_USERAPP_UID))
			return -EINVAL;
		return hans_network_cmd_parse(request.target_uid, request.persistent, request.pkg_cmd);
	}
	if (request.type != HANS_LOOPBACK) {
		atomic64_inc(&hans_unsupported);
		return -EOPNOTSUPP;
	}

	response = genlmsg_new(nla_total_size(sizeof(reply)), GFP_KERNEL);
	if (!response)
		return -ENOMEM;
	header = genlmsg_put(response, 0, info->snd_seq, &munch_hans_family,
			     0, HANS_MSG);
	if (!header || nla_put(response, HANS_MSG, sizeof(reply), &reply)) {
		nlmsg_free(response);
		return -EMSGSIZE;
	}
	genlmsg_end(response, header);
	{
		unsigned long flags;
		/* Publish before reply: socket-close notification must not be lost. */
		spin_lock_irqsave(&hans_peer_lock, flags);
		atomic64_inc(&hans_peer_generation);
		hans_peer_port = info->snd_portid;
		spin_unlock_irqrestore(&hans_peer_lock, flags);
		len = genlmsg_reply(response, info);
		if (len) {
			spin_lock_irqsave(&hans_peer_lock, flags);
			if (hans_peer_port == info->snd_portid)
				hans_peer_port = 0;
			spin_unlock_irqrestore(&hans_peer_lock, flags);
		} else {
			atomic64_inc(&hans_replied);
		}
	}
	return len;
}

static const struct nla_policy munch_hans_policy[HANS_MSG + 1] = {
	[HANS_MSG] = { .type = NLA_BINARY, .len = sizeof(struct munch_hans_message) },
};

static const struct genl_ops munch_hans_ops[] = {
	{
		.cmd = HANS_MSG,
		.flags = GENL_ADMIN_PERM,
		.policy = munch_hans_policy,
		.doit = munch_hans_receive,
	},
};

static struct genl_family munch_hans_family = {
	.name = "oplus_hans",
	.version = 1,
	.maxattr = HANS_MSG,
	.module = THIS_MODULE,
	.ops = munch_hans_ops,
	.n_ops = ARRAY_SIZE(munch_hans_ops),
};

static int __init munch_hans_init(void)
{
	int ret;
	if (!proc_create_single("munch_hans_transport", 0400, NULL,
				munch_hans_stats_show))
		return -ENOMEM;
	/* Test transport independently of the donor freezer policy. */
	if (!enable_hans_loopback)
		return 0;
	ret = hans_netfilter_init();
	if (ret)
		return ret;
	ret = netlink_register_notifier(&hans_netlink_notifier);
	if (ret) {
		hans_netfilter_deinit();
		return ret;
	}
	ret = register_trace_signal_generate(munch_hans_signal, NULL);
	if (ret) {
		netlink_unregister_notifier(&hans_netlink_notifier);
		hans_netfilter_deinit();
		return ret;
	}
	ret = genl_register_family(&munch_hans_family);
	if (ret) {
		unregister_trace_signal_generate(munch_hans_signal, NULL);
		tracepoint_synchronize_unregister();
		netlink_unregister_notifier(&hans_netlink_notifier);
		hans_netfilter_deinit();
	}
	return ret;
}
late_initcall(munch_hans_init);
