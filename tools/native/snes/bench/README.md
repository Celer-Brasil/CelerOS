# SNES S31

O [builder](build_s31.py) gera o app de toque por padrao. As duas variantes
usam o mesmo pacote e os mesmos saves. Veja a [instalacao](../../README.md#snes-s31).

- Abra arquivos `.sfc` e `.smc` em `/sd/roms/snes` ou `/local/roms/snes`.
  Toque no jogo, ou use direcional e A. L/R ou um deslize mudam a pagina.
- O modo Original centraliza 686 x 600 em uma area de 688 x 600. O JS
  desenha os controles nas laterais de 168 px e atualiza so os botoes
  alterados. O nucleo escreve o video diretamente no centro.
- O vao entre Y e B pressiona ambos. Arraste de Y ate ali para pular
  correndo e volte para Y para continuar correndo.
- Use PAUSA ou SELECT + START para acessar os tres slots, opcoes e troca
  de jogo. A pausa mostra os quadros emulados e desenhados por segundo
  da ultima janela de dois segundos. A bateria usa `.srm`, os estados
  usam `.ss0`, `.ss1` e `.ss2` na pasta de dados do app.
- Com `--gamepad`, o modo Auto libera a tela ao usar o controle e restaura
  os botoes ao tocar. Em Ocultos, toque em qualquer ponto para pausar.

Rode `node tools/native/snes/bench/test_ui.js` na raiz para simular
multitoque, controle, paginacao, estados e temporizacao sem precisar de ROM.

## Golden do core SNES (bancada, fora do CI)

O core em `../core` e o LakeSnes com mudancas de desempenho. Cada mudanca
tem que dar o MESMO quadro (video RGB565 do main screen) e o MESMO PCM que o
LakeSnes original, quadro a quadro. Precisa de ROMs reais (nao vao para o
repo) — o CI roda so `test/cpp/snes_test.cpp` com ROM sintetica.

```bash
B=/tmp/snesgold && mkdir -p $B && cd $B
git clone https://github.com/angelo-wf/LakeSnes && cd LakeSnes
git checkout $(cut -d' ' -f1 <REPO>/tools/native/snes/core/UPSTREAM)
python3 <REPO>/tools/native/snes/bench/patch_upstream_apu.py snes
cd $B && gcc -O2 -ILakeSnes/snes -o golden <REPO>/tools/native/snes/bench/golden.c LakeSnes/snes/*.c -lm
./golden ROM.sfc 3600 rom.txt [pasta_ppm] [intervalo]   # CRC por quadro

R=<REPO>/tools/native/snes
g++ -std=c++17 -O2 -I$R -I$R/core -o compare $R/bench/compare.cpp
./compare ROM.sfc 3600 rom.txt [pasta_do_1o_quadro_ruim]   # exit 0 = identico
SNES_NODEFER=1 ./compare ...   # sem a renderizacao adiada

# Tarefa paralela real. O custo de criar threads entra no tempo do host.
g++ -std=c++17 -O2 -pthread -DSNES_BENCH_THREADS -DSNES_BENCH_SCREEN \
    -I$R -I$R/core -o paralelo $R/bench/compare.cpp
./paralelo ROM.sfc 3600 rom.txt
SNES_SKIP=1 ./paralelo ROM.sfc 3600 rom.txt
SNES_NODEFER=1 ./paralelo ROM.sfc 3600 rom.txt
```

`SNES_BENCH_SCREEN` compara tambem a saida incremental de `row256`
com o redesenho completo de cada quadro visivel, com a imagem de 686x600
centralizada em 1024x600. A comparacao acontece fora da medicao do core
e detecta pixels antigos que o CRC da imagem antes da escala nao ve.

Com `SNES_SKIP=1` o teste compara o video de um quadro em cada tres e
o audio de todos. A mascara acumula os trabalhos paralelos executados
durante o teste. O valor 3 indica linhas iniciais e vblank, 7 inclui
tambem o audio em quadros pulados.

O roteiro de botoes (`script()` em golden.c e compare.cpp, iguais) entra no
Super Mario Bros. do Mario All-Stars e anda pela fase (quadros 150-1600:
menus; 1600+: direita + pulo + corrida). ROMs de teste usadas em 2026-11:
o Mario All-Stars + SMW (2,5 MB) e as demos/testes de PPU/CPU/SPC do
repositorio PeterLemon/SNES (67 ROMs, 240 quadros cada).
