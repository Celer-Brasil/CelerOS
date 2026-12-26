#!/usr/bin/env python3
"""Verifica o ELF apos o link. Uso: python3 test/check_headless.py build-devkit"""

import json
from pathlib import Path
import re
import subprocess
import sys


def check(build):
    config = json.loads((build / "config/sdkconfig.json").read_text())
    if config["CELEROS_UI"]:
        return

    # O objdump do proprio build mostra tambem a secao de cada simbolo.
    cache = (build / "CMakeCache.txt").read_text()
    objdump = re.search(r"^CMAKE_OBJDUMP:FILEPATH=(.+)$", cache, re.M).group(1)
    symbols = subprocess.check_output(
        [objdump, "-Ct", build / "CelerOS.elf"], text=True
    )

    # O gc-sections ja descartou o runtime inteiro quando o launcher
    # invisivel ficou sem consumidor. Conferir tambem os drivers opcionais.
    required = ["JSBindings::js_launchApp(", "JSBindings::js_installZip(",
                "JSBindings::js_button(", "JSBindings::js_otaStart("]
    for flag, symbol in (
        ("APP_SERVICES", "AppServices::tick("),
        ("USB_HOST", "JSBindings::js_usbListen("),
        ("JS_CAMERA", "JSBindings::js_cameraCapture("),
        ("BLUETOOTH", "JSBindings::js_meshStart("),
    ):
        if config.get("CELEROS_" + flag):
            required.append(symbol)
    errors = ["ausente " + name for name in required if name not in symbols]
    # EXT_RAM_BSS_ATTR vira no-op se faltar a opcao de BSS no sdkconfig.
    if config.get("SPIRAM") and not config.get("SPIRAM_IGNORE_NOTFOUND"):
        external = [line for line in symbols.splitlines() if ".ext_ram.bss" in line]
        buffers = ["s_logRing", "s_logFrame"]
        if config.get("CELEROS_USB_HOST"):
            buffers += ["s_devs", "s_pendRel"]
        for name in buffers:
            if not any(line.endswith("::" + name) for line in external):
                errors.append("fora da PSRAM " + name)
    # O miniz (lgfx_tinfl_*) continua necessario para installZip.
    for name in ("BoardDisplay::StubPanel", "lgfx::v1::LGFX_Device", "lgfx::v1::pixelcopy_t"):
        if name in symbols:
            errors.append("video indevido " + name)
    if errors:
        raise SystemExit(f"{build}: " + ", ".join(errors))
    print(f"{build}: runtime sem tela OK")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
