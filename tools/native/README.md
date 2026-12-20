# Jogos e emuladores nativos (CLRN)

## Jogos da Guition S31

A [versão 1.20.0](https://github.com/Celer-Brasil/CelerOS/releases/tag/v1.20.0) oferece pacotes para o cartão microSD. Os cinco jogos também estão na Loja. Use o [perfil experimental CLRN](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs) somente com módulos e cartões confiáveis. Ele permite executar código privilegiado na PSRAM. A OTA padrão restaura a proteção e desativa esse carregador.

| Jogo | ZIP da versão | Copiar para a raiz do cartão | Dados adicionais para quem instalou pela Loja |
|---|---|---|---|
| [Faróis](farois/README.md) | `Farois-S31.zip` | Conteúdo de `sd/` | Nenhum |
| [FreeHeroes](freeheroes/README.md) | `FreeHeroes-S31-0.3.0.zip` | Conteúdo de `sd/` | `sd/freeheroes/v030/` |
| [Freedoom](fps/README.md) | `Freedoom-S31.zip` | Conteúdo de `sd/` | `sd/freedoom/` com os dois WADs livres |
| [Hypersomnia S31](hypersomnia/README.md) | `Hypersomnia-S31.zip` | `apps/` | Nenhum |
| [Hypersomnia RV](hypersomnia/engine/README.md) | `Hypersomnia-RV-S31.zip` | `apps/` e `hyperrv/` | `hyperrv/mini.bin` |

Para instalar apenas os dados adicionais, preserve o caminho a partir da raiz do cartão. Por exemplo, o arquivo `sd/freeheroes/v030/city.bin` do ZIP fica em `/freeheroes/v030/city.bin` no cartão. Confira os arquivos com `sha256sum -c GAMES-SHA256SUMS` na pasta dos cinco ZIPs.

O [HyperCore](hypersomnia/original/README.md) depende do serviço de arena de um firmware de bancada separado. O [adaptador SMB](smb/README.md) usa um cartucho pessoal e gera apenas um pacote local.

## Interface CIO1

No CelerOS 1.20.0, `build_core.py --io` marca o cabeçalho CLRN v2 no byte 112. Confira o marcador e o tamanho da [tabela CelerIO](common/celer_io.h) no início da memória de trabalho antes de usá-la. Cada módulo pode abrir um arquivo para leitura por posição nas mesmas pastas permitidas a `nativeLoadFile`. Durante `nativeScreen`, se `forkFrame` devolver zero, desenhe no núcleo atual. Caso contrário, chame `joinFrame` antes de reutilizar os dados do quadro.

## Cores de emulador nativos

Emulador no CelerOS **nao entra no firmware**: o nucleo do console compila como
blob CLRN (`tools/native/build_core.py`) e viaja no pacote do app; o JS fala
com ele por `System.native*` (API 58) e desenha por `nativeDraw` (ou
`nativeScreen` na API 60). Corrigir um core = publicar um app, nao um OTA.

```
tools/native/
├── common/            # infra compartilhada (codigo CelerOS, sem GPL de terceiros)
│   ├── emu_compat.h   # freestanding: log, alloc, CRC32, rd/wr LE
│   ├── emu_core.h     # ABI canonica core_ctl (0-19) + frame arg
│   ├── emu_state.h    # save state versionado (CEMU: header + secoes tag/len)
│   ├── emu_video.h    # RGB565 swap + Scaler nearest por runs
│   ├── emu_audio.h    # box-average -> PCM16 44,1 kHz (decima ou repete)
│   ├── emu_screen.h   # FRAME_SCREEN: escala + carimbos direto no vidro
│   └── cpu6502_cycle.# CPU 6502/6507 cycle-stepped, barramento em template
├── nes/               # Anemoia (NES, GPLv3) — app Anemoia
├── a2600/             # Atari 2600 — app "Atari 2600"
│   ├── core/          # cpu reaproveitado de common, tia, riot6532, cart
│   ├── a2600.h/.cpp   # fachada: barramento, frame, save/load
│   ├── A2600Core.cpp  # TU unico (host g++ e blob)
│   └── A2600Blob.cpp  # fonte do blob: runtime + core + core_ctl
├── snes/              # SNES (LakeSnes, MIT) — app "SNES"
│   ├── core/          # LakeSnes + mudancas do CelerOS (ver UPSTREAM/LICENSE)
│   ├── bench/         # golden contra o LakeSnes original (bancada, nao CI)
│   ├── SnesCore.cpp   # TU unico (os .c compilam como C++)
│   └── SnesBlob.cpp   # fonte do blob: layout da scratch + core_ctl
└── runtime.c          # mem*/malloc de arena + CLRN_FAST (blobs)
```

## Guition ESP32-S31 (RISC-V)

O mesmo app leva `*_core.bin` para o S3 e `*_core_s31.bin` para o S31.
`celeros.emu` 0.4.1 seleciona o arquivo. O firmware precisa expor
`System.getInfo().hasNative` e video direto.
No 6.1.1 e no 6.2-beta1, com PMP e protecao previa da PSRAM, o heap
nao permite execucao. Nesse perfil o carregamento dinamico fica indisponivel.

Na tag v6.2-beta1, [XIP no S31](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_psram/esp32s31/Kconfig.spiram#L57-L66)
move as instrucoes do firmware para a PSRAM durante o boot. Com o
[perfil padrao](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_psram/Kconfig.spiram.common#L24-L38),
o [mapa PMP](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_hw_support/port/esp32s31/cpu_region_protect.c#L225-L250)
da permissao RX ao texto ate `_instruction_reserved_end`, R aos dados
constantes e RW ao heap. O CLRN carregado por `nativeLoad` fica no heap.
O [perfil de bancada da Guition](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs)
usa `CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION=n` no 6.2-beta1.
O PMP interno continua ativo. Toda a PSRAM cacheavel fica RWX, inclusive
o codigo e as constantes do firmware. Use apenas apps e arquivos confiaveis.
O SHA-256 do CLRN detecta corrupcao, mas qualquer autor pode gerar o hash.

O S31 usa CLRN v2, chip 2, ABI `ilp32f` e `medany`. O loader mantem a
distancia entre instrucoes e globais na PSRAM, sincroniza os caches e
executa `fence.i`. O builder recusa `.clrn_fast` movel e desliga o
relaxamento do linker e os acessos via `gp`. O perfil otimizado usa
`-O3` e habilita B, Zcb, Zcmp, XespLoop e XespV. A referencia usa
`-O2` e RV32IMAFC. Confira no ELF as instrucoes realmente emitidas
(por exemplo, `sh2add`, `bexti` e `rev8`). O codigo nao exige SIMD.

```sh
p=tools/native/nes
python3 tools/native/build_core.py --target esp32s31 --src "$p/NESBlob.cpp" \
  --include tools/native/common --include "$p" --include "$p/core" \
  --out /tmp/nes_core_s31.bin --keep-elf /tmp/nes.elf
riscv32-esp-elf-objdump -d /tmp/nes.elf
```

No alvo de 1024x600 o compositor pula as laterais estaticas. No Atari
ele reusa o buffer de quadro ocioso para comparar as linhas e copiar
somente o intervalo entre o primeiro e o ultimo pixel alterado. Se um
controle mudou, a linha inteira volta a ser desenhada. O bit 30 de
STAMP_PLACE guarda o bit 10 de x+256. A posicao y continua em 20..29.

### Comparacao na placa

O script gera um app temporario em uma pasta nova. Usa g++ no host e
o toolchain RISC-V do IDF. As ROMs sao a fixture de joystick do Atari,
um NROM com fundo animado e a ROM 65816 de `test/cpp/snes_test.cpp`.
O teste padrao roda os tres cores otimizados. Para comparar com a referencia,
passe `--compare a2600`, `--compare nes` ou `--compare snes` ao `build.py`
em uma pasta nova por vez. Os seis blobs juntos excedem o limite de 512 KiB
por app no toolchain 6.2-beta1.

```sh
python3 tools/native/bench_s31/build.py /tmp/RV31Test
python3 tools/celerctl.py -p /dev/ttyACM0 apps install --sd /tmp/RV31Test
python3 tools/celerctl.py -p /dev/ttyACM0 shell 'grant RV31Test'
python3 tools/celerctl.py -p /dev/ttyACM0 apps run RV31Test
# Depois de o app voltar ao launcher
python3 tools/celerctl.py -p /dev/ttyACM0 shell 'cat /local/rv31testrun.txt'
```

Confira a origem `CLRN /sd/apps/RV31Test/`, os resultados de cada core e
`done` no fim do log. Para testar a LittleFS, remova o app de teste com
`apps rm --sd RV31Test` e repita a instalacao sem `--sd`.

Em 2026-12-18, na Guition com ESP-IDF 6.2-beta1, `sdkconfig.audio` e
`sdkconfig.clrn`, os tres cores otimizados passaram pelo microSD e pela
LittleFS no mesmo boot. Cada um executou 240 quadros, gerou PCM e salvou
e restaurou o estado. O log mostrou `exec=data` na PSRAM, com reuso do
mesmo endereco pelo NES e pelo SNES. O teste verifica a quantidade de
PCM gerada, sem avaliar a reproducao nos fones.

### Medicoes anteriores com ESP-IDF 6.1.0

Guition a 320 MHz, 60 quadros de aquecimento e 180 medidos por variante.
As duas geram PCM e renderizam todos os quadros. O total mede
`nativeScreen` com sincronizacao do painel, sem o menu ou a espera de ritmo.
Os tempos internos usam `rdcycle`. A referencia (`--baseline`) usa
RV32IMAFC com o mesmo compositor largo e sem a copia parcial do Atari.

| Console | Referencia (ms/quadro) | Otimizado (ms/quadro) | Reducao |
| --- | ---: | ---: | ---: |
| Atari 2600 | 13,383 | 7,261 | 45,7% |
| NES | 9,028 | 8,022 | 11,1% |
| SNES | 34,544 | 33,144 | 4,1% |

No Atari o video caiu de 10,500 para 4,717 ms. No SNES a emulacao
ainda consome 31,316 ms, dos quais 11,964 ms na PPU e 5,550 ms na APU.
Os dois perfis geraram o mesmo numero de bytes PCM e passaram no
save/load. Os ganhos dependem da ROM e de quanto muda na tela.

### SNES 1.0.2 na Guition

O 65816 agrupa esperas WAI/STP e voltas completas de LDA absoluto
de 8 bits seguido de BEQ/BNE para o mesmo LDA. O segundo atalho exige
codigo em ROM, leitura de WRAM e estado estavel. Os dois param no
proximo evento e respeitam DMA e interrupcoes. A PPU indexa os sprites
por faixas de oito linhas e percorre os bits ativos com `ctz` (Zbb).
O DSP pula a interpolacao com ganho zero e a mistura de amostras nulas.

Guition, 320 MHz, ESP-IDF 6.1.0 sem Bluetooth, painel de 1024x600,
PCM ligado, sem pular quadros. Media de 120 chamadas de `nativeScreen`
apos 90 quadros de aquecimento. Ambos os blobs RV32 usam o builder de
`ad7c39ac` com `-O2`. Os tempos incluem a sincronizacao do painel.

| Caso | 1.0.1 (ms/quadro) | 1.0.2 (ms/quadro) | Reducao |
| --- | ---: | ---: | ---: |
| ROM sintetica | 33,542 | 15,050 | 55,1% |
| Uwol Quest for Money | 40,575 | 26,917 | 33,7% |
| Bucket | 49,525 | 43,417 | 12,3% |
| Hilda | 50,350 | 37,633 | 25,3% |
| Super Mario All-Stars + World, fase de SMB | 128,150 | 77,083 | 39,8% |

A fase parte de um estado salvo apos o quadro 1650 de `snes/bench/compare.cpp`.
Desenhando um quadro a cada dois, a media ficou em 61,992 ms por quadro
emulado (16,1 emulados e 8,1 desenhados por segundo). O custo da PPU
caiu de 30,625 para 15,903 ms. O jogo ainda roda abaixo da velocidade real.
Todos os casos passaram em save/load. No host, 7.920 quadros de sete
ROMs bateram com os CRCs de video e audio da versao anterior.

## ABI (`emu_core.h`)

`uint32_t core_ctl(void* scratch, int32_t cmd, int32_t arg)` — unica entrada do
blob. Comandos canonicos (iguais no NES e no 2600):

| cmd | nome | arg | retorno |
|----:|------|-----|---------|
| 0 | INIT | tamanho da scratch em KB | capacidade de ROM em bytes |
| 1..5 | ROM_OFF/PCM_OFF/FB_OFF/STATE_OFF/STATE_SIZE | — | offset/capacidade |
| 6 | LOAD | bytes copiados em ROM_OFF | 1/0 |
| 7 | RESET | — | 1 |
| 8 | FRAME | `buttons \| render << 8` | 1 |
| 9 | SAVE_STATE | — | bytes escritos (0 = falhou) |
| 10 | LOAD_STATE | bytes validos | 1/0 |
| 11 | PCM_LEN | — | bytes de PCM do ultimo FRAME |
| 12 | SET_SCALE | `dstW << 16 \| dstH` | offset do buffer escalado |
| 13 | SET_AUDIO | != 0 liga o PCM | 1 |
| 14 | PERF | 0 emulacao / 1 escala | ciclos |
| 15 | FRAME_SCREEN | `NativeScreen*` | `0xFFFFFFFF` = sem composicao direta |
| 16..19 | GRAB_OFF/STAMP_* | carimbos do overlay | 0 quando nao suporta |
| 20+ | extensoes do console | livre | livre |

O app nunca hardcoda offsets: INIT/ROM_OFF/... devolvem o layout da scratch.
O core nao chama o JS, nao aloca task e roda **um quadro por chamada** (o
watchdog nao ve o codigo nativo).

### Atari 2600: desempenho e video

Bancada 4848 (Pitfall!, audio ligado): emulacao 73 ms -> 10 ms por quadro e
video ~63 ms -> ~1 ms; o jogo roda a 60 fps (o relogio do Pitfall anda 1 s
por segundo). O que pesava, em ordem:

- **Barramento por ciclo.** A CPU e cycle-stepped, mas TIA/RIOT nao precisam
  andar a cada ciclo: o barramento (`A2600::Bus`, inline via `stepT<B>`) so
  sincroniza a TIA/o RIOT quando o jogo acessa um registrador deles
  (`advance(n)`), e o WSYNC vira ciclos somados na escrita. Mesmo quadro e
  mesma contagem de ciclos do modelo ciclo a ciclo.
- **Desenho preguicoso por trechos.** A TIA pinta o trecho ainda nao
  desenhado antes de cada escrita/leitura de colisao; objetos sao um byte por
  pixel remontado so quando o grafico VISIVEL muda (GRP=0 e HMOVE com 0 em
  toda linha nao custam nada); fundo/playfield puros saem de 4 em 4 pixels.
- **Video direto (FRAME_SCREEN).** A linha da TIA (RAM interna) vai para o
  compositor (`common/emu_screen.h`), que escala e compoe os carimbos do
  overlay no vidro inteiro e so reescreve as linhas que mudaram. O caminho
  FRAME + SET_SCALE + nativeDraw continua como fallback (sem frameskip
  automatico no direto: jogos do 2600 piscam sprites em quadros alternados).

### Extensoes do Atari 2600

| cmd | nome | arg |
|----:|------|-----|
| 20 | SET_SWITCHES | bit2 cor, bit3 dificuldade A do P0, bit4 do P1 |
| 21 | SET_PADDLE | `paddle0 \| paddle1 << 8` |
| 22 | MAPPER | >= 0 define o override do proximo LOAD; -1 le o atual |

### SNES: o que mudou no LakeSnes e por que

Base: LakeSnes (angelo-wf, MIT; commit em `snes/core/UPSTREAM`). Toda
mudanca abaixo foi conferida quadro a quadro (video e audio) contra o
LakeSnes original em ROMs reais (golden, `snes/bench/README.md`): 68 ROMs,
3600 quadros de jogatina do Mario All-Stars, 0 diferencas.

| Mudanca | Por que |
|---|---|
| Renderizador de linha (`core/ppu_render.c`): camadas decodificadas por sliver de 8 px (planar->chunky por tabela) num z-buffer de rank main/sub; Mode 7 e hires com laco proprio; composicao com cache de cores e color math empacotado (3 canais numa conta) | o original avaliava cada camada e a janela POR PIXEL (75% do host) |
| Renderizacao ADIADA: no ponto da linha so a foto dos registradores (172 B); as linhas saem em lote antes de escrita em VRAM/CGRAM/OAM, da leitura de $213E e no vblank | mesma saida linha a linha; codigo e VRAM da PPU ficam quentes |
| Escalonador por eventos + atalho (`nextEv`): so passos com evento rodam `snes_runCycle`; APU e auto-joypad creditados sob demanda | o original rodava 180 mil passos de 2 ciclos por quadro |
| Relogio da APU inteiro (`apuOwed` + `apuFrac`, sem 64 bits) | o S3 nao tem FPU double e o blob nao linka `__divdi3`; identico ao double |
| Mapa da CPU por pagina de 8 KB (ponteiro de leitura/escrita + tempo) e barramento direto CPU/SPC (sem ponteiro de funcao) | cada acesso decodificava banco/endereco |
| Timers do SPC preguicosos (andam no acesso a $F1/$FA-$FF) | 3 decrementos por ciclo de SPC |
| ROM externa sem copia nem expansao (espelho por tabela de 32 KB) | 2,5 MB do Mario custavam 4 MB |
| Save state direto num buffer fixo (`snes_saveStateTo`) | o StateHandler crescia por realloc |

**UMA instancia por vez**: o mapa de paginas e as linhas de trabalho sao
estaticos (o blob roda um console so).

Layout da scratch e extensoes (20 SRAM_OFF, 21 SRAM_SIZE, 22 INFO, 23
PERF_PART, 24 STAMP_USED, 25 SRAM_SUM, 26 DIAG): topo de `SnesBlob.cpp`.
Botoes: 12 bits na ordem do controle; os 8 baixos em `arg & 0xFF` e os 4
altos (A X L R) em `arg >> 16` (casca `celeros.emu` 0.4.0).

**Bancada 4848 (2026-11-07, firmware API 62, Mario All-Stars)**: 4,5 fps
(LakeSnes como veio) -> ~14 fps desenhados com frameskip 1:2 (~28% da
velocidade). Media por quadro na jogatina: CPU+barramento ~20 ms, APU ~11
ms, PPU ~60 ms por quadro DESENHADO. O que a bancada mostrou:
- a regiao CLRN_FAST cai na PSRAM: com WiFi+BLE o 4848 tem ~28 KB de RAM
  interna livre (maior bloco ~7 KB);
- escrever na PSRAM com o dado em cache custa o mesmo que na pilha interna
  (medido: 2,3 ciclos/palavra nos dois); linhas de trabalho na pilha nao
  ganharam nada e ~9 KB a mais na pilha da task main derrubavam o aparelho;
- leitura espalhada da VRAM: ~160 ciclos por falta de cache;
- o custo dominante e de INSTRUCAO: CPI ~2,5-3 mesmo em laco quente (codigo
  e dados vem da PSRAM pelo barramento que o DMA do painel RGB usa ~19 MB/s
  o tempo todo). Uma linha da PPU custa ~50 mil ciclos com cache quente.
- PSRAM: o Mario (2,5 MB) pede ~3,26 MB de scratch; com a casca aberta o
  maior bloco e ~3,4 MB (a imagem do blob sai dele antes). Firmware antes da
  API 62 cortava a scratch em 2560 KB.

Metodo: app de bancada numa pasta de `/sd/apps` (o `/local` enche) chamando
FRAME_SCREEN em laco e lendo PERF/PERF_PART/DIAG, log por
`FS.appendTextFile` no SD, `S.delay(1)` por quadro.

## Formatos

- **Video**: RGB565 com bytes TROCADOS (swap565), o formato de `nativeDraw`/
  `nativeScreen`/`FrameSprite`. O core preenche o FB nativo; SET_SCALE produz
  um segundo buffer no tamanho do retangulo pedido (nearest por runs).
- **Audio**: PCM16 mono LE a 44,1 kHz. `PCM_LEN` diz quantos bytes o ultimo
  FRAME gerou; o app drena com `nativeAudio`.
- **Save state**: container `CEMU` (`emu_state.h`): magic, versao, console,
  CRC32 da ROM, tamanho/CRC do payload e secoes `tag/len`. O reader recusa
  outro console/ROM e detecta truncamento; secoes desconhecidas sao puladas.

## Build e teste

```bash
# blob do app (toolchain Xtensa do IDF; gera header CLRN v2)
# ATENCAO: --src e --include sao resolvidos a partir da PASTA do app, nao do
# repo — passe caminhos ABSOLUTOS (ou relativos a pasta do app).
node tools/sdk/celer.js native "hub_apps/Atari 2600" \
  --src "$PWD/tools/native/a2600/A2600Blob.cpp" \
  --out "$PWD/hub_apps/Atari 2600/a2600_core.bin" \
  --include "$PWD/tools/native/common" --include "$PWD/tools/native/a2600" --include "$PWD/tools/native/a2600/core"

# teste host do core (mesmo TU do blob; sem Xtensa)
g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST \
  -Itools/native/common -Itools/native/a2600 -Itools/native/a2600/core \
  -o a2600_test test/cpp/a2600_test.cpp tools/native/a2600/A2600Core.cpp
./a2600_test
```

Regras do blob (validadas pelo builder): freestanding (sem libc/RTOS/IO),
`-mno-longcalls` (texto <= ~256 KB), sem `.sdata/.sbss` (`-G0`), apenas
relocacoes `R_XTENSA_32`, entradas `core_*` em ordem de endereco (max. 8) e
512 KB por blob. O estado quente vai de `CLRN_FAST` (RAM interna quando o
loader tem folga); os buffers grandes ficam na scratch (PSRAM).

## Como adicionar um console

1. Crie `tools/native/<console>/` com `core/` (chips), a fachada, um
   `*Core.cpp` (TU unico) e um `*Blob.cpp` (`core_ctl` + layout da scratch).
2. Reuse o que der de `common/` (CPU, state, video, audio) e o padrao do
   `A2600Blob.cpp` (placement-new no `.bss`, offsets devolvidos, SET_SCALE).
3. Escreva o teste host em `test/cpp/<console>_test.cpp` (chips + ROM
   sintetica original + save/load) e adicione a linha no CI/AGENTS.
4. No app: `app.json` com `requires:["psram","native"]` e a dep
   `celeros.emu`; o `main.js` vira um adapter de bits/geometria/extensoes e o
   `test.js` modela o `core_ctl` para o harness/emulador.
5. Publique a dep e o app (`celerhub.py publish-dep`, `celer.js publish`).

Nao ha Kconfig/CMake/ledger por emulador: o core nao esta no firmware. Se o
console exigir algo novo do loader (taxa de audio, formato de pixel), suba a
API **uma vez** em `emu_core.h` + firmware, nao por console.
