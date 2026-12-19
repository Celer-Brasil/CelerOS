# Faísca na Guition S31

O jogo roda em código RV32 na PSRAM. A versão do Hub é independente do
cartucho. O núcleo contém a física, as oito ilhas, a arte em pixels, a
partitura e o sintetizador de três canais. O JavaScript faz a verificação
da placa, lê os controles e envia áudio e vídeo para o CelerOS.

## Compatibilidade

Use o [perfil CLRN da Guition S31](../../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs).
O firmware padrão protege a PSRAM e desabilita esse carregador. No perfil
de bancada, toda a PSRAM cacheável é executável. Instale apenas apps de
confiança. Não há necessidade de conexão para jogar.

O catálogo é público. O manifesto declara `boards` como metadado e a Loja
consulta os requisitos `native` e `psram`. O app exige que `System.getInfo()`
informe a placa `guition-s31` com `hasNative` ativo e que a tela tenha
1024 × 600 pixels antes de chamar `System.nativeLoad`. O carregador
confere o chip do módulo. A restrição é de execução por modelo.

## Jogar

- **FASE** troca a ilha na abertura. **START** inicia a partida e pausa.
  Na pausa, **FASE** volta ao menu.
- Segure **B** para correr e **A** para um salto longo. Solte **A** cedo
  para um salto curto. Caia sobre os robôs para desativá-los.
- Pegue 30 cristais na mesma fase para ganhar uma vida. O primeiro farol
  marca o ponto de retorno. Alcance o último para terminar a ilha.
- Para jogar com controle, permita a entrada e selecione o dispositivo no
  app **Controle BT**. O toque continua disponível.

## Compilar e conferir

Na raiz do CelerOS, com o compilador RISC-V do ESP-IDF 6.2-beta1, Node,
G++ e libpng de desenvolvimento, execute os comandos abaixo. O teste
reproduz os comandos de corrida e salto das oito fases, verifica a pausa
e o fim de jogo e gera as prévias e o ícone a partir do mesmo desenho.

```sh
mkdir -p build-faisca
g++ -std=c++17 -O2 -Wall -Wextra -fsanitize=address,undefined tools/native/faisca/test.cpp -lpng -o build-faisca/check
(cd build-faisca && ./check)
cp build-faisca/icon.png hub_apps/Faisca/icon.png
python3 tools/native/build_core.py --src tools/native/faisca/faisca.cpp --target esp32s31 --out hub_apps/Faisca/faisca.bin
node tools/native/faisca/test.js
node tools/app_lint/lint.js hub_apps/Faisca
python3 tools/celerctl.py -p /dev/ttyACM0 apps install hub_apps/Faisca --sd --run
```
