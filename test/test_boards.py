#!/usr/bin/env python3
"""Testes do manifest de placas (host, sem build).

    python3 test/test_boards.py -v

Cobre os parsers do gen_boards.py (matrix do CI, flash_data.sh, CMake,
sdkconfig) e roda o validador na arvore real. Um caso negativo monta uma
arvore minima para garantir que o validador nao e um no-op.
"""

import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import factory_data as F  # noqa: E402
import gen_boards as G  # noqa: E402
import size_report as S  # noqa: E402


class ParsersTest(unittest.TestCase):
    def test_matrix(self):
        text = """
        include:
          - board: smartdisplay
            target: esp32s3
          - board: cyd
            target: esp32
        """
        self.assertEqual(
            G.matrix_boards(text), {"smartdisplay": "esp32s3", "cyd": "esp32"}
        )

    def test_flash_data_ignora_porta_e_catch_all(self):
        text = """
case "$BOARD" in
  spotpear-dog|waveshare-watch) DEFAULT_PORT="/dev/ttyACM0" ;;
  *)            DEFAULT_PORT="/dev/ttyUSB0" ;;
esac

case "$BOARD" in
  smartdisplay|spotpear-dog) PART_CSV="partitions_16MB.csv" ;;
  cyd|cyd-vspi|devkit) PART_CSV="partitions_4MB.csv" ;;
  *) echo "board invalida"; exit 1 ;;
esac
"""
        self.assertEqual(
            G.flash_data_boards(text),
            {
                "smartdisplay": "partitions_16MB.csv",
                "spotpear-dog": "partitions_16MB.csv",
                "cyd": "partitions_4MB.csv",
                "cyd-vspi": "partitions_4MB.csv",
                "devkit": "partitions_4MB.csv",
            },
        )

    def test_cmake(self):
        text = """
if(CELEROS_BOARD STREQUAL "smartdisplay")
elseif(CELEROS_BOARD STREQUAL "esp32-cam")
else()
endif()
"""
        self.assertEqual(G.cmake_boards(text), {"smartdisplay", "esp32-cam"})

    def test_flashsize(self):
        self.assertEqual(
            G.sdkconfig_flash_mb("CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y\n"), 16
        )
        self.assertIsNone(G.sdkconfig_flash_mb("CONFIG_SPIRAM=y\n"))

    def test_psram(self):
        self.assertEqual(G.sdkconfig_psram("CONFIG_SPIRAM=y\n"), "?")
        self.assertEqual(
            G.sdkconfig_psram("CONFIG_SPIRAM=y\nCONFIG_SPIRAM_MODE_OCT=y\n"), "octal"
        )
        self.assertEqual(
            G.sdkconfig_psram("CONFIG_SPIRAM=y\nCONFIG_SPIRAM_MODE_QUAD=y\n"), "quad"
        )
        self.assertEqual(G.sdkconfig_psram("CONFIG_SPIRAM_MODE_OCT=y\n"), "none")

    def test_stamp(self):
        # carimbo do 6dcc17df: com e sem aspas, e ausencia
        self.assertEqual(
            G.sdkconfig_stamp('CONFIG_CELEROS_SDKCONFIG_BOARD="cyd"\n'), "cyd"
        )
        self.assertEqual(
            G.sdkconfig_stamp("CONFIG_CELEROS_SDKCONFIG_BOARD=waveshare-watch\n"),
            "waveshare-watch",
        )
        self.assertIsNone(G.sdkconfig_stamp("CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y\n"))


