# CelerKit — shared modules for general apps (the `celeros.app.*` family)

CelerKit is to general (non-game) apps what CelerGame is to games: an
opinionated core plus small optional modules, distributed as **shared
dependencies** (API 30+). One `require` decorates a single `A` object —
the require cache makes `celeros.app` a singleton, and every module of the
family attaches to the same object:

```js
var A = require("celeros.app");
require("celeros.app.fmt");          // optional module, decorates A.fmt
A.run({ main: function (c) { /* ... */ } }, "main");
```

| dep | stripped | what it gives the app |
|-----|---------:|-----------------------|
| `celeros.app` (core) | 3.3 KB | theme/layout cache, screen loop with a stack (`A.run`), overlays (busy/progress/result/wifi-wait), polling ticker |
| `celeros.app.fmt` | 1.4 KB | bytes/uptime/duration/date formatting in the system's exact formats |
| `celeros.app.path` | 0.9 KB | base/dir/ext/stem/join/safeName |
| `celeros.app.semver` | 2.5 KB | version compare, `^` ranges, transitive dep resolution (same algorithm as the store) |
| `celeros.app.data` | 0.7 KB | JSON files and NVS blobs with try/catch, staleness-stamped caches |
| `celeros.app.history` | 0.6 KB | persistent ring with consecutive-dedup (command/chat history) |
| `celeros.app.net` | 1.0 KB | getJSON/getText that never throw, blocking retry with backoff, download + MD5 |
| `celeros.app.caps` | 0.8 KB | one cached probe: board, screen, PSRAM, mic/camera/BT/phone presence |
| `celeros.app.events` | 1.4 KB | event bus (on/once/off/emit, wildcard, priorities) |
| `celeros.app.text` | 0.7 KB | Latin-1 sanitizer and a ready scrollable text reader |
| `celeros.app.input` | 1.7 KB | docked keyboard session + the input line (caret, tail, placeholder, topbar chips) |
| `celeros.app.form` | 3.8 KB | settings screen from row builders (info/toggle/choice/picker/action/gauge/stepper/card), picker, validated askNum; rich rows when `A.rows` is adopted |
| `celeros.app.list` | 3.6 KB | stamp-cached lists, pre-keyed stable sort, badge colors, RSSI bars, **`view()` rich rows** (icons/sections/badges/painter/widget) |
| `celeros.app.style` | 4.7 KB | **design tokens + 4 presets**, safe-area content, stack, card (gradient/shadow), divider, button |
| `celeros.app.icons` | 0.2 KB | thin shim over the shared icon table below (`A.icons`, same 12 + `dot`) |
| `celeros.ui.icons` | 2.6 KB | **shared vector icon table** (dot + 12 common), used by apps **and** `celeros.game.ui`; depends only on `System.*` |
| `celeros.app.layout` | ~2 KB | safe content bounds, physical-width breakpoints and grid cells |
| `celeros.app.panels` | ~2 KB | responsive summary, list and action, scrollable reading view |
| `celeros.app.board` | ~6 KB | proportional board with matching drawing and touch coordinates |
| `celeros.app.widgets` | 4.7 KB | **header with actions**, icon button, ring/gauge, bottom sheet, segmented |
| `celeros.app.rows` | 2.0 KB | rich form row painter for `A.list.view` (toggle/gauge/stepper/choice/picker/info) |
| `celeros.app.launch` | 1.6 KB | installed-app scan (first seen wins), state rows against a hub catalog, open app |
| `celeros.app.ai` | 2.2 KB | AI.chat client: transient retry (502/504/429), busy flag, persisted history, Latin-1 output |
| `celeros.app.chat` | 1.8 KB | chat transcript: measured bubbles, inertial scroll following the tail, thinking bubble |
| `celeros.app.updater` | 2.2 KB | update check against a hub catalog, deps promotion into `/local/modules`, install flow |
| `celeros.app.fsx` | 2.3 KB | staged package install (.new + MD5 + batch rename), single-zip blob (API 42), ensureDir/treeSize |
| `celeros.app.svc` | 1.2 KB | background service kit (API 42): policy gates, drain cap, persisted state, notify-once |
| `celeros.app.mesh` | 1.8 KB | app protocol over CelerNet: family prefix, req/resp with nonce, replay dedup, TTL cache |
| `celeros.app.kit` | 0.3 KB | bundle of the 8 common modules (sidesteps the hub's 8-dep ceiling) |

The whole family is ~70 KB stripped; the `kit` closure is ~15.4 KB. Every
module declares its own `version` and registers a unique name in `A._mods`.

## Responsive app layouts

Declare `"celeros.app.layout": "^1.0.0"` in the app dependencies. Compute the rectangles when opening the screen and reuse them for drawing and touch.

`bounds({ top, bottom, pad })` returns the usable rectangle in canvas coordinates. The two bands default to zero and padding defaults to 4. Use `pad: 0` to reach the edge of a rectangular panel. Rounded panels keep their corner inset. The fixed system topbar is already outside the app canvas.

Call `A.init({ navigation: true })` before computing the layout. With CelerKit 1.2, `A.L` and `A.layout.bounds()` leave room for the upward gesture on a hidden navigation bar. A fixed bar already sits outside the canvas. The cached `A.caps.probe().h` is the available height in pixels and `screenH` is the full panel height. Standard 40-unit `A.widgets.header` headers forward system Back through their existing `back` result. Keep handling that result in the current screen. On older firmware the on-screen arrow still works.

`columns(rect, minWidthPx, gap)` returns how many columns fit, with a minimum of one. Only the minimum column width uses **physical pixels**. The gap and the rectangles passed to widgets use canvas units. `cell(rect, cols, rows, index, gap)` numbers cells from zero in row order and distributes leftover pixels to reach the last edge.

```js
var A = require("celeros.app");
require("celeros.app.layout");
A.init({ navigation: true });
var body = A.layout.bounds({ top: 40, bottom: 48 });
var cols = Math.min(2, A.layout.columns(body, 200, 6));
var timer = A.layout.cell(body, cols, 2 / cols, 0, 6);
var laps = A.layout.cell(body, cols, 2 / cols, 1, 6);
```

With `require("celeros.app.panels")`, call `A.panels.split(A.layout.bounds({top:40}), 96, 40)` at setup. It returns `summary`, `list`, `action` and `wide`. When two 320 physical pixel columns fit, the action follows the summary and the list fills the right side. `A.panels.scale()` maps circle offsets to virtual x and y. `A.panels.article(id, rect, c.full, [{s: text}])` measures and scrolls the content. `detail` takes the same arguments and returns true on close.

With `require("celeros.app.board")`, compute `var b = A.board.fit({x:0, y:0, w:200, h:200}, true)` once. Draw with `b.gfx` inside `b.paint(signature, draw)`. For touches inside `b.contains(x, y)`, use `b.localX(x)` and `b.localY(y)`. `hud`, `first` and `second` use widget coordinates. The second argument reserves the two buttons.

## UI kit 2.0 (`celeros.app.style`, `.icons`, `.widgets`, `.rows`)

Four optional modules give apps the same control the games got, with **no firmware change**. They compose the native `UI.*` (frame/touch/topbar/pacing) with `System.*` surfaces and vector icons:

- `celeros.app.style`: live tokens + 4 presets (`soft/flat/neon/paper`), safe-area `content()`, `stack()`, `card()` (native `UI.card` + gradient/shadow on full frames), `divider()`, `button()`, `full` (capability) and `custom()` (app-painted area with partial redraw on S3).
- `celeros.app.icons`: `A.icons.draw(name, x, y, size, { color })` with back/close/check/gear/wifi/star/play/search/menu/heart/info/alert. The geometry lives in `celeros.ui.icons` (same table the games use, so a fix lands once); the app shim only re-exports it.
- `celeros.app.widgets`: `header(title, { back, sub, actions, full })`, `button` with icon, `iconButton`, `ring`, `sheet` (non-blocking bottom sheet), `segmented`.
- `celeros.app.rows`: `A.rows.formRow` for `A.form.run` with `A.list.view` (gauge/stepper/toggle rows).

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

**Redraw rule:** `UI.card` pushes the background **every frame** and paints only on a full frame. Call `A.style.card`/`A.style.header` every frame and pass `{ full: c.full }`; never repaint an opaque surface every frame over slot-cached `UI.text` (it would cover text the slot skipped). `UI.text` inside a card uses the pushed bg; a preset change calls `UI.invalidate()`.

The rich list (`A.list.view`) supports `{label, sub, icon, right, badge, bars, disabled, section}`, `paintRow`, and a per-row `widget` (embed `UI.toggle`/`UI.button`); the native `UI.list` remains for simple rows.

Set `columns: 2` in the list options to display items in a scrollable two-column grid. The returned index and the order of items stay the same.

Budgets: each module is ≤5 KB; the kit closure stays ~15.4 KB. `style/icons/widgets/rows` are **outside** `celeros.app.kit` (the kit is already 8 deps): apps add what they need. The CYD App Store has ~6.4 KB free, so it can adopt at most `style`; the other apps have room. Native `UI.custom`/`UI.clip`/`UI.style` extras for S3 boards are a separate compile-time round (`CELEROS_UI_EXTRAS`), keeping the CYD on the base UI. The 4 presets and the shared icons are kept equal to the game side by `test/sdk/ui_parity.js` (the two families had already drifted once: shadow, paper radius and neon colors).

**Native extras (API 52, S3):** `CONFIG_CELEROS_UI_EXTRAS` (default `y` on S3) enables `UI.extras`, `UI.custom` and `UI.clip`/`UI.unclip`. The kit exposes them as `A.style.full` (capability) and `A.style.custom(id, x, y, w, h, sig, draw, { bg, clear })`: on S3 the firmware clears/clips the area and only redraws on a full frame or when the signature changes; on the CYD the same helper uses `A.full` from `A.run` plus the signature. Use `A.style.custom` for areas the app paints **entirely** with `System.*` (charts, icons, gauges) — not for areas containing `UI.text`/`UI.card`. The API is identical on both boards; only the internal path changes. The CYD App Store stays on the base UI.

## The core contract (`celeros.app`)

`A.init()` caches the theme (`A.T`) and the fixed virtual layout (`A.L`:
x=8, w=224, top=48, bottom=312, cx=120). `A.run(screens, first, opts)` owns
`UI.begin/UI.end`; a screen only draws and **returns**:

- `undefined` — stay on this screen;
- `"name"` — push the current screen and open `name`;
- `A.BACK` — pop the stack (empty stack exits the app);
- `A.EXIT` — exit immediately.

The ctx passed to each screen is `{ full, now, entered }`; `entered` is
true only on the screen's first frame (lazy load, scroll reset). Per-screen
fps: attach `.fps` to the screen function. Overlays (`A.busy`, `A.progress`,
`A.error`, `A.ok`, `A.wifiWait`) draw the chrome so the app doesn't have to;
`A.every(ms, key)` is the polling idiom (timers are scarce — the harness
caps the pool at 8, the firmware too).

## Services (API 42) and vendoring

Background services are compiled outside the app loader and do **not** load
the shared-deps table. To use kit modules in a `service.js`, vendor the
files into the app folder (`celeros.app.js` + `celeros.app.svc.js`): the
require precedence (app-local first) makes both `main.js` and `service.js`
load the same vendored copy. `app_lint` warns about vendoring — that is
expected for services.

## Publishing a kit module

```bash
node tools/sdk/celer.js publish-dep tools/sdk/engine/celeros.app.js --min-api 30
# per module; celeros.app.svc uses --min-api 42 (policy gates are API 42)
python3 tools/celerhub.py deps-status     # must come back clean
```

Edges live in `tools/sdk/engine/index.json` (publish-dep inherits them for
files in that directory; the harness and `celerctl --deps-local` resolve the
same closure). Ranges are `^x.y.z` (same major, >= base) or exact.

## App scaffolding

`node tools/sdk/celer.js new --appkit Nome` scaffolds an app with the kit
deps in `app.json` and copies the family `.d.ts` files (dev-only; publish
excludes them). With TypeScript-style editors, drop the `.d.ts` of the
modules you adopt next to your project — they augment `declare namespace A`.

## Conventions every module follows

- ES5 only (Duktape); no allocation in draw paths; preallocated scratch.
- Comments in Portuguese (no accents); UI strings may use accents.
- Exactly one `version: 'x.y.z'` literal per file (the hub rejects two).
- `test/sdk/celerosapp_r1.js` gates the family: d.ts + index entry per
  module, both guide languages cite every module, size budget, stripped
  line-number parity, and d.ts member coverage.


## Industrial app: the core in the binary (API 58+)

The package can carry the app's **rules** compiled (CLRN blob, `core.bin`)
and leave only input, drawing and UI in `main.js`. The contract is
`tools/native/celeros_core.h`: a single `core_ctl(scratch, cmd, arg)` entry,
`STEP` with input+dt in one int32, and an output block in the scratch with
the state (Q16.16), events and **dirty cells**, read with `nativeRead` in
256 B chunks.

Workflow: `celer.js new MyApp --native-logic` (example core.cpp + shell),
`celer.js native MyApp` compiles — `native/` stays OUT of the package and
`core.bin` goes in the root. `app.json` needs `requires: ["psram","native"]`
and `api >= 58`; the Studio forces both when the project has `native/` (and
compiles the blob during the build).

Two boundary rules that already cost bench time:

- **payload**: `nativeWrite` copies the raw Duktape string and chars > 0x7F
  travel as 2 bytes (CESU-8) — send bytes as nibbles (2 chars per byte) or
  use `nativeLoadFile` for big data. Otherwise the payload shifts and the
  core reads garbage (clock/player/enemies).
- **reading**: parse the block with `charCodeAt` into numeric bytes; never
  concatenate the chunks into a string (Duktape throws on symbol coercion).

Without the blob (CYD, old firmware) keep the JS path: feature-detect
`System.getInfo().hasNative` and test the fallback in the harness — the C++
core can (and should) be tested on the HOST (`g++` with
`test/cpp/test_detona_core.cpp`).
