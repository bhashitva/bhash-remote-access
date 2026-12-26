"""Windows loopback regression tests; never use a real desktop or paired keys."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
HOME_PORT = 43589
VIEWER_PORT = 43590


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


def expect_no_desktop(desktop):
    desktop.settimeout(.5)
    try:
        client, _ = desktop.accept()
        client.close()
        raise AssertionError("Unexpected connection to the desktop fixture")
    except socket.timeout:
        pass
    finally:
        desktop.settimeout(30)


def expect_closed(sock, allow_reset=False):
    try:
        assert sock.recv(1) == b"", "Expected EOF"
    except ConnectionResetError:
        if not allow_reset:
            raise


def check_vps_only(tmp):
    """Reject direct addresses before reading credentials or opening a socket."""
    binary = ROOT / "build/out/remote.exe"
    for role in ("home", "laptop"):
        for address in ("100.64.0.1", "192.168.1.1", "0.0.0.0", "127.0.0.2", "127.0.0.1:3390"):
            result = subprocess.run([str(binary), role, address], cwd=tmp, capture_output=True, timeout=5)
            assert result.returncode == 1 and b"Usage:" in result.stderr, (role, address, result.stderr)
        # Existing startup tasks may still supply the exact loopback argument.
        legacy = "127.0.0.1" if role == "home" else "127.0.0.1:43490"
        for args in ([role], [role, legacy]):
            result = subprocess.run([str(binary), *args], cwd=tmp, capture_output=True, timeout=5)
            assert result.returncode == 1 and b"missing device credentials" in result.stderr

    launcher = ROOT / "scripts/connect.ps1"
    for args in (["-Mode", "direct"], ["-HomeAddress", "100.64.0.1"]):
        result = subprocess.run(["pwsh", "-NoProfile", "-File", str(launcher), *args],
                                cwd=tmp, capture_output=True, timeout=10)
        assert result.returncode != 0 and args[0][1:].encode() in result.stderr
    print("Only VPS loopback endpoints accepted, including existing startup commands.")


def main():
    binary = ROOT / "build/out/remote-test.exe"
    assert binary.is_file(), "Build the test executable first"
    with tempfile.TemporaryDirectory() as tmp, socket.socket() as desktop:
        check_vps_only(tmp)
        root = Path(tmp) / "pair"
        subprocess.run(["pwsh", "-NoProfile", "-File", str(ROOT / "scripts/pair.ps1"),
                        "-Destination", str(root)], check=True)
        desktop.bind(("127.0.0.1", 43390))
        desktop.listen()
        desktop.settimeout(30)
        processes = []

        def start(role, suffix=""):
            log = Path(tmp) / f"{role}{suffix}.log"
            with log.open("wb") as output:
                child = subprocess.Popen([str(binary), role], cwd=root / role,
                                         stdout=output, stderr=subprocess.STDOUT)
            processes.append((child, log))
            return child, log

        def wait_log(agent, message, count=1):
            child, log = agent
            deadline = time.monotonic() + 30
            while time.monotonic() < deadline:
                output = log.read_text(encoding="utf-8", errors="replace")
                if child.poll() is not None:
                    raise AssertionError(f"Listener unexpectedly exited: {child.returncode}\n{output}")
                if output.count(message) >= count:
                    return
                time.sleep(.05)
            raise AssertionError(f"Missing log message {message!r}\n{output}")

        def stop(agent):
            child, _ = agent
            if child.poll() is None:
                child.terminate()
                child.wait(15)

        try:
            pin = root / "home" / "peer.sha256"
            original = pin.read_bytes()
            pin.write_bytes(bytes(32))
            home = start("home", "-wrong-pin")
            laptop = start("laptop")
            wait_log(home, "Waiting for laptop.")
            wait_log(laptop, "Connect Remote Desktop")

            # Invalid relay preface and empty viewer probes must not consume the listeners.
            with connect(HOME_PORT) as bad:
                bad.sendall(b"invalid handshake")
            for _ in range(3):
                with connect(VIEWER_PORT):
                    pass
            wait_log(laptop, "Viewer disconnected or sent no data", 3)
            expect_no_desktop(desktop)

            # A failed authentication must not consume the laptop listener either.
            with connect(VIEWER_PORT) as viewer:
                viewer.sendall(b"unauthorized")
                expect_closed(viewer, allow_reset=True)
            wait_log(home, "Peer certificate pin mismatch.")
            wait_log(laptop, "Laptop Bhash tunnel #1 failed")
            expect_no_desktop(desktop)
            stop(home)
            pin.write_bytes(original)
            home = start("home", "-correct-pin")
            wait_log(home, "Waiting for laptop.")
            print("Empty probes ignored; wrong certificate pin rejected; laptop still running.")

            # A viewer can reset its socket after negotiation, then reconnect immediately.
            # The relay must send close_notify rather than leaving the home side at EOF.
            with connect(VIEWER_PORT) as viewer:
                viewer.sendall(b"first")
                with desktop.accept()[0] as rdp:
                    rdp.settimeout(10)
                    assert receive(rdp, 5) == b"first"
                    rdp.sendall(b"reply")
                    assert receive(viewer, 5) == b"reply"
                    viewer.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("HH", 1, 0))
                    viewer.close()
                    with connect(VIEWER_PORT) as retry:
                        retry.sendall(b"retry")
                        expect_closed(rdp)
                        with desktop.accept()[0] as rdp2:
                            rdp2.settimeout(10)
                            assert receive(rdp2, 5) == b"retry"
                            rdp2.sendall(b"ready")
                            assert receive(retry, 5) == b"ready"
                            retry.shutdown(socket.SHUT_WR)
                            expect_closed(rdp2)
                            expect_closed(retry)
            wait_log(laptop, "Bhash tunnel #2 connected. Windows sign-in happens in Remote Desktop.")
            wait_log(laptop, "Bhash tunnel #2 closed.")
            wait_log(laptop, "Bhash tunnel #3 closed.")
            wait_log(home, "Bhash tunnel #1 connected. Windows RDP is reachable.")
            wait_log(home, "Bhash tunnel #1 closed.")
            wait_log(home, "Bhash tunnel #2 closed.")
            assert "failed (" not in home[1].read_text()
            assert laptop[1].read_text().count("Laptop Bhash tunnel #") == 1
            assert "Authenticated desktop session established" not in laptop[1].read_text()
            assert laptop[1].read_text().count("Connect Remote Desktop") == 1
            print("Viewer reset closed TLS cleanly; immediate retry succeeded.")

            # The exact same laptop process is reused, including after a rejected pin.
            for index, size in enumerate((1, 65537, 1048576, 2097152), 1):
                with connect(VIEWER_PORT) as viewer:
                    data = os.urandom(size)
                    reply = os.urandom(size)
                    # RDP is client-initiated; the first byte opens the remote session.
                    viewer.sendall(data[:1])
                    with desktop.accept()[0] as rdp:
                        viewer.settimeout(20)
                        rdp.settimeout(20)
                        for peer in (viewer, rdp):
                            peer.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 32768)
                            peer.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 32768)
                        with ThreadPoolExecutor(max_workers=4) as pool:
                            futures = (
                                pool.submit(viewer.sendall, data[1:]),
                                pool.submit(rdp.sendall, reply),
                                pool.submit(receive, rdp, size),
                                pool.submit(receive, viewer, size),
                            )
                            assert futures[2].result(30) == data
                            assert futures[3].result(30) == reply
                            futures[0].result(30)
                            futures[1].result(30)
                        # Alternate initiating a graceful shutdown from either side.
                        initiator, other = (viewer, rdp) if index % 2 else (rdp, viewer)
                        initiator.shutdown(socket.SHUT_WR)
                        expect_closed(other)
                        expect_closed(initiator)
                wait_log(laptop, f"Bhash tunnel #{index + 3} closed.")
                wait_log(home, f"Bhash tunnel #{index + 2} closed.")
                print(f"Passed {size} simultaneous bytes each way and graceful shutdown.")

            with connect(VIEWER_PORT):
                pass
            wait_log(laptop, "Viewer disconnected or sent no data", 4)
            expect_no_desktop(desktop)
            assert laptop[0].poll() is None and home[0].poll() is None
            print("Both session listeners remain available after every attempt.")
        finally:
            for agent in processes:
                stop(agent)
            for _, log in processes:
                print(f"--- {log.name} ---")
                print(log.read_text(encoding="utf-8", errors="replace"))


if __name__ == "__main__":
    main()