class FactoryTest(unittest.TestCase):
    def test_imagem_minima_por_placa(self):
        base = {"Settings", "App Store", "WiFi", "Nucleo"}
        display = base | {"Installer", "Web Server", "Controle BT"}
        expected = {
            "smartdisplay": display,
            "guition-s31": display,
            "cyd": base | {"Installer"},
            "cyd-vspi": base,
            "spotpear-dog": base | {"Dog Face", "Web Server"},
            "waveshare-watch": base | {"Installer", "Controle BT", "Watchface",
                                      "Celular", "Alarmes", "Timer"},
            "devkit": set(),
            "devkit-s3": {"USB HID"},
            "esp32-cam": set(),
        }
        self.assertEqual(set(expected), set(G.load()))
        for board, apps in expected.items():
            with self.subTest(board=board), tempfile.TemporaryDirectory() as tmp:
                stage = Path(tmp)
                F.stage_data(board, stage)
                self.assertEqual({p.name for p in (stage / "apps").glob("*")}, apps)
                modules, icons = set(), set()
                for name in apps:
                    app = stage / "apps" / name
                    meta = json.loads((app / "app.json").read_text())
                    for field in ("main", "service"):
                        if field in meta:
                            self.assertTrue((app / meta[field]).is_file())
                    if meta.get("icon") and not (app / "icon.png").exists():
                        icons.add(meta["icon"] + ".png")
                    if meta.get("deps"):
                        deps = json.loads((app / "deps.json").read_text())
                        self.assertTrue(meta["deps"].keys() <= deps.keys())
                        modules.update(stage / "modules" / k / v / (k + ".js") for k, v in deps.items())
                self.assertEqual(set(stage.glob("modules/**/*.js")), modules)
                self.assertEqual({p.name for p in stage.glob("icons/*")}, icons)
                self.assertFalse(any(p.name in {"AGENTS.md", "test.js", ".dev"}
                                     for p in stage.rglob("*")))

    def test_overlay_privado_resolve_modulos_sem_trazer_apps_opcionais(self):
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp) / "stage"
            stage.mkdir()
            extra = Path(tmp) / "extra"
            app = extra / "apps" / "Teste"
            app.mkdir(parents=True)
            (app / "app.json").write_text('{"deps":{"celeros.app":"^1.0.0"}}')
            (app / "main.js").write_text("System.exitApp();")
            (app / "deps.json").write_bytes((ROOT / "data/apps/Nucleo/deps.json").read_bytes())
            (extra / "config.txt").write_text("ok")
            F.stage_data("devkit", stage, private=extra)
            self.assertEqual((stage / "config.txt").read_text(), "ok")
            self.assertEqual([p.name for p in stage.glob("apps/*")], ["Teste"])
            self.assertTrue(list(stage.glob("modules/celeros.app/*/celeros.app.js")))

    def test_falha_em_vez_de_gerar_imagem_incompleta(self):
        for apps in (None, ["../"], ["Inexistente"], ["Settings", "Settings"]):
            with self.subTest(apps=apps), self.assertRaises(ValueError):
                G.factory_apps(ROOT, "smartdisplay", {"factory_apps": apps})
        with tempfile.TemporaryDirectory() as tmp:
            private = Path(tmp) / "extra"
            app = private / "apps" / "Settings"
            app.mkdir(parents=True)
            (app / "deps.json").write_text("{}")
            stage = Path(tmp) / "stage"
            stage.mkdir()
            with self.assertRaisesRegex(ValueError, "deps.json"):
                F.stage_data("smartdisplay", stage, private=private)


