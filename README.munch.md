# E404 for POCO F4 / munch

Experimental ColorOS 17 kernel adaptation. Base: Linux 4.19 E404R from https://github.com/dumpcode404/xiaomi_sm8250_kernel_e404_fork at 85721c7893451a5a7daee39a07b6adbaa146605f. This repository begins with a source snapshot; upstream history remains available at that URL. Original copyright and license notices are retained.

BakaSU sources: https://github.com/Baka-SU/BakaSU at 57b2db6076f439cfd489f14576444e8f0f2f0a25, included under KernelSU with its own license.

`e404-release-19.config` is the configuration of build #19. Build with an Android arm64 Clang toolchain, LLVM=1 LLVM_IAS=1, ARCH=arm64, and an out-of-tree output directory. The original build used Android NDK r27d Clang and four parallel jobs.

Build #19 is experimental. Full donor HybridSwap/HANS/Midas/EAS compatibility and stable behavior across all ColorOS ports have not been established. No claim of a complete donor port is made.

Target device: POCO F4 (munch), not POCO F5 (marble).

## Midas/HANS experimental integration, 2026-11-29

`e404-midas-hans-test.config` matches the new isolated test build. Its local build counter is #2; it does not imply a downgrade from the older build #21. Unified Midas CPU/memory/OCH and HANS transport, Binder/signal/UID/network adaptations are included. HANS remains opt-in. Memory units, donor ABI interoperability, and full device stability are not yet validated. See Documentation/munch-component-status.md and status notes.
