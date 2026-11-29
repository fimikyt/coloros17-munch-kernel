// SPDX-License-Identifier: GPL-2.0-only
/* E404 native CPU policy accounting, Oplus Midas OCH wire layout. */
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/jiffies.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include "midas_cpu.h"

struct midas_och_policy {
	struct list_head node;
	unsigned int cpu, count, floor, ceiling;
	u64 updated;
	unsigned int *frequency;
	struct cpufreq_health_info *stats;
};
static LIST_HEAD(och_policies);
static DEFINE_MUTEX(och_lock);

static unsigned int closest(struct midas_och_policy *p, unsigned int khz)
{
	unsigned int i, best = 0;
	u64 distance = U64_MAX;
	for (i = 0; i < p->count; i++) {
		u64 delta = p->frequency[i] > khz ? p->frequency[i] - khz : khz - p->frequency[i];
		if (delta < distance) { distance = delta; best = i; }
	}
	return best;
}
static void account(struct midas_och_policy *p, u64 now)
{
	u64 elapsed = now - p->updated;
	p->stats[closest(p, p->floor)].floor_time += elapsed;
	p->stats[closest(p, p->ceiling)].ceiling_time += elapsed;
	p->updated = now;
}
static int policy_notify(struct notifier_block *nb, unsigned long event, void *data)
{
	struct cpufreq_policy *policy = data;
	struct midas_och_policy *p;
	if (event != CPUFREQ_NOTIFY) return NOTIFY_DONE;
	mutex_lock(&och_lock);
	list_for_each_entry(p, &och_policies, node) {
		if (p->cpu != cpumask_first(policy->related_cpus)) continue;
		account(p, get_jiffies_64());
		if (p->floor != policy->min) p->stats[closest(p,p->floor)].floor_count++;
		if (p->ceiling != policy->max) p->stats[closest(p,p->ceiling)].ceiling_count++;
		p->floor = policy->min; p->ceiling = policy->max;
		break;
	}
	mutex_unlock(&och_lock);
	return NOTIFY_OK;
}
static struct notifier_block och_notifier = { .notifier_call = policy_notify };

void get_cpufreq_health_info(int *count, struct cpufreq_health_info *out)
{
	struct midas_och_policy *p;
	unsigned int n = 0;
	mutex_lock(&och_lock);
	list_for_each_entry(p, &och_policies, node) {
		account(p, get_jiffies_64());
		if (n + p->count > STATE_MAX) break;
		{
			unsigned int i;
			for (i = 0; i < p->count; i++) {
				out[n+i] = p->stats[i];
				out[n+i].floor_time = jiffies_64_to_clock_t(p->stats[i].floor_time);
				out[n+i].ceiling_time = jiffies_64_to_clock_t(p->stats[i].ceiling_time);
			}
		}
		n += p->count;
	}
	*count = n;
	mutex_unlock(&och_lock);
}

void midas_och_exit(void)
{
	struct midas_och_policy *p, *tmp;
	cpufreq_unregister_notifier(&och_notifier, CPUFREQ_POLICY_NOTIFIER);
	list_for_each_entry_safe(p, tmp, &och_policies, node) {
		list_del(&p->node); kfree(p->frequency); kfree(p->stats); kfree(p);
	}
}
int midas_och_init(void)
{
	unsigned int cpu, total = 0;
	int ret = 0;
	for_each_possible_cpu(cpu) {
		struct cpufreq_policy *policy = cpufreq_cpu_get(cpu);
		struct cpufreq_frequency_table *entry;
		struct midas_och_policy *p;
		unsigned int n = 0, i = 0;
		if (!policy) continue;
		if (cpu != cpumask_first(policy->related_cpus)) goto put;
		cpufreq_for_each_valid_entry(entry, policy->freq_table) n++;
		if (!n || total + n > STATE_MAX) { ret = -EOVERFLOW; goto put; }
		p = kzalloc(sizeof(*p), GFP_KERNEL);
		if (!p) { ret = -ENOMEM; goto put; }
		p->frequency = kcalloc(n, sizeof(*p->frequency), GFP_KERNEL);
		p->stats = kcalloc(n, sizeof(*p->stats), GFP_KERNEL);
		if (!p->frequency || !p->stats) {
			kfree(p->frequency); kfree(p->stats); kfree(p); ret = -ENOMEM; goto put;
		}
		cpufreq_for_each_valid_entry(entry, policy->freq_table) p->frequency[i++] = entry->frequency;
		p->count=n; p->cpu=cpu; p->floor=policy->min; p->ceiling=policy->max;
		p->updated=get_jiffies_64(); list_add_tail(&p->node, &och_policies); total += n;
put:
		cpufreq_cpu_put(policy);
		if (ret) break;
	}
	if (!ret && !total) ret = -ENODEV;
	if (!ret) ret = cpufreq_register_notifier(&och_notifier, CPUFREQ_POLICY_NOTIFIER);
	if (ret) midas_och_exit();
	return ret;
}
