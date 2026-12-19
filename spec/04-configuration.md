# 04 — Local configuration and USB/stdio maintenance mode

Provision each physical board directly through USB serial (or platform-provided local console). For a virtual node, read commands from stdin and publish terminal responses to stdout; diagnostic logs may use stderr. No configuration writes on CAN, no remote register provisioning, no mandatory YAML parser, no vendor-specific setup logic in Common Ground.

## Maintenance lifecycle
- Local terminal is usable after boot, even when node ID or network configuration is absent.
- Enter `maintenance` explicitly. Runtime transitions to MAINTENANCE only after controlled outputs are inhibited and any required deactivation is confirmed. No network actuation in this state; ownership is cleared.
- USB connection by itself does not change lifecycle or enable outputs.
- Read-only CAN introspection and heartbeat may continue when transport is configured; unprovisioned nodes may stay off bus.
- Edit local staged configuration. `save` validates and durably commits via a platform storage adapter. `discard` reverts staged edits. Failed commit preserves prior valid configuration.
- `exit` (maintenance exit, not process termination) applies the saved configuration, runs INITIALIZING and returns READY; no automatic reactivation of controlled outputs. Network identity/port changes take effect after reinitialization. Passive nodes may auto-activate if configured.
- Terminal input processing must be bounded/nonblocking relative to the runtime. Long peripheral procedures belong to application code.

## Minimal built-in console
```
help
status
node info
maintenance
node id 12
node name so101_arm
node uuid 8e72b4a1-657d-4c20-98f2-4c8fbb72be01
controller backup 20
device list
ports list
ports set motor.state 1000
save
discard
exit
reboot
```

Names and commands are proposed SDK conventions, not a wire protocol. Device IDs, names, profiles and capabilities are registered by application code; how servo IDs are assigned, motor hardware is calibrated or peripherals are discovered is entirely userspace. The convenience console may register custom commands such as `servo scan`, but Common Ground does not specify their behavior.

Platform persists logical UUID, friendly name, local node ID, port bindings, optional backup controller, timing parameters and application-managed device configuration. Hardware UID is independent and persistent across logical reconfiguration. Never persist output targets, active state or current authority. No mandatory remotely writable configuration or central server.

Virtual examples: each process has its own config file and uses stdin/stdout as local configuration endpoint. The web panel reads CAN introspection and sends operational commands only; it does not tunnel maintenance/configuration writes. A future USB/stdio frontend is separate from CAN.
