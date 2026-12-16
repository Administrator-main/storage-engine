import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

demo = Path(sys.argv[1]).resolve()
inspector = Path(sys.argv[2]).resolve()


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def run(executable, *args, expected=0):
    result = subprocess.run(
        [str(executable), *map(str, args)],
        capture_output=True,
        text=True
    )

    check(
        result.returncode == expected,
        result.stdout + result.stderr
    )

    return result.stdout.strip()


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)

    for version in [2, 3]:
        path = root / f"v{version}.wal"

        path.write_bytes(
            b"SCWL" + struct.pack("<I", version)
        )

        run(demo, path, "put", "balance", "100")
        run(demo, path, "put", "balance", "200")
        run(demo, path, "put", "project", "StorageCore")
        run(demo, path, "delete", "project")

        check(
            run(demo, path, "get", "balance") == "200",
            "Recovery failed"
        )

        check(
            run(demo, path, "size") == "1",
            "Delete recovery failed"
        )

        check(
            "Status: CLEAN" in run(inspector, path),
            "Inspector validation failed"
        )

        check(
            path.read_bytes()[:8] ==
            b"SCWL" + struct.pack("<I", version),
            "WAL version changed unexpectedly"
        )

        print(f"[PASS] WAL v{version} compatibility")

    default_wal = root / "default.wal"

    run(demo, default_wal, "put", "default", "v3")

    check(
        default_wal.read_bytes()[:8] ==
        b"SCWL" + struct.pack("<I", 3),
        "New WAL must use version 3"
    )

    check(
        run(demo, default_wal, "get", "default") == "v3",
        "Default WAL recovery failed"
    )

    print("[PASS] New WAL defaults to version 3")

    original = (root / "v3.wal").read_bytes()

    offset = 8
    count = 0

    while offset < len(original):
        length, length_crc = struct.unpack_from(
            "<II", original, offset
        )

        length_bytes = original[offset:offset + 4]

        check(
            zlib.crc32(length_bytes) == length_crc,
            "Length CRC32 mismatch"
        )

        payload_start = offset + 8
        payload_end = payload_start + length

        payload = original[payload_start:payload_end]

        payload_crc = struct.unpack_from(
            "<I", original, payload_end
        )[0]

        check(
            zlib.crc32(payload) == payload_crc,
            "Payload CRC32 mismatch"
        )

        offset = payload_end + 4
        count += 1

    check(count == 4, "Incorrect frame count")
    check(offset == len(original), "Incorrect frame boundary")

    print("[PASS] Independent binary frame validation")

    for name, position in [
        ("length", 8),
        ("length_crc", 12),
        ("payload", 16)
    ]:
        corrupted = bytearray(original)
        corrupted[position] ^= 0x01

        path = root / f"corrupted_{name}.wal"
        path.write_bytes(corrupted)

        run(inspector, path, expected=1)

        run(
            demo, path, "put", "unsafe", "write",
            expected=1
        )

        check(
            path.read_bytes() == bytes(corrupted),
            "Corrupted WAL was modified"
        )

        print(f"[PASS] {name} corruption rejected")

    path = root / "truncated.wal"
    path.write_bytes(original[:-1])

    output = run(inspector, path, expected=2)

    check(
        "INCOMPLETE_TAIL" in output,
        "Incomplete tail was not detected"
    )

    run(
        demo, path, "put", "unsafe", "write",
        expected=1
    )

    check(
        path.read_bytes() == original[:-1],
        "Truncated WAL was modified"
    )

    print("[PASS] Incomplete tail detected")
    print("[PASS] Unsafe append prevented")

print("All 9 WAL v3 regression checks passed.")
