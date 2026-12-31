# Apps de sistema

[English](/Celer-Brasil/CelerOS/wiki/System-Apps) | **Português (BR)**

Os apps de sistema são escritos em JavaScript (ES5, Duktape) e ficam na
partição LittleFS, montada em `/local`. A lista `factory_apps` de cada placa
em [boards.json](https://github.com/Celer-Brasil/CelerOS/blob/main/boards/boards.json)
seleciona os pacotes de `data/apps/` e `boards/<placa>/data/apps/`.

* Placas com tela recebem Loja, Ajustes, Wi-Fi e Núcleo. Wi-Fi e Núcleo
  ficam dentro de Ajustes. O instalador acompanha os modelos com SD habilitado.
* A seleção por hardware inclui os painéis de servidor web e Controle BT,
  Dog Face no cão e Watchface, Celular, Alarmes e Timer no relógio.
* DevKit e ESP32-CAM saem sem apps. O DevKit S3 leva só o driver USB HID.

A imagem inclui as versões dos módulos indicadas em `deps.json` e os ícones
necessários. Apps opcionais como Terminal, Celer Agent e as demonstrações
continuam disponíveis no código-fonte. Instale um pacote pela Loja quando
estiver no catálogo ou pelo `celerctl`. Atualizar o firmware por OTA preserva
os apps existentes.

## Layout

```
data/
├── apps/<Nome>/   # app.json + main.js (+ icon.png); nome da pasta = nome exibido
└── icons/<id>.png # GERADO por tools/make_icons.py (RGBA quantizado p/ RGB565)
```

Os [apps independentes da Loja](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps), como Croqui CAD, Celer Remote e 2048, usam o mesmo formato de pacote. Os fontes ficam em `open_apps/apps` após `git submodule update --init open_apps`. Os pacotes que dependem dos núcleos nativos mantidos no OS, como Anemoia e SNES, ficam em [`hub_apps/`](hub_apps).

O Celer Remote usa o Celer Link para localizar e controlar um robô por Bluetooth e exibir a telemetria dele. Veja o [código do app](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps/Celer%20Remote).

## app.json

Campos obrigatórios:

| Campo | Regra |
|---|---|
| `name` | nome de exibição |
| `packageName` | chave única de instalação (`celeros.<x>` para apps de sistema; o primeiro publicador no hub é o dono) |
| `version` | semver; o hub rejeita republicar a mesma versão sem `--force` |
| `api` | nível mínimo de `CELEROS_API_LEVEL` — declare o menor que você usa de fato |

Opcionais: `author`, `description`, `type` (`System|App|Game`),
`category`, `system`, `order` (ordem no launcher), `icon` (id em
`data/icons/`), `topbar`, `changelog`. Nunca preencha `size`/`md5` na mão —
o hub computa na publicação.

Guia completo de empacotamento em [Guia de apps](/Celer-Brasil/CelerOS/wiki/Guia-de-Apps).

## Regras da casa

* **ES5 somente**: sem arrow functions, `let`/`const`, `class`, template
  literals ou `Promise`. Use `var` + `function` + concatenação.
* O loop do app é um `while` bloqueante com `System.delay()`; saída por
  `System.exitApp()`. Desde a API 18/19 algumas chamadas assíncronas
  aceitam callback (`AI.chat`, `Mic.start`) — ele dispara uma única vez,
  no ciclo do próprio app (`present()`).
* Trabalhe em coordenadas virtuais 240x320 e pegue cores no
  `System.theme()`. Nunca hardcode o tamanho da tela.
* Estado persistente em `/local/...`, nunca dentro da pasta de outro app.
* Strings de UI em português.

## Como um app chega ao dispositivo

| Via | Comando |
|---|---|
| Imagem de fábrica | `tools/flash_data.sh <placa> <porta>` (regrava a partição LittleFS inteira) |
| Um app só, pela serial | `python3 tools/celerctl.py apps install "data/apps/Settings"` |
| Pela App Store | hub `https://os.celer.tec.br` (Wi-Fi) ou Installer via SD |

**OTA de firmware não atualiza apps**: a OTA (Settings → System Updates,
`/update` web ou `celerctl ota push`) troca só a imagem do firmware e não
tocam na LittleFS. Apps se atualizam pelas vias acima.
