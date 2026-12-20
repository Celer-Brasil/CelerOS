# Hypersomnia na Guition S31

A versão atual é [Hypersomnia Core 0.30.0](original/README.md). Abra **Hypersomnia Core** no SD da S31 com o perfil de bancada do CelerOS. Escolha **Desarme PC**, **Desarme rápido**, **Gun Game Solo** ou **Gun Game Times** em **fy_minilab**, **de_silo** ou **de_cyberaqua**. A partida usa o Cosmos, o modo de arena e os bots originais. Com o firmware HyperCore 0.25, escolha **Teste do Editor** para treinar sozinho por dois minutos com reposição opcional de munição. Com o firmware HyperCore 0.22, use **Anterior** e **Próximo** após a eliminação para acompanhar outro jogador. Toque em **Controles** no menu para consultar os comandos. Em **Ajustes**, personalize a mira e o movimento. O pacote com periféricos também permite alterar 32 atalhos de teclado. Com o firmware HyperCore 0.23, abra **Inventário** para conferir a munição das armas e dos carregadores de reserva. Use **Ant** e **Prox** para mudar de página. Para reorganizar a barra, arraste uma arma até outra para trocar os atalhos ou use **Ordenar**. Com o firmware HyperCore 0.26, segure uma pilha de granadas e toque em **+** para empunhar duas. Com o firmware HyperCore 0.27, use **Anterior** para recuperar a seleção das duas mãos. Em Desarme, use **Lançar** junto ao radar para arremessar granadas ou lâminas. Use **Impulso** em movimento e **Silêncio** para andar devagar.

Os protótipos [Hypersomnia RV 0.4.0](engine/README.md) e Hypersomnia S31 0.1.0 continuam separados no SD.

## Protótipo de treino 0.1.0

Este é um port parcial para a Guition S31. A pista, os obstáculos, o placar,
a patrulha de um bot, o desenho e a integração com o toque são específicos
deste teste. O cliente completo, o registro de entidades Cosmos, as arenas
oficiais, o áudio e a rede ainda ficam de fora.

O build fixa [Hypersomnia fd812be](https://github.com/TeamHypersomnia/Hypersomnia/tree/fd812be1053eaead68a06f30fd3717cfaa9a6caf).
O CMake original interrompe a configuração com `Unknown system` para
`CMAKE_SYSTEM_NAME=Generic` no compilador riscv32-esp-elf. O perfil local
compila diretamente o subconjunto C++ em um módulo CLRN, sem trocar o firmware.

## O que roda

- Movimento e física usam `movement_component`, os cálculos de velocidade e
  resposta, `simple_body`, o relógio de passos e os vetores de `augs`.
- O estado da arma e da mira vem de `components::gun` e `components::crosshair`.
  O teste usa a função de intervalo de disparo de `gun_system.cpp`, o
  `recoil_player`, temporizadores de recarga e o medidor de dano `value_meter`.
  A arma e os valores de treino são locais. Os tiros usam a interseção
  `b2AABB::RayCast` da cópia de Box2D do projeto.
- O bot usa o limite retangular do campo de visão e a interpolação de mira
  originais em dificuldade muito fácil. O movimento segue um corredor.
- O adaptador desenha uma pista em 512 × 300 com paleta indexada. Cada linha
  sai em RGB565 duplicada para o painel de 1024 × 600 via `System.nativeScreen`.
  A simulação avança a 60 passos por segundo, com limite de 150 ms por quadro.

O direcional esquerdo move. Toque na pista para mirar e disparar ou segure
**TIRO** para acompanhar o bot. Os dois controles funcionam simultaneamente.
O carregador de 24 tiros recarrega sozinho. **PAUSA** congela a simulação,
**VOLTAR** retoma e **SAIR** devolve o controle ao CelerOS.

## Reproduzir na raiz do CelerOS

Use Python 3, Git, Node, g++ e a toolchain riscv32-esp-elf do ESP-IDF
6.2-beta1. O empacotador da bancada em `tools/native/build_core.py` precisa
ter a opção `--compact`. A primeira execução baixa a revisão fixada. O
script gera os cabeçalhos adaptados em `build-hypersomnia/include` e mantém
a árvore original em `build-hypersomnia/upstream` sem alterações.

```sh
python3 tools/native/hypersomnia/build.py
python3 tools/celerctl.py -p /dev/ttyACM0 apps install build-hypersomnia/Hypersomnia --sd
python3 tools/celerctl.py -p /dev/ttyACM0 apps run Hypersomnia
python3 tools/celerctl.py -p /dev/ttyACM0 mtap 150 449 930 450 650 --glass 1024x600
python3 tools/celerctl.py -p /dev/ttyACM0 screencap build-hypersomnia/duelo.png
```

O teste no PC confere as duas formas de envio de vídeo, pausa, recarga,
colisões, pontuação e 20 mil atualizações. O build também executa o lint e
gera `build-hypersomnia/Hypersomnia-S31.zip` para extrair na raiz do cartão.
O arquivo `credits.json` guarda a revisão, a licença AGPLv3 e o aviso de Box2D.

Na bancada com CelerOS 1.19.0, API 63, o carregador registrou imagem de
9.644 bytes, BSS de 156.192 bytes e scratch de 4.096 bytes. O contador do
app registrou 24 a 26 quadros por segundo em amostras de treino.
