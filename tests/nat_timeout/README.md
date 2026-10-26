# NAT timeout recovery tests

This is a companion branch, not part of the firmware PR. Its parent is the
exact one-line timeout fix on `fix/nat-timeout-recovery`.

Run from the repository root on Linux with Python 3 and a C compiler:

```sh
python3 tests/nat_timeout/run.py
python3 tests/nat_timeout/run.py --baseline
CC=clang CFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer' python3 tests/nat_timeout/run.py
```

The runner extracts the complete `start_nat_rules()`, `stop_nat_rules()` and
`setup_udp_timeout()` functions from the checkout, without rewriting them.
NVRAM, ruleset application and kernel timeout writes are simulated. No root,
host network changes, sleeps or firmware toolchain are required.

The Broadcom, QCA and Ralink builds check already-normal recovery, custom
timeouts, repeated calls, existing auto-detection, non-normal transitions,
restore failures, redirect and initial-setup paths. Two additional builds
cover the repeater policy and the existing territory exception.

`--baseline` reads the pinned upstream commit before the fix. It confirms that
the Broadcom normal-state path leaves stale 1/6-second UDP timeouts unchanged;
QCA and Ralink already recover them. It does not reproduce or test the
concurrent-transition race, which this patch does not fix.

These are host-side function tests, not a complete firmware build or hardware
validation. Multi-WAN and VPN-specific compile-time branches are not exercised.
