# Hypersomnia RV 0.4.0 para Guition S31

O app `HyperRV` roda uma partida local de eliminação em **fy_minilab**.
Há um aliado e dois adversários controlados pelo jogo. Vence quem fizer
cinco pontos. O app de treino 0.1 continua na pasta separada `Hypersomnia`.

## Jogar

- Use o direcional esquerdo para andar. Afaste o dedo do centro para correr.
- Toque no cenário para mirar e disparar. Segure a mira amarela para
  acompanhar um rival. Movimento e tiro aceitam dois dedos simultâneos.
- Toque em **Armas** na barra inferior. A partida congela enquanto você
  escolhe uma arma. Use **Fechar** para manter a atual. Se você já estava
  em pausa, a partida continua pausada depois da escolha.
- Use **Recarregar** ou esvazie o carregador. Trocar de arma interrompe a
  recarga e conserva a munição de cada uma. Na rodada seguinte, você
  mantém a arma escolhida e recebe os três carregadores cheios.
- **Pausa** e **Voltar** congelam e retomam a rodada. **Sair** fecha o app.

| Arma | Balas | Dano por tiro | Intervalo | Recarga |
| --- | ---: | ---: | ---: | ---: |
| CyberSpray | 50 | 12 | 40 ms | 1 s |
| Baka47 | 30 | 40 | 100 ms | 1,4 s |
| Deagle | 8 | 98 | 475 ms | 1,5 s |

Os bots usam a CyberSpray. Cada projétil conserva o dano da arma que o
disparou, mesmo se você trocar de arma antes do impacto. A dispersão e
o recuo da mira foram adaptados para o controle por toque.

## Origem dos módulos e do conteúdo

