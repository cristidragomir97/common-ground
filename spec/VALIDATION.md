# Validation status

- Portable interface header and generated example port constants: compiled and executed C++17 smoke test.
- JSON examples, DSDL inventory/local type references, umbrella include names and Python generator syntax: checked.
## Wire validation, 2026-12-19

Run `./scripts/setup.sh` then `./scripts/test.sh`. A fresh Python 3.12.3 environment and clean GCC 13.3 build passed with the exact dependencies in `tools/requirements.txt`. Rerun after changing DSDL or dependency versions.

- All 22 schemas produced 26 wire types counting service requests and responses separately. The C11 and PyCyphal encoders produced identical maximum-size payloads from independently populated values. Python fixtures passed C decode/re-encode and Python decode for empty, singleton and full variable arrays. Both C++ smoke programs passed.
- The suite compares generated buffer sizes with PyDSDL maxima. The largest payload is battery.State at 597 bytes before transport overhead. Plan for multi-frame transfers.
- Both decoders agreed across 2,097 shorter prefixes of full fixtures and trailing-byte cases. Sealed decoding permits implicit zero extension and ignores excess bytes. Both rejected direct variable-array counts of capacity plus one and 255, including the unaligned battery cell count. Successful decoding alone does not establish application validity.
- PyCyphal and C use separate codec implementations with shared Nunavut/PyDSDL tooling. This covers serialization only. Live CAN interoperability, other schema versions and application-level validation remain untested.

## Portable runtime

The simulated-clock C++17 tests exercise startup, passive activation, invalid configuration, primary/backup grants, stale requests, device deadlines, pending operations, callback ordering, stop failures, fault recovery and maintenance. They also pass with exceptions and RTTI disabled under GCC AddressSanitizer and UndefinedBehaviorSanitizer. These tests use mock hooks and no bus.

## Transport

Queue capacity, blocked sends, expiration, flush, O1Heap exhaustion and decode failures pass offline tests. The Linux benchmark passed two-process acquisition, activation and 5,000 command/telemetry exchanges on vcan0. See [measurements and limitations](RA4M1.md).

## SDK

The typed C++ example runs without CAN. SDK tests cover registration, duplicate IDs and subjects, invalid profile modes, atomic batch acceptance, stale targets and partial refreshes. On isolated vcan0, `scripts/live.py` also verifies the C publisher against the Python receiver, source and device selection, callback lifetime and exception propagation.

## Remaining review

- Multi-node handover, hardware validation, firmware, ROS and the web panel remain outstanding.
- Proposed values requiring review: draft type versions and array limits, profile capability masks and action codes, generation/boot nonce representation, device ID 0 reserved for node-level, optional backup observation timing and startup watchdog. Virtual timing is illustrative.
