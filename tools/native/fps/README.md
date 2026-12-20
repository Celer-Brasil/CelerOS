# Freedoom para Guition S31

Jogo instalável para CelerOS 1.20.0, API 64, na Guition S31 de 1024 × 600.
É necessário o perfil de bancada CLRN com a extensão **CIO1**. O firmware
padrão sem essa extensão não executa esta versão. O perfil de bancada
permite execução de código na PSRAM. Use apenas módulos de confiança.

## Instalação pelo cartão

Copie o conteúdo de `sd/` do pacote para a raiz do cartão, preservando as
demais pastas. O app fica em `/sd/apps/Freedoom` e os dois WADs em
`/sd/freedoom`. O motor valida os recursos conforme os lê. Use os arquivos
originais da versão 0.13.0. O pacote não inclui firmware nem dados do Doom
comercial.

## Controles

Toque em Phase 1 (36 mapas) ou Phase 2 (32 mapas), escolha o mapa pelas
setas e toque em Jogar. A tela 4:3 ocupa 800 × 600 pixels no centro.
Na esquerda, use as setas para avançar, recuar e girar. As setas duplas
fazem o deslocamento lateral. Turbo alterna corrida e Mapa mostra as
áreas vistas. Na direita, use a mira para atirar, Usar para abrir portas
e acionar interruptores, Arma para trocar e Menu para pausar. Após morrer,
toque na mira para reiniciar o mapa. Sair encerra a partida.

O controle Bluetooth usa o serviço Controle BT e a permissão de entrada
do CelerOS, que também inclui teclado e mouse. Use o direcional ou o
analógico esquerdo para mover, o direito para girar, A ou RT para atirar,
B para usar, X para trocar de arma, Y para correr, Start para pausar e
Select para o mapa. No seletor, cima e baixo escolhem campanha, esquerda
e direita escolhem mapa e A começa ou retoma. Na pausa, B inicia o mapa
selecionado.

A dificuldade é média. A passagem de fase é direta. Há efeitos sonoros
mono, sem música, partidas em rede, cenas de intervalo ou salvamento.

## Desempenho na S31

A versão 1.1.0 mira 42 quadros por segundo. A simulação continua a 35
passos por segundo. O motor interpola a câmera entre passos sem repetir
áudio nem acelerar o jogo. A leitura inicial de texturas do SD e cenas
complexas podem reduzir a taxa.

Com a extensão opcional `forkFrame` do CIO1, um núcleo desenha a cena
em 320 × 200 enquanto o outro amplia o quadro anterior para 800 × 600.
Isso acrescenta um quadro de latência. Três páginas de 64.000 bytes
permitem comparar linhas sem copiar o quadro anterior. A barra de
estado é atualizada quando seus valores mudam. O caminho síncrono
continua disponível quando o segundo núcleo não está acessível.

O app tenta reservar de 4.064 a 2.528 KiB para a área de trabalho,
além da imagem nativa e dos dados estáticos. Em caso de PSRAM muito
fragmentada ou erro de memória em um mapa grande, reinicie a placa e
abra o jogo antes dos demais apps.

## Código e compilação

O adaptador usa o motor C do [cpp-doom](https://github.com/lefticus/cpp-doom)
(Crispy Doom, revisão `89196b5a76c3351eb45bf28f6797c437d3838ee2`).
O port substitui SDL, entrada, áudio, gerenciamento de arquivos, apresentação
e menus. Gera as tabelas de textura no primeiro uso. Os cabeçalhos dos
sprites e CRCs dos recursos são calculados a partir dos WADs. As modificações
nos fontes do motor são aplicadas por `build.py` na pasta de compilação.

No repositório CelerOS, com Python 3, Git, GCC e riscv32-esp-elf do ESP-IDF
6.2-beta1, execute na raiz do projeto

```sh
python3 tools/native/fps/build.py --zip /caminho/freedoom-0.13.0.zip --test --package
node tools/app_lint/lint.js build-doom/Freedoom
```

Para recompilar o pacote extraído sem baixar fontes, use

```sh
cd source
cp -r ../sd/freedoom build-doom/
python3 tools/native/fps/build.py --test --package
```

O teste inicia cada mapa por 120 quadros, verifica os limites do painel,
o mapa automático, áudio e disparos nas aberturas e percorre as duas rotas
principais com saídas simuladas. Nas duas aberturas, também confere
35 passos em 42 quadros, movimento da câmera nos quadros extras,
repintura após o menu e saída síncrona e paralela. O binário RV32 fica em
`build-doom/Freedoom/fps.bin` e o pacote em `build-doom/Freedoom-S31.zip`.

Para medir a placa, `python3 tools/native/fps/bench.py 1` ou `2` gera
`build-doom/bench-main.js` sem modificar o instalador. Use esse arquivo
como `main.js` temporário no app de bancada, rode o jogo e restaure
`build-doom/Freedoom/main.js` ao acabar. A rotina usa áudio e mede
janelas de 3,5 segundos no primeiro mapa. A janela 0 inclui o primeiro
desenho, as janelas 1 a 7 mantêm o giro à direita e a última mede
a câmera parada. No log `FD bench`, divida a soma de `frames` pelo
tempo total em segundos. São quadros enviados pelo app. O campo `us`
estima a 320 MHz o tempo médio de simulação e áudio por passo, seguido
de cena, barra e espera pela saída de vídeo por quadro.

O motor e seu adaptador seguem a GNU GPL v2 ou posterior. Consulte
`GPL-2.0.md` e os avisos dos fontes originais em `source/build-doom/src.tar`.
Os dados são do projeto [Freedoom](https://freedoom.github.io/), versão
0.13.0. Preserve os termos e créditos de `sd/freedoom/COPYING.txt`,
`CREDITS.txt` e `CREDITS-MUSIC.txt` ao redistribuir.
