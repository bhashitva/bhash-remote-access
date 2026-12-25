"""Exercise the Windows binaries against a loopback-only desktop fixture."""
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import threading


def connect(port):
    for _ in range(1200):
        try:
            return socket.create_connection(("127.0.0.1", port), timeout=30)
        except ConnectionRefusedError:
            time.sleep(.05)
    raise RuntimeError(f"Listener missing on {port}")


def receive(sock, size):
    result = bytearray()
    while len(result) < size:
        block = sock.recv(size - len(result))
        if not block:
            raise EOFError(f"Connection closed after {len(result)} bytes")
        result.extend(block)
    return result


def main():
    binary = Path("build/remote-test.exe").resolve()
    with tempfile.TemporaryDirectory() as tmp, socket.socket() as desktop:
        root = Path(tmp) / "pair"
        subprocess.run(["pwsh", "-NoProfile", "-File", "pair.ps1", "-Destination", str(root)], check=True)
        desktop.bind(("127.0.0.1", 43390))
        desktop.listen()
        desktop.settimeout(20)

        def start(role):
            return subprocess.Popen([str(binary), role, "127.0.0.1"], cwd=root / role)

        pin = root / "home" / "peer.sha256"
        original = pin.read_bytes()
        pin.write_bytes(bytes(32))
        home = start("home")
        try:
            with connect(43489) as bad:
                bad.sendall(b"invalid handshake")
            laptop = start("laptop")
            with connect(43389) as viewer:
                viewer.sendall(b"unauthorized")
                try:
                    assert viewer.recv(1) == b""
                except ConnectionResetError:
                    pass
            assert laptop.wait(30) != 0
            desktop.settimeout(.3)
            try:
                desktop.accept()
                raise AssertionError("An unpinned client reached the desktop")
            except socket.timeout:
                print("Wrong certificate pin rejected.")
            home.terminate()
            home.wait()
            pin.write_bytes(original)
            desktop.settimeout(20)
            home = start("home")
            with connect(43489):
                pass
            for size in (1, 65537, 1048576):
                laptop = start("laptop")
                with connect(43389) as viewer, desktop.accept()[0] as rdp:
                    rdp.settimeout(8)
                    data = os.urandom(size)
                    reply = os.urandom(size)
                    thread = threading.Thread(target=viewer.sendall, args=(data,))
                    thread.start()
                    assert receive(rdp, size) == data
                    thread.join()
                    rdp.sendall(reply)
                    assert receive(viewer, size) == reply
                assert laptop.wait(30) == 0
                print(f"Passed {size} bytes in each direction.")
        finally:
            home.terminate()
            home.wait()
            if 'laptop' in locals() and laptop.poll() is None:
                laptop.terminate()
                laptop.wait()


if __name__ == "__main__":
    main()
