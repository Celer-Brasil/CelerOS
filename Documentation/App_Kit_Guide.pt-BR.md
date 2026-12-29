# CelerKit — módulos compartilhados para apps gerais (família `celeros.app.*`)

O CelerKit é para apps gerais (não-jogo) o que o CelerGame é para os jogos:
um core opinado e módulos pequenos opcionais, distribuídos como
**dependências compartilhadas** (API 30+). Um `require` decora um único
objeto `A` — o cache do require faz `celeros.app` ser singleton, e todo
módulo da família se pendura no mesmo objeto:

```js
var A = require("celeros.app");
require("celeros.app.fmt");          // módulo opcional, decora A.fmt
A.run({ main: function (c) { /* ... */ } }, "main");
```

| dep | stripped | o que dá ao app |
|-----|---------:|-----------------|
| `celeros.app` (core) | 3.3 KB | tema/layout cacheados, loop de telas com pilha (`A.run`), overlays (ocupado/progresso/resultado/espera Wi-Fi), ticker de polling |
| `celeros.app.fmt` | 1.4 KB | bytes/uptime/duração/data nos formatos exatos do sistema |
| `celeros.app.path` | 0.9 KB | base/dir/ext/stem/join/safeName |
| `celeros.app.semver` | 2.5 KB | comparação de versão, ranges `^`, resolução transitiva de deps (mesmo algoritmo da loja) |
| `celeros.app.data` | 0.7 KB | JSON em arquivo e blobs no NVS com try/catch, caches com carimbo de validade |
| `celeros.app.history` | 0.6 KB | anel persistente com dedup consecutivo (histórico de comandos/conversa) |
| `celeros.app.net` | 1.0 KB | getJSON/getText que nunca estouram, retry bloqueante com backoff, download + MD5 |
| `celeros.app.caps` | 0.8 KB | uma sonda cacheada: placa, tela, PSRAM, presença de mic/câmera/BT/phone |
| `celeros.app.events` | 1.4 KB | barramento de eventos (on/once/off/emit, coringa, prioridades) |
| `celeros.app.text` | 0.7 KB | saneamento Latin-1 e leitor rolante pronto |
| `celeros.app.input` | 1.7 KB | sessão de teclado dockado + linha de digitação (caret, cauda, placeholder, chips) |
| `celeros.app.form` | 3.8 KB | tela de ajustes a partir de construtores de linha (info/toggle/choice/picker/action/gauge/stepper/card), seletor, askNum validado; linhas ricas quando `A.rows` é adotado |
| `celeros.app.list` | 3.6 KB | listas com cache por carimbo, sort estável com chave pré-computada, cores de badge, barras RSSI, **`view()` com linhas ricas** (ícones/seções/badges/painter/widget) |
| `celeros.app.style` | 4.7 KB | **tokens + 4 presets**, safe area, stack, card (gradiente/sombra), divider, botão |
| `celeros.app.icons` | 0.2 KB | shim fino sobre a tabela compartilhada abaixo (`A.icons`, os mesmos 12 + `dot`) |
| `celeros.ui.icons` | 2.6 KB | **tabela de ícones vetoriais compartilhada** (dot + 12 comuns), usada pelos apps **e** pelo `celeros.game.ui`; depende só de `System.*` |
| `celeros.app.layout` | ~2 KB | área útil, colunas por largura física e células de grade |
| `celeros.app.panels` | ~2 KB | resumo, lista e ação responsivos, leitura com rolagem |
| `celeros.app.board` | ~6 KB | campo proporcional com desenho e toque na mesma escala |
| `celeros.app.widgets` | 4.7 KB | **header com ações**, botão com ícone, iconButton, anel/medidor, sheet inferior, segmented |
| `celeros.app.rows` | 2.0 KB | pintor de linha rico do form no `A.list.view` (toggle/gauge/stepper/choice/picker/info) |
| `celeros.app.launch` | 1.6 KB | scan dos apps instalados (1ª vista vence), linhas de estado contra o catálogo do hub, abrir app |
| `celeros.app.ai` | 2.2 KB | cliente do AI.chat: retry dos transientes (502/504/429), busy flag, histórico persistido, saída Latin-1 |
| `celeros.app.chat` | 1.8 KB | transcript: bolhas medidas, rolagem por inércia que segue o fim, bolha "pensando" |
| `celeros.app.updater` | 2.2 KB | checagem contra o catálogo do hub, promoção de deps no `/local/modules`, fluxo de instalação |
| `celeros.app.fsx` | 2.3 KB | instalação staged (.new + MD5 + rename em lote), blob zip único (API 42), ensureDir/treeSize |
| `celeros.app.svc` | 1.2 KB | kit de serviço em segundo plano (API 42): gates de política, drain com cap, estado persistido, notify-once |
| `celeros.app.mesh` | 1.8 KB | protocolo de app sobre a CelerNet: prefixo de família, req/resp com nonce, dedup de replay, cache TTL |
| `celeros.app.kit` | 0.3 KB | pacote dos 8 módulos comuns (contorna o teto de 8 deps do hub) |

