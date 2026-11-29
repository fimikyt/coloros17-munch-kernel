/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _MUNCH_HANS_NETWORK_ABI_H
#define _MUNCH_HANS_NETWORK_ABI_H
#include <linux/types.h>
#define HANS_NOERROR 0
#define HANS_ERROR (-1)
#define MIN_USERAPP_UID 10000
/* Donor wire value, not a local invented enum. */
#define PKG 4
enum pkg_cmd { ADD_ONE_UID, DEL_ONE_UID, DEL_ALL_UID, PKG_CMD_MAX };
int hans_report(int type, int caller_pid, int caller_uid, int target_pid, int target_uid, const char *rpc_name, int code);
int hans_network_cmd_parse(uid_t uid, int persistent, enum pkg_cmd cmd);
int hans_netfilter_init(void);
void hans_netfilter_deinit(void);
#endif
