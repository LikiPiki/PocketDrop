"""Loopback integration tests against the same server as the reader uses."""
import http.client
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import unittest
from urllib.parse import quote, urlsplit


class ServerCase(unittest.TestCase):
    host = os.environ.get("DROP_HOST", "build/pocketdrop")

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.addCleanup(self.stop)
        self.root = Path(temp.name)
        self.inbox = self.root / "Books/Inbox"
        self.launch()

    def launch(self, port=0):
        self.proc = subprocess.Popen([self.host, self.root, str(port)],
                                     stdout=subprocess.PIPE, text=True)
        self.url = urlsplit(self.proc.stdout.readline().strip())
        self.assertEqual(self.url.hostname, "127.0.0.1")
        self.assertNotEqual(self.url.port, 80)
        self.pin = self.url.fragment
        self.assertRegex(self.pin, r"^[0-9]{6}$")
        status, token = self.http("/pair", {"X-PIN": self.pin})
        self.assertEqual(status, 200)
        self.auth = "Bearer " + token.decode()

    def stop(self):
        self.proc.terminate()
        self.assertEqual(self.proc.wait(timeout=2), 0)
        self.proc.stdout.close()

    def http(self, path, headers=None, body=b""):
        conn = http.client.HTTPConnection(self.url.netloc, timeout=4)
        try:
            conn.request("GET" if path == "/" else "POST", path, body=body, headers=headers or {})
            res = conn.getresponse()
            return res.status, res.read()
        finally:
            conn.close()

    def upload(self, name, data=b"book", **headers):
        return self.http("/upload", {"Authorization": self.auth, "X-Book-Name": quote(name),
                                     **headers}, data)[0]

    def connect(self):
        client = socket.create_connection((self.url.hostname, self.url.port or 80), timeout=3)
        self.addCleanup(client.close)
        return client

    def partial(self, name="partial.pdf"):
        sock = self.connect()
        header = (f"POST /upload HTTP/1.1\r\nHost: {self.url.netloc}\r\n"
                  f"Authorization: {self.auth}\r\nX-Book-Name: {name}\r\nContent-Length: 8\r\n\r\n")
        sock.sendall(header[:22].encode())
        sock.sendall(header[22:].encode() + b"1234")
        self.wait_temp(True)
        return sock

    def wait_temp(self, exists):
        deadline = time.monotonic() + 2
        while bool(list(self.inbox.glob("*.part"))) != exists:
            if time.monotonic() >= deadline:
                self.fail(f"unexpected contents: {list(self.inbox.iterdir())}")
            time.sleep(.01)


class IdleTimeout(ServerCase):
    host = os.environ.get("DROP_IDLE_HOST", "build/idle-test")

    def test_long_upload_then_idle(self):
        # A three-second idle limit must not cut off a four-second transfer.
        sock = self.partial()
        for chunk in (b"5", b"6", b"7", b"8"):
            time.sleep(1)
            sock.sendall(chunk)
        self.assertIn(b"201", sock.recv(256))
        self.assertEqual((self.inbox / "partial.pdf").read_bytes(), b"12345678")
        self.assertEqual(self.http("/")[0], 200)
        self.assertEqual(self.proc.wait(timeout=5), 0)
        with self.assertRaises(OSError):
            self.connect()


