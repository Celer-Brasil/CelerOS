#!/usr/bin/env python3
"""Grava um token por nome no chaveiro do aparelho (API 66).

Exemplos (requer cryptography e pyserial):
  python3 tools/keyring.py -p /dev/ttyUSB0 openrouter
  python3 tools/keyring.py -p IP:5555 clima https://api.example.org/tempo

Prefira USB. O envelope protege contra escuta passiva, mas nao autentica
o aparelho numa rede hostil. O token so entra pelo prompt sem eco.
"""
import argparse
import getpass
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import warnings

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF


def seal(public, name, url, token):
    info = b"CelerOS/Keyring/1"
    private = ec.generate_private_key(ec.SECP256R1())
    peer = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), public)
    nonce = os.urandom(12)
    key = HKDF(hashes.SHA256(), 32, nonce, info).derive(private.exchange(ec.ECDH(), peer))
    data = b"\0".join(s.encode("ascii") for s in (name, url, token))
    pub = private.public_key().public_bytes(serialization.Encoding.X962,
                                            serialization.PublicFormat.UncompressedPoint)
    return pub + nonce + AESGCM(key).encrypt(nonce, data, info)


def provision(port, name, url, token):
    def ctl(*args):
        command = [sys.executable, str(Path(__file__).with_name("celerctl.py")), "-p", port]
        return subprocess.check_output(command + list(args), text=True)

    match = re.search(r"KEYRING1 ([a-f0-9]{130})", ctl("shell", "keyring begin"))
    if not match:
        raise SystemExit("Chaveiro indisponivel (requer API 66).")
    box = seal(bytes.fromhex(match[1]), name, url, token)
    with tempfile.NamedTemporaryFile() as tmp:
        tmp.write(box)
        tmp.flush()
        ctl("push", tmp.name, "/local/keyring.box")
    if "KEYRING OK" not in ctl("shell", "keyring import"):
        raise SystemExit("Falha ao importar o token.")
    print("Token gravado no chaveiro.")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("-p", "--port", required=True)
    p.add_argument("name")
    p.add_argument("url", nargs="?", default="")
    a = p.parse_args()
    if not re.fullmatch(r"[a-z0-9-][a-z0-9_-]{0,14}", a.name):
        p.error("nome invalido (1-15 letras minusculas, numeros, - ou _)")
    if a.name in ("openrouter", "deepseek"):
        if a.url:
            p.error("provedor com URL fixa")
    elif not re.fullmatch(r"https://[\w.-]+/[!-~]*", a.url, re.ASCII) or len(a.url) > 191:
        p.error("informe a URL HTTPS completa, com caminho e sem credenciais")
    if not sys.stdin.isatty():
        p.error("use um terminal para digitar o token sem eco")
    with warnings.catch_warnings():
        warnings.simplefilter("error", getpass.GetPassWarning)
        token = getpass.getpass("Token: ")
    if not re.fullmatch(r"[!-~]{1,255}", token):
        p.error("token invalido (1-255 caracteres ASCII sem espacos)")
    provision(a.port, a.name, a.url, token)


if __name__ == "__main__":
    main()
