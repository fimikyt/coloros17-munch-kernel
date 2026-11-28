// SPDX-License-Identifier: GPL-2.0-only
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/init.h>
#include <linux/kernel_stat.h>
#include <linux/pm_qos.h>
#include <linux/proc_fs.h>
#include <linux/sched/topology.h>
#include <linux/seq_file.h>

static int munch_freq_show(struct seq_file *m, void *unused)
{
	struct cpufreq_policy *policy;
	cpumask_t displayed;
	unsigned int cpu;

	cpumask_clear(&displayed);
	seq_puts(m, "policy_cpu min_khz max_khz last_khz\n");
	for_each_possible_cpu(cpu) {
		if (cpumask_test_cpu(cpu, &displayed))
			continue;
		policy = cpufreq_cpu_get(cpu);
		if (!policy)
			continue;
		cpumask_or(&displayed, &displayed, policy->related_cpus);
		seq_printf(m, "%u %u %u %u\n",
			   cpumask_first(policy->related_cpus),
			   READ_ONCE(policy->min), READ_ONCE(policy->max),
			   READ_ONCE(policy->cur));
		cpufreq_cpu_put(policy);
	}
	return 0;
}

static int munch_qos_show(struct seq_file *m, void *unused)
{
	seq_printf(m, "cpu_dma_latency_us %d\n",
		   pm_qos_request(PM_QOS_CPU_DMA_LATENCY));
	return munch_freq_show(m, unused);
}

static int munch_cpufreq_health_show(struct seq_file *m, void *unused)
{
	struct cpufreq_policy *policy;
	cpumask_t displayed;
	unsigned int cpu;

	cpumask_clear(&displayed);
	seq_puts(m, "policy_cpu hardware_min_khz hardware_max_khz policy_min_khz policy_max_khz thermal_pressure\n");
	for_each_possible_cpu(cpu) {
		if (cpumask_test_cpu(cpu, &displayed))
			continue;
		policy = cpufreq_cpu_get(cpu);
		if (!policy)
			continue;
		cpumask_or(&displayed, &displayed, policy->related_cpus);
		seq_printf(m, "%u %u %u %u %u %lu\n",
			   cpumask_first(policy->related_cpus),
			   READ_ONCE(policy->cpuinfo.min_freq),
			   READ_ONCE(policy->cpuinfo.max_freq),
			   READ_ONCE(policy->min), READ_ONCE(policy->max),
			   arch_scale_thermal_pressure(cpu));
		cpufreq_cpu_put(policy);
	}
	return 0;
}

static int munch_cpu_accounting_show(struct seq_file *m, void *unused)
{
	unsigned int cpu;

	seq_puts(m, "cpu user_ns nice_ns system_ns irq_ns softirq_ns idle_ns iowait_ns\n");
	for_each_possible_cpu(cpu) {
		const u64 *stats = kcpustat_cpu(cpu).cpustat;

		seq_printf(m, "%u %llu %llu %llu %llu %llu %llu %llu\n", cpu,
			   READ_ONCE(stats[CPUTIME_USER]),
			   READ_ONCE(stats[CPUTIME_NICE]),
			   READ_ONCE(stats[CPUTIME_SYSTEM]),
			   READ_ONCE(stats[CPUTIME_IRQ]),
			   READ_ONCE(stats[CPUTIME_SOFTIRQ]),
			   READ_ONCE(stats[CPUTIME_IDLE]),
			   READ_ONCE(stats[CPUTIME_IOWAIT]));
	}
	return 0;
}

static int __init munch_freq_info_init(void)
{
	struct proc_dir_entry *dir, *qos;

	dir = proc_mkdir("oplus_freqreq_monitor", NULL);
	if (!dir)
		return -ENOMEM;
	if (!proc_create_single("munch_policy", 0400, dir, munch_freq_show))
		goto remove_policy;
	if (!proc_create_single("munch_cpufreq_health", 0400, dir,
				munch_cpufreq_health_show))
		goto remove_policy;
	qos = proc_mkdir("oplus_qos_sched", NULL);
	if (!qos)
		goto remove_policy;
	if (proc_create_single("munch_constraints", 0400, qos, munch_qos_show) &&
	    proc_create_single("munch_cpu_accounting", 0400, qos,
			       munch_cpu_accounting_show))
		return 0;
	proc_remove(qos);
remove_policy:
	proc_remove(dir);
	return -ENOMEM;
}
late_initcall(munch_freq_info_init);
