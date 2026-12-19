# 02 — Master state machine and controller authority

## Master state machine (every node)

The runtime is the sole writer of the master state. Application code requests transitions or reports faults; it does not assign state directly. The state applies to the whole node; individual device availability is reported in telemetry and descriptors. In this phase a blocking fault inhibits the whole controlled node; no per-device independent lifecycle.

| State | Meaning |
|---|---|
| INITIALIZING (0) | Load/validate local configuration, initialize transport and hardware |
| READY (1) | Initialized, no externally commanded output active |
| ACTIVE (2) | Application function enabled |
| RESTARTING (3) | Stop prior application activity; clear stale targets and authority; reset application state |
| FAULT (4) | Blocking fault; no activation until explicit recovery |
| MAINTENANCE (5) | Local configuration mode; controlled outputs inhibited, no external activation |

Firmware boot begins INITIALIZING, owner unset, commands invalid. Telemetry and diagnostics may remain available in READY, FAULT, RESTARTING and MAINTENANCE if locally possible. Heartbeat is independent. A passive node may automatically activate after successful initialization when configured to do so. No actuator auto-activation after boot, handover, faults or maintenance.

```mermaid
stateDiagram-v2
    [*] --> INITIALIZING
    INITIALIZING --> READY: init OK
    INITIALIZING --> FAULT: init failure
    INITIALIZING --> MAINTENANCE: missing provisioning
    READY --> ACTIVE: activate OK
    ACTIVE --> READY: deactivate OK
    ACTIVE --> RESTARTING: owner lost or revoked
    READY --> RESTARTING: owner lost or revoked
    RESTARTING --> READY: reset OK
    RESTARTING --> FAULT: reset failure
    READY --> MAINTENANCE: local request
    ACTIVE --> MAINTENANCE: local request after deactivation
    FAULT --> MAINTENANCE: local servicing
    MAINTENANCE --> INITIALIZING: local exit / apply config
    ACTIVE --> FAULT: blocking fault
    READY --> FAULT: blocking fault
    FAULT --> RESTARTING: explicit successful recovery
```

On deactivate, restart, fault or maintenance entry: immediately reject new actuation, invalidate targets, request hardware-specific stop/hold via callback, then publish the resulting state. Completion is acknowledged only after the hardware implementation confirms its applicable quiescent condition. Failure or unknown condition means FAULT, not false success. Callbacks must be bounded or return pending via application-managed asynchronous work. The runtime keeps communication and watchdogs serviced during pending work. Maintenance entry failure must not allow provisioning to alter active hardware.

Callback order:
- boot: onInit -> onConfigure -> READY (or local-only MAINTENANCE if configuration missing).
- activate: verify authority and required conditions -> onActivate -> ACTIVE only on success. No stale setpoints; driver implementation enables output only in accordance with validated fresh targets or documented safe initial behavior.
- deactivate: invalidate targets -> onDeactivate(reason) -> READY.
- restart: invalidate targets/authority -> onDeactivate if needed -> onRestart(reason) -> READY.
- fault: invalidate target/authority -> onDeactivate if needed -> onFault -> FAULT; report quiescence outcome.
- recovery: onRecover -> RESTARTING -> READY, never automatically ACTIVE for controllable nodes.
- maintenance: invalidate targets/authority -> deactivate if needed -> MAINTENANCE -> onMaintenanceEnter; onMaintenanceExit then INITIALIZING after applying saved config. Maintenance must not erase a latched fault without application verification/recovery.

## Authority: one group, primary and optional backup

Node 0 is primary. A backup node ID (1–127; 255 = absent) is provisioned identically on every controlled node and both controllers. No separate coordinator. Both controllers may publish ordinary telemetry at any time. Only one may command the control group. An actuator retains owner node ID, grant generation, and fresh boot nonce; no lease, renewals, distributed consensus or election protocol.

