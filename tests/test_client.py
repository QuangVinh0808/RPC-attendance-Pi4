"""Integration tests using the real framing protocol over loopback TCP."""

import contextlib
import io
import json
from pathlib import Path
import socket
import struct
import tempfile
import threading
import unittest
from unittest.mock import patch

from client.client import RPCError, RPCProtocolError, call_rpc, main
from protocol.protocol import receive_message, send_message


@contextlib.contextmanager
def fake_server(handler, requests=1):
    errors = []
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen()
        listener.settimeout(3)

        def serve():
            try:
                for _ in range(requests):
                    conn, _ = listener.accept()
                    with conn:
                        conn.settimeout(3)
                        handler(conn, receive_message(conn))
            except Exception as exc:
                errors.append(exc)

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        try:
            yield listener.getsockname()[1]
        finally:
            thread.join(4)
            if thread.is_alive():
                raise AssertionError("Mock server did not stop")
            if errors:
                raise errors[0]


class ClientTests(unittest.TestCase):
    def invoke(self, handler, method="getDeviceStatus"):
        with fake_server(handler) as port:
            return call_rpc("127.0.0.1", port, method)

    def test_status_request_and_new_connection_for_every_call(self):
        ids = []

        def handler(conn, request):
            self.assertEqual(set(request), {"id", "method", "params"})
            self.assertEqual(request["params"], {})
            self.assertEqual(request["method"], "getDeviceStatus")
            self.assertIsInstance(request["id"], str)
            ids.append(request["id"])
            send_message(conn, {"id": request["id"], "result": {"face_count": 1}})

        with fake_server(handler, requests=2) as port:
            for _ in range(2):
                self.assertEqual(call_rpc("127.0.0.1", port, "getDeviceStatus"),
                                 {"face_count": 1})
        self.assertNotEqual(ids[0], ids[1])

    def test_fragmented_header_and_payload(self):
        def handler(conn, request):
            payload = json.dumps({"id": request["id"], "result": {"device": "Pi"}}).encode()
            for value in struct.pack("!I", len(payload)) + payload:
                conn.sendall(bytes([value]))
        self.assertEqual(self.invoke(handler), {"device": "Pi"})

    def test_remote_error(self):
        def handler(conn, request):
            send_message(conn, {"id": request["id"], "error": {
                "code": "RPC_FAILED", "message": "Can dung 1 khuon mat"}})
        with self.assertRaises(RPCError) as caught:
            self.invoke(handler, "extractFaceFeature")
        self.assertEqual(caught.exception.code, "RPC_FAILED")

    def test_invalid_envelopes(self):
        for response in ({"id": "wrong", "result": {}}, {"id": None, "result": {}},
                         {}, {"result": {}, "error": {}}, {"error": "bad"},
                         {"error": {"code": 1, "message": "bad"}}, {"result": []}):
            with self.subTest(response=response):
                def handler(conn, request):
                    send_message(conn, {"id": request["id"], **response})
                with self.assertRaises(RPCProtocolError):
                    self.invoke(handler)

    def test_invalid_json_and_non_object(self):
        for payload in (b"{broken", b"[]", b"\xff"):
            with self.subTest(payload=payload):
                def handler(conn, request):
                    conn.sendall(struct.pack("!I", len(payload)) + payload)
                with self.assertRaises(RPCProtocolError):
                    self.invoke(handler)

    def test_invalid_length(self):
        for size in (0, 1024 * 1024 + 1):
            with self.subTest(size=size):
                def handler(conn, request):
                    conn.sendall(struct.pack("!I", size))
                with self.assertRaises(RPCProtocolError):
                    self.invoke(handler)

    def test_premature_disconnect(self):
        def handler(conn, request):
            conn.sendall(struct.pack("!I", 100) + b"{")
        with self.assertRaises(ConnectionError):
            self.invoke(handler)

    def test_timeout(self):
        def handler(conn, request):
            # Wait until the timed-out client closes, without a fixed sleep.
            self.assertEqual(conn.recv(1), b"")
        with fake_server(handler) as port:
            with self.assertRaises(TimeoutError):
                call_rpc("127.0.0.1", port, "getDeviceStatus", timeout=0.1)

    def test_connection_refused(self):
        # Windows/firewall settings may turn a real refusal into a timeout.
        with patch("client.client.socket.create_connection", side_effect=ConnectionRefusedError):
            with self.assertRaises(ConnectionRefusedError):
                call_rpc("127.0.0.1", 5000, "getDeviceStatus", timeout=1)
            with contextlib.redirect_stderr(io.StringIO()) as errors:
                self.assertEqual(main(["--host", "127.0.0.1", "--method", "getDeviceStatus"]), 1)
            self.assertIn("IP, port", errors.getvalue())

    def test_input_validation(self):
        cases = ({"host": " "}, {"port": 0}, {"port": 65536}, {"port": True},
                 {"method": "unknown"}, {"timeout": 0}, {"timeout": float("nan")},
                 {"timeout": float("inf")})
        for changes in cases:
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                call_rpc(**{"host": "127.0.0.1", "port": 5000,
                            "method": "getDeviceStatus", **changes})

    def test_cli_saves_embedding_and_preserves_existing_file(self):
        result = {"model": "sface_2021dec", "dimensions": 3, "embedding": [0.1, 0.2, 0.3]}

        def handler(conn, request):
            self.assertEqual(request["method"], "extractFaceFeature")
            send_message(conn, {"id": request["id"], "result": result})

        with tempfile.TemporaryDirectory() as directory:
            target = Path(directory) / "feature.json"
            with fake_server(handler, requests=2) as port:
                args = ["--host", "127.0.0.1", "--port", str(port), "--method",
                        "extractFaceFeature", "--output", str(target)]
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(main(args), 0)
                self.assertEqual(json.loads(target.read_text(encoding="utf-8")), result)
                before = target.read_bytes()
                with contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(main(args), 1)
                self.assertEqual(target.read_bytes(), before)

    def test_cli_remote_error_returns_failure(self):
        def handler(conn, request):
            send_message(conn, {"id": request["id"], "error": {
                "code": "RPC_FAILED", "message": "No face"}})
        with fake_server(handler) as port, contextlib.redirect_stderr(io.StringIO()) as errors:
            self.assertEqual(main(["--host", "127.0.0.1", "--port", str(port),
                                   "--method", "extractFaceFeature"]), 1)
        self.assertIn("RPC_FAILED", errors.getvalue())

    def test_cli_invalid_arguments(self):
        for extra in (["--port", "65536"], ["--timeout", "nan"], ["--timeout", "0"]):
            with self.subTest(extra=extra), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as caught:
                    main(["--host", "127.0.0.1", "--method", "getDeviceStatus", *extra])
                self.assertEqual(caught.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
