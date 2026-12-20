"""Single-threaded Linux desktop bindings for the Bento C API.

Use Node as a context manager. Types come from the PyCyphal-generated
bento package. All bus work happens during explicit spin() calls.
"""
import ctypes as _c
from dataclasses import dataclass
import json as _json
import os as _os
from pathlib import Path as _Path
import pycyphal.dsdl as _dsdl
from pkgutil import extend_path as _extend_path

# Share the package with the generated DSDL submodules in build/python.
__path__ = _extend_path(__path__, __name__)
from . import battery, imu, io, motor, node, power

_package = _Path(__file__).resolve().parent
_root = _package.parents[1]
_library = _package / "libbento_desktop.so"
_bindings = _package / "example-ports.json"
if not _library.is_file():
    _library = _root / "build/libbento_desktop.so"
    _bindings = _root / "protocol/example-ports.json"
_lib = _c.CDLL(str(_library), use_errno=True)
_deployment = _json.loads(_bindings.read_text())
_ports = _deployment["subjects"]
_types = {
    node.Status_0_1: "node.status", motor.State_0_2: "motor.state",
    motor.Command_0_2: "motor.command", imu.State_0_1: "imu.state",
    battery.State_0_1: "battery.state", power.State_0_1: "power.state",
    io.State_0_1: "io.state", io.Command_0_1: "io.command",
}
_ptr, _u8, _u16, _u64 = _c.c_void_p, _c.c_uint8, _c.c_uint16, _c.c_uint64
_listener = _c.CFUNCTYPE(None, _ptr, _u8, _u16, _u64, _ptr, _c.c_size_t)
_lib.bento_open.argtypes = [_c.c_char_p, _u8]
_lib.bento_open.restype = _ptr
_lib.bento_close.argtypes = [_ptr]
_lib.bento_close.restype = None
_lib.bento_subscribe.argtypes = [_ptr, _u16, _u8, _u8, _listener, _ptr]
_lib.bento_publish.argtypes = [_ptr, _u16, _c.c_char_p, _c.c_size_t, _u64]
_lib.bento_begin.argtypes = [_ptr]
_lib.bento_spin.argtypes = [_ptr]


def _check(code):
    if code < 0:
        raise OSError(-code, _os.strerror(-code))


def _port(cls):
    if cls not in _types:
        raise TypeError("Expected a generated Bento subject type")
    return _ports[_types[cls]]


@dataclass(frozen=True)
class Context:
    """Source node, subject ID and local monotonic receipt time in microseconds."""
    source: int
    subject: int
    received_at: int


class Node:
    """Passive desktop node with an explicit, nonblocking event loop.

    Args:
        node_id: Unique Cyphal node ID, from 0 to 127.
        interface: Linux CAN FD interface name. Defaults to vcan0.

    Raises:
        OSError: SocketCAN cannot open the requested interface.
        ValueError: Invalid node ID or interface name.
    """
    def __init__(self, node_id: int, interface: str = "vcan0"):
        if not 0 <= node_id <= 127 or not interface or "\0" in interface:
            raise ValueError("Invalid node ID or interface")
        self._callbacks = []
        self._events = []
        self._handle = self._open(interface.encode(), node_id)
        if not self._handle:
            err = _c.get_errno()
            raise OSError(err, _os.strerror(err), interface)

    _open = staticmethod(_lib.bento_open)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        """Close the socket, dropping unsent frames. Repeated calls are safe."""
        if self._handle:
            _lib.bento_close(self._handle)
            self._handle = None
            self._callbacks.clear()
            self._events.clear()

    def subscribe(self, message_type, callback, *, source=None, device=None):
        """Register callback(context, message) before begin(), once per subject.

        Pass a generated observation class. Optional source selects one node
        and device selects one entry within a batch. Commands are excluded.
        Callback exceptions propagate from spin() in Python.
        """
        if not callable(callback):
            raise TypeError("Expected a callable")
        if source is not None and not 0 <= source <= 127:
            raise ValueError("Invalid source")
        if device is not None and not 1 <= device <= 255:
            raise ValueError("Invalid device")
        events = self._events

        @_listener
        def receive(_, src, port, time, data, size):
            events.append((callback, message_type, Context(src, port, time), _c.string_at(data, size)))

        _check(_lib.bento_subscribe(self._handle, _port(message_type), 255 if source is None else source,
                                 device or 0, receive, None))
        self._callbacks.append(receive)

    def begin(self):
        """Start the passive runtime after registering listeners."""
        _check(_lib.bento_begin(self._handle))

    def publish(self, message, *, ttl_us=100_000):
        """Enqueue a generated message with a positive TX lifetime in microseconds.

        Raises BlockingIOError on queue pressure. Call spin() to transmit.
        Publishing a command does not acquire authority or confirm acceptance.
        """
        if not 0 < ttl_us < 2**64:
            raise ValueError("Invalid lifetime")
        port = _port(type(message))
        payload = b"".join(_dsdl.serialize(message))
        _check(_lib.bento_publish(self._handle, port, payload, len(payload), ttl_us))

    def spin(self):
        """Pump up to eight frames per direction and deliver callbacks.

        Returns the number of delivered observations. The callback owns its
        Python message and may retain it after returning.
        """
        _check(_lib.bento_spin(self._handle))
        delivered = 0
        while self._events:
            fn, cls, ctx, data = self._events.pop(0)
            value = _dsdl.deserialize(cls, [memoryview(data)])
            if value is None:
                raise ValueError("Invalid observation from native library")
            fn(ctx, value)
            delivered += 1
        return delivered
