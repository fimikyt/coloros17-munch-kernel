/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_OPLUS_MUNCH_HANS_H
#define _LINUX_OPLUS_MUNCH_HANS_H
#include <linux/types.h>
struct task_struct;
#ifdef CONFIG_OPLUS_MUNCH_HANS_GENL
int hans_report(int type, int caller_pid, int caller_uid, int target_pid, int target_uid, const char *rpc_name, int code);
int munch_hans_query_uid(unsigned int uid, int type, bool detail);
bool munch_hans_has_peer(void);
void munch_hans_cpuctl_binder(struct task_struct *target, bool oneway);
void munch_hans_frozen_binder(struct task_struct *target, bool oneway, unsigned int code, const char *rpc);
#else
static inline bool munch_hans_has_peer(void) { return false; }
static inline void munch_hans_frozen_binder(struct task_struct *target, bool oneway, unsigned int code, const char *rpc) {}
#endif
#endif
