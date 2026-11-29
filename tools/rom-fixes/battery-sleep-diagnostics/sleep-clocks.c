/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdio.h>
#include <stdint.h>
#include <time.h>

static int64_t milliseconds(struct timespec ts)
{
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int main(void)
{
	struct timespec before, boot, after;
	int64_t mono, boot_ms;

	if (clock_gettime(CLOCK_MONOTONIC, &before) ||
	    clock_gettime(CLOCK_BOOTTIME, &boot) ||
	    clock_gettime(CLOCK_MONOTONIC, &after))
		return 1;
	mono = (milliseconds(before) + milliseconds(after)) / 2;
	boot_ms = milliseconds(boot);
	printf("boottime_ms %lld\nmonotonic_ms %lld\nsuspended_ms %lld\n",
		(long long)boot_ms, (long long)mono,
		(long long)(boot_ms - mono));
	return 0;
}
