# HANS daemon integration audit

Phone: E404 #21, 2026-11-29.
/system_ext/etc/init/hans.rc runs /system_ext/bin/hans as system, with NET_ADMIN.
Service is disabled by default and starts only when sys.hans.enable=true.
Current property is false; service stopped.
Binary identifies itself as Hans Communication Server 2.0 and has generic-netlink family lookup, LOOP_BACK, and framework socket/Binder paths.
Current kernel provides opt-in loopback only, not a full daemon registration or freezer/network policy implementation.
Do not enable the property as a claimed fix before the full expected protocol is implemented and tested.
Observed native Binder diagnostics on #21: 45 one-way transactions to frozen targets in the captured interval; not evidence of handled HANS notifications.

Transport adaptation in source:
- Tracks authenticated initial-network-namespace sender port after successful loopback setup; payload port must match socket identity.
- NETLINK_URELEASE clears peer identity on socket close.
- Publishes identity before replying to avoid missing a concurrent close; failed reply clears it.
- Exposes peer port and disconnect count in root-readable transport diagnostics.
This still does not implement frozen-process wake notifications or UID/network policy; daemon compatibility and reconnect require runtime testing. Transport remains opt-in.

Binder bridge implemented in source:
- Frozen-target sync/one-way Binder submission captures IDs/code into GFP_ATOMIC allocation.
- Bounded queue of 64 events; deferred genl unicast avoids sending under Binder locks.
- Events carry peer registration generation; worker drops outdated queued events after a disconnect/re-registration.
- Native Binder delivery/freezer behavior is unchanged.
First HANS and Binder object compilation passed. Generation revision is under a second object compilation.
Still pending: daemon runtime protocol test, interface-token matching for async events, UID add/remove network policy, network event producer, frozen transaction query, signal producer and capability negotiation. It is not a complete HANS port.

Integrated network source milestone:
- Authenticated PKG commands call native UID add/delete/clear handlers.
- Native socket credentials and pernet lifecycle are used; tables bounded to 1024 entries.
- TCP headers read through skb_header_pointer; network header linearity checked.
- Queue-based hans_report feeds PKG notifications to registered transport.
- UID errors propagate to netlink caller. Persistent deletion is allowed even when tables are full.
- All netfilter branches return NF_ACCEPT; no packet filtering/drop policy is introduced.
First integrated transport/network objects compiled; error-propagation revision compiling separately. Not yet runtime tested or enabled at boot.

Signal and query adaptation:
- Native signal_generate tracepoint reports selected fatal/termination signals to frozen targets through the bounded workqueue; signal object compiled.
- Oplus ordinary per-UID Binder pending query adapted inside binder.c with native process/thread locks and credential RCU protection.
- Detailed query mode and capability probe UID are not advertised as supported; unsupported requests return errors.
- Runtime daemon interoperability, async interface-token filtering, cpuctl-specific policy and detailed query remain unverified/pending.

Detailed Binder and cpuctl milestone:
- Donor detailed per-UID transaction query adapted within native Binder and compiled.
- Async interface token read from the already-copied Binder allocation before node/proc locks, bounded to 140 bytes; non-ASCII bytes rejected.
- CFS quota-based cpuctl Binder and signal conditions implemented for object compilation.
- Still pending runtime capability negotiation, socket reconnect tests, real daemon interpretation and stress tests. Async buffer-pressure notifications/reply hooks require separate review. No full-port or enabled-policy claim.