O build usa [TeamHypersomnia/Hypersomnia em fd812be](https://github.com/TeamHypersomnia/Hypersomnia/tree/fd812be1053eaead68a06f30fd3717cfaa9a6caf).
Os [recursos visuais e a arena são CC0](https://github.com/TeamHypersomnia/Hypersomnia/blob/fd812be1053eaead68a06f30fd3717cfaa9a6caf/hypersomnia/content/README.md).
O pacote exclui ícones de login social e do editor. As licenças do código
AGPLv3, do Box2D e do LZ4 acompanham o app em `credits.json`.

- `profile_s31.py` extrai o fluxo de `standard_solver`, o passo lógico, as
  fases de entrada, a mira, a chamada de física e os parâmetros das três armas.
  Mantém 14 chamadas de `standard_solve` na ordem do código de origem.
- `local.hpp` e `combat.hpp` adaptam o registro de entidades, as filas,
  o movimento, disparos, danos e recarga para capacidades fixas. O mundo
  Box2D do projeto usa colisão contínua com 57 obstáculos, quatro limites,
  quatro personagens e 64 projéteis reutilizáveis.
- `match.hpp` implementa as rodadas e a navegação local dos bots. A lógica
  usa passos de 1/60 s, até quatro por quadro. Em baixa taxa de quadros,
  o tempo do jogo avança mais devagar. O contador de passos fica parado
  durante a pausa, o intervalo entre rodadas e a espera inicial.
- `content.py` e `pack.cpp` leem o JSON, posições de nascimento, texturas,
  âncoras e 12 luzes. O conversor pré-calcula o cenário RGB565 a um quarto
  da escala linear. As caixas são fixas e alguns materiais usam substitutos.
  A câmera e os personagens são desenhados em 512 × 300 e ampliados para
  1024 × 600. O carregador verifica o tamanho e o identificador do arquivo,
  descompacta a cena e reutiliza os 1.264 KiB temporários para o quadro de vídeo,
  os sprites do arsenal, o estado da partida e o alocador do Box2D.
  As imagens extras ocupam 9.490 bytes em LZ4 no núcleo e 84.000 bytes
  após a carga. A arena no SD é idêntica à da versão 0.3.0.
- Este porte parcial cobre uma arena e três armas. Faltam o Cosmos completo,
  outros modos de jogo, compra e inventário completos, áudio e multiplayer.

## Compilar e instalar

Na raiz do CelerOS, use Git, Python 3, Node, GCC/G++ e a toolchain
riscv32-esp-elf do ESP-IDF 6.2-beta1. O empacotador local
`tools/native/build_core.py` precisa oferecer `--compact`, `--baseline` e
`--io`. O cabeçalho `tools/native/common/celer_io.h` define a interface CIO1.
O núcleo testa o tamanho da tabela e a presença dos callbacks antes de usar
o segundo núcleo. Na ausência deles, a mesma rotina cobre a tela inteira.
O primeiro build baixa a revisão fixada em `build-hypersomnia/upstream`.
As adaptações geradas ficam fora do clone, em `include` e `rv` dentro de
`build-hypersomnia`.

```sh
python3 tools/native/hypersomnia/engine/build.py
```

Extraia `build-hypersomnia/rv/Hypersomnia-RV-S31.zip` na raiz do cartão.
O ZIP inclui as pastas `apps/HyperRV` e `hyperrv`. Mantenha a cena e o
núcleo da mesma compilação. Para instalar via USB, crie a pasta
`/sd/hyperrv` na primeira instalação e use os comandos abaixo.

```sh
python3 tools/celerctl.py -p /dev/ttyACM0 mkdir /sd/hyperrv
python3 tools/celerctl.py -p /dev/ttyACM0 push build-hypersomnia/rv/mini.bin /sd/hyperrv/mini.bin
python3 tools/celerctl.py -p /dev/ttyACM0 apps install build-hypersomnia/rv/HyperRV --sd --run
```

O build executa o teste de host e o lint do app. O teste rejeita arquivos
truncados e alterados, compara os dois modos de saída de vídeo, testa
movimento, disparo, troca de armas, recarga e pausa e simula uma partida
até cinco pontos.

## Medidas na Guition S31

Bancada com CelerOS 1.19.0, API 63, RISC-V RV32IMAFC e painel de 1024 × 600.
O núcleo usa o perfil básico da toolchain. Os primeiros testes com o perfil
estendido reiniciaram durante o combate. Também foi preciso inicializar
explicitamente o movimento anterior dos corpos no Box2D modificado do jogo.

| Item | Bytes |
| --- | ---: |
| Núcleo CLRN com cabeçalho | 68.544 |
| Área estática do núcleo (BSS) | 2.278.920 |
| Área temporária reutilizada | 1.294.336 |
| Cena descompactada, incluída na BSS | 2.248.376 |
| Cena LZ4 no SD | 1.290.083 |
| ZIP do cartão | 1.034.770 |

A reserva temporária precisa ser contígua, assim como o bloco que reúne
a imagem e a BSS. Com a memória reutilizada, duas reaberturas consecutivas
carregaram os 129 corpos sem reiniciar a placa. O teste local passou também
com AddressSanitizer e UndefinedBehaviorSanitizer.

## Vídeo e teste comparativo

O perfil de 0.2.0 mediu cerca de 56 ms só para ampliar a imagem e enviar
as linhas. Agora, com o painel direto alinhado, uma escrita de 32 bits
duplica o pixel RGB565, e cada núcleo preenche metade das linhas. O jogo
aguarda as duas metades antes de alterar o quadro. O caminho por linhas
continua disponível para o compositor.

A máscara de blocos de 16 × 4 pixels identifica os trechos com objetos,
texto e controles. Os demais pixels vêm diretamente do mapa. Com a câmera
parada, o jogo redesenha a união dos blocos atuais e anteriores para apagar
rastros. Troca de alvo, movimento de câmera ou intervenção do CelerOS
forçam a repintura completa. Em pausa, no arsenal, em espera ou entre rodadas,
o jogo pula quadros idênticos e continua lendo o toque. A saída direta
troca a ordem dos bytes dos dois pixels de uma vez por rotação de 32 bits.

O teste [bench.js](bench.js) repete 240 quadros de corrida em diagonal e
disparos, com 100 ms simulados a cada três quadros e o mesmo limite de
33 ms por quadro do app. Todos os testes terminaram no passo 370 do
solver, com outros 110 passos no intervalo entre rodadas. A taxa usa o
tempo real do laço inteiro, incluindo esperas. O contador do HUD usa o
tempo simulado durante esse teste, por isso a comparação usa o log.

| Medida na mesma S31 | 0.2.0 | 0.3.0 | 0.4.0 |
| --- | ---: | ---: | ---: |
| Tempo dos 240 quadros | 18,427 s | 8,335 s | 8,270 s |
| Média | 13,0 FPS | 28,8 FPS | 29,0 FPS |
| Vídeo por quadro | 71,6 ms | 25,9 ms | 22,0 ms |
| Simulação por quadro | 1,75 ms | 1,73 ms | 1,78 ms |
| Quadros com mais de 40 ms de trabalho | 240 | 1 | 1 |

A repetição da versão 0.4.0 levou 8,293 s (28,9 FPS), com 5,291 s de
vídeo e um quadro acima de 40 ms. A medição inclui o intervalo entre
rodadas e usa a CyberSpray nas três versões. A economia de vídeo de
cerca de 15% vale para essa sequência. O limite de 33 ms por quadro
reduz o impacto dessa economia na taxa exibida.

O teste de host compara os pixels da saída direta com o desenho completo,
incluindo retomada após sobreposição, câmera fixa e recusa da tarefa auxiliar.

### Repetir a medição no SD

Com a arena instalada, execute na raiz do CelerOS. Os comandos substituem
temporariamente o app por uma cópia de bancada, leem o resultado e restauram
o jogo. Um toque durante a medição interrompe o teste.

```sh
rv=build-hypersomnia/rv
mkdir -p "$rv/bench/HyperRV"
cp "$rv/HyperRV/app.json" "$rv/HyperRV/credits.json" "$rv/HyperRV/core.bin" "$rv/bench/HyperRV/"
cp tools/native/hypersomnia/engine/bench.js "$rv/bench/HyperRV/main.js"
python3 tools/celerctl.py -p /dev/ttyACM0 apps install "$rv/bench/HyperRV" --sd --run
sleep 30
python3 tools/celerctl.py -p /dev/ttyACM0 logcat --dump --grep RVbench
python3 tools/celerctl.py -p /dev/ttyACM0 apps install "$rv/HyperRV" --sd --run
```
