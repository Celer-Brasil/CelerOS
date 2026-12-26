# Anemoia S31

O Anemoia S31 da Loja usa o nucleo Anemoia (GPLv3) na Guition 1024 x 600
com firmware CLRN. O pacote `celeros.anemoias31` convive com o Anemoia
do catalogo. Le as ROMs `.nes` em `/sd/roms` e `/local/roms`. O formato
dos estados continua ANEMOIA, com CRC da ROM e extensoes .s0, .s1 e .s2.
Cada app tem a propria pasta de dados. A instalacao nao migra estados.

## Gerar e instalar

Com o toolchain do IDF para RISC-V no PATH, na raiz do repositorio,
escolha um destino novo.

```sh
python3 tools/native/nes/bench/build_s31.py build-anemoia-s31/AnemoiaS31
python3 tools/celerctl.py -p "$PORT" apps install --sd build-anemoia-s31/AnemoiaS31
python3 tools/celerctl.py -p "$PORT" apps run AnemoiaS31
```

O perfil padrao pede acesso a arquivos. Para usar o controle Bluetooth
do sistema acrescente `--gamepad` ao builder, que inclui a permissao
`input`. Use apenas uma variante por vez. Ambas usam o mesmo pacote.

- Toque no jogo ou use direcional e A. B volta. Deslize para mudar de pagina.
- Na partida, o vao entre A e B aciona ambos. Para correr e pular
  deslize de B para o meio e volte a B.
- PAUSA ou SELECT + START abre os slots e as opcoes. O modo original
  ocupa 640 x 600 com paineis de 192 px. A altura tambem aceita 480,
  360 ou 240 px. O modo Ocultos permite pausar tocando no vidro.
- O padrao desenha todos os quadros. Automatico pode pular ate dois
  desenhos seguidos para recuperar o atraso. O ritmo segue o PCM mono
  de 44,1 kHz, com o periodo NTSC quando o som esta desligado.

## Video

O builder junta `common/s31_ui.js` e o perfil `main.js`. Os controles
so mudam ao pressionar ou soltar. O JS envia a regiao central ao
FRAME_SCREEN. O blob e compilado com `--io --video` (CIO1 e VID1).

O framebuffer de 120 KiB, ocioso na saida direta, comporta dois lotes
de 40 linhas de indices e o historico de 256 x 240 indices. Enquanto
a CPU emula as proximas linhas, o outro nucleo compara o lote com o
quadro anterior, converte as cores e amplia a faixa alterada. A troca
de enfase invalida a linha inteira. Cada lote termina antes da proxima
entrega e o ultimo antes de fechar o quadro. Se a tarefa nao estiver
disponivel, o mesmo consumidor roda em serie. O comando 21 conta os
lotes enviados ao outro nucleo no ultimo FRAME_SCREEN (normalmente seis).
O comando 14 com argumento 1 mede o custo de video no caminho critico,
incluindo as esperas. O tempo do trabalho paralelo se sobrepoe a emulacao.

Sem o buffer ampliado nem os carimbos, a reserva fixa pedida ao loader
cai de 1340 para 232 KiB, mais o tamanho da ROM arredondado para KiB.
O perfil convencional de NESBlob.cpp continua disponivel sem
`NES_DIRECT_PANELS`.

## Validacao

```sh
node tools/native/nes/bench/test_ui.js
node tools/native/snes/bench/test_ui.js
g++ -std=c++17 -O2 -pthread -Wall -Wextra -DCELER_HOST_TEST \
    tools/native/nes/bench/test_video.cpp -o /tmp/anemoia-video
/tmp/anemoia-video
```

Teste na Guition a 320 MHz com a ROM local de Super Mario Bros.,
som ligado, paineis visiveis e 600 quadros a partir da abertura. Foi
usada uma copia instrumentada de cada interface. A mascara foi injetada
apos a leitura da entrada. START nos quadros 45 a 49 e 100 a 104.
A partir do quadro 111, direita e B com A quando `quadro % 87 < 20`.
Tempo em blocos de 120 quadros incluindo o delay. Todos os 600 blocos
de PCM foram aceitos em cada modo.

| Perfil | Imagem | Modo | Tempo total | Desenhados | FPS desenhados |
|---|---|---|---:|---:|---:|
| Anemoia 1.5.0 | 384 x 360 | Auto | 10012 ms | 536 | 53,54 |
| Anemoia 1.5.0 | 640 x 600 | Auto | 10009 ms | 477 | 47,66 |
| Anemoia S31 | 640 x 600 | Auto | 10080 ms | 585 | 58,04 |
| Anemoia 1.5.0 | 640 x 600 | Todos | 12674 ms | 600 | 47,34 |
| Anemoia S31 | 640 x 600 | Todos | 10082 ms | 600 | 59,51 |

Nos ultimos 480 quadros em Todos, o S31 levou 7987 ms (60,10 fps).
A taxa e de desenho. O painel permaneceu no perfil de 46,4 Hz.
Outras ROMs e cargas podem mudar o resultado.