A família inteira tem ~70 KB stripped; o fecho do `kit`, ~15,4 KB. Todo
módulo declara o próprio `version` e registra um nome único em `A._mods`.

## Layout adaptável dos apps

Declare `"celeros.app.layout": "^1.0.0"` nas dependências do app. Calcule os retângulos ao abrir a tela e reutilize-os no desenho e no toque.

`bounds({ top, bottom, pad })` devolve a área útil em coordenadas do app. As faixas superior e inferior começam em zero e a margem padrão é 4. Use `pad: 0` para ocupar até a borda de um painel retangular. Painéis arredondados preservam a margem dos cantos. A barra fixa do sistema já fica fora do canvas do app.

Chame `A.init({ navigation: true })` antes de calcular o layout. A partir do CelerKit 1.2, `A.L` e `A.layout.bounds()` deixam espaço para deslizar de baixo para cima quando a barra está oculta. A barra fixa já fica fora do canvas. Na consulta `A.caps.probe()`, `h` indica a altura útil em pixels e `screenH` a altura total do painel. O cabeçalho padrão de 40 unidades de `A.widgets.header` entrega o Voltar do sistema no campo `back`. Trate esse retorno na tela atual. Em firmware anterior, a seta do cabeçalho continua funcionando.

`columns(rect, minWidthPx, gap)` calcula quantas colunas cabem, com mínimo de uma. Só a largura mínima da coluna usa **pixels físicos**. O espaçamento e os retângulos dos widgets usam as coordenadas do canvas. `cell(rect, cols, rows, index, gap)` numera as células por linha a partir de zero e distribui os pixels restantes até a última borda.

```js
var A = require("celeros.app");
require("celeros.app.layout");
A.init({ navigation: true });
var body = A.layout.bounds({ top: 40, bottom: 48 });
var cols = Math.min(2, A.layout.columns(body, 200, 6));
var timer = A.layout.cell(body, cols, 2 / cols, 0, 6);
var laps = A.layout.cell(body, cols, 2 / cols, 1, 6);
```

Com `require("celeros.app.panels")`, use `A.panels.split(A.layout.bounds({top:40}), 96, 40)` ao montar a tela. O resultado contém `summary`, `list`, `action` e `wide`. Quando cabem duas colunas de 320 pixels físicos, a ação fica sob o resumo e a lista ocupa a direita. `A.panels.scale()` converte deslocamentos de círculos em x e y virtuais. `A.panels.article(id, rect, c.full, [{s: texto}])` mede e rola o conteúdo. `detail` aceita os mesmos argumentos e devolve verdadeiro ao fechar.

Com `require("celeros.app.board")`, calcule `var b = A.board.fit({x:0, y:0, w:200, h:200}, true)` uma vez. Desenhe com `b.gfx` dentro de `b.paint(assinatura, desenho)`. Para toques dentro de `b.contains(x, y)`, use `b.localX(x)` e `b.localY(y)`. `hud`, `first` e `second` estão no espaço dos widgets. O segundo argumento reserva os dois botões.

## Kit de UI 2.0 (`celeros.app.style`, `.icons`, `.widgets`, `.rows`)

Quatro módulos opcionais dão aos apps o mesmo controle que os jogos ganharam, **sem mexer no firmware**. Eles compõem o `UI.*` nativo (frame/toque/topbar/pacing) com superfícies `System.*` e ícones vetoriais:

