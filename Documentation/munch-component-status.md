# Oplus components on E404 4.19 for munch

The current source tree includes partial adaptations and Linux equivalents. Rows
describe source status. The diagnostic kernel on the phone can lag the source.

| Requested component | E404 status |
| --- | --- |
| HYBRIDSWAP, HYBRIDSWAP_CORE, HYBRIDSWAP_SWAPD, HYBRIDSWAP_ZRAM, HYBRID_ZSMALLOC | Pending. The SM8550 donor HYBRIDSWAP_ZRAM explicitly excludes native ZRAM and its HYBRIDSWAP core also excludes its own ZRAM writeback mode. Native ZRAM, zsmalloc and writeback support exist. Native writeback charges its budget at submission. No active backing device was found on the phone. |
| ZRAM_OPT, oplus_bsp_zram_opt | Partial. Split direct/kswapd swappiness and an opt-in two-tier file-LRU based kswapd swappiness policy adapted to native 4.19 reclaim. Defaults inherit native behavior; pressure/latency validation pending. |
| KSHRINK_SLABD | Pending. Native slab reclaim already exists. |
| EXIT_MM_OPTIMIZE, PCPPAGES_OPT, ABORT_MM_OPT, LOOK_AROUND | Pending VM implementation review. |
| MAPPED_PROTECT, MAPPED_PROTECT_ALL | Pending. The optional foreground PAGEOUT guard handles a narrower case. |
| MIDAS_GKI | Partial. Midas v2 RASM suspend/resume notification. CPU/memory ioctl and mmap ABI are pending. |
| GAME_OPT, PERFORMANCE_SCHED, PERFORMANCE_MM | Pending scheduler and userspace ABI review. |
| FRAME_BOOST, oplus_bsp_frame_boost | Partial. SurfaceFlinger ioctl timing and a bounded native idle-CPU hint at 120 Hz. Current source defaults the hint on and exposes its selection count. Donor boost policy pending. |
| EAS_OPT, oplus_bsp_eas_opt, FAKE_CAP | Pending. Preserve existing capacity and thermal accounting. |
| CPUFREQ_IOWAIT_PROTECT, cpufreq_bouncing, cpufreq_effiency, cpufreq_health | Pending donor governor behavior. Native CPU frequency statistics are enabled. The optional schedutil I/O-wait cap applies to boosts already in flight. |
| TASK_CPUSTATS, oplus_bsp_task_cpustats, oplus_procs_load | Partial. Root-only aggregate process CPU time. Tools can derive load from two samples. |
| CPU_JANKINFO, PERF_SCHEDINFO, oplus_schedinfo | Partial. Scheduler tracepoints and per-CPU accounting. No donor jank policy. |
| HORAE_THERMAL_SHELL | Compiled separately and disabled in the current build. No validated skin-temperature producer. |
| SCHED_ASSIST, oplus_bsp_sched_assist | Partial. Frame timing, compatibility nodes, and native uclamp assist. Donor scheduling commands remain pending. |
| OPLUS_FEATURE_MUNCH_DEVINFO | Partial. LCD compatibility nodes. |
| BINDER_STRATEGY, BINDER_PRIO_SKIP, BINDER_REF_OPT, BINDER_TRANS_CTRL | Pending donor behavior. Binder tracepoints already exist. |
| AFS_CONFIG_STUB | Compatibility node already present. |
| HANS | Partial diagnostics. Native cgroup v2 tracks time from effective thaw until the frozen-task count reaches zero. Binder counts synchronous and one-way requests to frozen targets in /proc/oplus_binder/munch_stats. The HANS v1 generic-netlink loopback can be enabled at boot for transport testing. Per-UID policy and freezer notifications remain pending. |
| OPROJECT | Source present and disabled. Board data validation remains pending. |
| DUMP_TASKS_MEM | Partial. Root-only bounded process memory report. |
| DYNAMIC_READAHEAD | E404 implementation built in. Optional cached-process readahead reduction. |
| PROACTIVE_COMPACT | Partial. Fragmentation scoring and opt-in, periodic kcompactd wakeups. Runtime pressure and latency tests pending. |
| KSWAPD_OPT | Partial. Priority control and wake/sleep accounting. Backported RCU Tasks reporting at reschedule points in classic LRU and MGLRU reclaim loops from Melt commit 4f50593c9cbc. Donor allocator hooks and runtime pressure testing remain pending. |
| UXMEM_OPT | Pending allocator hooks and pressure tests. |
| PROCESS_RECLAIM | Partial. Native process_madvise plus optional foreground PAGEOUT protection rechecked between iovec ranges, with RCU-protected target credentials. In-flight ranges are not interrupted. Donor ABI pending. |
| STORAGE_IO_METRICS, FILE_MONITOR | Partial. Block statistics and per-mount EROFS read/decode counters exposed through mountstats. Donor file monitor pending. |
| OPLUS_CMDLINE | Pending ABI review. The separate oplus_boot metadata port is excluded per prior instruction. |
| oplus_bsp_task_sched, oplus_locking_strategy, task_overload, ua_cpu_ioctl, oplus_omrg | Pending scheduler policy and ABI work. |
| oplus_bsp_qos_sched, oplus_freqqos_monitor | Partial. Read-only CPU DMA latency and CPU frequency-policy snapshots. Donor request/vote tracking pending. |
| oplus_subsys_sleep_monitor | Partial. Native suspend statistics alias. Per-subsystem monitoring pending. |
| oplus_freeze_debug | Partial. Root-only cgroup v1 and v2 freeze/thaw request counters and completed frozen interval totals. HANS integration pending. |
