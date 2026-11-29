# Native Midas v2 on E404 munch — experimental

Implemented source paths:
- Original Oplus v2 64-bit CPU/memory/OCH structures and ioctl numbers.
- Native cpufreq task-time producer, fixed 60-state bounds, real task names.
- Private per-open mmap allocation, exact shared mapping length, offset validation, serialized ioctl/mmap and VMA-held file lifetime.
- RSS/UID/OOM from E404 process/mm data; allocated GPU bytes from referenced KGSL process statistics (converted to KiB).
- CPU policy floor/ceiling residency and change counters via CPUFREQ_NOTIFY, with jiffies converted to donor clock_t units at snapshot.
- RASM platform suspend/resume events.

Not proven by source implementation: ColorOS consumer interpretation of memory units, successful runtime daemon operation, hotplug/reprobe policy accounting, 32-bit clients, performance impact under load. Default is disabled. Standalone RASM must be disabled when testing the native device.

Build check: use the separate obj-ksu-midas-check configuration. Do not call successful individual compilation a validated full port.

Original donor copyright/license notices remain in all adapted files.
