"""Read Fallout 3's message queue without input, injection, or process writes."""
import argparse
import ctypes
import json
import struct


class Reader:
    def __init__(self, pid):
        self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        self.kernel.OpenProcess.restype = ctypes.c_void_p
        self.kernel.OpenProcess.argtypes = [ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32]
        self.kernel.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                                                  ctypes.c_void_p, ctypes.c_size_t,
                                                  ctypes.POINTER(ctypes.c_size_t)]
        self.kernel.CloseHandle.argtypes = [ctypes.c_void_p]
        self.handle = self.kernel.OpenProcess(0x410, False, pid)  # Query + read only.
        if not self.handle:
            raise ctypes.WinError(ctypes.get_last_error())

    def close(self):
        self.kernel.CloseHandle(self.handle)

    def read(self, address, size):
        if size < 0 or size > 4096 or address < 0x10000 or address + size > 0x100000000:
            raise ValueError("Invalid bounded read")
        data = ctypes.create_string_buffer(size)
        count = ctypes.c_size_t()
        if not self.kernel.ReadProcessMemory(self.handle, address, data, size,
                                             ctypes.byref(count)) or count.value != size:
            raise OSError(ctypes.get_last_error(), f"Cannot read {address:08X}")
        return data.raw

    def uint(self, address):
        return struct.unpack("<I", self.read(address, 4))[0]

    def string(self, address):
        if not address:
            return ""
        data = bytearray()
        while len(data) < 4096:
            chunk = self.read(address, min(64, 4096 - (address & 4095), 4096 - len(data)))
            end = chunk.find(b"\0")
            if end >= 0:
                data.extend(chunk[:end])
                return data.decode("cp1252", errors="replace")
            data.extend(chunk)
            address += len(chunk)
        raise ValueError("Unterminated message string")

    def verify(self):
        if self.read(0x400000, 2) != b"MZ":
            raise ValueError("Unsupported executable base")
        offset = self.uint(0x40003C)
        if offset > 0x1000:
            raise ValueError("Invalid PE offset")
        pe = 0x400000 + offset
        if (self.read(pe, 4) != b"PE\0\0" or self.read(pe + 4, 2) != b"\x4c\x01"
                or self.uint(pe + 8) != 0x4A40F18B
                or self.uint(pe + 24 + 56) != 0xF6C000
                or self.read(0x6698E0, 16) != bytes.fromhex("6aff68f86ac60064a1000000005083ec")):
            raise ValueError("Unsupported or modified Fallout 3 runtime")

    def messages(self):
        self.verify()
        array = self.uint(0xF6B1A0)
        count = self.uint(0xF6B1A4)
        index = self.uint(0x1076CF0)
        if count > 64:
            raise ValueError("Message queue exceeds diagnostic bound")
        result = []
        for i in range(count):
            entry = self.uint(array + i * 4)
            if not entry:
                continue
            result.append({"index": i, "active": i == index, "pointer": f"{entry:08X}",
                           "title": self.string(self.uint(entry + 8)),
                           "message": self.string(self.uint(entry + 12)),
                           "buttons": self.string(self.uint(entry + 20)),
                           "callback": f"{self.uint(entry + 40):08X}",
                           "warning_context": self.uint(entry + 44)})
        if (array, count, index) != (self.uint(0xF6B1A0), self.uint(0xF6B1A4), self.uint(0x1076CF0)):
            raise ValueError("Message queue changed during read; retry")
        return {"queue_count": count, "current_index": index, "messages": result,
                "always_active": bool(self.read(0x107A550, 1)[0]),
                "background_mouse": bool(self.read(0x11795E4, 1)[0]),
                "visible_menu_ids": [1001 + i for i, value in enumerate(self.read(0x11797C4, 60)) if value]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pid", required=True, type=int)
    args = parser.parse_args()
    reader = None
    try:
        reader = Reader(args.pid)
        result = reader.messages()
        result["pid"] = args.pid
        print(json.dumps(result, indent=2, ensure_ascii=True))
    except (OSError, ValueError) as error:
        parser.exit(1, f"Menu probe failed: {error}\n")
    finally:
        if reader:
            reader.close()


if __name__ == "__main__":
    main()