- `celeros.app.style`: tokens vivos + 4 presets (`soft/flat/neon/paper`), `content()` com safe area, `stack()`, `card()` (UI.card nativo + gradiente/sombra no frame cheio), `divider()`, `button()`, `full` (capacidade) e `custom()` (área pintada pelo app com redesenho parcial nas S3).
- `celeros.app.icons`: `A.icons.draw(name, x, y, size, { color })` com back/close/check/gear/wifi/star/play/search/menu/heart/info/alert. A geometria mora no `celeros.ui.icons` (a mesma tabela dos jogos, então um fix vale para os dois); o shim do app só reexporta.
- `celeros.app.widgets`: `header(title, { back, sub, actions, full })`, botão com ícone, `iconButton`, `ring`, `sheet` (sheet inferior não bloqueante), `segmented`.
- `celeros.app.rows`: `A.rows.formRow` para o `A.form.run` com `A.list.view` (linhas gauge/stepper/toggle).

```js
var A = require("celeros.app");
require("celeros.app.style");
require("celeros.app.icons");
require("celeros.app.widgets");
A.style.preset("neon");
var h = A.widgets.header("Rede", { full: c.full,
  actions: [{ icon: "wifi", id: "wifi" }] });
if (h.back) return A.BACK;
if (h.action === "wifi") abrirWifi();
var cr = A.style.card(8, 48, 224, 120, { full: c.full, draw: function (r) {
  UI.text("Conteudo", r.x, r.y);
}});
```

**Regra de redesenho:** o `UI.card` empilha o fundo em **todo frame** e pinta só no frame cheio. Chame `A.style.card`/`A.style.header` todo frame e passe `{ full: c.full }`; nunca repinte uma superfície opaca todo quadro por cima de um `UI.text` slotizado (apagaria o texto que o slot pulou). O `UI.text` dentro do card usa o bg empilhado; trocar de preset chama `UI.invalidate()`.

A lista rica (`A.list.view`) aceita `{label, sub, icon, right, badge, bars, disabled, section}`, `paintRow` e um `widget` por linha (embute `UI.toggle`/`UI.button`); o `UI.list` nativo continua para linhas simples.

Use `columns: 2` nas opções da lista para mostrar os itens em duas colunas com rolagem. A ordem dos itens e o índice retornado continuam iguais.

Orçamento: cada módulo ≤5 KB; o fecho do kit fica em ~15,4 KB. `style/icons/widgets/rows` ficam **fora** do `celeros.app.kit` (o kit já tem 8 deps): cada app adiciona o que precisa. A Loja na CYD tem ~6,4 KB livres, então adota no máximo o `style`; os outros apps têm folga. Os extras nativos `UI.custom`/`UI.clip`/`UI.style` para as placas S3 são uma rodada separada, habilitada em compilação (`CELEROS_UI_EXTRAS`), mantendo a CYD na UI base. Os 4 presets e os ícones compartilhados são mantidos iguais aos do lado dos jogos pelo `test/sdk/ui_parity.js` (as duas famílias já divergiram uma vez: sombra, raio do paper e cores do neon).

**Extras nativos (API 52, S3):** `CONFIG_CELEROS_UI_EXTRAS` (padrão `y` nas S3) liga `UI.extras`, `UI.custom` e `UI.clip`/`UI.unclip`. O kit expõe isso como `A.style.full` (capacidade) e `A.style.custom(id, x, y, w, h, sig, draw, { bg, clear })`: nas S3 a área é limpa e recortada pelo firmware e só redesenha no frame total ou quando a assinatura muda; na CYD o mesmo helper usa o `A.full` do `A.run` e a assinatura. Use `A.style.custom` em áreas que o app pinta **inteiras** com `System.*` (gráficos, ícones, medidores) — não em áreas com `UI.text`/`UI.card` dentro. A API é a mesma nas duas placas; só o caminho interno muda. A Loja na CYD continua na UI base.

## O contrato do core (`celeros.app`)

`A.init()` cacheia o tema (`A.T`) e o layout virtual fixo (`A.L`: x=8,
w=224, top=48, bottom=312, cx=120). `A.run(screens, first, opts)` é dono do
`UI.begin/UI.end`; a tela só desenha e **devolve**:

