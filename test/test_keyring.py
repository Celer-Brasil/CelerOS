"""Contrato do provisionamento do chaveiro via HostLink. Nao requer placa."""
import importlib.util
from pathlib import Path
import unittest
from unittest.mock import patch

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

spec = importlib.util.spec_from_file_location(
    "celer_keyring", Path(__file__).resolve().parents[1] / "tools" / "keyring.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


class KeyringTest(unittest.TestCase):
    def test_import(self):
        private = ec.generate_private_key(ec.SECP256R1())
        pub = private.public_key().public_bytes(serialization.Encoding.X962,
                                                 serialization.PublicFormat.UncompressedPoint)
        token = "simulado-" + "x" * 140
        files = []

        def ctl(args, text):
            self.assertNotIn(token, " ".join(args))
            if args[-1] == "keyring begin":
                return "KEYRING1 " + pub.hex()
            if args[-1] == "keyring import":
                self.assertFalse(files[0].exists())
                return "KEYRING OK"
            self.assertEqual(args[-1], "/local/keyring.box")
            files.append(Path(args[-2]))
            data = files[0].read_bytes()
            self.assertNotIn(token.encode(), data)
            peer = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), data[:65])
            secret = private.exchange(ec.ECDH(), peer)
            nonce = data[65:77]
            info = b"CelerOS/Keyring/1"
            key = HKDF(hashes.SHA256(), 32, nonce, info).derive(secret)
            plain = AESGCM(key).decrypt(nonce, data[77:], info)
            self.assertEqual(plain.split(b"\0"), [b"teste", b"https://example.org/v1", token.encode()])
            return ""

        with patch.object(tool.subprocess, "check_output", ctl):
            tool.provision("PORT", "teste", "https://example.org/v1", token)

    def test_sem_chaveiro_nao_envia_arquivo(self):
        with patch.object(tool.subprocess, "check_output", return_value="indisponivel") as ctl:
            with self.assertRaises(SystemExit):
                tool.provision("PORT", "openrouter", "", "simulado")
            self.assertEqual(ctl.call_count, 1)


if __name__ == "__main__":
    unittest.main()
