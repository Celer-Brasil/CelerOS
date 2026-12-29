<p align="center">
  <img src="Documentation/assets/celeros_logo.png" alt="CelerOS" width="480"/>
</p>

# CelerOS

[English](README.md) | **Português (BR)**

Crie apps em JavaScript para ESP32, teste no computador e instale por USB ou pela [Loja do CelerOS](https://os.celer.tec.br/#loja). O CelerOS é um sistema operacional de código aberto para telas sensíveis ao toque, relógios e placas sem tela.

[Instale na placa](https://github.com/Celer-Brasil/CelerOS/releases/latest) · [Crie seu primeiro app](Documentation/App_Development_Guide.pt-BR.md) · [Explore os exemplos](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps) · [Apresentação](https://os.celer.tec.br/docs/apresentacao.html) · [Teste 3D no Linux](https://github.com/Celer-Brasil/C3D/blob/main/README.pt-BR.md)

**Experimente o Croqui CAD 1.10 na Guition S31.** Desenhe uma planta offline, deixe duas paredes perpendiculares e altere uma medida. Compare a prévia com o original antes de exportar em DXF. [Faça o exercício de geometria](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps/Croqui#teste-de-um-triângulo-com-três-medidas-travadas).

## 3D em tempo real no ESP32-S31

Na **Guition S31**, o Venturi 0.5.0 atingiu **46,4 FPS** em uma área de voo de **1024 × 464** pixels
com o perfil SIMD. É o limite de atualização do painel na configuração de bancada usada no teste.

| Venturi · voo em perspectiva | Salmoura · personagens em 3D | Visor 3D · modelo GLB |
| :---: | :---: | :---: |
| <img src="Documentation/assets/imgs/s31-venturi.png" width="320" alt="Nave entre os arcos do vale com 46,4 FPS no painel"/> | <img src="Documentation/assets/imgs/s31-salmoura.png" width="320" alt="Dalva atrás do gerador na sala de máquinas"/> | <img src="Documentation/assets/imgs/s31-aguia.png" width="320" alt="Águia do cume e painel de desempenho"/> |

[Venturi](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Venturi), [Salmoura](https://github.com/Celer-Brasil/Salmoura) e [Visor 3D](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Visor3D) agora usam a [C3D](https://github.com/Celer-Brasil/C3D/blob/main/README.pt-BR.md), nossa engine 3D de código aberto. Experimente a cena Orbit no Linux sem precisar da placa.

As três capturas mostram protótipos no perfil nativo experimental (CLRN), desativado no firmware padrão.
[Veja as cenas em tamanho original e as medições na wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Renderizacao-3D).

## Novidades

**Firmware 1.22.0 · API JS 68**

* A CYD volta a ler as senhas de Wi-Fi salvas e a abrir conexões HTTPS. A Loja carrega o catálogo em blocos menores para caber na RAM.
* Configure o OpenRouter uma vez em **Ajustes > Segurança > Chaveiro**. Chat IA, Qwen, Quiz IA e Croqui CAD podem usar o mesmo token.
* Na Guition S31, use o teclado dividido em modo paisagem ou dite uma planta no [Croqui CAD](https://github.com/Celer-Brasil/CelerOS-OpenApps/blob/main/apps/Croqui/README.md). Confira a prévia antes de aplicar as mudanças. O desenho por toque funciona offline. Os pedidos por voz enviam áudio ao OpenRouter e podem consumir saldo.
* Depois de atualizar o firmware, abra a Loja para atualizar os apps. A imagem de fábrica da S31 também inclui Teste STT e Teste TTS.

**Firmware 1.21.0 · API JS 64**

* A CYD pode guardar bytecode JavaScript na flash quando a RAM está baixa. Atualize a App Store e o Celer Agent na Loja para reduzir o consumo de memória dos serviços ociosos.
* A [Guition S31](boards/guition-s31/README.md#battery-and-power) mostra a carga estimada da bateria. Uma interrogação indica que a leitura de tensão está indisponível.
* [Anemoia S31 e SNES S31](tools/native/README.md#emuladores-da-guition-s31) trazem botões laterais e suporte a controle Bluetooth. Ambos exigem o perfil experimental CLRN e ROMs próprias. A OTA padrão substitui perfis personalizados.
* O [`celerctl top`](tools/README_USBTOOL.pt-BR.md) mostra a variação da RAM interna e separa o tempo de desenho do tempo de envio para a tela.

**Firmware 1.20.0 · API JS 64**

* O [CelerLink por Wi-Fi](Documentation/JS_API_Guide.pt-BR.md#58-celerlink-por-wi-fi) usa o vínculo BLE já salvo. A opção `auto:` tenta Wi-Fi e depois BLE. O dispositivo remoto precisa oferecer o servidor TLS do CelerLink.
* Música e efeitos do app param ao sair. No perfil A2DP da Guition, ajuste o volume pela barra superior.
* Os [jogos para Guition S31](tools/native/README.md) exigem o perfil experimental CLRN. A imagem padrão mantém a proteção da PSRAM.

**Firmware 1.19.0 · API JS 63**

* A Guition JC1060F570C ganha pacote de fábrica e canal OTA próprio. O launcher de seis colunas acompanha o arrasto no painel de 1024 × 600.
* O perfil padrão usa NimBLE para Celer Link, CelerNet e HID. A API `System.btAudio` exige o perfil A2DP opcional. O carregador experimental de código nativo para o S31 fica desativado por padrão.
* Após atualizar o firmware, abra a Loja para atualizar apps e módulos. A OTA preserva os dados e os apps instalados.

Firmware 1.18.0 — a rodada do vidro nativo (API JS níveis 59–62):

* **Core nativo escreve direto no vidro** — `System.nativeScreen(h, fnIdx, ...)` (API 60) chama uma entrada do blob com uma vista do framebuffer (`&NativeScreen`): o framebuffer do próprio painel RGB na SmartDisplay com as linhas saindo por GDMA, ou o quadro do app com caixa suja nos demais alvos; `System.nativeGrab()` lê o alvo de volta para o scratch do blob. O Anemoia (emulador de NES) foi de 16 para 52–60 fps com som a 480x450 na bancada. `System.setAlpha(0..255)` (API 59) mistura os primitivos imediatos com o alvo — jogo em tela cheia com controles translúcidos por cima.
* **O gamepad virou input do OS** — `Input.pad(state)`/`Input.padState()` (API 61) é um canal de broadcast (estado corrente + `seq`, sem fila para drenar): o driver residente **Controle BT** injeta o pad e o launcher move o foco da grade, abre apps (A), volta (B) e sai para o home (guide), enquanto o stick direito dirige o ponteiro e o R2 clica. Apps com a permissão `"input"` fazem o diff do mesmo canal a cada quadro — consumidores nunca brigam.
* **Teclados e mouses Bluetooth** — `BT.state().kind` (API 62) classifica o device conectado pelo HID Report Map (`kbd`/`mouse`/`combo`/`pad`) e o `BT.paired()` carrega nome + tipo por bond; um teclado físico digita em todo campo de texto (layout US, Shift/Caps Lock, Enter/Esc, Backspace com repeat) e a dep `celeros.hid` decodifica reports de teclado/mouse sobre o parser da `celeros.gamepad`. Fones Bluetooth não funcionam: o rádio S3 não tem Bluetooth Classic (A2DP) nem ISO/LE Audio.
* **Forense de crash para código nativo** — a linha do `crash.txt` (layout 2/3) agora carrega o motivo arquitetural do panic (`InstructionFetchError`, `LoadStoreError`, ...) e a base de execução do blob carregado, e um fetch proibido na janela de dados da PSRAM se denuncia sozinho. O loader também mudou: imagem na RAM interna e scratch na PSRAM.
* **Ociosidade mais leve** — a sonda de maior bloco livre no `System.delay`/`UI.end` roda a cada 500 ms nas placas com PSRAM (a caminhada a cada 100 ms sobre 5 MB de heap custava tempo de quadro mensurável na bancada).

Firmware 1.15.0, antes disso — a rodada do código nativo carregável (API JS níveis 57–58):

* **Código nativo carregável (SPIKE)** — um blob autocontido de C/C++ (`core.bin`, formato CLRN, teto de 512 KB) compilado fora do firmware é carregado pelo `System.nativeLoad()` (scratch na PSRAM, até 2560 KB; janela de instrução via `esp_mmu_map`, blobs v2/v3 relocáveis), invocado pelo `System.nativeCall()`, alimentado por `nativeWrite/nativeLoadFile/nativeSaveFile/nativeDraw/nativeAudio` (API 58) e liberado pelo `System.nativeFree()`; o `System.appDir()` expõe o caminho do pacote instalado. Só em placas S3 com PSRAM — apps testam com `getInfo().hasNative`.
* **Anemoia, o emulador de NES** — um core de NES inteiro (CPU/PPU/APU, mappers) embarca como blob `core.bin` e a ROM carrega da pasta do próprio app; a rodada também transformou o demo nativo de bancada em app de hub.
* **Gamepad Bluetooth LE** — transporte cru `BT.*` (scan, conexão, SMP Just Works com bonds no NVS, fila de reports de input, saída de rumble) com o parsing dos reports na dep `celeros.gamepad`, não no firmware. (API 57)
* **Onda da RAM interna** — a stack da task do `Net` assíncrono (24 KB), corpos de POST da web, buffers de linha do screencap e o WAV/base64 do mic migraram para PSRAM-first, e os pools do controller BLE enxugaram na SmartDisplay: a bancada foi de um mínimo histórico de 88 B livres na interna para ~26 KB estáveis.

Firmware 1.14.0, antes disso — a rodada do OS first-class (API JS nível 56):

* **Contrato do app verificado no aparelho** — o `api` do `app.json` é checado antes do heap ser criado (um app incompatível recebe uma tela nativa de "requer atualização" em vez de morrer em `TypeError`) e o `main` declarado passa a ser honrado. O novo `App.info()` expõe id/name/version/dataDir/api/runtimeApi e as permissões concedidas; o novo `Net.fetch()` espera a rede, repete GETs com backoff e sempre devolve um resultado tipado (`NO_NETWORK`/`TIMEOUT`/`TRANSPORT`/`HTTP`/`TRUNCATED`) em vez de um `null` silencioso.
* **Boot resiliente** — instalações de app interrompidas são journaladas e revertidas para a última versão que rodou; atualização de app de sistema em boot instável é desfeita; 3 boots falhados seguidos entram em modo seguro (home app e autostart suspensos, com aviso na tela).
* **Política de atualização nativa** — a checagem automática de firmware saiu do app Nucleo para um serviço do OS (gates puros com teste no host; checagens cacheadas por 5 minutos para o app antigo não bater duas vezes no hub).
* **Pontas endurecidas na bancada** — erros honestos de scan/connect no portal WiFi, barramento I²C do OLED do cão fechado para apps, pinos de touch/IMU do watch negados a apps, conserto do input do encoder e a camada de tap de modal do game.ui 1.4; a imagem de módulos de fábrica encolheu ~12–30% por módulo (os mesmos bytes que o hub serve).

Firmware 1.13.0, antes disso — a rodada do CelerKit (API JS nível 52):

* **CelerKit UI 2.0** — apps de fábrica e do hub reescritos sobre o kit `celeros.app` (`style`, `icons`, `widgets`, `rows`, `list`, `form`, `caps`): App Store 3.0 (1.648 → 437 linhas), Settings 2.0, Installer 2.0 (instalação transacional — staging `.new`, MD5 por arquivo, rename em lote com rollback), Terminal, Snake e mais 14 apps do hub; no watch seis apps agora cabem no vidro redondo, e os apps USB do devkit-s3 também subiram no kit.
* **WiFi virou app JS** — a tela nativa de configuração saiu do firmware: `System.openWifiSetup()` agora abre o `celeros.wifi` 2.0.0, que dirige o portal cativo nativo pelas novas chamadas `System.wifiPortalStart/Poll/Stop/Ssid`, e o `Net.wifiConnect` arma reconexão automática no sucesso. O objeto `AI` virou opção de build (Kconfig `CELEROS_JS_AI`, desligado na CYD) — apps testam com `typeof AI`. (API 52)
* **Extras nativos de UI nas S3** — `UI.custom(id, x, y, w, h, sig, draw)`, a pilha `UI.clip`/`UI.unclip` e `UI.extras` (Kconfig `CELEROS_UI_EXTRAS`, só S3): o firmware limpa e recorta uma área declarada pelo app e só a repinta no quadro total ou quando a assinatura muda. Na CYD o kit usa o caminho base com a mesma API.
* **Jogos viram projetos nativos do Studio** — Detona! 1.2.4, Arrasa! 2.1.3, Lenda de Celer 2.2.4 e Supernova 3.1.2 vivem como cenas/tilemaps/entidades em `open_apps/studio_games/` (fonte única; as antigas cópias planas em `hub_apps/` foram removidas), com menus no `celeros.game.ui` 1.4 (E.ui.menuBox/menuCard) e slots de sprite expondo `E.spr.id` (spr 1.7.3).
* **Modo programa do Celer Studio** — projetos `runtime:"app"` geram apps de telas Kui sem dependência de engine (cabem na CYD), o copiloto de IA embutido (`studio ai`) edita o projeto, scripts exportam props tipados e a imagem de dados de fábrica vai minificada para as placas de 4 MB caberem o kit inteiro.

Firmware 1.12.0, antes disso — a rodada da forense (API JS nível 51):

* **Forense de crash** — um crash do firmware guarda um retrato da RAM na RTC e escreve `crash.txt`, e nas placas com vidro desenha uma tela de crash com QR; o Celer Agent reporta crashes do firmware ao cloud. A senha do WiFi passou a ser cifrada em repouso (AES-CCM), o watch ganhou modo pen drive USB (MSC) e as sessões de app registram telemetria no `apps.log`.
* **Estado do vidro para apps** — `System.isScreenOn()` e `System.screenState()` ("on|dim|aod|off", API 51): o motor de jogo pausa update/draw com a tela apagada e repinta no acordar (`E.onSleep`/`E.onWake`).

Firmware 1.11.6, antes disso — a rodada da frota (API JS nível 50):

* **OTA assinado** — o manifesto `update.json` passa a carregar uma assinatura ECDSA P-256 sobre `version`, `api_version`, `firmware_sha256` e `variant`; o aparelho confere contra a chave pública embutida no firmware e continua validando o SHA-256 do stream antes de trocar o slot de boot. Manifesto HTTPS sem assinatura válida é recusado, e a chave privada nunca entra no repositório. Na bancada, uma placa 1.11.5 aceitou um manifesto 1.11.6 assinado; a 1.11.6 recusou um manifesto mais novo com assinatura ruim sem baixar o firmware e permaneceu na versão.
* **Agente de frota** — o novo app de sistema `celeros.agent` roda um serviço em background (svchost, API 50): heartbeat com firmware/API/apps/capacidades e comandos de OTA assinado, atualização de apps, self-update, reboot, sync e diagnostics. Os pacotes vêm do hub com MD5 conferido antes do `System.installZip`, a fila de comandos sobrevive a reboots e um manifesto recusado pelo firmware vira falha no ack, não "sem atualização". O heartbeat declara `caps.ota_signed`, para o plano de controle saber se o aparelho valida a assinatura ECDSA.
* **Rede e OTA no background** — serviços agora usam `Net.request`/`Net.download` com a permissão `net` e `System.otaStart`/`restart`/`installZip` com `system`, sem bombear o app em foreground (`present()` é pulado no svchost). O agente herda só o que o app declarou e o dono concedeu.
* **Oito placas** — o devkit ESP32-S3 headless (`devkit-s3`, USB Host + objetos JS `USB`/`Input`) entra na família, ao lado do nó de câmera ESP32-CAM, do devkit clássico, CYD/CYD-VSPI, SmartDisplay, cão robô e watch Waveshare. Cada placa tem seu canal OTA assinado.
* 1.11.0–1.11.5, no meio do caminho, trouxeram o SHA-256 do stream, o `System.epoch()`, o instalador de app.zip único, a saída do app antes do OTA, o gate duro de `firmware_sha256` em HTTPS e o download retomável endurecido na bancada.

Firmware 1.8.2, antes disso — a rodada dos jogos (API JS nível 36):

* **Supernova 2.4, Detona! 0.8 e Arrasa! 1.1** — três jogos completos agora sobre a **CelerGame, a engine de jogos entregue como família de dependências compartilhadas** (`celeros.game` core + módulos `.fx`/`.spr`/`.tilemap`/`.ui`): um shooter de sprites 480×480 em **canvas nativo** (API 28), um bomberman de grade cujo **duelo 1×1 roda pela malha Bluetooth** — lobby, convite e melhor de 3 na **mesma arena construída a partir de uma semente compartilhada**, com apenas eventos discretos de um quadro cruzando o rádio — e um jogo de física estilingue contra fortalezas de goblins. A `celeros.engine` monolítica segue no hub como shim de compatibilidade 1.2.5 que monta a família.
* **Dependências compartilhadas no hub** (API 30) — a família da engine de jogos, física, malha, SFX e bibliotecas de grade instalam uma vez e todo app reutiliza (`deps.json`): os pacotes ficaram menores e o teto de tamanho dos apps subiu de 128 KB para **1 MB**.
* **Física verlet nativa** (`System.verlet*`, API 31) e **corpos rígidos nativos** (`System.rigid*`, API 33) — integração, relaxamento e colisões em C++ para mundos com milhares de pontos; corpos que giram, empilham e tombam. A dependência de física está na 2.1: os helpers `P.world`/`P.tiles`/`P.flow` saíram (na 2.0) — as grades foram para `celeros.grid`, os caixotes que rolam para `System.rigid*`. Physics Drop 4 e o app Bench Fisica já usam.
* **Jogos que soam e se movem direito** — o `System.sfx` mistura efeitos sonoros na música (API 32 — um único slot de áudio antes travava o jogo), só os retângulos que mudaram vão para o vidro (até 8 dirty boxes por quadro) e a interrupção do painel da SmartDisplay saiu do core JavaScript: a imagem não treme mais e as placas com PSRAM ganham até ~2× mais quadros por segundo.
* A 1.8.1, no meio do caminho, fez a **atualização over-the-air sobreviver à viagem**: uma conexão caída retoma por HTTP Range do último byte gravado, com backoff crescente, e o `celerctl push` confere se a placa bootou mesmo o slot que ele gravou.

Firmware 1.8, antes disso (API JS nível 27) — a matilha:

* **A matilha** — os CelerOS se descobrem e formam uma **malha Bluetooth multi-salto** (CelerNet, API 26–27): cada nó repete sozinho (as placas no meio não precisam de app nenhum), a presença leva o **papel** de cada aparelho (som, mic, tela, patas, LEDs) e as mensagens viajam direto ou em broadcast até 434 bytes por até 8 saltos. O serviço **Pack**, por cima, passa a **música chiptune em curso para o vizinho com alto-falante** — do mesmo ponto da música — e entrega envelopes de app com deduplicação.
* **Seis apps que vivem na malha** (App Store): **Sonar** (radar da vizinhança em anéis de saltos, ping real de RTT e perda, censo), **Batata Quente** (a batata voa por unicast com o pavio correndo), **Mural** (recadinho da casa que alcança quem estava **desligado**, sincronizando pelo algoritmo Trickle), **Sentinela** (vigia por IMU/microfone com alarme em duas vias), **Coral** (coro de 4 vozes com **entrada sincronizada** compensando o atraso de cada salto) e **Pong Duplo** (pong espelhado pelo Celer Link, pareamento por código).
* **Rádio blindado na bancada (3 placas, 2026-10-07)** — o unicast fragmentado agora **chega de verdade**: as cópias redundantes dividem uma identidade só e remendam os fragmentos perdidos umas das outras; os relays saem da frente da rajada e se cancelam quando um vizinho já repetiu; o rádio arbitra entre a malha, o Celer Link e os scans do app; e o roaming do Wi-Fi só escaneia com o sinal realmente fraco (um scan conectado deixava o Bluetooth **surdo por ~9 s a cada 39 s**).
* **RAM para viver na matilha** — stacks pelo pico medido, `.bss` na PSRAM nas placas S3 e o vazamento das re-tentativas do CelerLink consertado: o relógio agora segura malha + phone link + Wi-Fi sem entrar em colapso de RAM interna (o mínimo na bancada era 1,6 KB).
* **meshsim no CI** — os apps da malha agora rodam **de verdade, em N nós simulados**, na suíte de testes do host: relógio virtual em lockstep por nó, um ar que modela TTL/saltos, fragmentos de 14 bytes com perda por enlace, a fila TX de 96 quadros tudo-ou-nada, envelopes do Pack e até o pareamento do Celer Link — os cenários roteiram toques em cada nó e conferem o que cada tela desenhou e o que voou no ar.

O firmware 1.7, antes em outubro: o **cão que fala** — `AI.speak()` TTS tocado ao vivo (API 24), a LLM escrevendo a própria coreografia (`dog_script`), a marcha hop com o giro de barriga, latidos renderizados por IA em QOA, o **celerctl por Wi-Fi** (Debug Bridge + `provision`), o profiling do `celerctl top` e os logs persistentes em `/local/log`, mais uma rodada de robustez pelo runtime.

O firmware 1.6: o **toolkit UI** (`UI.*`, API 22), **apps JS multi-arquivo** com `require()` (API 23) e instalação multi-arquivo na App Store, a **voz 2.0** (a LLM coreografa o cão via `dog_sequence`) e o **Celer Link selado** com quadros AES-GCM (API 21).

Antes disso, no ciclo da 1.5: IA no aparelho (`AI.chat` com function calling, API 18–20), voz e a **wake word "Hi Celer"** rodando no chip (API 19–20), o debugger JavaScript por USB, o deep sleep do watch com sentinela ULP-RISC-V, o **Phone Link** pelo [Gadgetbridge](https://gadgetbridge.org) (`Phone.*`, API 15), **plugins de watchface** (API 16), APIs de runtime 12–17 (timers, `Storage` por app, HTTP assíncrono, `playTone`/`playWav`, permissões), a sexta placa (devkit barebone), o **CelerOS Flasher** e o **SDK de apps**.

## Tela inicial e gaveta de apps

Na Guition S31 e na SmartDisplay 480 × 480, deslize para cima a partir do meio da tela ou toque em **Todos os apps** (**Apps** na SmartDisplay). Deslize para os lados para mudar de página. Para voltar, deslize para baixo no meio da grade ou toque em **Início**. Na tela inicial, deslize para baixo pelo meio para ver as notificações.

* Toque em **Buscar** ou na barra no topo da gaveta. A busca ignora maiúsculas e acentos do português. O contador mostra quantos apps correspondem ao filtro. Toque no texto para editar ou no **x** para limpar.
* Toque em **+** nos favoritos e escolha um app na gaveta. A busca e as páginas continuam disponíveis. Os números indicam a posição dos atalhos já fixados. Escolher um deles move o atalho para a vaga. **Cancelar** volta sem alterar nada.
* Na tela inicial, segure um ícone por 600 ms e arraste até os favoritos. A prévia mostra o resultado. Solte para mover, trocar dois favoritos ou substituir um atalho por uma sugestão ou app recente. Solte fora da fileira para cancelar.
* Segure um app e solte sem arrastar para ver **Fixar** ou **Tirar**. Com os quatro lugares ocupados, **Fixar** permite escolher qual atalho substituir. **Remover** exige uma confirmação separada e apaga o app e seus dados.
* **Recentes** abre os cartões dos últimos quatro apps da grade usados desde a inicialização. Cada cartão mostra a hora de abertura. Toque para reabrir, deslize o cartão para cima ou toque no **X** para tirá-lo do histórico. **Limpar tudo** apaga o histórico em RAM e preserva apps, dados e favoritos.
* Toque nos três pontos ou segure uma área vazia do início por 600 ms para personalizar a tela. Escolha **Favoritos** ou **Grade** para definir a tela de abertura e de saída dos apps.

### Escala e legibilidade

Em **Tela inicial**, escolha **Compacto**, **Padrão** ou **Grande**. Em **Texto dos apps na grade**, escolha **Auto**, **Menor** ou **Maior**. A prévia mostra as colunas e linhas disponíveis na gaveta. As escolhas são salvas ao tocar. Use **Pronto** para sair.

A densidade estimada usa a diagonal nominal e a resolução. A escala lógica parte de 160 dpi por unidade de referência. Largura disponível, proporção, tamanho dos ícones e fonte limitam a grade. No padrão, cabem 6 × 4 apps na S31 de 7" e 4 × 3 na SmartDisplay de 4". A escala afeta o launcher, a central de notificações e os diálogos Kui. O espaço virtual de 240 × 320 dos apps e o modo de pixels nativos continuam disponíveis.

O recurso é opcional no firmware (`CONFIG_CELEROS_LAUNCHER_HOME`). As outras placas mantêm o launcher anterior.

### Gestos de navegação

Deslize para cima a partir do **centro da borda inferior** e solte para ir ao início. Para abrir **Recentes**, suba e mantenha o dedo na tela por meio segundo antes de soltar. Volte à borda antes de soltar para cancelar. Em um app, esses gestos encerram a execução como o X da barra superior. Salve seu trabalho antes de sair. Ao reabrir, cada app restaura apenas o que ele próprio salvou.

Os cantos inferiores continuam abrindo notificações. Em **Tela inicial**, na opção **Centro da borda inferior**, escolha **Notificações** para restaurar esse gesto em toda a borda ou **Início e recentes** para navegar pelo centro. A escolha é mantida após reiniciar.

### Notificações e ajustes rápidos

Na S31 e na SmartDisplay, puxe do centro da borda superior para ver as notificações e os atalhos de Wi-Fi, Não perturbe, Lanterna e Ajustes. Toque em uma notificação para ler mais ou deslize o cartão para o lado para dispensá-lo.

Toque em **Expandir** ou puxe o cabeçalho para baixo para ajustar brilho e volume. Para abrir esses controles diretamente, puxe do canto superior esquerdo. Esse atalho mantém as notificações como não lidas até a lista aparecer. Deslize para cima para recolher os controles. Toque no **X** para fechar a central.

## Screenshots

| Launcher | App Store | Settings |
| :---: | :---: | :---: |
| <img src="Documentation/assets/imgs/celeros-launcher.png" width="260" alt="Launcher"/> | <img src="Documentation/assets/imgs/celeros-appstore.png" width="260" alt="App Store"/> | <img src="Documentation/assets/imgs/celeros-settings.png" width="260" alt="Settings"/> |
| **Terminal (teclado acoplado)** | **Snake** | |
| <img src="Documentation/assets/imgs/celeros-terminal.png" width="260" alt="Terminal"/> | <img src="Documentation/assets/imgs/celeros-snake.png" width="260" alt="Snake"/> | |

*Capturas do framebuffer real de uma SmartDisplay 4" (firmware 1.5) via `celerctl screencap`.*

### Watch Waveshare AMOLED 2.06

| Watchface (tela inicial) | Launcher |
| :---: | :---: |
| <img src="Documentation/assets/imgs/watch-watchface.png" width="220" alt="Mostrador do relógio"/> | <img src="Documentation/assets/imgs/watch-launcher.png" width="220" alt="Launcher do watch"/> |

*O watch boota direto no mostrador (papel de parede, passos, bateria); swipe pra cima abre o launcher. Desde a 1.5 o mostrador também carrega notificações do celular, clima, música e widgets de plugins. Mesmo `celerctl screencap`, pelo USB nativo.*

### CYD (2.8" 320x240, sem PSRAM)

A CYD roda o mesmo firmware e os mesmos apps, mas é uma máquina bem menor que
a SmartDisplay (ESP32 com ~320 KB de RAM e sem PSRAM, painel SPI de 2.8" e
toque resistivo), então a experiência é visivelmente mais simples:

* **Apps esticados.** Os apps JS são desenhados para um canvas 240x320 em
  retrato; no vidro 320x240 em paisagem eles são escalados 1,33x na largura e
  0,75x na altura — texto e formas ficam achatados.
* **Apps podem piscar.** Não há RAM para um quadro fora da tela, então os
  apps JS desenham direto no painel (`System.isBuffered()` é `false`). A UI
  do sistema (launcher, diálogos, barra superior dos apps) é composta em duas
  faixas pequenas e não pisca, mas um app que limpa e redesenha a tela
  inteira a cada evento vai piscar.
* **Mais lenta.** Um redesenho de tela cheia é limitado pelo SPI de 40 MHz
  (~31 ms); apps grandes levam 1–2 s compilando ao abrir (Settings, App Store).
* **Memória apertada.** Um app recebe ~220 KB de RAM interna (parte em IRAM,
  mais lenta); o teto prático é um `main.js` de ~60 KB, e apps grandes levam
  alguns segundos para abrir. Apps maiores aparecem como "Requer PSRAM" na
  loja.
* **Toque resistivo.** Pede um toque mais firme e calibração no primeiro
  boot; os alvos são pequenos (ícones de 48 px, barra superior de 20 px).
  Também dá para operar a tela pelo navegador com o espelho ao vivo.
* **Hardware da placa também em JS.** O LED RGB do verso, o sensor de luz
  (brilho automático) e o conector de alto-falante funcionam via
  `System.led` / `lightLevel` / `beep`.
* **Sem cartão SD** por enquanto (o slot divide o barramento do display).

## Funcionalidades

* **Runtime de apps JavaScript** — apps interativos em ES5 rodam nativamente via Duktape (API nível 64): desenho estilo canvas, toque e teclado na tela acoplado (`System.keypad*`), sistema de arquivos com storage privado por app, timers, rede HTTP/JSON (bloqueante e assíncrona) e pacotes multi-arquivo com `require()` (API 23).
* **IA e voz no aparelho** — `AI.chat()` conversa com a DeepSeek ou a OpenRouter de qualquer app (assíncrono, TLS, function calling; as chaves ficam fora da sandbox JS) e o `AI.speak()` (API 24) transforma texto em **voz no alto-falante**, tocada ao vivo direto do TTS sem nada passar pela RAM. O `Mic.*` grava WAV de 16 kHz atrás de uma permissão `mic` (com corte do silêncio das pontas no `stop`), e os apps **Chat IA** e **Qwen** são um cliente de chat e um assistente de voz push-to-talk. No cão robô, a wake word **"Hi Celer"** roda no próprio aparelho (detector microWakeWord próprio, TFLite Micro) e comandos de voz ("hi celer, senta") dirigem as pernas — que a LLM também coreografa diretamente, chegando a escrever o próprio script (`WakeWord.*`, API 20; `dog_script`, Dog Face 1.10).
* **Debugger JavaScript** — `celerctl debug MeuApp` anexa um debugger Duktape pelo USB: breakpoints (inclusive condicionais), step into/over/out, eval, watches, call stack, reinício com sync do fonte e pausa automática em erros não capturados (alvos ESP32-S3).
* **UI immediate-mode** — layout adaptativo (`main/Display/Layout.h`): os mesmos apps escalam de 240x320 até 480x480, com ícones PNG decodificados para um cache RGB565+A4.
* **Apps de sistema em JS** — Settings, App Store, Installer, Help, Web Server, Terminal, Snake, Chat IA, Qwen e as demos (HTTP Demo, Touch Test) moram na partição LittleFS; o firmware carrega só o core (isso cortou ~330 KB da imagem da CYD). Cada placa escolhe o app de casa nessa imagem (Watchface no watch, Barebone no devkit headless — o resto é filtrado por `boards/<b>/data-exclude.txt`) ou traz o próprio overlay (Dog Face no cão, os seis apps do watch).
* **App Store e Installer** — navegue e instale apps do [CelerOS Hub](https://os.celer.tec.br) via Wi-Fi, ou instale manualmente a partir do cartão SD.
* **Jogos e bibliotecas compartilhadas** — um stack de jogos de verdade no runtime JS: a **CelerGame como família de deps compartilhadas** (`celeros.game` + `.fx`/`.spr`/`.tilemap`/`.ui`; a engine monolítica antiga segue como shim de compatibilidade), canvas nativo com pool de sprites (`System.setNativeCanvas`, API 28), física verlet em C++ (`System.verlet*`, API 31), corpos rígidos nativos que giram, empilham e tombam (`System.rigid*` + sprites rotacionados, API 33), efeitos sonoros misturados na música (`System.sfx`, API 32) e dependências compartilhadas no hub (`deps.json`, API 30 — família de jogos/física/malha/SFX/grade instalam uma vez por aparelho; teto de app de 1 MB). Supernova, Detona! (cujo duelo 1×1 roda pela malha) e Arrasa! (estilingue contra fortalezas de goblins) são construídos nela.
* **Atualização over-the-air** — firmware direto do aparelho (Settings → System Updates), pelo navegador (página de upload `/update`) ou via `celerctl ota push`. Os manifestos são assinados com ECDSA P-256 e o aparelho confere a assinatura e o SHA-256 do stream antes de trocar de slot; veja [tools/README_OTA.md](tools/README_OTA.md).
* **Frota no background** — o app `celeros.agent` roda como serviço: heartbeat com firmware/API/apps/capacidades e comandos de OTA assinado, atualização de apps, self-update, reboot, sync e diagnostics. A fila sobrevive a reboots e `caps.ota_signed` informa ao plano de controle se o firmware valida a assinatura do manifesto.
* **Configuração de Wi-Fi por portal cativo** — sem credenciais salvas? O aparelho abre o access point `CelerOS-Setup-XXXX` e você configura o Wi-Fi pelo celular. O Wi-Fi reconecta sozinho se o roteador cair.
* **Tela ao vivo no navegador** — `/screen` espelha o display via Wi-Fi (quadros RLE servidos bloco de linhas por bloco, então o aparelho segue fluido) e repassa seus cliques como toques.
* **Hardware da placa em JS** — LED RGB (`System.led`), sensor de luz com brilho automático (`System.lightLevel`), alto-falante (`System.beep`), linhas de relé nas SKUs "Y" da SmartDisplay (`System.relay`), servos (`System.gpio.servo`) e hardware de placa de robô — bateria, microfone, pad capacitivo, NeoPixel (`System.battery`/`micLevel`/`touchPad`/`neopixel`). O watch acrescenta IMU com pedômetro e raise-to-wake (`Sensors.*`), bateria, RTC que segura a hora sem rede e volume de áudio (`System.setVolume`). O devkit sem tela expõe o botão BOOT (`System.button()`, API 17).
* **Energia de smartwatch** — no watch Waveshare a escada de tela dim depois de alguns segundos, cai para um mostrador always-on com anti burn-in e então entra em deep sleep automático, guardado por uma sentinela ULP-RISC-V que vigia os botões, a bateria e o cabo (o PWR acorda em ~100 ms, e levantar o pulso também); o aparelho boota direto no mostrador. O cão robô mantém um watchdog de bateria por ULP enquanto dorme.
* **Celer Link (BLE)** — link Bluetooth LE entre CelerOS próximos (API 9): ponha uma placa num robô e dirija pelo app de outra placa (`CelerLink.scan/connect/send` — o app Celer Remote do hub faz exatamente isso). Desde a API 11 o link pareia com código de 6 dígitos e desafio-resposta com chave por bond. Roda na SmartDisplay, no watch e no cão robô.
* **A matilha — malha BLE (API 26–27)** — os aparelhos formam uma **malha multi-salto** com configuração zero (`CelerNet.*`): cada nó repete sozinho, a presença leva o papel de cada aparelho (`caps`), mensagens diretas ou em broadcast até 434 B / 8 saltos, e o unicast fragmentado chega (as cópias redundantes remendam os fragmentos perdidas umas das outras). O serviço **Pack** (`Pack.*`), por cima, passa a música chiptune em curso para o vizinho com alto-falante e entrega envelopes de app com deduplicação. Os apps da malha (Sonar, Batata Quente, Mural, Sentinela, Coral) vivem nela — veja a [wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Pack-Mesh); um simulador multi-nó (`test/meshsim`) cuida da honestidade disso tudo no CI.
* **Phone Link (Gadgetbridge)** — o relógio pareia com o Android via BLE se passando por um Bangle.js (app [Gadgetbridge](https://gadgetbridge.org)): notificações com alerta em tela cheia, controle de música, clima, chamadas recebidas e achar celular (`Phone.*`, API 15).
* **Notificações e alarmes** — central de notificações do sistema (apps disparam toasts/histórico via `System.notify`; no watch uma notificação nova acorda a tela com alerta em tela cheia) e alarmes persistentes com tela de disparo própria (API 15).
* **Plugins de watchface** — apps instalados estendem o mostrador do relógio com linhas de widget (`watchface.js` + `System.launchApp`, API 16); veja a [wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Plugins-de-Watchface).
* **Flash sem toolchain** — todo [release no GitHub](https://github.com/Celer-Brasil/CelerOS/releases) traz pacotes por placa (firmware + imagem LittleFS) e o **CelerOS Flasher**, um flasher gráfico para Linux/Windows com esptool embutido.
* **SDK de apps** — `tools/sdk/celer.js`: scaffold, lint contra a API real do firmware, types para o editor, emulador headless (snapshots PNG, um PNG por marco do relógio com diff de pixels), dev loop no aparelho e publicação, com zero dependências npm.
* **Companheiro `celerctl`, USB ou Wi-Fi** — ferramenta estilo adb pelo link serial **ou por TCP/Wi-Fi** (a Celer Debug Bridge; o `provision` deixa uma placa pronta num comando): shell interativo, push/pull de arquivos, logcat ao vivo (timestamps, filtros e dump não-destrutivo), o debugger JS, atualização de firmware in-place, screencap e profiling por task (`top`). Os logs persistem no aparelho (`/local/log/kern.log` + `apps.log`; `dmesg`/`appslog` no Terminal), e o último erro de app persiste em `/local/lastcrash.txt` (`lasterror` no shell). Veja [tools/README_USBTOOL.md](tools/README_USBTOOL.md).
* **PIN nas Settings** — PIN numérico opcional (SHA-256 com salt, tratado nativamente) protege as Settings, com sessão de desbloqueio de 60 s.
* **Gerenciador web com autenticação** — arquivos, editor de texto e upload de firmware pelo navegador, protegidos por HTTP Basic Auth (senha exibida no app Web Server ou no `celerctl info`).
* **Gerenciador de arquivos** — explorador e editor de texto no LittleFS e no cartão SD.

## Placas Suportadas

| SmartDisplay 4" | CYD |
| :---: | :---: |
| <img src="Documentation/assets/imgs/celeros-home.jpg" width="300" alt="SmartDisplay rodando o CelerOS"/> | <img src="Documentation/assets/imgs/CYD2432S028R.jpg" width="300" alt="CYD"/> |

| Placa | SoC | Display | Toque | Observações |
|---|---|---|---|---|
| [**Guition 7"** (JC1060F570C)](boards/guition-s31/README.md) | ESP32-S31 | 7" IPS 1024x600 RGB | Capacitivo GT911 | 16 MB de flash e 16 MB de PSRAM, microSD via SDMMC, RX8025, ES8389, Ethernet e RS485. Imagem de fábrica e OTA |
| **SmartDisplay 4"** (Guition ESP32-S3-4848S040) | ESP32-S3-N16R8 | IPS 4" 480x480 RGB (ST7701) | Capacitivo GT911 | 16 MB flash / 8 MB PSRAM, microSD (`/sd`), alto-falante I2S (NS4168 — `System.beep`); SKUs "Y" de parede com 1 ou 3 relés (`System.relay`) |
| **CYD** (ESP32-2432S028R, "Cheap Yellow Display") | ESP32 | ILI9341 2.8" 240x320 SPI | Resistivo XPT2046 | Variante clássica witnessmenow (TFT no HSPI 14/13/12, toque em pinos dedicados, backlight GPIO21); LED RGB, sensor de luz e alto-falante (GPIO26) em JS; slot SD desligado por enquanto; calibração de toque no primeiro boot |
| **CYD-VSPI** (variante não testada) | ESP32 | ILI9341 2.8" 240x320 SPI | Resistivo XPT2046 | Pinout legado (TFT no VSPI 18/23/19, barramento de toque compartilhado, backlight GPIO22) mantido para placas cabladas assim — **nunca testada no hardware**; build com `-DCELEROS_BOARD=cyd-vspi` |
| **Cão robô** (SpotPear ESP32-S3 AI Robot Dog, ZZPET `zzpet-s3`) | ESP32-S3R8 | OLED SH1106 128x64 de 1,3" (cara) | Pad capacitivo (GPIO10) | 16 MB flash / 8 MB PSRAM embutida, 4 servos de perna, microfone + alto-falante I²S, 2x WS2812, bateria no ADC; boota no app **Dog Face** (olhos expressivos, gaits com rampas e keepalive dead-man); controlado por outra placa CelerOS via Celer Link BLE ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Robo-Cachorro)) |
| **Watch Waveshare AMOLED 2.06** (ESP32-S3-Touch-AMOLED-2.06) | ESP32-S3R8 | AMOLED redondo 2.06" 410x502 QSPI (CO5300) | Capacitivo FT3168 | 32 MB flash / 8 MB PSRAM embutida, PMU AXP2101, RTC PCF85063 + IMU QMI8658 (pedômetro) + codec ES8311 no I²C, microSD; boota no app **Watchface**; escada de tela com always-on display e deep sleep automático sob uma sentinela ULP-RISC-V (o PWR acorda em ~100 ms); `celerctl` pelo USB nativo ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Watch-Waveshare)) |
| **Devkit barebone** (qualquer placa ESP32 comum, ex. DOIT DevKit v1) | ESP32 | nenhuma — LED na placa (GPIO2) | Botão BOOT (GPIO0) | 4 MB flash, sem tela: apps rodam headless via `System.button()` + `System.led`; Wi-Fi pelo shell serial; canal OTA `updates/devkit`; boota no app **Barebone** ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Devkit-Barebone)) |
| **Devkit ESP32-S3 headless** (ESP32-S3 N16R8) | ESP32-S3 | nenhuma — headless | nenhum | 16 MB flash / 8 MB PSRAM, `CELEROS_UI=n`; USB Host com os objetos JS `USB`/`Input` (API 48), canal OTA `updates/devkit-s3`; placa de referência da frota/agente; build com `-DCELEROS_BOARD=devkit-s3` |
| **ESP32-CAM** (AI-Thinker, módulo ESP32-S) | ESP32 | nenhuma — o "vidro" é o sensor OV2640 | nenhum (LED de flash no GPIO4 como lanterna) | 4 MB flash / 4 MB PSRAM; nó de câmera da rede de sensores do CelerNet: `Camera.*` (API 35 — fotos e QR on-device), apps e módulos no microSD, malha NimBLE (`CAPS_CAMERA`), slots OTA de 1,81 MB; fonte de 5 V firme (brownout é a falha nº 1), GPIO0 no GND para gravar; canal OTA `updates/esp32-cam` |

As definições de placa ficam em `boards/<placa>/` (defaults de sdkconfig) e
`main/Boards/<placa>/` (mapa de pinos e driver de display). Selecione o alvo
com `-DCELEROS_BOARD=<placa>` (os ids da tabela). A UI é adaptativa à resolução, então
adicionar um painel é, na maior parte, um novo perfil de placa.

## Compilando e Gravando

O CelerOS usa **ESP-IDF v6.2-beta1**. Ao trocar de SDK, use um novo diretório de build.

```bash
git clone https://github.com/Celer-Brasil/CelerOS.git && cd CelerOS
git submodule update --init          # LovyanGFX, C3D, OpenApps
source ~/esp/v6.2-beta1/esp-idf/export.sh  # ESP-IDF v6.2-beta1 instalado

# Guition JC1060F570C (ESP32-S31)
idf.py -B build-guition-s31 -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 build

# SmartDisplay 4" (ESP32-S3)
idf.py -B build -DSDKCONFIG=build/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/smartdisplay/sdkconfig.defaults" \
  -DCELEROS_BOARD=smartdisplay set-target esp32s3
idf.py -B build build flash -p /dev/ttyUSB0 monitor

# CYD (ESP32 clássico)
idf.py -B build-cyd -DSDKCONFIG=build-cyd/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/cyd/sdkconfig.defaults" \
  -DCELEROS_BOARD=cyd set-target esp32
idf.py -B build-cyd build flash -p /dev/ttyUSB0 monitor

# Watch Waveshare AMOLED 2.06 (ESP32-S3, USB-Serial/JTAG nativo)
idf.py -B build-watch -DSDKCONFIG=build-watch/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/waveshare-watch/sdkconfig.defaults" \
  -DCELEROS_BOARD=waveshare-watch set-target esp32s3
idf.py -B build-watch build flash -p /dev/ttyACM0 monitor

# Cão robô SpotPear (ESP32-S3, USB-Serial/JTAG nativo)
idf.py -B build-dog -DSDKCONFIG=build-dog/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/spotpear-dog/sdkconfig.defaults" \
  -DCELEROS_BOARD=spotpear-dog set-target esp32s3
idf.py -B build-dog build flash -p /dev/ttyACM0 monitor

# Devkit barebone (ESP32 clássico, sem tela)
idf.py -B build-devkit -DSDKCONFIG=build-devkit/sdkconfig \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/devkit/sdkconfig.defaults" \
  -DCELEROS_BOARD=devkit set-target esp32
idf.py -B build-devkit build flash -p /dev/ttyUSB0 monitor

# Imagem LittleFS de data/ (apps de sistema + ícones + demos)
tools/flash_data.sh smartdisplay /dev/ttyUSB0    # ou: cyd|spotpear-dog|waveshare-watch|devkit <porta>

# Servidor OTA local de testes
python3 tools/ota_server.py --board smartdisplay
```

Os componentes de terceiros (ArduinoJson, esp_littlefs, nlohmann/json) são
baixados pelo component manager do ESP-IDF; o LovyanGFX é um submodule —
clonar com `--recurse-submodules` ou rodar `git submodule update --init`.

## Apps JS e Documentação

Os [apps independentes da Loja](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/apps) e [os três projetos 3D](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects) vivem no **CelerOS-OpenApps**. Os apps de fábrica ficam em `data/apps` e nas pastas das placas. Explore [os jogos do Studio](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/studio_games), [os exemplos de programas](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/studio_apps) e [os jogos nativos da Guition S31](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/tools/native). O SDK, os emuladores e o teste do carregador nativo ficam no CelerOS.

Para testar a versão dos apps usada por este checkout, rode

```sh
git submodule update --init open_apps
node tools/sdk/celer.js test open_apps/apps/Cronometro --ms 600
```

* [Wiki](https://github.com/Celer-Brasil/CelerOS/wiki) — arquitetura, build, placas, ferramentas e guias (gerada por CI a partir de [`wiki/`](wiki/) no repo).
* [Guia de Desenvolvimento de Apps](Documentation/App_Development_Guide.pt-BR.md) ([in English](Documentation/App_Development_Guide.md)) — como empacotar um app JS (`app.json`, estrutura de pastas, ícones).
* [Guia da API JavaScript](Documentation/JS_API_Guide.pt-BR.md) ([in English](Documentation/JS_API_Guide.md)) — referência completa do runtime JS e dos bindings nativos (inclui AI, Mic e WakeWord).
* [tools/README_USBTOOL.pt-BR.md](tools/README_USBTOOL.pt-BR.md) ([in English](tools/README_USBTOOL.md)) — referência de comandos do `celerctl` e o protocolo do link.
* [tools/README_OTA.pt-BR.md](tools/README_OTA.pt-BR.md) ([in English](tools/README_OTA.md)) — esquema de manifest OTA (`update.json`) e canais de atualização.
* [components/README.md](components/README.md) — componentes auxiliares vendados e patches locais.

Harness desktop para os apps pré-instalados (sem hardware):

```bash
node test/js_harness/run.js
```

## Roadmap

* Mais placas (ajuda com bring-up é bem-vinda — perfis de placa são pequenos e autocontidos; o [devkit barebone](https://github.com/Celer-Brasil/CelerOS/wiki/Devkit-Barebone), o [cachorro robô SpotPear](https://github.com/Celer-Brasil/CelerOS/wiki/Robo-Cachorro), o [watch Waveshare AMOLED 2.06](https://github.com/Celer-Brasil/CelerOS/wiki/Watch-Waveshare) e o [nó de câmera ESP32-CAM](https://github.com/Celer-Brasil/CelerOS/wiki/Placas-Suportadas) foram os quatro últimos a pousar).
* Mais APIs de hardware no runtime JS (sensores I2C/SPI), e voz/wake word em mais placas.

## História e Créditos

O CelerOS começou como um fork do
[KryonOS](https://github.com/Haris16-code/KryonOS), do Haris, e desde então
divergiu bastante: a base Arduino/PlatformIO foi trocada por ESP-IDF 6.1, o
stack gráfico migrou para o LovyanGFX, os apps de sistema foram para
JavaScript e as ferramentas foram reconstruídas em torno do `celerctl` e do
CelerOS Hub. Obrigado, Haris, pelo excelente ponto de partida!

## Licença

O CelerOS é licenciado sob a [GNU General Public License v3.0](./LICENSE).
