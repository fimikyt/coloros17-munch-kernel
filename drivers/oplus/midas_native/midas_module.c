// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include "midas_dev.h"
static int __init munch_midas_init(void) { return midas_dev_init(); }
static void __exit munch_midas_exit(void) { midas_dev_exit(); }
module_init(munch_midas_init);
module_exit(munch_midas_exit);
MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Experimental native Midas v2 adapter for E404 munch");
