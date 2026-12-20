"""Desktop RPC and controlled motor endpoints using the native Bento runtime."""
import ctypes as c
import json
from collections import defaultdict, deque

import pycyphal.dsdl as dsdl
import uavcan.node as standard
from . import Node, _check, _lib, _ptr, _root, _u8, _u16, _u64, node, motor

_ports = json.loads((_root / "config/example-ports.json").read_text())["services"]
IDENTITY = _ports["node.get_identity"]
DEVICE = _ports["node.get_device"]
AUTHORITY = _ports["node.authority"]
ACTION = _ports["node.action"]
INFO = dsdl.get_fixed_port_id(standard.GetInfo_1_0)
_services = {IDENTITY: node.GetIdentity_0_1, DEVICE: node.GetDevice_0_1,
             AUTHORITY: node.Authority_0_1, ACTION: node.Action_0_1, INFO: standard.GetInfo_1_0}

_commit = c.CFUNCTYPE(c.c_int, _ptr, c.c_size_t)
_rpc = c.CFUNCTYPE(None, c.c_int, _u16, _u8, _u8, _ptr, c.c_size_t)
_lib.bento_endpoint.argtypes = [c.c_char_p, _u8, _u8, _u64, _u64, _commit, _rpc]
_lib.bento_endpoint.restype = _ptr
_lib.bento_device.argtypes = [_ptr, _u8, _u8, c.c_char_p, c.c_uint32]
_lib.bento_status.argtypes = [_ptr, _ptr, c.c_size_t]
_lib.bento_control.argtypes = [_ptr, _u16, _u8, _u8, _u64, _u64]
_lib.bento_maintenance.argtypes = [_ptr, c.c_int]
_lib.bento_service_send.argtypes = [_ptr, c.c_int, _u16, _u8, _u8, c.c_char_p, c.c_size_t]
_lib.bento_heartbeat.argtypes = [_ptr, c.c_char_p, c.c_size_t]


def _encode(value):
    return b"".join(dsdl.serialize(value))


class Endpoint(Node):
    """Serve discovery and lifecycle RPCs on the same socket as typed subjects.

    Supply a UUID, name, generated descriptors and optional motor model.
    The model's commit(batch) accepts or rejects a whole batch synchronously.
    Its invalidate() must immediately clear targets and inhibit output.
    Neither method may call the endpoint.
    """
    def __init__(self, node_id, interface, name, uuid, devices, model=None, watchdog_ms=250, startup_ms=15000):
        self.name = name.encode()
        self.uuid = uuid.bytes
        self.devices = tuple(devices)
        self.model = model
        self.watchdog = watchdog_ms * 1000
        self.startup = startup_ms * 1000
        self._inbox = deque()
        self._tids = defaultdict(int)
        self._error = None
        self._commit = _commit(self._accept)
        self._rpc = _rpc(self._receive)
        if not 0 < self.startup < 2**64 or not 0 < self.watchdog < 2**64 or len(self.devices) > 255 or len(self.name) > 48:
            raise ValueError("Invalid endpoint parameters")
        super().__init__(node_id, interface)
        try:
            for d in self.devices:
                _check(_lib.bento_device(self._handle, d.device_id, d.profile,
                                         bytes(d.friendly_name), d.capabilities))
        except Exception:
            self.close()
            raise

    def _open(self, interface, node_id):
        count = sum(d.profile == 1 for d in self.devices)
        if bool(count) != (self.model is not None):
            raise ValueError("Motor descriptors require a motor model")
        return _lib.bento_endpoint(interface, node_id, count, self.watchdog, self.startup, self._commit, self._rpc)

    def _accept(self, data, size):
        try:
            if not data:
                self.model.invalidate()
                return 1
            batch = dsdl.deserialize(motor.Command_0_2, [memoryview(c.string_at(data, size))])
            return int(batch is not None and self.model.commit(batch))
        except BaseException as exc:
            self._error = exc
            return 0

    def _receive(self, request, port, peer, tid, data, size):
        self._inbox.append((request, port, peer, tid, c.string_at(data, size)))

    @property
    def status(self):
        """Return a snapshot of the native lifecycle and authority state."""
        data = c.create_string_buffer(64)
        size = _lib.bento_status(self._handle, data, len(data))
        _check(size)
        return dsdl.deserialize(node.Status_0_1, [memoryview(data.raw[:size])])

    def maintenance(self, enter):
        """Enter or leave local maintenance, clearing authority on entry."""
        code = _lib.bento_maintenance(self._handle, enter)
        if code:
            raise ValueError(f"Maintenance failed ({code})")

    def heartbeat(self, uptime):
        """Publish standard Cyphal health and mode with integer uptime in seconds."""
        state = self.status.state
        data = _encode(standard.Heartbeat_1_0(
            uptime=uptime, health=standard.Health_1_0(value=2 if state == 4 else 0),
            mode=standard.Mode_1_0(value=2 if state == 5 else 0)))
        _check(_lib.bento_heartbeat(self._handle, data, len(data)))

    def request(self, peer, port, **fields):
        """Queue a generated Bento request and return its per-session transfer ID."""
        if not 0 <= peer <= 127 or port not in _services or port == INFO:
            raise ValueError("Invalid destination or service")
        tid = self._tids[peer, port]
        self._send(True, port, peer, tid, _services[port].Request(**fields))
        self._tids[peer, port] = (tid + 1) % 32
        return tid

    def _send(self, request, port, peer, tid, message):
        data = _encode(message)
        _check(_lib.bento_service_send(self._handle, request, port, peer, tid, data, len(data)))

    def _answer(self, peer, port, req):
        response = _services[port].Response
        if port == INFO:
            return response(unique_id=self.uuid, name=b"org.bento.virtual",
                            protocol_version=standard.Version_1_0(major=1),
                            software_version=standard.Version_1_0(minor=4))
        if port == IDENTITY:
            return response(logical_uuid=self.uuid, friendly_name=self.name, backup_node_id=255,
                            device_count=len(self.devices), requires_controller=self.model is not None)
        if port == DEVICE:
            if req.index >= len(self.devices):
                return response(result=node.Result_0_1(code=2))
            return response(device=self.devices[req.index])
        code = _lib.bento_control(self._handle, port, req.operation, peer, req.boot_nonce, req.generation)
        return response(result=node.Result_0_1(code=code), status=self.status)

    def spin(self):
        """Pump CAN, answer requests and return decoded (peer, port, tid, response) tuples."""
        super().spin()
        if self._error:
            raise self._error
        replies = []
        while self._inbox:
            request, port, peer, tid, data = self._inbox.popleft()
            service = _services[port]
            value = dsdl.deserialize(service.Request if request else service.Response, [memoryview(data)])
            if value is None:
                continue
            # Sealed DSDL permits zero extension. Require complete fields for RPCs.
            canonical = _encode(value)
            if not data.startswith(canonical) or any(data[len(canonical):]):
                continue
            if request:
                self._send(False, port, peer, tid, self._answer(peer, port, value))
            else:
                replies.append((peer, port, tid, value))
        return replies