The host/supervisor userspace holds a configured manifest of all required controlled nodes. Both controllers must use the same group membership. The runtime provides acquire/revoke and activate/deactivate primitives; controller userspace orchestrates handover, wake/sleep and fallback decisions. On cold start, primary is preferred; backup is eligible only after its configured primary-loss observation interval and no currently owned/active member. Primary must not automatically preempt a backup that owns control.

Grant generation is a nonzero 64-bit assignment token newly created for every acquisition attempt, common across the group. It must not be reused across controller restarts; platform supplies suitably unique generation/boot nonce (e.g. persistent counter or secure random where available). Each controlled node's boot nonce changes on boot and is returned in status. Acquire and revoke requests carry the observed boot nonce; stale requests for older boot instances fail. Grant generation is included in runtime commands and lifecycle actions.

### Handover
1. Current owner stops issuing targets; optionally sends explicit revoke to each member. Only current owner may revoke its grant, or local watchdog may invalidate it. Revocation runs RESTARTING, clears command buffers and returns READY when quiescent.
2. On controller crash, each member's local command watchdog independently revokes and runs the same restart path. Neither a generic heartbeat nor activity from another controller refreshes a motion watchdog.
3. Candidate controller reads fresh status from every required member and confirms READY/no owner (explicit revoke acknowledgement or fresh matching status).
4. Candidate requests acquisition from each node with fresh generation and observed boot nonce. Each node accepts only a configured candidate, while READY, quiescent and owner unset. Repeated identical request is idempotent; competing request is rejected while assigned. Node stores owner from Cyphal source metadata, not a claimed source in payload.
5. Candidate must confirm the complete group shares its own grant before sending activate requests or targets. If partial grant or timeout, revoke acquired members and stay inactive. A new owner never assumes authority from absence of bus traffic alone.
6. Activate explicitly. No old target replay. A failed activation blocks coordinated motion; controller deactivates the group and reports incomplete activation.

SBC return follows the same explicit revoke/acquire sequence. No independent node self-selects an owner while active. Grants and targets are nonpersistent. On controller restart, reconcile existing assignments before trying a new generation (wait for local watchdog revocation or revoke the known prior grant using its generation). If a member is unreachable, takeover of the configured group is not complete. A backup must not claim motion merely because it sees no SBC heartbeat.

### Watchdogs
- Configure maximum command age per controlled device and activation/start grace period locally; no universal physical defaults.
- Only a valid, addressed, current-grant command for that device refreshes its activity timer. Rejected/out-of-order commands do not refresh it. Controllers periodically refresh persistent targets even when unchanged; no separate lease traffic.
- While assigned but not active, a configurable acquisition/activation timeout releases abandoned incomplete assignments using the restart path. This is a local watchdog on incomplete startup, not renewable ownership.
- On active timeout, restart controlled node as above, including local stopping/holding policy.
- Controller and receiver bound TX age; on transition flush old commands, reject previous generations. Cyphal transfer IDs are not application ownership tokens.
- Prototype values may be set in virtual configuration only; validate timing and stop/hold policies on real hardware independently.

## Error semantics

Operation result is distinct from fault and health. Failed operations (invalid parameter, wrong state, unavailable dependency, unauthorized source) return Result and do not inherently fault the device. Blocking hardware or runtime fault raises primary fault status and transitions FAULT. Hardware-specific conditions and recovery logic are userspace. Report current active blocking fault in NodeStatus, with profile code/detail; detailed diagnostics may be extended later. Cyphal standard heartbeat conveys NOMINAL/ADVISORY/CAUTION/WARNING; map actual degraded functionality, not simply every non-ACTIVE state to warning. No exceptions required in protocol API. No claim of safety certification, authenticated commands or physical emergency-stop coverage.

Trusted network with unique IDs. Fault containment, hardwired protection, emergency circuits and physical stopping requirements must be engineered outside the protocol. Group handover tests must cover partial delivery and return of the primary.
