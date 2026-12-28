"""Verify local Pico W artifacts without a connected display or network."""
from pathlib import Path
import gzip
import struct
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
build = root / ".pio/build/pico_w"
binary = (build / "firmware.bin").read_bytes()
ota = (build / "firmware.ota").read_bytes()
uf2 = (build / "firmware.uf2").read_bytes()
assert struct.unpack_from("<II", binary, 0x2ff0) == (0x100ff000, 0x101ff000), "Unexpected partition map"
assert len(binary) <= 0xff000
assert (root / "web/index.html").read_bytes() in binary, "Rebuild to include the latest UI"
assert gzip.decompress(ota[256:]) == binary, "Wrong compressed payload"
for offset in range(0, len(uf2), 512):
    assert struct.unpack_from("<II", uf2, offset + 12) == (0x10000000 + offset // 2, 256)
assert b"".join(uf2[n+32:n+288] for n in range(0, len(uf2), 512))[:len(binary)] == binary

with tempfile.TemporaryDirectory() as tmp:
    key = str(root / ".keys/ota.pem")
    public = str(Path(tmp) / "public.pem")
    signature = Path(tmp) / "signature"
    signature.write_bytes(ota[:256])
    subprocess.run(["openssl", "pkey", "-in", key, "-pubout", "-out", public], check=True)
    modulus = subprocess.check_output(["openssl", "rsa", "-in", key, "-modulus", "-noout"])
    assert bytes.fromhex(modulus.decode().strip().split("=")[1]) in binary
    verify = ["openssl", "dgst", "-sha256", "-verify", public, "-signature", str(signature)]
    subprocess.run(verify, input=ota[256:], check=True)
    assert subprocess.run(verify, input=ota[256:-1], capture_output=True).returncode != 0
print(f"Verified flash layout, web UI, UF2, OTA and signature ({len(binary)} bytes raw, {len(ota)} packaged)")
