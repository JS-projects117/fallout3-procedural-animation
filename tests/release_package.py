"""Exercise the packaged release in an empty folder, without starting Fallout."""
import argparse
import hashlib
import math
import os
import socket
import struct
import subprocess
import tempfile
import time
import zipfile
from pathlib import Path
from xml.etree import ElementTree


def check_controller(runtime, name):
    exe = runtime / name / (name + "-controller.exe")
    binary = exe.read_bytes()
    for marker in (b"HOLD_QUERY_DUMP", b"--review", b"--features", b"resources/features.bin"):
        assert marker not in binary, marker
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    env = dict(os.environ, HOLD_PORT=str(port), HOLD_LEARNED="1")
    process = subprocess.Popen([exe], cwd=runtime / "hold", env=env,
                               creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
            client.settimeout(.25)
            poses = []
            seq = 0
            deadline = time.monotonic() + 30
            while len(poses) < 30 and time.monotonic() < deadline:
                assert process.poll() is None, name
                seq += 1
                packet = struct.pack("<4I8f", 0x31415046, 7, seq, 0,
                                     seq / 60, seq * .025, 0., 0., 0., .45, .45, .15)
                client.sendto(packet, ("127.0.0.1", port))
                try:
                    data, _ = client.recvfrom(1024)
                except (TimeoutError, ConnectionResetError):
                    time.sleep(.05)
                    continue
                magic, session, reply, flags, *floats = struct.unpack("<4I65f", data)
                assert magic == 0x31415046 and session == 7 and reply <= seq
                assert all(map(math.isfinite, floats))
                poses.append(tuple(floats[2:]))
            assert len(poses) == 30 and len(set(poses)) > 1, name
            print(name, "returned 30 finite poses with moving joints")
    finally:
        if process.poll() is None:
            process.terminate()
        process.wait(5)


def check(archive):
    with tempfile.TemporaryDirectory() as temp, zipfile.ZipFile(archive) as z:
        stage = Path(temp)
        z.extractall(stage)
        manifest = z.read("SHA256SUMS.txt").decode().splitlines()
        assert len(z.namelist()) == len(manifest) + 1
        for line in manifest:
            checksum, name = line.split("  ", 1)
            with (stage / name).open("rb") as stream:
                assert hashlib.file_digest(stream, "sha256").hexdigest() == checksum, name
        mapping = ElementTree.fromstring(z.read("fomod/ModuleConfig.xml")).find("./requiredInstallFiles/folder")
        assert mapping.attrib["destination"] == ""
        plugins = stage / mapping.attrib["source"] / "FOSE/Plugins"
        assert [p.name for p in plugins.glob("*.dll")] == ["FalloutMesquida.dll"]
        dll = (plugins / "FalloutMesquida.dll").read_bytes()
        for marker in ("FPA_GetPlayerPoseDiagnostic", "FPA_SetEnhancedCameraObserver",
                       "FPA_TestCheckpoint", "load_test_save", "ground-feet-%lu.jsonl",
                       "player-view-%lu.csv", "npc-transitions-%lu.jsonl", "TestControl"):
            for encoding in ("ascii", "utf-16le"):
                assert marker.encode(encoding) not in dll, marker
        runtime = plugins / "mesquida-runtime"
        for name in ("hold", "hold-npc"):
            check_controller(runtime, name)
        assert not (runtime / "hold/resources/features.bin").exists()
        print(len(manifest), "manifest entries verified")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    check(parser.parse_args().archive)
