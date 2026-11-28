/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _OPLUS_MUNCH_COMPAT_H
#define _OPLUS_MUNCH_COMPAT_H

#include <linux/fs.h>

#ifdef CONFIG_OPLUS_MUNCH_FRAME_TIMING
unsigned int munch_frame_rate(unsigned int fallback);
void munch_frame_sched_hint(pid_t tid, int flag);
long munch_frame_ioctl(struct file *file, unsigned int cmd, unsigned long arg);
#ifdef CONFIG_COMPAT
long munch_frame_compat_ioctl(struct file *file, unsigned int cmd, unsigned long arg);
#endif
extern const struct file_operations munch_frame_status_fops;
#endif

#ifdef CONFIG_OPLUS_MUNCH_HORAE_SHELL
extern const struct file_operations munch_horae_shell_fops;
#endif

#ifdef CONFIG_OPLUS_MUNCH_FRAGMENTATION
extern const struct file_operations munch_fragmentation_fops;
struct seq_file;
int munch_compaction_stats_show(struct seq_file *seq, void *unused);
#endif

#ifdef CONFIG_OPLUS_MUNCH_KSWAPD_NICE
extern const struct file_operations munch_kswapd_nice_fops;
#endif

#endif