- `undefined` — fica na tela;
- `"nome"` — empilha a atual e abre `nome`;
- `A.BACK` — volta na pilha (pilha vazia encerra o app);
- `A.EXIT` — encerra na hora.

O ctx passado a cada tela é `{ full, now, entered }`; `entered` vale true
só no primeiro frame da tela (lazy load, reset de rolagem). FPS por tela:
pendure `.fps` na função da tela. Os overlays (`A.busy`, `A.progress`,
`A.error`, `A.ok`, `A.wifiWait`) desenham o chrome para o app não desenhar;
`A.every(ms, chave)` é o jeito de fazer polling (timers são escassos — o
pool é de 8, no firmware e no harness).

## Serviços (API 42) e vendoring

Serviços em segundo plano compilam fora do carregador de apps e **não**
carregam a tabela de deps compartilhadas. Para usar o kit num
`service.js`, vendorize os arquivos na pasta do app (`celeros.app.js` +
`celeros.app.svc.js`): a precedência do require (cópia local primeiro) faz
`main.js` e `service.js` carregarem a mesma cópia. O `app_lint` avisa de
vendoring — para serviços é esperado.

## Publicando um módulo do kit

```bash
node tools/sdk/celer.js publish-dep tools/sdk/engine/celeros.app.js --min-api 30
# um por módulo; celeros.app.svc usa --min-api 42 (gates de política são API 42)
python3 tools/celerhub.py deps-status     # tem que voltar limpo
```

As arestas moram em `tools/sdk/engine/index.json` (o publish-dep herda para
arquivos desse diretório; o harness e o `celerctl --deps-local` resolvem o
mesmo fecho). Ranges são `^x.y.z` (mesma major, >= base) ou exatos.

## Scaffold de app

`node tools/sdk/celer.js new --appkit Nome` cria o app com as deps do kit
no `app.json` e copia os `.d.ts` da família (só dev; o publish exclui).
Com editor com suporte a tipos, deixe os `.d.ts` dos módulos adotados junto
do projeto — eles aumentam o `declare namespace A`.

## Convenções que todo módulo segue

- Só ES5 (Duktape); zero alocação em caminho de desenho; scratch pré-alocado.
- Comentários em português (sem acentos); texto de tela pode ter acentos.
- Exatamente um literal `version: 'x.y.z'` por arquivo (o hub recusa dois).
- O `test/sdk/celerosapp_r1.js` trava a família: d.ts + entrada no
  index.json por módulo, o guia cita todo módulo em EN e pt-BR, orçamento
  de tamanho, paridade de linhas stripped e cobertura de membros do d.ts.


## Aplicação industrial: o miolo no binário (API 58+)

O pacote pode levar as **regras** do app compiladas (blob CLRN, `core.bin`) e
deixar no `main.js` só input, desenho e UI. O contrato é
`tools/native/celeros_core.h`: entrada única `core_ctl(scratch, cmd, arg)`,
`STEP` com input+dt num int32 e um bloco de saída no scratch com estado
(Q16.16), eventos e **células sujas**, lido por `nativeRead` em fatias de
256 B.

Workflow: `celer.js new MeuApp --native-logic` (core.cpp de exemplo + casca),
`celer.js native MeuApp` compila — `native/` fica FORA do pacote e o
`core.bin` vai na raiz. O `app.json` precisa de `requires: ["psram","native"]`
e `api >= 58`; o Studio força isso quando o projeto tem `native/` (e compila
o blob no build).

Duas regras de fronteira que já custaram bancada:

- **payload**: `nativeWrite` copia a string do Duktape CRUA e char > 0x7F
  viaja como 2 bytes (CESU-8) — mande bytes em nibbles (2 chars por byte) ou
  use `nativeLoadFile` para dados grandes. Sem isso o payload desalinha e o
  core lê lixo (tempo/jogador/inimigos).
- **leitura**: parseie o bloco por `charCodeAt` em bytes numéricos; não
  concatene os chunks numa string (o Duktape estoura em coerção de symbol).

Sem o blob (CYD, firmware antigo) mantenha o caminho JS: feature-detect
`System.getInfo().hasNative` e teste o fallback no harness — o core C++ pode
(e deve) ser testado no HOST (`g++` com `test/cpp/test_detona_core.cpp`).
