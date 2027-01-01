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

**Firmware 1.24.2 · API JS 71**

* **10,9 MB de armazenamento na SmartDisplay** — no lugar de 3,4 MB, com o mesmo slot único da CYD. Rode o **CelerOS Flasher** uma vez pelo cabo USB e escolha a opção 2 para mudar uma placa em uso sem perder apps, arquivos ou Wi-Fi. A SmartDisplay que ficar no esquema antigo continua atualizando por Wi-Fi.

**Na 1.24.1**

* **1408 KB de armazenamento em toda CYD** — o slot único agora é o padrão de fábrica, no lugar dos 768 KB. Para mudar uma CYD em uso, rode o **CelerOS Flasher** uma vez pelo cabo USB e escolha a opção 2: ele faz backup da placa inteira, mantém apps, arquivos e Wi-Fi, e retoma se o cabo cair. A CYD que ficar no esquema antigo continua recebendo atualizações por Wi-Fi.
* **O Flasher atualiza sem apagar** — em qualquer placa que já roda o CelerOS.
* **A App Store volta a instalar pacotes na CYD**, e o sistema deixa mais RAM livre para os apps nessa placa.

**Na 1.24.0**

* **Slot único na CYD** — com `partitions_4MB_single.csv`, o espaço para apps e arquivos sobe de 768 KB para 1408 KB, e o firmware passa a ter 2 MB no lugar de 1,6 MB. Cada atualização é um pacote assinado com o delta de ida e o de volta. O aparelho ensaia o resultado antes de reiniciar, o bootloader continua depois de uma queda de energia, e um firmware que não fica 30 segundos de pé é desfeito.
* A imagem da CYD ficou menor que a da 1.23.1, mesmo com a função nova.

**Firmware 1.23.1 · API JS 71**

* **Primeira atualização entregue por delta** — um aparelho na 1.23.0 baixa só a diferença (de 3 a 61 KB conforme a placa, no lugar de 1,4 a 3,7 MB) e reconstrói o resto a partir do firmware em execução.
* **A CYD não reinicia mais sozinha em apps lentos** — na placa de um núcleo, um app que desenhava mais devagar que o ritmo pedido deixava a tarefa ociosa sem rodar, e o watchdog reiniciava o aparelho após 15 segundos. Versões antigas de Ajustes sempre caíam nisso.
* A instalação de firmware pelo cabo também funciona enquanto a atualização anterior ainda espera a confirmação de 30 segundos.

**Firmware 1.23.0 · API JS 71**

* **Diagnóstico de memória e controle de serviços** — `System.memoryInfo()` e `System.setServiceRunning()` (API 71) mostram a RAM interna e a PSRAM (livre, maior bloco, fragmentação) e listam os serviços de fundo com o estado. Ajustes ganha a página Memória nas placas com PSRAM; sob pressão o sistema pausa serviços não essenciais e os retoma quando a memória volta.
* **Atualização OTA por delta** — o Hub publica `<base>-<alvo>.bin` junto da imagem completa; o aparelho reconstrói o firmware novo a partir da partição em execução mais o delta e só permite o boot depois de conferir o SHA-256 da imagem inteira com o manifesto assinado. Se algo falhar, ele baixa a imagem completa.
* **Jogos nativos sem motor JS** — com o perfil de bancada (`sdkconfig.app`), um app cujo `main` é `main.clrn` (APP1) abre pelo carregador CLRN sem heap Duktape; os jogos Godot da C3D chegam assim.
* **Uma regra por borda** — a borda de baixo é da navegação (deslizar para cima mostra Voltar, Início e Recentes), a de cima é a bandeja de notificações na largura inteira (o segundo arrasto abre os ajustes rápidos), em qualquer app; em tela cheia com a barra automática o primeiro arrasto só revela a barra.
* **O Storage sobrevive à NVS cheia** — valores de apps que não cabem na pequena partição NVS vão para arquivos protegidos em `/local` (`AppStore`), sem mudar o `Storage.*` para os apps.
* **Apps de fábrica vêm do manifesto da placa** — `boards/boards.json` lista os `factory_apps` de cada placa, no lugar dos arquivos `data-exclude.txt`; na CYD o tinfl fica na ROM.
* Atualize a App Store (3.5.1), os Ajustes (2.10.0) e os jogos depois do firmware; a Loja agora instala jogos nativos APP1 (`main.clrn`).

**Firmware 1.22.0 · API JS 68**

* A CYD volta a ler as senhas de Wi-Fi salvas e a abrir conexões HTTPS. A Loja carrega o catálogo em blocos menores para caber na RAM.
* Configure o OpenRouter uma vez em **Ajustes > Segurança > Chaveiro**. Chat IA, Qwen, Quiz IA e Croqui CAD podem usar o mesmo token.
* Depois de atualizar o firmware, abra a Loja para atualizar os apps.

