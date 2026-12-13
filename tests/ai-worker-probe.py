"""Probe one resident process without downloading a model."""
import subprocess, sys

def frame(fields):
    data = b''.join(s.encode('utf-8').hex().encode('ascii') + b'\n' for s in fields)
    return str(len(data)).encode('ascii') + b'\n' + data

requests = [['probe','','0'], ['probe','','0'], ['grammar','__sumire_nonexistent_model__.gguf','0','hello','',''], ['probe','','0']]
result = subprocess.run([sys.argv[1], '--worker'], input=b''.join(map(frame, requests)), capture_output=True, timeout=35)
assert result.returncode == 0, (result.returncode, result.stderr)
remaining = result.stdout
for expected in (b'OK\n', b'OK\n', b'ERR\n', b'OK\n'):
    header, remaining = remaining.split(b'\n', 1)
    n = int(header)
    assert remaining[:n] == expected, remaining[:n]
    remaining = remaining[n:]
assert not remaining
print('Resident process: 4/4 responses passed (including missing-model recovery); real GGUF inference not exercised.')
