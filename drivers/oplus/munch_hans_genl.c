// SPDX-License-Identifier: GPL-2.0-only
/* HANS v1 generic netlink loopback ABI from the OnePlus SM8550 tree. */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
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

	if (!attr)
		return -EINVAL;
	len = nla_len(attr);
	if (len != sizeof(request) && len != offsetof(struct munch_hans_message, persistent))
		return -EINVAL;
	memcpy(&request, nla_data(attr), len);
	if (request.type != HANS_LOOPBACK)
		return -EOPNOTSUPP;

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
	return genlmsg_reply(response, info);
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
	/* Test transport independently of the donor freezer policy. */
	if (!enable_hans_loopback)
		return 0;
	return genl_register_family(&munch_hans_family);
}
late_initcall(munch_hans_init);