Versões anteriores — 1.21: bytecode na flash na CYD, bateria na S31; 1.20: CelerLink por Wi-Fi; 1.19: a S31 ganha canal próprio; 1.18: render nativo, gamepad e teclados Bluetooth; 1.15: código nativo carregável (CLRN); 1.13: CelerKit UI 2.0 e Wi-Fi como app JS; 1.12: forense de crash; 1.11: OTA assinada e o agente de frota; 1.8: a família de engines de jogo e a malha BLE; 1.5–1.7: IA no aparelho, voz e o toolkit UI. Histórico completo nas [releases](https://github.com/Celer-Brasil/CelerOS/releases).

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

A borda inferior é da navegação em todas as telas, como num tablet Android. Em um app com a barra automática, deslize para cima a partir da borda inferior, em qualquer ponto da largura, para subir os botões Voltar, Início e Recentes; eles se escondem três segundos após o último toque. Com a barra fixa os botões estão sempre à vista. Na tela inicial, deslizar para cima abre a gaveta de apps. Para abrir **Recentes**, suba e mantenha o dedo na tela por meio segundo antes de soltar. Salve seu trabalho antes de sair. Ao reabrir, cada app restaura apenas o que ele próprio salvou.

### Notificações e ajustes rápidos

A borda superior é a bandeja de notificações, na largura inteira. Puxe para baixo a partir da barra de status ou da borda do topo, em qualquer app, para ver as notificações e os atalhos de Wi-Fi, Não perturbe, Lanterna e Ajustes. Toque em uma notificação para ler mais ou deslize o cartão para o lado para dispensá-lo.

Puxe para baixo de novo (ou toque em **Expandir** ou puxe o cabeçalho) para ajustar brilho e volume. Deslize para cima para recolher os controles e de novo para fechar; no fim de uma lista longa, deslizar para cima fecha a bandeja. Toque no **X** para fechar. Em um app em tela cheia o primeiro puxão só revela a barra superior do app, como no modo imersivo do Android; o seguinte abre a bandeja.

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
* **Apps de fábrica** — Nas placas com tela, a LittleFS traz Loja, Ajustes, Wi-Fi e Núcleo. A [lista por placa](boards/boards.json) acrescenta o instalador SD, os painéis de sistema, drivers e a tela inicial conforme o hardware. Jogos, demos, testes, assistentes e o agente de frota são opcionais. A OTA preserva os apps instalados.
* **App Store e Installer** — navegue e instale apps do [CelerOS Hub](https://os.celer.tec.br) via Wi-Fi, ou instale manualmente a partir do cartão SD.
* **Jogos e bibliotecas compartilhadas** — um stack de jogos de verdade no runtime JS: a **CelerGame como família de deps compartilhadas** (`celeros.game` + `.fx`/`.spr`/`.tilemap`/`.ui`; a engine monolítica antiga segue como shim de compatibilidade), canvas nativo com pool de sprites (`System.setNativeCanvas`, API 28), física verlet em C++ (`System.verlet*`, API 31), corpos rígidos nativos que giram, empilham e tombam (`System.rigid*` + sprites rotacionados, API 33), efeitos sonoros misturados na música (`System.sfx`, API 32) e dependências compartilhadas no hub (`deps.json`, API 30 — família de jogos/física/malha/SFX/grade instalam uma vez por aparelho; teto de app de 1 MB). Supernova, Detona! (cujo duelo 1×1 roda pela malha) e Arrasa! (estilingue contra fortalezas de goblins) são construídos nela.
* **Jogos nativos (APP1) e controle de memória** — com o perfil de bancada da S31 um app cujo `main` é `main.clrn` roda GDScript compilado pelo carregador CLRN sem heap Duktape; os seis jogos Godot da C3D chegam assim. `System.memoryInfo()` e `System.setServiceRunning()` (API 71) mostram a fragmentação e controlam os serviços de fundo.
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
| **Devkit barebone** (qualquer placa ESP32 comum, ex. DOIT DevKit v1) | ESP32 | nenhuma — LED na placa (GPIO2) | Botão BOOT (GPIO0) | 4 MB flash, sem tela: apps rodam headless via `System.button()` + `System.led`; Wi-Fi pelo shell serial; canal OTA `updates/devkit`; app **Barebone** opcional ([wiki](https://github.com/Celer-Brasil/CelerOS/wiki/Devkit-Barebone)) |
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

# Imagem LittleFS de data/ (apps essenciais por placa)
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
