# FreeHeroes para Guition S31 · A Coroa de Cinzas

Campanha original para um jogador em português. Roda offline no CelerOS 1.19.0 com CLRN para ESP32-S31, PSRAM, cartão SD e tela de 1024 × 600. Não lê arquivos de Heroes III, não precisa de conversor nem baixa conteúdo.

## Instalação

Extraia o ZIP e copie o **conteúdo de `sd/`** para a raiz do cartão. Mantenha as duas pastas do pacote, `apps/FreeHeroes/` para o programa e `freeheroes/v030/` para os cinco cenários. A pasta de cenas fica fora do aplicativo para que a instalação de uma versão nova não apague os recursos de outra. Abra **FreeHeroes** no launcher. Instale apenas módulos nativos de confiança.

Para compilar e instalar pelo USB a partir do repositório CelerOS, execute na raiz e ajuste a porta ao seu dispositivo.

```sh
bash tools/native/freeheroes/deploy.sh /dev/ttyACM0
python3 tools/celerctl.py -p /dev/ttyACM0 apps run FreeHeroes
```

## Como jogar

**Nova campanha** inicia uma aventura com Lia de Aurora. **Continuar** abre o último progresso. **Batalha livre** permite praticar em quatro arenas sem alterar a campanha. Escolha Maré sombria ou Fogo e cinzas para experimentar as três promoções desde o primeiro turno.

1. Abra **Missão** para ver a condição de vitória. No primeiro capítulo, conquiste a Torre Oeste e tome a Cidadela Rubra. No segundo, liberte Pedra Alta e as duas torres. No terceiro, tome as duas torres e obtenha o Tesouro Real. Toque em um objetivo para ver o destino. Se não estiver ao alcance, **Ver parada** mostra o próximo trecho sem gastar marcha. A missão também informa quando e para onde a patrulha vai avançar. Cada capítulo usa uma disposição e uma rede de estradas próprias na mesma paisagem.
2. Toque em um local e confirme a viagem. Um trecho custa 700 de marcha. Cruze territórios já conquistados para ir mais longe. **Fim do dia** restaura a marcha, recupera parte da mana e paga a renda. A patrulha avança a cada três dias. Intercepte-a antes que alcance Aurora.
3. Conquiste minas, bosques, baús e fontes. Em **Cidade**, toque para contratar uma unidade ou erguer um edifício. O mercado aumenta a renda, o quartel dobra os reforços semanais e a torre arcana melhora a mana. As reservas são renovadas a cada sete dias. Com o quartel pronto, abra **Academia** para promover a tropa e seus futuros recrutas até o fim do capítulo. Cada relíquia reduz cada preço em 35 de ouro.
4. **Batalhar** abre o campo hexagonal. Toque no destino ou inimigo para ver o plano. Confirme pelo botão ou repita o toque. A ordem de iniciativa fica no alto. Durante seu turno, **Ver tropas** mostra atributos, munição e habilidades de cada grupo. Esperar adia a vez, defender aumenta a defesa e tropas vizinhas bloqueiam disparos. Na campanha, toque no retrato inferior para lançar Raio, Muralha ou Tempestade uma vez por rodada. **Automático** resolve o encontro com as regras da batalha manual e sem gastar magia.
5. Aplique pontos em **Heroína**. Após uma vitória, os sobreviventes continuam no mapa. Ao trocar de capítulo, os talentos e relíquias acompanham Lia. Ouro, exército e cidade recomeçam. Ao perder um encontro, você pode tentar de novo ou recuar ao mapa.

O Paladino contra-ataca sem limite, Geada mantém o dano a longa distância e Trovão ataca sem receber resposta. Na travessia, o Tritão evita reações, o Oráculo luta de perto sem penalidade e a Couraça sempre revida quando pode. Na última região, Brasa ignora metade da defesa, o Espectro dispara de longe sem penalidade e Vulcão atinge também os aliados vizinhos do alvo com metade do dano. Mantenha espaço entre as tropas.

