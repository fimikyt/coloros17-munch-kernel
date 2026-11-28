/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_OPLUS_MUNCH_MEMORY_H
#define _LINUX_OPLUS_MUNCH_MEMORY_H

#include <linux/uidgid.h>

#ifdef CONFIG_OPLUS_MUNCH_SIGKILL_DIAGNOSIS
struct task_struct;
void munch_record_sigkill(struct task_struct *task);
#endif

#ifdef CONFIG_OPLUS_MUNCH_MEMORY_INFO
void munch_kswapd_wake(int nid);
void munch_kswapd_sleep(int nid);
bool munch_uid_is_foreground(kuid_t uid);
#else
static inline bool munch_uid_is_foreground(kuid_t uid)
{
	return false;
}
#endif

#endif
