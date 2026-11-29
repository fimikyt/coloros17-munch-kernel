/* SPDX-License-Identifier: GPL-2.0-only */
#undef TRACE_SYSTEM
#define TRACE_SYSTEM munch_midas
#if !defined(_TRACE_MUNCH_MIDAS_H) || defined(TRACE_HEADER_MULTI_READ)
#define _TRACE_MUNCH_MIDAS_H
#include <linux/tracepoint.h>
struct task_struct;
DECLARE_TRACE(munch_midas_task_time,
	TP_PROTO(u64 cputime, struct task_struct *task, unsigned int state),
	TP_ARGS(cputime, task, state));
#endif
#include <trace/define_trace.h>
