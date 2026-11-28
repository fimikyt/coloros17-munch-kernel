/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_OPLUS_MUNCH_FRAME_H
#define _LINUX_OPLUS_MUNCH_FRAME_H

#include <linux/types.h>

struct task_struct;

#ifdef CONFIG_OPLUS_MUNCH_FRAME_TIMING
void oplus_munch_frame_set_panel_rate(unsigned int fps);
bool munch_frame_prefer_idle(struct task_struct *task);
void munch_frame_note_idle_selection(void);
#else
static inline void oplus_munch_frame_set_panel_rate(unsigned int fps) {}
static inline bool munch_frame_prefer_idle(struct task_struct *task) { return false; }
static inline void munch_frame_note_idle_selection(void) {}
#endif

#endif
