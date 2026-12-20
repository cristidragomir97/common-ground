"""Managed local children. Launch only bundled entrypoints with server-owned paths."""

import json
import os
import subprocess
import sys
import time
from pathlib import Path

from virtual_nodes.common import save
from virtual_nodes.imu import Imu
from virtual_nodes.motor import MotorBank

LAB = Path(__file__).resolve().parents[2]
MODELS = {"motor": MotorBank, "imu": Imu}
GALLERY = {
    k: json.loads((LAB / "virtual_nodes" / k / "manifest.json").read_text())
    for k in MODELS
}


class Child:
    def __init__(self, path, interface, kind):
        self.path = path
        self.interface = interface
        self.kind = kind
        self.p = None
        self.preview = {}

    def start(self, config):
        if self.p:
            raise ValueError("Already running")
        save(self.path, config)
        read, write = os.pipe()
        try:
            self.p = subprocess.Popen(
                [
                    sys.executable,
                    "-m",
                    GALLERY[self.kind]["entrypoint"],
                    "--config",
                    str(self.path),
                    "--interface",
                    self.interface,
                    "--preview-fd",
                    str(write),
                ],
                cwd=LAB,
                pass_fds=(write,),
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                bufsize=0,
            )
        except Exception:
            os.close(read)
            raise
        finally:
            os.close(write)
        self.buffers = {read: b"", self.p.stdout.fileno(): b""}
        self.preview_fd = read
        for fd in [*self.buffers, self.p.stdin.fileno()]:
            os.set_blocking(fd, False)
        self.seen = 0

    def send(self, line):
        if not self.p or self.p.poll() is not None:
            raise ValueError("Start this node first")
        self.p.stdin.write((line + "\n").encode())

    def poll(self, output):
        if not self.p:
            return
        for fd in self.buffers:
            try:
                chunk = os.read(fd, 16384)
            except BlockingIOError:
                continue
            lines = (self.buffers[fd] + chunk).split(b"\n")
            self.buffers[fd] = lines.pop()[-8192:]
            for line in lines:
                if fd == self.preview_fd:
                    self.preview = json.loads(line)["data"]
                    self.seen = time.monotonic()
                else:
                    output(line.decode(errors="replace"))
        if self.p.poll() is not None:
            output(f"Process exited ({self.p.returncode})")
            self.stop()

    def stop(self):
        if self.p:
            self.p.terminate()
            try:
                self.p.wait(0.3)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait()
            self.p.stdin.close()
            self.p.stdout.close()
            os.close(self.preview_fd)
            self.p = None
            self.preview = {}
