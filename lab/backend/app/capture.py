"""Passive Linux CAN capture. Isolate the pinned PyCyphal CAN codec APIs here."""

import json
import socket
import struct
import time
from collections import OrderedDict, deque
from datetime import datetime

from bento import _ports, _types
from bento.endpoint import _services, standard
from pycyphal import dsdl
from pycyphal.transport import Timestamp, TransferFrom
from pycyphal.transport.can._frame import CyphalFrame
from pycyphal.transport.can._identifier import CANID, ServiceCANID
from pycyphal.transport.can._session._transfer_reassembler import TransferReassembler
from pycyphal.transport.can.media import DataFrame, FrameFormat

SUBJECTS = {_ports[name]: (name, cls) for cls, name in _types.items()}
SUBJECTS[7509] = ("Heartbeat", standard.Heartbeat_1_0)


def stamp():
    return datetime.now().strftime("%H:%M:%S.%f")[:-3]


def clean(value):
    if isinstance(value, dict):
        return {k: clean(v) for k, v in value.items()}
    if isinstance(value, list):
        return [clean(v) for v in value]
    if isinstance(value, float):
        return round(value, 5) if abs(value) < float("inf") else None
    if isinstance(value, int) and abs(value) >= 2**53:
        return str(value)
    return value


class Capture:
    def __init__(self, name):
        self.socket = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
        self.socket.setsockopt(socket.SOL_CAN_RAW, socket.CAN_RAW_FD_FRAMES, 1)
        self.socket.bind((name,))
        self.socket.setblocking(False)
        self.sessions = OrderedDict()
        self.frames = deque(maxlen=300)
        self.last = {}
        self.values = {}
        self.metrics = {
            "errors": 0,
            "rx": 0,
            "tx": 0,
            "load": 0,
            "trend": [0] * 60,
            "throughput": [0] * 60,
        }
        self.total = self.rx = self.tx = self.bits = 0
        self.since = time.monotonic()

    def poll(self, now, active):
        for _ in range(96):
            try:
                packet = self.socket.recv(72)
            except BlockingIOError:
                break
            cid, size = struct.unpack_from("=IB", packet)
            data = packet[8 : 8 + size]
            self.total += 1
            self.bits += 70 + 8 * len(data)
            row = {
                "key": self.total,
                "time": stamp(),
                "id": f"{cid & 0x1FFFFFFF:08X}",
                "profile": "generic",
                "source": -1,
                "name": "",
                "subject": "CAN",
                "kind": "Raw",
                "hex": data.hex(" ").upper().split(),
                "fields": {},
            }
            if cid >> 29 == 4:
                try:
                    self.decode(row, cid & 0x1FFFFFFF, data, now)
                except (
                    ValueError,
                    AssertionError,
                    TypeError,
                    IndexError,
                    UnicodeError,
                ):
                    self.metrics["errors"] += 1
            if active and row["source"] == 0:
                self.tx += 1
            else:
                self.rx += 1
            self.frames.append(row)
        elapsed = now - self.since
        if elapsed >= 1:
            m = self.metrics
            # Uncapped demand as a percentage of 1 Mbps. Each viewer chooses
            # its own reference capacity for the entire rolling window.
            load = round(self.bits / elapsed / 10000, 4)
            m.update(
                rx=round(self.rx / elapsed),
                tx=round(self.tx / elapsed),
                load=load,
                trend=m["trend"][1:] + [load],
                throughput=m["throughput"][1:] + [round((self.rx + self.tx) / elapsed)],
            )
            self.rx = self.tx = self.bits = 0
            self.since = now

    def decode(self, row, cid, data, now):
        meta = CANID.parse(cid)
        if meta is None or meta.source_node_id is None:
            return
        src = meta.source_node_id
        self.last[src] = now
        row.update(source=src, name=f"Node {src}")
        frame = CyphalFrame.parse(DataFrame(FrameFormat.EXTENDED, cid, bytearray(data)))
        if not frame:
            return
        fields = row["fields"]
        fields["transfer_id"] = frame.transfer_id
        if isinstance(meta, ServiceCANID):
            req = meta.request_not_response
            service = _services.get(meta.service_id)
            cls = (service.Request if req else service.Response) if service else None
            name = (
                service.__name__.rsplit("_", 2)[0] if service else str(meta.service_id)
            )
            fields.update(destination=meta.destination_node_id, service=meta.service_id)
            row.update(kind="Request" if req else "Response", subject=name)
        else:
            name, cls = SUBJECTS.get(meta.subject_id, (str(meta.subject_id), None))
            fields["subject"] = meta.subject_id
            row.update(kind="Message", subject=name)
        row["profile"] = (
            name.split(".")[0] if name.startswith(("motor.", "imu.")) else "controller"
        )
        if cls is None:
            return
        session = cid & 0x3FFFFFF
        if session not in self.sessions:
            if len(self.sessions) >= 512:
                self.sessions.popitem(last=False)
            self.sessions[session] = TransferReassembler(
                src, dsdl.get_extent_bytes(cls)
            )
        self.sessions.move_to_end(session)
        transfer = self.sessions[session].process_frame(
            Timestamp.now(), meta.priority, frame, 2_000_000_000
        )
        if isinstance(transfer, TransferFrom):
            value = dsdl.deserialize(cls, transfer.fragmented_payload)
            if value is None:
                self.metrics["errors"] += 1
                return
            body = clean(dsdl.to_builtin(value))
            fields.update(
                {k: json.dumps(v, ensure_ascii=False) for k, v in body.items()}
            )
            if name in ("motor.state", "imu.state", "node.status", "Heartbeat"):
                self.values[src, name] = (now, body)
        elif transfer is None:
            fields["fragment"] = "See final frame for decoded transfer"
        else:
            self.metrics["errors"] += 1

    def telemetry(self, peer, now):
        return {
            name: data
            for (src, name), (seen, data) in self.values.items()
            if src == peer and now - seen < (3 if name == "Heartbeat" else 1.2)
        }
