"""Check the OTA multipart request without rebooting a Pico."""
import unittest
from unittest.mock import patch

from scripts import upload


class UploadTests(unittest.TestCase):
    @patch.object(upload.http.client, "HTTPConnection")
    def test_signed_package_needs_no_credentials(self, connect):
        http = connect.return_value
        http.getresponse.return_value.status = 200
        image = bytes(range(256)) * 150
        upload.send("vfdash.local", image)
        http.putrequest.assert_called_once_with("POST", "/api/update")
        headers = dict(call.args for call in http.putheader.call_args_list)
        self.assertEqual(set(headers), {"Content-Type", "Content-Length", "X-VFDash-Size"})
        self.assertEqual(int(headers["X-VFDash-Size"]), len(image))
        prefix = http.endheaders.call_args.args[0]
        data = b"".join(call.args[0] for call in http.send.call_args_list)
        self.assertEqual(int(headers["Content-Length"]), len(prefix) + len(data))
        self.assertEqual(data[:len(image)], image)
        http.close.assert_called_once()
