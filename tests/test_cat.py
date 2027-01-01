import os
import shutil
import socket
import subprocess
import sys
import time

binary = os.path.abspath(sys.argv[1])
with socket.socket() as probe:
    probe.bind(("127.0.0.1", 0))
    port = probe.getsockname()[1]
server = subprocess.Popen([binary, str(port), "--armed-test"])


def connect():
    return socket.create_connection(("127.0.0.1", port), timeout=2)


def exchange(sock, command):
    sock.sendall((command + "\n").encode())
    result = b""
    while not result.endswith(b"\n") or (command.startswith("+") and b"RPRT " not in result):
        chunk = sock.recv(4096)
        if not chunk:
            raise RuntimeError("Unexpected CAT EOF")
        result += chunk
    return result.decode()


try:
    for _ in range(50):
        try:
            first = connect()
            break
        except OSError:
            time.sleep(0.1)
    else:
        raise RuntimeError("CAT server did not start")
    with first, connect() as second:
        assert exchange(first, "f") == "2400060000\n"
        assert exchange(first, "+f") == "get_freq:\nFrequency: 2400060000\nRPRT 0\n"
        assert exchange(first, "F 2400060055.000000") == "RPRT 0\n"
        assert exchange(first, "f") == "2400060055\n"
        assert exchange(first, "F 2400061000") == "RPRT 0\n"
        assert exchange(first, "F 1000000") == "RPRT -1\n"
        for malformed in ["F", "F abc", "F 1e9999", "F nan", "F 2400061000 extra"]:
            assert exchange(first, "T 1") == "RPRT 0\n"
            assert exchange(first, malformed) == "RPRT -1\n"
            assert exchange(first, "t") == "0\n"
        assert exchange(first, "T 1") == "RPRT 0\n"
        assert exchange(second, "T 1") == "RPRT -1\n"
        assert exchange(second, "+T 1") == "set_ptt: 1\nRPRT -1\n"
        first.close()
        for _ in range(30):
            if exchange(second, "t") == "0\n":
                break
            time.sleep(0.1)
        else:
            raise AssertionError("PTT remained set after disconnect")
    rigctl = shutil.which("rigctl")
    if rigctl:
        for command, expected in [(["f"], "2400061000"), (["m"], "USB"),
                                  (["t"], "0"), (["M", "USB", "2400", "m"], "USB")]:
            p = subprocess.run([rigctl, "-m", "2", "-r", f"127.0.0.1:{port}", *command],
                               capture_output=True, text=True, timeout=12, check=True)
            assert expected in p.stdout, p.stdout + p.stderr
    print("CAT tests passed; no radio or audio hardware accessed.")
finally:
    server.terminate()
    server.wait(timeout=5)
