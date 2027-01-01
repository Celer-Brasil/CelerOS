# Jogos e emuladores nativos (CLRN)

## Jogos da Guition S31

Os projetos ficam no [OpenApps](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native), incluindo [Faísca](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/faisca). Use `git submodule update --init open_apps` e entre em `open_apps/` para executar os comandos de cada jogo.

A [versão 1.20.0](https://github.com/Celer-Brasil/CelerOS/releases/tag/v1.20.0) oferece pacotes para o cartão microSD. Os cinco jogos também estão na Loja. Use o [perfil experimental CLRN](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs) somente com módulos e cartões confiáveis. Ele permite executar código privilegiado na PSRAM. A OTA padrão restaura a proteção e desativa esse carregador.

| Jogo | ZIP da versão | Copiar para a raiz do cartão | Dados adicionais para quem instalou pela Loja |
|---|---|---|---|
| [Faróis](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/farois/README.md) | `Farois-S31.zip` | Conteúdo de `sd/` | Nenhum |
| [FreeHeroes](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/freeheroes/README.md) | `FreeHeroes-S31-0.3.0.zip` | Conteúdo de `sd/` | `sd/freeheroes/v030/` |
| [Freedoom](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/fps/README.md) | `Freedoom-S31.zip` | Conteúdo de `sd/` | `sd/freedoom/` com os dois WADs livres |
| [Hypersomnia S31](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/hypersomnia/README.md) | `Hypersomnia-S31.zip` | `apps/` | Nenhum |
| [Hypersomnia RV](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/hypersomnia/engine/README.md) | `Hypersomnia-RV-S31.zip` | `apps/` e `hyperrv/` | `hyperrv/mini.bin` |

Para instalar apenas os dados adicionais, preserve o caminho a partir da raiz do cartão. Por exemplo, o arquivo `sd/freeheroes/v030/city.bin` do ZIP fica em `/freeheroes/v030/city.bin` no cartão. Confira os arquivos com `sha256sum -c GAMES-SHA256SUMS` na pasta dos cinco ZIPs.

O [HyperCore](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native/hypersomnia/original/README.md) depende do serviço de arena de um firmware de bancada separado. O [adaptador SMB](smb/README.md) usa um cartucho pessoal e gera apenas um pacote local.

## Aplicativo APP1 na S31

O perfil experimental `boards/guition-s31/sdkconfig.app` complementa `sdkconfig.clrn` na bancada. Requer UI, PSRAM executável e módulos confiáveis. O firmware padrão deixa `CONFIG_CELEROS_NATIVE_APPS` desligado. O aplicativo roda com privilégios do firmware.

No manifesto, use `"main": "main.clrn"`, `"topbar": false` e `"requires": ["psram", "native"]`. Compile com `build_core.py --app --target esp32s31 --compact core_app`. A imagem CLRN v2 tem uma entrada, com marcador APP1 no deslocamento 112. O carregador distingue essa entrada dos módulos auxiliares de JavaScript.

Implemente `extern "C" uint32_t core_app(CelerAppFrame*)` com [celer_app.h](common/celer_app.h). A cada chamada, valide a versão e o tamanho da estrutura. Desenhe no framebuffer RGB565 com o stride informado e informe a área alterada em coordenadas semiabertas. A saída 0 continua, 1 encerra e os demais valores indicam falha. O sistema trata a apresentação e a saída por dois dedos. Para persistir o registro do pacote, termine `storage` com NUL e marque `save`. A entrada APP1 dispensa a criação do heap Duktape do aplicativo.

Em `celerctl stats --json`, o campo `app1` vale 1 durante a sessão nativa, incluindo a carga e a liberação dos recursos. O campo `js.active` acompanha somente o contexto Duktape. Antes de instalar ou remover um aplicativo, verifique ambos. Em firmware antigo, a ausência de `app1` deixa o estado nativo desconhecido. Em testes de bancada, confirme a saída no log do aplicativo antes de remover a cópia de teste.

### Teclado e gamepad INP1 no APP1

Declare `"permissions": ["input"]` quando o app usa o barramento. O sufixo `CelerAppFrameInput` vem depois de TRF1 em [celer_app.h](common/celer_app.h). Verifique o tamanho antes de ler qualquer campo. Com permissão, defina `requestInput` uma vez. A leitura começa no tick seguinte. Um firmware anterior pode continuar usando o toque.

```cpp
if (frame->bytes >= sizeof(CelerAppFrameInput)) {
    auto* input = reinterpret_cast<CelerAppFrameInput*>(frame);
    if (input->inputAbi == CELER_APP_INPUT_V1) {
        input->requestInput = CELER_APP_INPUT_V1;
        // keys[0..keyCount) traz ate 16 eventos HID em ordem.
        // pad.seq diferente de zero indica um estado de gamepad publicado.
    }
}
```

Cada evento contém `usage`, `mods` e `down`. O aplicativo mantém as teclas pressionadas entre chamadas. O gamepad é uma fotografia do último relatório com `buttons`, `dpad` e quatro eixos de −127 a 127. Os bits seguem [InputBus.h](../../main/Hardware/InputBus.h). O ponteiro do mouse já chega pelo fluxo de toque. Sem permissão ou sem pedido, a fila permanece disponível para os outros consumidores. Teste com `g++ -std=c++17 test/cpp/native_input_test.cpp -o /tmp/native_input_test && /tmp/native_input_test`.

### Reservas opcionais de PSRAM no APP1 RV32

O empacotador de jogos 3D da C3D pode anexar à BSS até duas reservas que o [carregador](../../main/Runtime/NativeAppArena.h) aloca separadamente. Isso permite abrir um jogo mesmo quando nenhum bloco livre comporta a imagem e a BSS juntas. O aplicativo continua sujeito ao teto combinado de 12 MiB. O total de PSRAM livre e os tamanhos dos blocos disponíveis limitam a execução.

O cabeçalho v2 mantém `APP1` no byte 112 e o campo de `JOB1` no 124. Os bytes 116 a 123 contêm `RAM1` e o tamanho de uma reserva em bytes (uint32 little-endian), ou `RAM2` e dois tamanhos em unidades de 256 bytes (uint16 little-endian). Cada reserva começa em um múltiplo de 64 bytes e ocupa uma faixa consecutiva no fim da BSS. A primeira fica depois dos 4 KiB do quadro APP1 em scratch. A segunda recebe uma alocação própria. Os pedidos são feitos do maior para o menor.

O empacotador acrescenta as reservas após a linkedição. Referências relativas ao PC continuam no bloco principal. Cada reserva recebe exatamente uma relocação de dados para seu endereço inicial. O ponteiro fica depois de uma marca `RAM1` e do tamanho em bytes no descritor da imagem. A verificação de integridade cobre os descritores e a tabela de relocações. O carregador recusa a divisão se os descritores não corresponderem aos tamanhos. Se faltar memória durante a reserva dos blocos, libera os pedidos parciais e tenta o layout contíguo. Firmwares anteriores que aceitam APP1 usam o layout contíguo do mesmo pacote. O log `[Native] RAM2` confirma o uso das duas reservas.

### Leitura de recursos no APP1

O perfil de bancada com `CONFIG_CELEROS_NATIVE_APPS` fornece o sufixo opcional `CelerAppFrameAssets` de [celer_app.h](common/celer_app.h). Verifique se `frame->bytes >= sizeof(CelerAppFrameAssets)`, se `assetAbi == CELER_APP_ASSETS_V1` e se `loadAsset` está disponível. Os campos de trabalho paralelo podem ser nulos. A leitura independe de `JOB1`.

Chame `loadAsset(assetCtx, offset, length, crc)` somente da tarefa principal do aplicativo. O primeiro intervalo de 128 KiB corresponde a `assets.bin` na pasta do módulo e o seguinte a `assets1.bin`. Uma leitura pode cruzar o limite. O CRC é o CRC32 de zlib dos bytes gravados. A função devolve um ponteiro de leitura temporário em PSRAM, válido até a próxima leitura ou o fim da chamada de quadro. Arquivo ausente, dados incompletos, faixa inválida, memória insuficiente ou CRC divergente resultam em ponteiro nulo. O aplicativo não deve reter nem liberar esse ponteiro.

## Interface CIO1

No CelerOS 1.20.0, `build_core.py --io` marca o cabeçalho CLRN v2 no byte 112. Confira o marcador e o tamanho da [tabela CelerIO](common/celer_io.h) no início da memória de trabalho antes de usá-la. Cada módulo pode abrir um arquivo para leitura por posição nas mesmas pastas permitidas a `nativeLoadFile`. Durante `nativeScreen`, se `forkFrame` devolver zero, desenhe no núcleo atual. Caso contrário, chame `joinFrame` antes de reutilizar os dados do quadro.

### Saída PCM e banco AUD1 no APP1

Com `CONFIG_CELEROS_AUDIO`, confira `frame->bytes >= sizeof(CelerAppFrameAudio)`, `audioAbi == CELER_APP_AUDIO_V1` e os dois callbacks em [celer_app.h](common/celer_app.h). Use apenas na tarefa do tick. O sufixo é opcional e mantém as posições de JOB1, AST1 e multitoque.

A função `soundBank(audioCtx, bytes, crc)` lê de um a seis arquivos contíguos de `sound0.bin` a `sound5.bin` na pasta do módulo. Cada parte anterior à última contém exatamente 128 KiB. Os primeiros quatro bytes do conjunto são `AUD1`. Forneça o tamanho e o CRC32 do conjunto inteiro, incluindo o cabeçalho. O conteúdo após o cabeçalho é interpretado pelo módulo. O sistema guarda a cópia na PSRAM e devolve um ponteiro emprestado somente até o fim do tick. Uma falha devolve nulo. O banco que excede a cota de recursos da Loja requer instalação local no SD.

Use `pcm(audioCtx, samples, count)` com até 4.096 amostras PCM16 mono por chamada a 11.025 Hz. O sistema copia o bloco antes de retornar e informa quantos milissegundos estão na fila. Passe nulo e zero para consultar a fila, ou nulo e -1 para interromper e liberar a saída. O retorno -1 indica falha. O sistema também libera a fila e o banco ao sair do aplicativo.

No I2S interativo, um efeito após silêncio começa com o primeiro bloco disponível. O contador `starves` também inclui o esvaziamento normal da fila entre efeitos isolados. O reabastecimento de 200 ms se aplica à fala em fluxo contínuo.

### Transferência de pixels TRF1 no APP1

Confira `frame->bytes >= sizeof(CelerAppFrameTransfers)`, `transferAbi == CELER_APP_TRANSFERS_V1`, o ponteiro `transfer` e a operação desejada em `caps`. O sufixo vem após SWM1 e usa o mesmo `videoCtx` de `CelerAppFrameVideo`. A disponibilidade de TRF1 independe da ativação do LP.

Chame `acquireFb` antes de transferir. Use `transfer(videoCtx, &op, base, bytes)` na tarefa dona do quadro após concluir qualquer trabalho paralelo com `joinFrame`. As coordenadas são absolutas no framebuffer adquirido. Para cópias, a origem fica em `base + op.srcOffset`, com deslocamento em bytes. A faixa inteira deve caber na imagem ou BSS contígua do app. As reservas separadas RAM1 e RAM2 ficam fora dessa faixa. Um preenchimento dispensa origem. A chamada é síncrona e o retorno zero indica que o app deve desenhar por CPU. O framebuffer e o contexto valem apenas durante o tick.

### Trabalho paralelo opcional na S31

O perfil de bancada `sdkconfig.jobs` habilita `CONFIG_CELEROS_NATIVE_JOBS` somente em builds CLRN da S31. A opção fica desligada por padrão. Aplique o perfil CLRN por último, em um diretório novo. Use apenas módulos confiáveis na bancada, conforme o [aviso sobre PSRAM executável](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs).

```sh
idf.py -B build-dynamics-game -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.jobs;boards/guition-s31/sdkconfig.clrn" build
grep -qx 'CONFIG_CELEROS_NATIVE_JOBS=y' build-dynamics-game/sdkconfig
```

Um módulo CLRN v2 de cálculo solicita a extensão com `CIO1` no deslocamento 112 e `JOB1` no 124, sem `VID1`. O contrato de `forkFrame` e `joinFrame` passa a valer também durante `nativeCall`. A primeira solicitação cria uma tarefa com 12 KiB de pilha no outro núcleo. No perfil JOB1, as pilhas auxiliares de cálculo e vídeo (4 KiB) exigem RAM interna de 8 bits com capacidade DMA. Isso evita a RAM LP na S31. Se faltar memória adequada, o módulo deve executar o trabalho localmente. O proprietário libera a pilha com `vTaskDeleteWithCaps` após a última notificação. `nativeFree` e a saída do app liberam a tarefa. O carregador aguarda o fim do trabalho antes de retornar ao JS. O módulo deve aguardar explicitamente antes de ler resultados ou liberar dados locais.

O callback fica dentro da imagem do módulo, opera sem chamadas ao sistema e não deve compartilhar alocadores ou estado mutável com a tarefa principal. Confira o tamanho de `CelerIO` antes de acessar os ponteiros. Quando `forkFrame` retorna zero, execute a operação localmente. Esse caminho também funciona com as imagens CLRN anteriores.


## Video direto VID1

`build_core.py --video` grava `VID1` no byte 116 do CLRN v2. Pode ser
usado com ou sem `--io`. A [estrutura CelerScreen](common/celer_screen.h)
mantem os 32 bytes. Blobs antigos continuam com a opcao de entregar
linhas a `put`. O novo perfil dispensa os tres blocos internos da GDMA
(22,5 KiB ao todo) e permite limitar a sincronizacao da cache.

Dentro de `nativeScreen`, use `celer_video(screen)`. Em firmware antigo
o retorno e nulo. Em alvo fora do painel ou placa sem aceleradores,
`caps` e zero. O compositor comum ja acompanha as linhas alteradas e
os tres emuladores informam quando pularam o desenho. Outros cores
podem chamar `celer_video_rows(screen, primeira, quantidade)` uma vez ao
final, cobrindo todas as linhas escritas pela CPU, inclusive overlays.
Sem declaracao ou com faixa invalida, o firmware sincroniza tudo.

Exemplo para um quadro de 256x224 em RGB565 swap ja pronto na scratch,
com um alvo do mesmo tamanho. `offset` esta em bytes e o passo em pixels.

```c
CelerVideo *v = celer_video(screen);
CelerVideoOp op = {CELER_VIDEO_COPY, 0, 0, 256, 224, offset, 256, 256, 224, 0};
if (v && (v->caps & op.op) && v->submit(v->ctx, &op)) {
    celer_video_rows(screen, 0, 0);
} else {
    const uint8_t *src = (const uint8_t *)scratch + offset;
    for (int y = 0; y < 224; ++y)
        memcpy(screen->px + y * screen->stride, src + y * 512, 512);
}
```

O destino e relativo ao retangulo de `nativeScreen`. A chamada bloqueia
ate terminar. Use a tabela apenas na tarefa dona, depois de `joinFrame`
se houve trabalho paralelo. Nunca guarde a tabela para outro quadro.
Na Guition, `CELER_VIDEO_COPY` usa DMA2D sem conversao. O inicio da
origem e o passo em bytes devem estar alinhados a 64 bytes, e o ultimo
padding deve caber na scratch. `CELER_VIDEO_FILL` usa PPA com a cor na
ordem do painel. Ambos exigem largura de pelo menos 64 pixels e area
de pelo menos 8192 pixels. Sempre trate retorno zero com desenho pela CPU.
O SRM do PPA interpolou cores no teste 2x. Os cores continuam usando
vizinho mais proximo para ampliar imagens.

## Troca de quadro SWP1 na Guition S31

`build_core.py --video --swap` adiciona `SWP1` no byte 120 do CLRN v2.
A estrutura de vídeo mantém o mesmo tamanho. Com `CELER_SCREEN_SWAP` em
`screen->flags`, tanto `px` quanto as operações VID1 apontam para o buffer
inativo. O firmware aguarda o fim do trabalho no outro núcleo e a confirmação
de troca da lista GDMA antes de liberar o buffer anterior. Uma cópia DMA2D
com `celer_video_rows(screen, 0, 0)` também participa da troca.

Na imagem de jogos da S31, com `CONFIG_CELEROS_NATIVE_JOBS`, um módulo
SWP1 pode definir `screen->flags |= CELER_SCREEN_PIPELINE` no fim de um
quadro bem-sucedido. O app volta à simulação enquanto a troca está em curso.
Há somente uma apresentação pendente. O próximo acesso ao buffer inativo,
a composição de outra imagem, a liberação do módulo ou a saída do app
aguardam a confirmação da GDMA. O módulo não pode guardar ponteiros do
quadro. O tempo de `nativeScreen` pode incluir a espera do quadro anterior.
Sem o pedido ou em firmware antigo, a espera ocorre na própria apresentação.

Repinte todo o retângulo a menos que receba `CELER_SCREEN_RETAINED`.
Esse bit indica que o alvo contém a cena de **duas** chamadas atrás.
Nas primeiras duas trocas, após troca de módulo ou retângulo e após uma
intervenção do compositor, o firmware pede dois desenhos completos.
Nunca guarde `px` entre chamadas.

Desenhe a moldura no canvas JS antes de `nativeScreen`. A troca já apresenta
o quadro. O Venturi lê o toque no início do próximo ciclo e só chama
`present` explicitamente quando a troca está indisponível.
O firmware reaplica as áreas alteradas da moldura nos dois buffers em
apresentações sucessivas. O [Venturi](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Venturi) usa esse fluxo.

O pedido é opcional. Sem o bit de resposta, vale o contrato anterior,
inclusive quando o sistema precisa compor uma sobreposição. Não use
`--swap` em cores que dependem dos pixels deixados pelo último quadro.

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
python3 tools/native/build_core.py --target esp32s31 --video --src "$p/NESBlob.cpp" \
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
Antes dos cores, `video.c` testa as operacoes anunciadas no painel,
confere cada pixel e os vizinhos, e rejeita uma origem fora da scratch.
O tempo em ciclos cobre apenas a transferencia. Sem VID1 o teste de
hardware e pulado. O teste padrao roda os tres cores otimizados.
Para comparar com a referencia,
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

Guition a 320 MHz com ESP-IDF 6.2-beta1, `sdkconfig.clrn` e NimBLE,
microSD. Com `VID1 caps 3` o teste de 256x224 mediu 271745 ciclos
(0,85 ms) no preenchimento PPA e 846852 (2,65 ms) na copia DMA2D.
Os tempos incluem a sincronizacao das linhas que contem os vizinhos.
O custo de preparar os dados e a conferencia dos pixels ficam de fora.
Nas ROMs sinteticas, a media de `nativeScreen` nos 180 quadros apos
60 de aquecimento foi de 6,806 ms no Atari, 6,194 ms no NES e 8,089 ms
no SNES. Os tres geraram PCM e restauraram o estado salvo. Estes testes
usam o compositor por linhas e medem uma carga diferente da de um jogo.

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

## Emuladores da Guition S31

Na Loja, instale **Anemoia S31** ou **SNES S31** para usar toque e controle
Bluetooth. Ambos exigem o [perfil experimental CLRN](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs).
Os pacotes não incluem jogos. Use suas próprias ROMs. Os dois apps leem as
mesmas pastas dos emuladores multiplataforma, mas salvam o progresso em
pastas separadas. Para reproduzir os pacotes da Loja, use `--gamepad` nos
comandos de geração.

### Anemoia S31

O [perfil NES para a Guition](nes/bench/README.md) usa os mesmos
[paineis de toque](common/s31_ui.js) do SNES e compoe o video no outro
nucleo. O Anemoia do catalogo continua com o perfil multiplataforma.

### SNES S31

O SNES S31 usa outro pacote (`celeros.sness31`) e diretorio de saves.
Ela le os mesmos diretorios de ROMs do SNES. Requer o perfil CLRN da
Guition. A [interface da S31](common/s31_ui.js) ja vai no pacote.
Para gerar uma pasta nova e instalar no SD
com a placa pareada, rode na raiz do repositorio

```bash
python3 tools/native/snes/bench/build_s31.py build-snes-s31/SnesS31
python3 tools/celerctl.py -p "$PORT" apps install --sd build-snes-s31/SnesS31
node tools/native/snes/bench/test_ui.js
```

Para usar um controle Bluetooth, gere a pasta com `--gamepad` para incluir
a permissao `input`. Consulte os [controles e testes da interface](snes/bench/README.md).

O builder pede `--io --video`. Com `forkFrame` e `joinFrame` a PPU pode desenhar
as 64 primeiras linhas enfileiradas enquanto o 65816 continua. Escritas
em VRAM, OAM ou CGRAM e leituras de status esperam o lote. No vblank
o desenho restante coincide com a execucao da APU. Nos quadros pulados,
o outro nucleo executa lotes de audio ja devidos. Sem os callbacks o
mesmo blob roda em serie. O comando 23 com argumento 5 mostra os lotes
concluidos no ultimo quadro (bits 0, 1 e 2, respectivamente).

O XespV copia blocos alinhados de 128 bits no nucleo 1. No nucleo 0
uma instrucao vetorial pode migrar a tarefa para o 1 e serializar os dois
trabalhos. O compositor usa o framebuffer direto no caminho paralelo.
O contrato do trabalhador nao permite chamar o SO. O SNES usa VID1 para
limitar as linhas sincronizadas. O caminho rapido do modo 1 depende apenas
da configuracao das camadas, com retorno ao geral para janelas, mosaico
ativo, tiles grandes ou outra combinacao de prioridades e color math.

Guition a 320 MHz, CelerOS 1.20.0 API 64, tela de 1024x600, imagem de
686x600. Super Mario Bros. em All-Stars + World (USA), estado anterior ao
quadro 1800 de `snes/bench/compare.cpp`. O teste injeta o mesmo roteiro
de botoes por 720 quadros. Cada janela de 120 quadros mede o tempo total
do laco de `celeros.emu` instrumentado, incluindo controles, envio de PCM
e espera. As medias agregadas dividem o total de quadros pelo tempo.

| Modo | Tempo (s) | Emulados/s | Desenhados/s | Desenhos |
|---|---:|---:|---:|---:|
| Auto, ritmo pelo PCM | 13,714 | 52,50 | 26,18 | 359 |
| Desenha tudo | 17,284 | 41,66 | 41,66 | 720 |

No auto as janelas variaram de 45,20 a 60,15 emulados/s. Nas duas
execucoes o sistema aceitou PCM nos 720 quadros. Medindo apenas
`nativeScreen`, com geracao de PCM mas sem envio ao player ou carimbos,
os **primeiros 240** quadros passaram de 62,84 ms no 1.0.2 para 16,32 ms.
Nos **720** a media do novo blob foi 17,92 ms. Os tempos da PPU e da
APU se sobrepoem. O [painel da Guition](../../boards/guition-s31/README.md#display-refresh-profiles)
tem relogio proprio. Com o app instalado, o controlador contou 2.000
VSYNC em 43,107 s (46,40 Hz), sem timeout ou underrun nesse intervalo.

### Comparacao dos blobs no firmware com VID1

Mesmo roteiro de 720 quadros, perfil CLRN com NimBLE e a mesma imagem
de firmware para as quatro execucoes. O blob anterior pede apenas CIO1.
O novo tambem pede VID1. Cada linha inclui controles, PCM e espera.

| Blob | Modo | Tempo (s) | Emulados/s | Desenhados/s | Desenhos |
|---|---|---:|---:|---:|---:|
| Anterior | Auto | 13,430 | 53,61 | 27,70 | 372 |
| VID1 | Auto | 13,387 | 53,78 | 28,09 | 376 |
| Anterior | Desenha tudo | 16,834 | 42,77 | 42,77 | 720 |
| VID1 | Desenha tudo | 16,877 | 42,66 | 42,66 | 720 |

O player aceitou PCM em todos os quadros. As diferencas de velocidade
entre blobs ficaram abaixo de 0,4% em quadros emulados por segundo.
Uma passagem por modo nao demonstra ganho de FPS. Isolando `nativeScreen`
sem os carimbos e o envio ao player, a media foi 16,82 ms com o blob
anterior e 17,45 e 16,90 ms em duas passagens com VID1. O SNES dispensa
os buffers de GDMA e sincroniza so a faixa alterada. A escala e os
controles sobrepostos ainda usam a CPU. No acompanhamento do painel,
12000 VSYNC em 258,644 s, sem timeout ou underrun.

### SNES S31 com atualizacao por blocos

O compositor guarda oito assinaturas de 32 pixels por linha (7 KiB para
224 linhas). Na escala de 2 a 3 vezes, amplia apenas o intervalo entre
o primeiro e o ultimo bloco alterado. A troca de controles, o redesenho
forcado e a entrega por GDMA continuam permitindo a linha inteira. O
modo 1 detecta quais dos tres planos sao transparentes ao decodificar
os tiles. Se so ha um plano secundario visivel e BG1 esta vazio, uma
consulta por pixel ja inclui a mistura com a cor de fundo.

Comparacao na mesma S31, com VID1 nas duas versoes, mesmo estado e
roteiro de 720 quadros descritos acima. Uma execucao por modo e versao.

| Compositor | Modo | Tempo (s) | Emulados/s | Desenhados/s | Desenhos |
|---|---|---:|---:|---:|---:|
| Linha inteira | Auto | 13,377 | 53,82 | 28,48 | 381 |
| Blocos | Auto | 13,067 | 55,10 | 35,36 | 462 |
| Linha inteira | Desenha tudo | 16,840 | 42,76 | 42,76 | 720 |
| Blocos | Desenha tudo | 15,303 | 47,05 | 47,05 | 720 |

O player aceitou PCM nos 720 quadros de cada execucao. Sem envio de
PCM e sem controles sobrepostos, `nativeScreen` passou de 17,23 para
16,15 ms por quadro. A taxa de desenho pode ultrapassar os 46,40 Hz
do painel. O controlador contou 14000 VSYNC em 301,752 s sem timeout
ou underrun. O [teste no host](snes/bench/README.md) conferiu tambem
a escala de 686x600 em 5400 quadros. Uma primeira assinatura FNV por
bloco deixava pixels antigos no quadro 1225. A versao com rotacao passou
no roteiro completo, em serie, em paralelo e com salto de quadros.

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