O salvamento automático no mapa alterna entre `/sd/freeheroes0.sav` e `/sd/freeheroes1.sav`. Há uma campanha por cartão. A versão 0.3.0 lê as partidas da 0.2.1. Depois de promover uma tropa, mantenha a versão nova para continuar a partida. Uma batalha interrompida volta à posição anterior ao combate. O menu do mapa também permite salvar e retornar ao título.

## Base e limites

O port usa partes do [FreeHeroes de mapron](https://github.com/mapron/FreeHeroes/tree/01537e2a8f529285c43ffbda567c188450b0edbd/src/Core), sob MIT, copyright Smirnov Vladimir. O arquivo `core/LICENSE` acompanha os fontes e os créditos instalados. O port especializa as estruturas de dados para memória fixa e C++17 sem Qt, Lua ou alocação de contêineres durante a partida.

| Código adaptado do FreeHeroes | Implementação |
| --- | --- |
| BattleFieldPosition, BattleField, BattleFieldPathFinder | `core/Field.hpp`, geometria, distâncias e desempate de rotas |
| BattleManager, BattleStack, GeneralEstimation, BonusRatio | `core/Battle.hpp` e `core/BonusRatio.hpp`, fila, dano físico, baixas, espera, guarda, contra-ataques e penalidades de distância e combate próximo |
| AdventureKingdom, LibraryResource, AdventureArmy, AdventureEstimation, GeneralEstimation | `core/Adventure*.hpp`, calendário, marcha, experiência, mana e recursos |

Campanha, missões, IA, magias, economia, interface, cenários e arte são próprios desta edição. O escopo é uma heroína, 15 tipos de tropa e três capítulos. Não inclui o editor, o catálogo completo de regras do motor desktop, mapas H3M, campanhas comerciais, multijogador ou áudio. Os glifos usam Lato Heavy e Liberation Serif Bold sob SIL OFL 1.1. Consulte os avisos em `art/` e `credits.json`.

## Recursos do cartão

O módulo CLRN mantém a lógica, os retratos, os ícones e as fontes. Ao mudar de cenário, o aplicativo envia os dados compactados do SD diretamente à PSRAM com `nativeLoadFile`. A janela de 300 KiB recebe uma cidade de 1024 × 600 ou um mapa ou campo de 1024 × 440. O último KiB fica separado para ler e gravar a campanha. O motor verifica o tamanho e a soma de integridade de cada cena antes de desenhar. Se houver erro, recopie os arquivos da mesma versão do pacote.

As animações, a pausa e o livro de magia reutilizam a cena em memória. A troca entre cidade, mapa e batalha relê o cartão. A tela de saída RGB565 ocupa mais 1.228.800 bytes. A reserva de 301 KiB cobre apenas a janela de dados e a área de salvamento.

## Desenvolvimento

O ZIP traz os fontes em `source/`. Para recompilar nessa pasta, execute `bash tools/native/freeheroes/build.sh`. O envio por USB usa o repositório CelerOS completo. Requer Bash, Python 3, pkg-config, g++ C++17, libpng, FreeType, as fontes acima nos caminhos de `pack.cpp` e riscv32-esp-elf do ESP-IDF com suporte ao S31. O script gera o módulo CLRN, os recursos e o ícone em `build-freeheroes/FreeHeroes` e os fundos em `build-freeheroes/scenes/v030`. Executa os testes locais e, com o repositório completo, o lint do app.

Com Node.js, `test_loader.js` verifica o cache e a falha de leitura. `check.cpp` testa cenas corrompidas, rotas, promoções, gestos, 400 batalhas livres, obstáculos, economia, atributos, magia, retomada, derrota e os três capítulos até o final. Para comparar distâncias e passos com a implementação upstream, rode `bash tools/native/freeheroes/compare.sh`. Esse teste opcional usa Git, g++ C++20 e o commit fixado no script. Baixa o código aberto na primeira execução e compila apenas a geometria e as rotas de referência.