class ManifestTest(unittest.TestCase):
    def test_arvore_real_consistente(self):
        self.assertEqual(G.validate(ROOT), [])

    def test_aes_ccm_tem_caminho_por_software(self):
        # Sem esta opcao o wrapper do PSA devolve NOT_SUPPORTED tambem para o
        # AES-CCM, que cifra as senhas do WiFi: a 1.21.0 deixou a CYD sem rede.
        root = Path(__file__).resolve().parents[1]
        for f in [root / "sdkconfig.defaults", *root.glob("boards/*/sdkconfig*")]:
            text = f.read_text(encoding="utf-8")
            self.assertNotIn("CONFIG_MBEDTLS_GCM_SUPPORT_NON_AES_CIPHER=n", text, f)
            self.assertNotIn("# CONFIG_MBEDTLS_GCM_SUPPORT_NON_AES_CIPHER is not set", text, f)

    def test_release_matrix_e_subconjunto_do_manifest(self):
        # O zip de fabrica publica so uma parte das placas (headless ficam
        # fora), mas o que publica tem que existir no manifest e bater o
        # target — renomear placa/typo no release.yml pegava so na tag,
        # dentro do job caro do IDF.
        release = G.matrix_boards(
            G.read_text(ROOT / ".github" / "workflows" / "release.yml"))
        self.assertTrue(release, "release.yml sem matrix de placas?")
        manifest = G.load(ROOT)
        for board, target in release.items():
            self.assertIn(board, manifest)
            self.assertEqual(manifest[board]["target"], target)

    def test_size_report_le_o_manifest(self):
        manifest = G.load(ROOT)
        self.assertEqual(set(S.BOARDS), set(manifest))
        for board, cfg in manifest.items():
            self.assertEqual(S.BOARDS[board]["build"], cfg["build_dir"])
            self.assertIn(S.BOARDS[board]["csv"], (cfg["partitions"], cfg.get("legacy_partitions")))
        # Dois slots e slot unico recebem o mesmo binario: vale o menor
        self.assertEqual(S.slot_size(S.BOARDS["cyd"]["csv"]), 0x190000)
        self.assertEqual(S.slot_size(S.BOARDS["smartdisplay"]["csv"]), 0x400000)

    def test_canal_ota_confere_todos_os_perfis_sem_espelho_local(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "boards").mkdir()
            board = root / "main/Boards/demo/Board.cpp"
            board.parent.mkdir(parents=True)
            def check(channel, profiles):
                manifest = {"boards": {"demo": {"ota_channel": channel, "target": "esp32",
                            "partitions": "partitions_4MB.csv", "build_dir": "build-demo"}}}
                (root / "boards/boards.json").write_text(json.dumps(manifest))
                board.write_text("".join(f'    .otaChannel = "{p}",\n' for p in profiles))
                return [e for e in G.validate(root) if "canal de OTA" in e]
            self.assertFalse(check("demo-s3", ["demo-s3", "demo-s3"]))
            self.assertTrue(check("demo-s3", ["demo-s3", "outro"]))
            self.assertTrue(check("demo-s3", []))
            self.assertTrue(check("../demo", ["../demo"]))

    def test_validador_nao_e_no_op(self):
        # Arvore minima: so o manifest e um defaults vazio. Tudo o resto falta,
        # entao o validador precisa acumular erros (nao estourar excecao).
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "boards" / "bogus").mkdir(parents=True)
            (root / "boards" / "bogus" / "sdkconfig.defaults").write_text("")
            (root / "boards" / "boards.json").write_text(
                json.dumps(
                    {
                        "boards": {
                            "bogus": {
                                "target": "esp32",
                                "flash_mb": 4,
                                "psram": "none",
                                "partitions": "partitions_4MB.csv",
                                "ota_channel": "esp32",
                                "build_dir": "build-bogus",
                                "data_overlay": False,
                                "factory_apps": [],
                            }
                        }
                    }
                )
            )
            # release.yml com placa FORA do manifest: o validador da fabrica
            # tambem nao pode ser no-op
            wf = root / ".github" / "workflows"
            wf.mkdir(parents=True)
            (wf / "release.yml").write_text(
                "      - board: fantasma\n        target: esp32\n", encoding="utf-8")
            errors = G.validate(root)
            self.assertTrue(errors)
            joined = "\n".join(errors)
            for expected in (
                "main/Boards/bogus/Board.cpp",
                "particao",
                "canal de OTA",
                "matrix",
                "flash_data",
                "CMake",
                "release: fantasma nao esta no manifest",
                # carimbo ausente no defaults do bogus e CMakeLists da raiz
                # ausente na arvore minima: os dois guards do 6dcc17df
                "carimbo",
                "raiz: CMakeLists.txt",
            ):
                self.assertIn(expected, joined)


if __name__ == "__main__":
    unittest.main()