class Transfer(ServerCase):
    def test_http_port(self):
        self.stop()
        # Low ports may be privileged on the host running the tests.
        with socket.socket() as probe:
            probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                probe.bind(("127.0.0.1", 80))
                probe.listen()
                available = True
            except OSError:
                available = False
        self.launch(80)
        self.assertEqual(self.url.port is None, available)
        self.assertEqual(self.upload("book.epub", Origin=f"http://{self.url.netloc}"), 201)
        for host in ["127.0.0.1", "127.0.0.1:80"]:
            self.assertEqual(self.http("/", {"Host": host})[0], 200 if available else 403)
            self.assertEqual(self.http("/", {"Origin": f"http://{host}"})[0], 200 if available else 403)
        self.assertEqual(self.http("/", {"Host": "127.0.0.1:81"})[0], 403)
        self.assertEqual(self.http("/", {"Origin": "http://127.0.0.1:81"})[0], 403)

    def test_busy_port(self):
        self.stop()
        with socket.socket() as busy:
            busy.bind(("127.0.0.1", 0))
            busy.listen()
            port = busy.getsockname()[1]
            self.launch(port)
            self.assertIsNotNone(self.url.port)
            self.assertNotEqual(self.url.port, port)
            self.assertEqual(self.http("/", {"Host": f"127.0.0.1:{port}"})[0], 403)
            self.assertEqual(self.upload("book.epub", Origin=f"http://{self.url.netloc}"), 201)

    def test_batch_and_unicode(self):
        self.connect()  # Browser speculative connection must not block other requests.
        data = bytes(range(256)) * 8201
        for name in ["Лев Толстой — Война и мир.epub", "Лёд + 10%.FB2.ZIP", "書.pdf",
                     "книга.fb2", "Atlas.djvu", "Read.MOBI", "Test.txt"]:
            self.assertEqual(self.upload(name, data), 201)
            self.assertEqual((self.inbox / name).read_bytes(), data)
        self.assertEqual(self.upload("Test.txt"), 409)
        self.assertEqual((self.inbox / "Test.txt").read_bytes(), data)
        self.assertEqual(len(list(self.inbox.iterdir())), 7)

    def test_no_overwrite_at_commit(self):
        sock = self.partial("race.pdf")
        target = self.inbox / "race.pdf"
        target.write_bytes(b"keep")
        sock.sendall(b"5678")
        self.assertIn(b"409", sock.recv(256))
        self.assertEqual(target.read_bytes(), b"keep")
        self.wait_temp(False)

    def test_interrupted_fat_publication(self):
        self.stop()
        # A crash can happen before or after creating the destination slot.
        (self.inbox / ".pd-Чтение 100%.fb2.ready").write_bytes(b"complete")
        (self.inbox / ".pd-second.pdf.ready").write_bytes(b"recovered")
        (self.inbox / "second.pdf").touch()
        (self.inbox / "Recovered-1-second.pdf").write_bytes(b"original")
        (self.inbox / ".pd-bad.app.ready").write_bytes(b"ignored")
        (self.inbox / ".pocketdrop-interrupted.part").write_bytes(b"partial")
        self.launch()
        self.assertEqual((self.inbox / "Чтение 100%.fb2").read_bytes(), b"complete")
        self.assertEqual((self.inbox / "Recovered-2-second.pdf").read_bytes(), b"recovered")
        self.assertEqual((self.inbox / "Recovered-1-second.pdf").read_bytes(), b"original")
        self.assertEqual((self.inbox / "second.pdf").stat().st_size, 0)
        self.assertFalse((self.inbox / "bad.app").exists())
        self.assertTrue((self.inbox / ".pocketdrop-interrupted.part").exists())
        self.assertEqual(self.upload("second.pdf"), 409)

    def test_disconnect_busy_and_stop(self):
        self.assertEqual(self.upload("good.epub"), 201)
        sock = self.partial()
        self.assertFalse((self.inbox / "partial.pdf").exists())
        self.assertEqual(self.upload("other.pdf"), 503)
        sock.close()
        self.wait_temp(False)
        self.partial()
        self.stop()
        self.assertEqual(list(self.inbox.iterdir()), [self.inbox / "good.epub"])
        self.assertEqual((self.inbox / "good.epub").read_bytes(), b"book")
        with self.assertRaises(OSError):
            self.connect()
        old = self.auth
        self.launch()
        self.assertEqual(self.upload("new.pdf", Authorization=old), 401)

    def test_session_and_origin(self):
        status, html = self.http("/")
        self.assertEqual(status, 200)
        self.assertIn(b"PocketDrop", html)
        self.assertNotIn(self.auth.encode(), html)
        self.assertEqual(self.http("/", {"Host": "invalid.local"})[0], 403)
        self.assertEqual(self.http("/pair", {"X-PIN": self.pin, "Origin": "http://example.org"})[0], 403)
        self.assertEqual(self.upload("test.fb2", Authorization=""), 401)
        self.assertEqual(self.upload("test.fb2", Origin="null"), 403)
        for expected in [401, 401, 401, 401, 429]:
            self.assertEqual(self.http("/pair", {"X-PIN": "wrong"})[0], expected)
        self.assertEqual(self.http("/pair", {"X-PIN": self.pin})[0], 429)
        self.assertEqual(list(self.inbox.iterdir()), [])

    def test_limits_and_names(self):
        for encoded in ["../bad.pdf", "foo%2Fbad.epub", "a%5Cb.txt", ".book.fb2", "bad%00.txt",
                        "%f0%82%82%ac.pdf", "bad%e2%80%ae.pdf", "nul.pdf", "LPT1.txt", "a:1.pdf",
                        "bad%.epub", "book.zip", "some.app", "a"*240 + ".epub"]:
            self.assertEqual(self.upload("", **{"X-Book-Name": encoded}), 422, encoded)
        self.assertEqual(self.upload("blank.pdf", b""), 422)
        for line, expected in [
            ("Content-Length: 536870913", 413), ("Content-Length: 99999999999999999999999", 413),
            ("Content-Length: -3", 400), ("Content-Length: 3\r\nContent-Length: 5", 400),
            ("Transfer-Encoding: chunked", 400), ("X-Test: one\r\n two", 400), ("X-Test: a", 411),
            ("X-Long: " + "x"*9000, 400)
        ]:
            with self.connect() as sock:
                sock.sendall((f"POST /upload HTTP/1.1\r\nHost: {self.url.netloc}\r\nAuthorization: {self.auth}\r\n"
                              f"X-Book-Name: file.pdf\r\n{line}\r\n\r\n").encode())
                self.assertEqual(int(sock.recv(256).split()[1]), expected)
        self.assertEqual(list(self.inbox.iterdir()), [])

    def test_symlink_is_not_followed(self):
        original = self.root / "original.txt"
        original.write_bytes(b"keep")
        (self.inbox / "link.txt").symlink_to(original)
        self.assertEqual(self.upload("link.txt"), 409)
        self.assertEqual(original.read_bytes(), b"keep")


if __name__ == "__main__":
    unittest.main(verbosity=2)
