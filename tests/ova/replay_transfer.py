"""Offline replay route and sealed-container regression tests."""
import importlib.util
import io
import json
import tempfile
import unittest
from email.message import Message
from hashlib import sha256
from pathlib import Path
from struct import pack
from zlib import crc32

path = Path(__file__).resolve().parents[2] / "tools/ova/replay_transfer.py"
spec = importlib.util.spec_from_file_location("ova_transfer", path)
service = importlib.util.module_from_spec(spec)
spec.loader.exec_module(service)


def chunk(kind, data):
    return pack("<4sIII", kind, 100, len(data), crc32(data)) + data


class ReplayRoutes(unittest.TestCase):
    def test_ticket_and_media(self):
        token = "a" * 32
        header = pack("<8sIIIIHH64s", b"OVAREP02", 71, 8, 0, 7, 52, 117, b"arena")
        data = (header + pack("<I", crc32(header)) + chunk(b"KEYF", bytes(12)) +
                chunk(b"DONE", pack("<I", 1)))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "current").write_text("11223344", encoding="ascii")
            target = root / f"11223344-7-{token}.ovareplay"
            target.write_bytes(data)
            self.headers = Message()
            self.path = "/ova-transfer/media"
            self.wfile = io.BytesIO()
            self.assertTrue(service.serve_replay(self, [root]))
            self.assertEqual(self.status, 404)
            self.headers["Authorization"] = "Bearer " + token
            self.assertTrue(service.serve_replay(self, [root]))
            self.assertEqual(self.wfile.getvalue(), data)
            self.wfile = io.BytesIO()
            self.path = "/ova-transfer/descriptor"
            self.assertTrue(service.serve_replay(self, [root]))
            self.assertEqual(json.loads(self.wfile.getvalue())["replay"]["sha256"], sha256(data).hexdigest())
            self.path = "/ova-transfer/other"
            self.assertFalse(service.serve_replay(self, [root]))
            for invalid in [data[:-1], data + b"extra", data[::-1], data[:-20] + chunk(b"DONE", pack("<I", 2))]:
                target.write_bytes(invalid)
                for part in ("media", "descriptor"):
                    self.status = None
                    self.path = "/ova-transfer/" + part
                    self.assertTrue(service.serve_replay(self, [root]))
                    self.assertEqual(self.status, 404)

    def send_response(self, code):
        self.status = code

    send_error = send_response

    def send_header(self, name, value):
        pass

    def end_headers(self):
        pass


if __name__ == "__main__":
    unittest.main()
