from pathlib import Path
import subprocess
import tempfile
import hashlib
import sys

demo = Path(sys.argv[1]).resolve()
inspector = Path(sys.argv[2]).resolve()

def check(condition, message):
    if not condition:
        raise AssertionError(message)

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def inspect(path, expected_code, expected_text):
    before = digest(path)

    result = subprocess.run(
        [str(inspector), str(path)],
        capture_output=True,
        text=True,
        timeout=10,
    )

    output = result.stdout + result.stderr

    check(
        result.returncode == expected_code,
        f"Unexpected exit code: {output}"
    )

    check(
        expected_text in output,
        f"Unexpected output: {output}"
    )

    check(
        before == digest(path),
        "Inspector modified the WAL"
    )

    return output

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    normal = root / "normal.wal"

    # Explicit legacy v2 fixture
    normal.write_bytes(b"SCWL\x02\x00\x00\x00")

    for key, value in [
        ("a", "100"),
        ("b", "200"),
        ("c", "300"),
    ]:
        subprocess.run(
            [str(demo), str(normal), "put", key, value],
            check=True,
            capture_output=True,
            timeout=10,
        )

    data = normal.read_bytes()

    check(len(data) == 59, "Wrong WAL size")

    output = inspect(normal, 0, "Status: CLEAN")
    check("Valid records: 3" in output, "Wrong count")
    check("Last valid offset: 59" in output, "Wrong offset")
    print("[PASS] Clean WAL")

    truncated = root / "truncated.wal"
    truncated.write_bytes(data[:-6])

    output = inspect(
        truncated, 2, "Status: INCOMPLETE_TAIL"
    )

    check("Valid records: 2" in output, "Wrong count")
    check("Last valid offset: 42" in output, "Wrong offset")
    check("Unverified bytes: 11" in output, "Wrong tail size")
    print("[PASS] Incomplete tail")

    corrupted = root / "corrupted.wal"
    damaged = bytearray(data)
    damaged[35] ^= 1
    corrupted.write_bytes(damaged)

    inspect(corrupted, 1, "WAL checksum mismatch")
    print("[PASS] Middle record corruption")

    invalid_magic = root / "invalid-magic.wal"
    invalid_magic.write_bytes(b"FAIL" + data[4:])

    inspect(invalid_magic, 1, "Status: REJECTED")
    print("[PASS] Invalid magic number")

    invalid_version = root / "invalid-version.wal"
    invalid_version.write_bytes(
        data[:4] + b"\xFF\x00\x00\x00" + data[8:]
    )

    inspect(invalid_version, 1, "Status: REJECTED")
    print("[PASS] Unsupported version")

    partial_header = root / "partial-header.wal"
    partial_header.write_bytes(data[:5])

    inspect(partial_header, 1, "Status: REJECTED")
    print("[PASS] Incomplete file header")

    check(normal.read_bytes() == data, "Original WAL changed")
    print("[PASS] Original WAL preserved")

print("All 7 WAL inspector checks passed.")
