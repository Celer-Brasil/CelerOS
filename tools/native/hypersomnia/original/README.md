# Hypersomnia Core 0.30.0 para Guition S31

Abra **Hypersomnia Core** no CelerOS e escolha o mapa. Toque em **Modo**
para alternar entre **Desarme PC**, **Gun Game Solo**, **Gun Game Times**,
**Desarme rápido** e **Teste do Editor**. Tocar em **Alterar** muda para o desarme rápido.
Nele, **Ant** e **Prox** percorrem 28 armas que podem ser atribuídas
às duas equipes. **Som** é opcional e começa desligado. Em **Times**, escolha **Auto**
para usar a quantidade do mapa no desarme ou toque para alternar entre
1 × 1, 2 × 2, 3 × 3, 4 × 4 e 5 × 5. Toque em **Jogar**.

| Arena local | Desarme PC | Rápido | Corpos | Móveis | Polígonos personalizados | Nascimentos de equipe | Nascimentos Solo | LZ4 no SD |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| fy_minilab | 80 s | 120 s | 77 | 19 | 23 | 66 | 27 | 523.398 B |
| de_silo | 80 s | 120 s | 89 | 8 | 0 | 16 | 37 | 223.456 B |
| de_cyberaqua | 100 s | 100 s | 306 | 38 | 85 | 16 | 99 | 327.405 B |

Com o firmware HyperCore 0.18, Gun Game Solo distribui os jogadores pelos
pontos individuais do editor. Gun Game Times e Desarme PC usam as bases
de cada facção na ordem do editor. Desarme rápido mantém a ordem anterior.
Os arquivos v12 do SD continuam iguais.

Os totais incluem os objetos móveis. Empurre uma caixa ou cadeira com o
personagem para mudar sua posição. Em Silo, os tiros atravessam os doze
móveis. Oito deles também deixam a visão passar. Em Minilab, o vidro nas
duas extremidades da arena segue os recortes dos aquários do editor.
Com o app e o firmware 0.28.0, o tanque norte tem 22 animais e o sul
tem 12. Cyberaqua tem 40 em um único tanque. O Silo não tem aquário.
Com o firmware e o app 0.29.0, há bolhas dos peixes, das flores e das
bombas de água. Disparos e colisões também produzem partículas nos três mapas.
A partir da 0.30.0, com o app e o firmware atualizados, a luz do disparo
acompanha o cano e ilumina o cenário conforme a arma e os obstáculos.

O modo de desarme de bomba ajusta a quantidade de bots e suporta até dez
participantes no total. **Desarme PC** começa com 15 segundos de aquecimento
com a loja fechada. Resistance recebe SZTURM e Metropolis recebe BAKA47.
As duas equipes recebem Assault Rattle, mochila e duas Force Grenades. Após
quatro segundos de contagem regressiva, a primeira rodada começa com KEK9 e
Yellow Dagger para Resistance, SN69 e Cyan Scythe para Metropolis e 2.000
créditos por jogador. A loja abre nos dez segundos de preparação e fica
disponível por mais 30 segundos dentro da zona de compra. O intervalo de
fim de rodada é de cinco segundos. O perfil local dispensa a espera de rede.

Desde o firmware 0.15.1, o painel indica a equipe vencedora da rodada e quanto
falta para a próxima. Depois de 15 rodadas, o placar mostra **Intervalo**
e a contagem de oito segundos para a troca de lados. O resultado final
indica a equipe vencedora ou o empate.

**Desarme rápido** pula o aquecimento e reduz o intervalo de fim de rodada
para dois segundos. Escolher uma arma específica pula também a preparação.

Em Gun Game, jogue individualmente ou por equipes. O perfil permite dois,
quatro, seis, oito ou dez participantes. **Auto** usa dez, conforme o
editor do PC. São nove bots e um jogador local. Após 15 segundos de
aquecimento e a contagem regressiva, a partida começa com a ELON. Avance pelas 25 armas e faça o abate final com a
Yellow Dagger. O limite é de 30 minutos. O retorno leva um segundo e o
anel indica a proteção de até 1,5 segundo. Não há loja nesse modo.

### Teste do Editor

Com o firmware HyperCore 0.25, toque quatro vezes em **Modo** a partir de
**Desarme PC**. Este é o treino solo de 120 segundos do editor, sem bots
ou loja. Ao morrer, o personagem retorna em um segundo. **Trocar** alterna
entre arma de fogo e lâmina. **Menu** encerra o teste. A edição do mapa
no aparelho ainda não está disponível.

| Mapa | Resistance | Metropolis |
|---|---|---|
| Minilab | BAKA47, Electric Rapier e mochila | BAKA47 |
| Silo | BAKA47, Electric Rapier e mochila | SZTURM, Electric Rapier e mochila |
| Cyberaqua | Mãos livres | SZTURM, Electric Rapier, mochila e uma Force |

**Ant** e **Prox** substituem a arma inicial por uma das 28 disponíveis.
Em **Munição**, **Normal** mantém a carga do mapa e **Repor** gera uma
reserva compatível quando a última se esgota. Continue usando **Recarregar**.
Amplifier Arm e Blunaz usam eletricidade pessoal, indicada por **PE**.

## Controles

- Mova o direcional da esquerda para andar. Afaste o dedo para correr.
- Toque em **Silêncio** para alternar o passo silencioso. Enquanto estiver
  ativo, ele tem prioridade sobre a corrida. Use **Impulso** em movimento.
  A barra mostra a reserva de consciência do personagem. Fica cinza
  durante a recarga. O motor decide quando o impulso é possível.
- Toque no cenário para mirar e disparar ou segure **Tiro** para disparar
  na direção atual. O segundo toque permite andar e atirar ao mesmo tempo.
- Toque em **Mira e tiro** para mudar para **Só mira**. Arraste no cenário
  para espiar uma passagem. Use **Tiro** para disparar. O anel amarelo
  acompanha a mira com recuo. A partida seguinte começa com a opção salva em **Ajustes**.
- Enquanto seu personagem está vivo, o setor claro do piso e do radar
  indica a visão de 165°. Paredes e obstáculos opacos escondem os
  adversários. O vidro deixa passar a visão. Aliados permanecem visíveis.
  Em Gun Game Solo, todos os outros personagens são adversários.
- Toque em um ícone na barra numerada para equipar o item. A faixa amarela
  marca a mão principal e a azul marca a segunda mão. Segure um atalho e
  toque em outro para usar os dois itens. O motor valida a combinação.
  O aviso de coleta, plantio ou desarme tem prioridade sobre essa barra.
- Com o firmware HyperCore 0.27, toque em **Anterior** acima de **Silêncio**
  ou use **Q** no teclado ou **Y** no controle. Na primeira vez, o cliente
  procura na barra outro item que ainda possa ser usado. Depois, o comando
  recupera a seleção anterior das duas mãos, inclusive as mãos livres.
  Um item descartado deixa de ser uma opção. Repetir o número de uma arma
  pode trocá-la de mão. Uma granada isolada permanece na mesma mão.
- Com o firmware HyperCore 0.26, segure um atalho com duas ou mais
  granadas ou lâminas iguais e toque no **+** com outro dedo. As duas
  faixas no mesmo atalho indicam uma cópia em cada mão. No teclado,
  mantenha a tecla da pilha pressionada e aperte um número vazio. O
  botão **+** aparece quando há uma pilha e sobra um dos dez atalhos.
  A barra marca em vermelho a arma que está sem carga e sem recarga
  possível. Quando o motor solta a arma, o atalho desaparece.
- Em **Inventário**, toque em um item para equipar. Para trocar os atalhos,
  arraste um item numerado até outro ou até um número da barra que aparece
  durante o arrasto. A origem aparece em amarelo e o destino em azul.
  Soltar fora dos destinos ou encostar outro dedo cancela a troca.
  Também é possível tocar em **Ordenar** e escolher os dois itens.
  Nesse modo, repetir a escolha desmarca a origem. A ordem
  acompanha os itens enquanto estiverem com o personagem. Lâminas e
  granadas iguais compartilham um atalho. A bomba mantém o botão próprio.
- **Recarregar**, **Usar** e **Bomba** enviam os comandos de inventário ao motor.
- Em Gun Game, **Lâmina** e **Arma** alternam o item em uso. Toque em **Usar**
  ou **Secundário** para golpear. A tela mostra o líder e a próxima arma.
  O placar ordena os participantes por nível e depois por abates.
- Acima dos atalhos, o histórico mostra até cinco eliminações dos últimos
  oito segundos de simulação. A mais recente fica embaixo. A silhueta
  identifica a arma ou feitiço. O sinal de soma indica assistência,
  **HS** indica tiro na cabeça e **P** indica disparo através de parede.
  Uma faixa amarela marca sua participação e uma vermelha marca sua morte.
  O aviso de eliminação informa quem acertou o golpe e com qual item
  enquanto o evento estiver no histórico.
- **Loja** abre as abas de armas e equipamento. Toque em um item para
  comprá-lo dentro da zona de compra da sua equipe. A munição corresponde
  à arma em uso. Observe o saldo e o tempo restante. A partida continua.
- **Inventário** ou **Mochila** abre os itens do personagem. Toque em uma
  arma para empunhá-la. Há comandos de mãos livres, descarte e arremesso.
  Toque em **Segunda mão** e escolha outro item disponível. **Inverter**
  troca as mãos. **Secundário** aciona a segunda arma ou o ataque alternativo.
- Com o firmware HyperCore 0.23, o número ao lado de cada arma indica
  a munição carregada. As reservas aparecem depois dos equipamentos,
  com a quantidade de cada carregador ou pilha. Elas servem para consulta.
  Use **Recarregar** para trocar o carregador. A partir do 13º item,
  **Ant** e **Prox** percorrem as páginas de 12 itens.
- Em Desarme, aproxime-se de um item no chão e mire nele. Quando o motor
  permitir a coleta, um anel azul destaca o item e a tela mostra seu nome.
  Toque em **Pegar**. Uma arma arremessada pode rebater na parede.
- Com uma granada em mãos, segure **Usar** para armá-la e solte para
  lançá-la. A barra sobre o personagem acompanha o pavio e passa para a
  granada quando ela sai da mão. A barra fica vermelha no último terço.
- Em Desarme, use os dois botões **Lançar** ao lado do radar sem abrir
  a mochila. No de cima, a seta alterna entre os tipos disponíveis
  (Force, PED, Interferência e Flash). Segure o nome para armar, mire
  com outro dedo no cenário e solte o primeiro para lançar. O segundo
  dedo continua só mirando até sair da tela. O pavio corre enquanto
  você segura a granada. Ela pode explodir na sua mão.
- O botão **Lâmina** lança uma arma branca. Com duas ou mais disponíveis,
  toque em **X2** para lançar duas juntas. Os atalhos ficam cinza durante
  a preparação da rodada. Em Gun Game, a mesma área continua livre para mirar.
- **Feitiços** mostra preço, custo em energia (PE) e recarga. Compre na
  zona da equipe. Toque de novo para selecionar e lançar quando permitido.
  O ícone abaixo do medidor serve de atalho. Exaltation e Echoes precisam
  de vida ou consciência a recuperar. Haste pode ser usado na preparação.
- Um B sobre um aliado identifica o portador da bomba. O radar marca
  a bomba solta para a equipe atacante e a bomba plantada para ambas.
  Na Resistance, aproxime-se da bomba solta e use **Pegar**. Toque em
  **Bomba**, pare dentro de um alvo e segure **Plantar**. Na Metropolis,
  pare perto da bomba ativa e segure **Desarmar**. Mãos livres e kit
  aceleram o desarme. O motor verifica a posição e a direção da interação.
- O radar mostra o jogador em branco, aliados em azul e as áreas A, B e C.
- Se continuar eliminado após três segundos de simulação, use **Anterior**
  ou **Próximo** para mudar de câmera. No pacote com periféricos, use o
  botão direito do mouse ou LT para voltar e o esquerdo ou RT para avançar.
  Após cinco segundos, a arena escolhe um alvo automaticamente se houver
  alguém disponível. Quando a equipe inteira cai, as regras podem permitir
  observar um adversário. A interface oculta a vida e a munição dele.
  Ao renascer, a câmera volta para você. Em modos com retorno rápido,
  é possível voltar à partida antes de aparecerem os botões.
- **Pausa** mostra o placar e interrompe a partida. **Voltar** retoma a simulação.
- **Menu** encerra a partida para escolher outra arena. **Sair** no menu
  devolve o controle ao CelerOS.

### Ajustes dos controles

No menu, abra **Ajustes**. Toque em uma linha para mudar seu valor.
**Salvar** grava as preferências no armazenamento privado do CelerOS.
**Cancelar** mantém a configuração anterior. Para desfazer as mudanças
já salvas, toque em **Restaurar padrão** e depois em **Salvar**.

| Ajuste | Efeito na próxima partida |
|---|---|
| Mira inicial | Tocar na arena mira e dispara ou apenas mira. O botão de tiro funciona nos dois casos. |
| Zona morta | No direcional, os primeiros 6, 10 ou 14 pixels por eixo não movem o personagem. |
| Corrida | A corrida começa ao ultrapassar 20, 26 ou 32 pixels por eixo. |
| Silêncio inicial | Comece andando em silêncio. Durante a partida, toque em **Silêncio** para alternar. |

As distâncias usam a resolução interna de 512 × 300. As versões Touch e
com periféricos compartilham o perfil. Restaurar o padrão pelo Touch
preserva as teclas da outra versão.

### Teclado, mouse e controle BT

Abra **Controles** no menu para consultar os atalhos. No pacote com entrada
externa, use o serviço **Controle BT** do CelerOS. A placa aceita um dispositivo
HID BLE por vez. Para teclado e mouse simultâneos, use um dispositivo combinado.
A permissão `input` do CelerOS permite ler e injetar eventos. O jogo somente lê
`Input.poll()`, `Input.pointer()` e `Input.padState()` enquanto está aberto.
O pacote **Touch** funciona sem essa permissão.

Na versão com periféricos, **F2** ou o clique no analógico esquerdo abre
**Ajustes** no menu. Mude de aba com Page Up / Page Down ou L1 / R1.
Escolha uma das 32 ações com as setas e Enter ou com o toque e pressione
a nova tecla. São aceitos letras, números da fileira superior, Tab,
Espaço e F2 a F12. Se outra ação já usar a tecla, as duas trocam de lugar.
Esc cancela a captura, Ctrl + Enter salva e Delete restaura os padrões
para revisão. No controle, use A para selecionar, B para cancelar,
Start para salvar e X para restaurar. A navegação do menu, modificadores,
botões do mouse e do controle são fixos. **Controles** mostra os padrões
da tabela abaixo.

| Ação | Teclado e mouse | Controle |
|---|---|---|
| Mover e mirar | WASD e mouse | Analógicos esquerdo e direito |
| Disparar e usar a segunda mão | Botões esquerdo e direito | R2 e L2 |
| Correr e andar em silêncio | Shift ou Ctrl antes da direção | Inclinação máxima ou LS |
| Impulso e interação | Espaço e E | B e A |
| Recarregar e sacar bomba | R e C | X e direcional para cima |
| Loja e inventário | B e I | Select e L1 |
| Navegar e selecionar | Setas e Enter | Direcional e A |
| Trocar aba | Page Up e Page Down | L1 e R1 |
| Próxima página do inventário | Tab | X |
| Equipar | 1 a 0, na ordem da barra | Direcional para os lados |
| Ordenar no inventário | Q, selecione dois itens com Enter | Y, selecione dois itens com A |
| Seleção anterior e mãos livres | Q e H | Y e RS |
| Soltar em Desarme | G | Direcional para baixo |
| Ver placar sem pausa | Segurar Tab | Segurar R1 |
| Pausar e retomar | Esc | Start |
| Voltar ao menu durante pausa | Enter | B |

No menu, use esquerda e direita para escolher o mapa e cima e baixo para
mudar o número de participantes. M ou Y troca o modo, F ou X muda a equipe,
Page Up e Page Down ou L1 e R1 escolhem o armamento. Enter ou A inicia.
F1 ou Select abre a ajuda. Durante a partida, T arremessa o item, J usa
a granada de interferência e os botões do meio, 4 e 5 do mouse acionam
Force, PED e Flashbang. Z, X, V, N, O e P lançam os seis feitiços na
ordem da aba, quando aprendidos e disponíveis.

O driver informa os modificadores nos eventos das outras teclas.
Pressione Shift ou Ctrl antes de WASD. Se o teclado desconectar com uma
tecla pressionada, pause e retome para limpar as teclas retidas.
A mira do mouse é absoluta, limitada à resolução virtual 240 × 320 do
CelerOS. A mira do analógico é relativa ao personagem mesmo nas bordas
do mapa. Os dois analógicos usam zona morta radial de 25 em 127.
O toque de mira tem prioridade quando há dois dispositivos ativos.
No teclado, mantenha o número da mão principal pressionado e aperte outro
para a segunda mão. No mouse, arraste com o botão esquerdo para trocar os
atalhos no inventário.

## Código e dados

O build usa [Hypersomnia fd812be](https://github.com/TeamHypersomnia/Hypersomnia/tree/fd812be1053eaead68a06f30fd3717cfaa9a6caf)
e a revisão correspondente do Introspector-generator. A árvore original fica
em `build-hypersomnia/upstream`. O diretório `original/overlay` dentro do
build recebe as adaptações de tipos do RV32, armazenamento temporário para
uma sessão e capacidade para 512 entradas de imagem (380 IDs básicos e até 32 perfis por mapa).
O gerador do projeto produz a introspecção e os nomes dos enums.

- `build.py` compila os 98 arquivos de produção de `src/game` em C++20.
  O mapa da imagem de bancada lista objetos de 81 desses arquivos. O linker
  elimina código sem referência. O arquivo estático também contém Box2D,
  utilitários de `augs` e definições de personagens, armas, materiais e itens.
  O construtor das regras vem de `test_scenes/scenes/testbed.cpp`.
- `setup.hpp` monta os pontos de nascimento, áreas de bomba e de compra,
  corpos físicos e uma ilha de navegação. Em Minilab e Silo, o motor gera
  patrulhas a cada rodada. Em Cyberaqua, o perfil de PC combina os pontos
  gerados com os 11 pontos ativos de patrulha do editor.
- Na geração das patrulhas, `waypoint_grid.hpp` guarda as oito saídas
  possíveis de cada célula em um byte, só durante a geração. A busca
  de distâncias do PC conserva as filas, os custos e a distância de corte.
  Com várias ilhas ou portais, o algoritmo percorre os vizinhos como no PC.
  A seleção usa uma fila de prioridade que devolve as posições na ordem
  da classificação original e para ao atingir a cota. O gerador mantém
  a mesma sequência de sorteios e o desempate pelo índice da célula.
- `markers.py` percorre camadas e nós de trás para frente, como
  `build_arena_from_editor_project`. O firmware guarda os marcadores
  adicionais. `markers.hpp` confere as dimensões e a lista de nascimentos
  de equipe do mapa v12 antes de usá-los. As duas variantes de Gun Game
  usam os pontos individuais para gerar patrulhas.
- `obstacles.hpp` usa `populate_crate_flavours` do módulo original
  `test_scenes/ingredients/obstacles.cpp`. Para recursos externos, o build
  extrai de `editor_rebuild_resource.hpp` os filtros de colisão, a densidade,
  o atrito, a restituição e a sensibilidade de som. Os polígonos e partições
  convexas vêm dos metadados das imagens e do JSON de cada mapa.
- `physics.py` expande as peças estruturais dos dois aquários de Minilab.
  `mobile_draw.hpp` reposiciona os objetos móveis com as transformações do
  Cosmos. Cada mapa comporta 48 corpos móveis e dez texturas de 32 × 32
  em RGB565. Os objetos móveis ficam separados do piso pré-calculado.
- `aquarium.py` lê as posições de Cyberaqua, os dois grupos de Minilab
  e as definições de `decorations.cpp`. Na montagem de Minilab, a rotina
  `spawn_multiple_of` do editor usa a semente de cada grupo. O Cosmos
  controla a direção, o movimento do cardume e o quadro da animação.
  Na versão 0.28.0 o serviço envia mais 324 bytes por estado nos dois
  mapas com aquários. A versão 0.29.0 também envia os eventos no Silo.
- `aquarium_draw.hpp` usa as 50 imagens de cinco sequências reduzidas
  para RGB565. As duas variedades de peixe-dragão compartilham as imagens.
  A variante arco-íris interpola as cores de `COLOR_WAVE` por coluna.
  As sequências ocupam 10.832 bytes no módulo e dispensam leituras do SD
  durante a animação. Os mapas v12 e o banco de mídia continuam iguais.
- `particle_pack.cpp` executa `load_test_scene_particle_effects` no
  computador. O gerador compacta as definições repetidas e consulta
  os tempos das animações de bolhas e de brilho. A S31 recebe a posição,
  direção, cor e escalas de até 32 mensagens `start_particle_effect`
  por passo. O estado com partículas da 0.29.0 ocupa 6.080 bytes.
- `flash.hpp` consome `start_temporary_light` do Cosmos. O build extrai
  `get_attenuation_mult` e `to_light_component` de
  `particles_simulation_system.cpp`. O serviço segue a transformação da
  arma e consulta `visibility_system` com `muzzle_light` para paredes e
  personagens ou `light` para paredes, conforme a definição da arma.
  Os comandos 30, 31 e 32 negociam e entregam o estado de 8.388 bytes.
  Versões anteriores continuam com os respectivos comandos e tamanhos.
- `service.cpp` envia os comandos por `mode_entropy`, chama `arena_mode::advance`
  e consulta o Cosmos para apresentar vida, munição, movimento, projéteis e placar.
  O motor usa `standard_solve`, armas, dano, recarga, física e IA originais.
- `sight.hpp` usa `calc_look_direction`, `calc_sector_within_rect_aabb` e
  `visibility_system::calc_visibility` com o filtro `line_of_sight` do jogo.
  A consulta usa o recorte da câmera. Uma mudança na mira, na posição do
  jogador ou na transformação de um móvel invalida o resultado guardado.
  Até 256 segmentos seguem para o painel com precisão de 1/16 de pixel.
  Nos 6.000 passos de cada mapa no teste integrado, os picos foram 14
  em Minilab, 7 em Silo e 13 em Cyberaqua.
- `sight_mask.hpp` rasteriza os triângulos com um bit por pixel.
  `sight_draw.hpp` alterna duas máscaras de 19.200 bytes e compara
  os bits por bloco de 16 × 4. O piso usa duas paletas RGB565. Só
  os pixels visíveis dos adversários são desenhados, e a barra de vida
  depende do centro do personagem. O radar destaca apenas a parte
  do setor que cabe na tela. A câmera ainda tem escala fixa.
- O build extrai de `game_gui_system::rebuild_hotbar` os filtros, a ordenação
  por `incoming_transfer_id`, o agrupamento e a posição separada da bomba.
  O serviço executa esse trecho do cliente a cada passo do jogador. A troca
  usa `commands.swap_hotbar_buttons` no solver original. Cinco bytes reservados
  em `EquipmentView` transportam dez índices de quatro bits. O sexto indica
  a presença e o tamanho da barra. O formato de `Frame` mantém o mesmo tamanho.
- O comando 17 identifica o suporte a `test_mode`. O comando 18 ativa
  `infinite_ammo_for` na sessão de treino. `modes.py` lê os padrões do
  editor e as substituições de `quick_test` de cada arena. O serviço
  chama `test_mode::advance` e compartilha os controles, a leitura de
  entidades e a saída de áudio com `arena_mode`. O treino dispensa a cópia
  do mundo usada para restaurar rodadas. O menu oculta o modo quando o
  firmware anterior não responde à consulta.
- `commands.hpp` encaminha o inventário e os feitiços com as mesmas
  verificações usadas no toque. A captura de ações em `app/main.js` usa
  o mapeamento de `hypersomnia/default_config.json` da revisão do PC
  para as ações implementadas em comum. O serviço encaminha `DASH`,
  `WALK_SILENTLY` e os lançamentos rápidos ao motor do jogo.
- `world_view.hpp` usa `query_use_interaction`, `calc_ground_item_scale`,
  `calc_item_fall_height` e `calc_trace_scaling` do jogo. O quadro mostra até
  64 itens soltos próximos, com prioridade para o alvo e explosivos armados.
  `world_draw.hpp` reaproveita as miniaturas da loja e converte a posição e a
  rotação para o painel em ponto fixo. A munição usa uma miniatura comum.
- `modes.py` extrai as regras e o equipamento de Desarme e Gun Game
  do editor do PC. O build resolve os identificadores para os tipos do motor
  e usa a progressão de Gun Game do editor. O serviço passa as regras a
  `arena_mode`. O arquivo gerado `levels.inc` inclui o tempo de rodada do
  editor com as alterações de cada mapa, preservando os arquivos v12 do SD.
- `melee.py` e `melee.hpp` registram as poses, os tempos e os polígonos das
  armas brancas. Os 30 quadros de ataque em RGB565 ocupam 16.496 bytes
  com LZ4. O módulo descompacta um quadro por vez em 4.032 bytes.
- `inventory.hpp` usa os preços, as facções e as zonas do motor. O pedido
  passa por `mode_commands::item_purchase`. O próprio jogo verifica saldo,
  capacidade e tempo. As trocas usam `commands.wield`. Os IDs de entidades
  ficam no serviço. O motor também processa as compras e os lançamentos
  por `mode_commands::spell_purchase` e `commands.cast_spell`. O painel lê
  a energia, as condições de uso e a recarga diretamente do personagem.
  As ondas de choque usam as mensagens `exploding_ring_effect`.
  O comando opcional 16 de `inventory_page.hpp` lê 248 bytes por página
  quando o inventário está aberto, entre passos da arena. O serviço percorre
  os itens do personagem, sem contar novamente a munição dentro das armas.
  Ele confere o dono e a identidade do item exibido antes de equipá-lo.
  O tamanho de `Frame` permanece igual. Em firmware anterior à 0.23, o app
  mostra os 16 itens do painel compacto, sem as reservas.
- A partir da 0.26, `belt.hpp` acrescenta 48 bytes ao quadro do
  espectador. A consulta 19 habilita o passo 20 e o envio paralelo 21.
  O serviço mantém a posição de cada atalho na mochila completa e conta
  as cópias de cada lâmina ou granada. A seleção continua limitada aos
  dez botões e aos 64 candidatos de `rebuild_hotbar` do PC. O build
  extrai também `get_setup_from_button_indices` e `get_assigned_entity`
  do cliente para equipar as duas mãos. A cor de munição usa
  `is_ammo_depleted`. Os protocolos anteriores continuam disponíveis.
- Na 0.27, a consulta 22 habilita o histórico sem alterar o tamanho do
  quadro. O build extrai do cliente de PC `control_hotbar_button`,
  `save_as_last_setup`, `make_wielding_setup_for_last_hotbar_selection_setup`
  e a ação `LAST_USED_WEAPON`. O serviço acompanha as mudanças de identidade
  dos itens no Cosmos e limpa o histórico quando muda o personagem.
  Em firmware anterior, Q e Y ainda procuram uma arma pelo tipo e o botão
  de toque fica oculto.
- `firmware.py` gera uma cópia de bancada do CelerOS em diretório de build.
  O código da arena fica na imagem OTA. Uma extensão privada de CelerIO
  liga o módulo CLRN do SD à tarefa da arena, com pilha de 96 KiB em PSRAM.
  O carregador padrão mantém os limites de tamanho dos demais apps.
  O perfil de bancada permite leitura, escrita e execução em toda a PSRAM
  cacheável. Use apenas módulos de confiança neste firmware.
- `levels.py` e `arena_pack.cpp` leem o JSON da arena. Cada piso tem sua
  própria paleta de 256 cores e iluminação pré-calculada. O mapa ativo é
  descompactado no próprio buffer. A física mantém as unidades de mundo do PC.
- `terrain_pack.cpp` converte o piso em blocos de 16 × 16 pixels. Cada bloco
  usa uma paleta local com o mínimo de bits por índice, ou os 256 índices
  diretos se forem mais econômicos. O conversor compara cada bloco reconstruído
  com o piso anterior e testa 80 posições da câmera em cada mapa. O ZIP leva
  só os mapas v12. O build local também guarda os v08 para os testes da física.
- `terrain.hpp` mantém uma janela circular de 528 × 320 índices de cor.
  Antes do desenho, só expande os blocos que entraram no campo da câmera.
  Os dois núcleos leem a mesma janela durante o desenho. Mover a câmera
  não exige leituras do SD.
- `media_pack.cpp` compõe 84 sequências de sprites e converte 210 efeitos
  para mono a 14.700 Hz com duração máxima de 21.000 amostras cada.
  O banco `equipment.hc` de 2.715.236 bytes fica no SD. O mixer mantém até oito efeitos
  em cache e mistura até seis vozes a partir dos eventos de som do motor.
  A saída PCM16 de 44.100 Hz segue a rota atual do CelerOS.
- `view.cpp` e `app/main.js` cuidam da tela RGB565 e do toque. O painel
  de 512 × 300 é ampliado para 1024 × 600. A partir de seis
  participantes o app desenha o último estado concluído enquanto o outro
  núcleo calcula o próximo. A partir do firmware 0.27.1, `worker.hpp`
  escolhe o núcleo oposto ao que iniciou a arena. Antes, a simulação
  ficava sempre na CPU1. O controle aparece com um quadro de atraso. O comando
  3 inicia o passo e o 4 espera antes de trocar os estados. O encerramento
  também aguarda o passo em andamento. Com menos participantes os dois
  núcleos dividem o desenho sem áudio. Com som e menos de seis jogadores,
  o núcleo da simulação desenha após calcular o passo. O vídeo
  compartilha as rotinas de desenho com HyperRV.
  O combate e a IA vêm do Hypersomnia.
- Desde a 0.25.1, a ampliação do piso usa duas paletas com pares de
  pixels prontos para o painel. Para cada grupo de 16 pixels de uma
  linha, o desenho escolhe a paleta uma vez se a iluminação for uniforme.
  Nas bordas do campo de visão a escolha continua sendo por pixel.
  Na repintura total com um passo em paralelo, os núcleos dividem
  as 300 linhas em 25 faixas de 12 linhas. O outro núcleo assume faixas livres
  quando termina a simulação. Se o CelerOS recusar a tarefa, o app
  faz o trabalho inteiro. A troca de quadro aguarda as duas tarefas.
- Desde a 0.25.2, a divisão por faixas também vale para dois passos.
  Se a câmera se moveu, a tarefa de vídeo guarda o resultado
  do primeiro passo e pede o segundo enquanto o app continua a desenhar.
  Depois ajuda a terminar as faixas que sobrarem. Na atualização parcial
  ou quando a tarefa de vídeo está indisponível, o app pede o segundo
  passo antes de copiar os pixels. A apresentação usa o estado anterior
  até a barreira, com ou sem som. Sem apresentação, a barreira executa
  o segundo passo.
- A partir da 0.13.1, o app também mistura o áudio do quadro visível enquanto
  o outro núcleo simula o próximo. Só após a espera pelo passo entram os eventos
  novos no mixer. Se a saída do CelerOS falhar, o app interrompe as vozes
  e as leituras de efeitos do SD até o jogador voltar a ativar o áudio.
- Na 0.13.2, o áudio atende até 120 ms entre quadros com duas escritas
  de até 60 ms nos mesmos 6 KiB. O mixer carrega a fração de amostra
  para o bloco seguinte e só percorre as vozes ativas. Uma pausa limpa
  esse resto e a retomada começa com 33 ms. Uma travada acima de 120 ms
  ainda pode interromper o som.
- O painel chama `System.delay` antes de aguardar a simulação. O
  CelerOS apresenta o quadro e atende os serviços enquanto a arena avança.
  Se houver dois passos no mesmo quadro, a espera é de um tick para deixar
  tempo para o segundo passo. O log registra esses quadros em `duplos`.
  O campo `espera` exclui o tempo cedido ao sistema. Por isso, compare
  o tempo do motor entre versões com o ensaio de bancada abaixo.

- Na 0.17.0, a fase da passada vem de `movement.four_ways_animation`
  de cada jogador. O serviço usa a velocidade efetiva, a postura da arma
  e `torso::calc_leg_anim` para orientar as pernas. A caminhada silenciosa
  efetiva usa a fase zero. O painel preserva as poses de tiro e de ataque.
  Os oito quadros visíveis de `silver_trousers` e `silver_trousers_strafe`
  são compartilhados entre as equipes e ocupam 4.032 bytes em RGB565.
  O recorte de visão também se aplica aos pés.

## Limitações e medições

A interface de toque e as poses das armas são adaptações. A iluminação
e as sombras dos objetos móveis são simplificadas. A fumaça e as faíscas
usam formas reduzidas e as trilhas de projéteis usam segmentos. A placa
não reproduz todos os emissores, movimentos e efeitos de luz do PC. Em versões do
serviço anteriores à 0.26, a barra só alcança os primeiros 16 equipamentos.
Faltam a organização livre dos espaços, outros modos,
os menus de PC, rede e editor. A recompra não está disponível. O comando
`REBUY_PREVIOUS` no modo de arena da revisão usada não executa uma compra.
As ondas de choque usam anéis em RGB565, com até 24 eventos simultâneos.
Uma atualização comum do CelerOS pode remover o serviço HyperCore sem
apagar o aplicativo do SD. Desde a 0.15.0 o app consulta o serviço antes de exibir
Desarme PC. Com o serviço 0.14.0 abre em Desarme rápido e mantém a barra. Nos serviços
0.10.x, 0.11.x e 0.13.x os números seguem a ordem da mochila, sem a nova barra.
O app requer os arquivos
`v12_*.hc`. Os mapas v08 podem continuar no SD para permitir o retorno
à versão 0.10.0.

O firmware de bancada HyperCore 0.30.0 ocupa 6.060.960 dos 6.553.600
bytes do slot OTA. Na versão 0.30.0, o módulo do SD tem
371.720 bytes. O script minificado mede 13.383 bytes com o leitor de
periféricos e 10.854 bytes no pacote de toque. A simulação visa 30 passos por segundo.

### Luz dos disparos na versão 0.30.0

O serviço mantém 32 luzes temporárias. Até 16 luzes no campo da câmera
compartilham 256 arestas por passo. Se faltar espaço, o serviço omite
a luz inteira para evitar um contorno incompleto e registra a ocorrência.
O painel cruza o contorno com o campo de visão. Reaproveita a segunda
máscara de visão e calcula 128 níveis de brilho por luz. A soma em RGB565
atua sobre o cenário e os objetos no chão, antes de desenhar personagens
e interface. Os reflexos, a iluminação das paredes e os filtros de tela do
PC ainda são simplificados. As explosões mantêm os anéis e as partículas.

Em Silo, o teste de 270 quadros no computador encontrou luz em 139.
Em todos os 139, removê-la mudou os pixels. O pico foi de duas luzes e
13 arestas, sem descarte. O painel persistente coincidiu com o redesenho
completo. Para inspecionar na placa, `bash build_timing.sh --flash` gera
um HCTiming que exibe o mesmo passo três vezes, com luz, sem luz e com
luz de novo. O ensaio mantém cada imagem por seis segundos.

Na S31, as três capturas registraram o passo 36 e raio de 230 unidades
em Silo. A diferença atingiu 13.848 pixels de 1024 × 600. A primeira
e a terceira capturas coincidiram byte por byte. Um teste separado no
computador verificou a interseção da sombra com um único pixel visível
e a saturação dos canais RGB565.

Em Cyberaqua 3 × 3, o roteiro de movimento e rajadas `HCTiming --pace`
executou 540 passos em 432 quadros. As assinaturas dos seis blocos foram
iguais nas duas versões com e sem desenho. Com o painel na CPU0, a média
passou de 44,12 ms na 0.29.0 para 44,64 ms na 0.30.0, cerca de 22,4 FPS.
Nas duas execuções, 275 quadros excederam o tempo previsto de 33 ou 66 ms.
Sem desenho, as médias foram 27,34 e 27,46 ms. A comparação inclui a
abertura e mede uma execução por versão.

### Partículas na versão 0.29.0

O gerador executa as definições de 97 efeitos e reduz 1.455 entradas
de partículas a 490 modelos distintos. As máscaras de sete animações
ocupam 3.760 bytes. Na placa, a apresentação tem um gerador de números
aleatórios separado do motor. As colisões, a mira dos bots e a dispersão
das armas não consomem números desse gerador. A fila do solver descreve
o início do efeito. Os emissores breves ficam na posição de origem e as
trilhas longas continuam usando a posição do projétil.

O aplicativo mantém até 768 partículas e 24 emissões temporizadas.
Em cada emissão há até 16 partículas por lote, com até seis para fumaça
breve e três para fumaça longa. A fumaça ocupa no máximo 120 posições.
As bolhas usam os eventos do motor e 19 fontes fixas dos mapas. Na S31,
no quadro 120 da câmera de teste, havia 20 bolhas pequenas e 79 maiores
ao norte de Minilab, 17 e 93 ao sul, e 35 e 108 em Cyberaqua.

O teste no computador com fogo contínuo no Silo 3 × 3 compara a tela
persistente com o redesenho completo e com a cena sem partículas.
A primeira compilação esgotou as 512 posições em 156 de 270 quadros.
A compilação final chegou a 518 de 768 posições, com pico de 10 eventos
em um passo. Houve diferença visível em 267 quadros. A troca para o
Silo também verifica que a partida nova começa com as filas vazias.

Em Cyberaqua 3 × 3, com o painel na CPU0, o teste `HCTiming --pace`
de 432 quadros marcou 43,51 ms por quadro na 0.28.0, 44,61 ms na
primeira versão com partículas e 44,12 ms após ajustar a fumaça.
Isso corresponde a cerca de 22,7 FPS na última medição. O tempo de
tela foi 39,79 ms e a espera pela simulação foi 3,41 ms. Os resumos
dos estados da partida coincidiram nos seis blocos de 90 passos.

### Aquários na versão 0.28.0

O sistema de movimento consulta um mesmo vizinho várias vezes no passo.
A S31 guarda a direção e a ponta do corpo em uma tabela local de 64 entradas.
Uma mudança de entidade, posição ou rotação exige recalcular os valores.
O número de entradas não limita a quantidade de vizinhos. A consulta
continua usando a grade de organismos e a ordem de atualização do PC.

`test.sh` executa `test_aquarium.sh`, que liga o sistema de movimento
original e o otimizado em dois executáveis. Em 1.500 passos por arena com
aquários, os 972.000 bytes de posição, direção, tipo, quadro e contagem
coincidiram. O teste também verifica os limites dos três tanques e as
populações por espécie. Para compilar sem a tabela, use
`HYPER_NO_SCHOOL_CACHE=1`. No teste do painel, 192 quadros persistentes
coincidiram com o redesenho completo. A troca para Silo zerou a contagem.

Na S31, o teste `HCTiming --pace` de Cyberaqua 3 × 3 com rajadas e
movimento percorreu 540 passos em 432 quadros. Sem o cache e com o
sistema de movimento dos peixes compilado com `-Os`, a média foi
47,26 ms por quadro. Com o cache e `-O3` nesse módulo, as duas
execuções ficaram em 43,51 e 43,54 ms, cerca de 23 FPS. O painel
usou a CPU0 nos três ensaios. Os quadros acima do prazo de 33 ou
66 ms caíram de 309 para 270. A versão 0.27.1 sem os cardumes, com
o painel na CPU1, levou 40,76 ms. Os resumos do estado da partida
a cada 90 passos coincidiram nas quatro execuções. Eles não incluem
os peixes, que são comparados em separado no computador.

### Distribuição do trabalho na versão 0.27.1

Com o painel na CPU1, o comando para iniciar a simulação na mesma CPU
podia esperar a tarefa de maior prioridade terminar. Em Cyberaqua 3 × 3
com movimento e tiro, usei o mesmo módulo de diagnóstico no SD antes e
depois da OTA. A CPU1 apresentou os seis blocos nos dois testes. O tempo
acumulado de envio dos 360 quadros após o primeiro bloco caiu de 6.250
para 2 ms. O tempo total médio dos 432 quadros passou de 49,61 para
40,97 ms. Com o painel na CPU0, a versão anterior já separava as tarefas.

O app também prepara cada letra pequena inteira de uma vez. Nas bordas,
mantém o recorte por ponto. O escurecimento dos painéis trata dois pixels
por operação de 32 bits e usa a operação individual nas pontas desalinhadas.
O teste cobre todas as 65.536 cores RGB565 e os 36 caracteres.
No computador, os 972 quadros RGB565 de 1024 × 600 de Cyberaqua
coincidiram byte a byte com os do desenho 0.27.0. A comparação usou
540 quadros com passo simples e 432 com recuperação.

Na S31, as duas execuções finais de `HCTiming --pace` na CPU1 deram
40,76 e 40,57 ms por quadro. A chamada de tela levou 37,05 e 36,88 ms.
Em ambas, o envio após o bloco inicial somou 3 ms. Os resumos dos
estados coincidiram com a 0.27.0. Em 258 e 257 dos 432 quadros, o
tempo excedeu o prazo de 33 ou 66 ms. A execução anterior mais rápida,
com 41,00 ms por quadro, não registrava em qual CPU o app iniciou.

### Seleção das duas mãos na versão 0.27.0

Em Desarme PC 3 × 3, no aquecimento de Cyberaqua, o primeiro toque
em **Anterior** trocou a BAKA47 pela Assault Rattle. O segundo recuperou
o fuzil. Depois de equipar duas Force Grenades e voltar ao fuzil pela
barra, **Anterior** recuperou uma granada em cada mão. A S31 registrou
`item=36` e `mao2=36` no mesmo passo.

Com uma arma de fogo apenas na esquerda, o nome aparece em azul
e o botão **Tiro** dispara essa arma. **Secundário** continua sendo a
ação alternativa. Com uma arma em cada mão, **Tiro** aciona a direita
e **Secundário** aciona a esquerda.
Na S31, repetir o atalho 2 passou a BAKA47 para a esquerda com 31 tiros.
Após uma rajada, o painel indicou 16 tiros. A volta à direita conservou
os 16.

Para representar uma arma apenas na mão esquerda, o painel espelha a
pose em torno da linha de mira ao trocar de quadro. O teste no computador
comparou as 640 poses das duas equipes sem leituras adicionais do banco.
Descarte, coleta e seleção de duas pistolas também foram exercitados
no computador. A implementação compartilha a consulta de munição entre
as classes de itens, economizando 13.920 bytes no firmware em relação à
primeira compilação da 0.27.

Em Cyberaqua 3 × 3 com movimento e tiro, `HCTiming --pace` executou
540 passos em 432 quadros. As duas medições antes do ajuste do texto do
botão deram 41,31 e 41,53 ms por quadro. Na compilação final foram
41,00 ms, com 37,57 ms na chamada de tela. A simulação roda em paralelo.
Dos 432 quadros, 258 excederam o prazo de 33 ms para um passo ou 66 ms
para dois. Os seis resumos de estado coincidiram com os da 0.26.0.
O roteiro mede a corrida e as rajadas, sem trocar armas pela barra.

### Barra da versão 0.26.0

No computador, `belt_test.cpp` modifica apenas o equipamento inicial
de uma partida de teste. Em Cyberaqua, o Cosmos guardou 17 granadas
iguais, e a Assault Rattle apareceu na posição 21. O teste confirmou
a posição na segunda página, trocou os atalhos no solver, equipou a
lâmina, pegou uma granada em cada mão e mudou para outro tipo de granada.
O teste do painel também cobre a posição 25 em uma terceira página
simulada. Os testes de treino confirmaram a remoção da SZTURM quando
o motor a solta por falta de munição.

Na S31, o teste com dois toques simultâneos usou o equipamento normal de
Metropolis no aquecimento de Desarme PC 3 × 3 em Cyberaqua. O atalho 3
e o botão **+** equiparam duas Force Grenades. O inventário exibiu uma
como principal e outra como secundária. Depois o atalho 2 voltou à
BAKA47 com 31 tiros e a outra mão livre.

Na corrida com movimento e tiro, `HCTiming --pace` registrou 41,03 e
40,93 ms por quadro na 0.26.0, contra 40,90 e 40,74 na 0.25.2.
O resumo dos estados coincidiu nos seis blocos. O roteiro não inclui
a interação com a mochila e só compara a parte comum dos estados.

### Abertura da partida

O ensaio na S31 isolou o primeiro passo do motor, sem toque nem desenho.
As duas últimas colunas são execuções independentes do firmware otimizado.
O módulo Touch 0.25.1, os mapas e o programa de medição ficaram no SD
durante a OTA. Os valores abaixo são em milissegundos.

| Cenário | Firmware anterior | Novo | Repetição |
|---|---:|---:|---:|
| Cyberaqua, Desarme PC 3 × 3 | 482 e 483 | 369 e 368 | 366 e 366 |
| Minilab, Desarme PC 5 × 5 | 356 | 300 | 298 |
| Silo, Desarme PC 3 × 3 | 256 | 268 | 217 |
| Cyberaqua, Gun Game Times 5 × 5 | 310 | 276 | 277 |
| Cyberaqua, Teste do Editor | 23 | 23 | 23 |

No Desarme PC em Cyberaqua, a preparação dos arquivos levou 418 a
422 ms, a criação do mundo 96 a 102 ms e as poses restantes 14 ms.
Somando essas etapas e o primeiro passo, a abertura passou de 1.015–1.019
para 897–900 ms antes de desenhar. Em Silo os resultados variaram nos
dois sentidos. O teste individual não gera patrulhas.

Na S31, o módulo de medição de corrida foi idêntico nos dois firmwares.
Nos 540 passos do Desarme PC 3 × 3 em Cyberaqua, o pico sem desenho
caiu de 547 para 382 ms. Com desenho, caiu de 535 para 469 ms. A média
com tela passou de 36,91 para 36,57 ms, com 419 e 420 passos acima
de 33 ms respectivamente. As assinaturas dos seis blocos coincidiram
nas duas fases e nos dois firmwares. A comparação mede principalmente
uma melhora na abertura. O tempo durante o combate ainda varia.

A suíte no computador manteve os 33 avisos do motor sobre a falta de
um ponto de patrulha para a letra A em um conjunto de 16 pontos. A
otimização preserva essa escolha do motor.

### Recuperação durante o combate

O roteiro `HCTiming --pace` repetiu na S31 a corrida de Cyberaqua 3 × 3
sem som, com um quadro de dois passos a cada quatro quadros. O total
foi de 540 passos em 432 quadros. O prazo é de 33 ms para um passo e
66 ms para dois. O primeiro quadro inclui o custo de carregar as poses.

| Módulo | Tela | Espera final | Total por quadro | Acima do prazo |
|---|---:|---:|---:|---:|
| 0.25.1 | 34,34 ms | 6,47 ms | 41,73 ms | 260 |
| 0.25.1 repetição | 34,14 ms | 6,41 ms | 41,51 ms | 257 |
| 0.25.2 | 37,40 ms | 2,56 ms | 40,90 ms | 259 |
| 0.25.2 repetição | 37,32 ms | 2,50 ms | 40,74 ms | 259 |

A chamada de tela agora inclui parte da espera pela simulação. O total
inclui também o envio do comando. Nas duas execuções por versão, a média
caiu de 41,62 para 40,82 ms, cerca de 1,9%. A frequência de atrasos
ficou praticamente igual. As duas fases, com e sem tela, produziram
os mesmos resumos nos seis blocos das quatro execuções.

No computador, a comparação com a 0.25.1 confirmou os mesmos pixels
nos 432 quadros. O teste de referência por linhas também passou, com
25 recusas simuladas da tarefa de vídeo. Repetir a apresentação antes
da barreira manteve o estado visível e a contagem de passos.

Na partida com o Touch 0.25.2 no SD da S31, o aquecimento em Cyberaqua
3 × 3 sem som começou a 26 FPS. Com movimento e tiro simultâneos, o
contador marcou 22 FPS e 21 quadros duplos em três segundos. A posição X
passou de 6.626 a 5.541 e a BAKA47 esgotou os 31 tiros. Na janela seguinte,
com o jogador parado, o contador marcou 30 FPS e 30 tiros após a recarga.
São amostras de uma partida, sem garantia de 30 FPS durante o combate.

### Desenho em movimento

Na S31, o roteiro `HCTiming --run` mediu 540 passos de Desarme PC
3 × 3 em Cyberaqua, com movimento, tiro e som desligado. O firmware
HyperCore 0.25 e os arquivos das arenas foram os mesmos em todas as execuções.

| Módulo | Simulação isolada | Tela em paralelo | Passo com tela | Passos acima de 33 ms |
|---|---:|---:|---:|---:|
| 0.25.0 | 18,62 ms | 41,16 ms | 44,12 ms | 422 |
| Só paletas e blocos | 18,82 ms | 35,68 ms | 38,97 ms | 420 |
| 0.25.1 | 18,77 ms | 33,59 ms | 36,83 ms | 421 |
| 0.25.1 repetição | 18,46 ms | 33,64 ms | 36,91 ms | 419 |

Os tempos são médias. A simulação e o desenho se sobrepõem. A coluna
de passo com tela inclui o envio do comando, o desenho e a espera final.
O primeiro bloco inclui o carregamento das poses. Houve picos de 533 a
539 ms nas execuções com tela da 0.25.0 e da 0.25.1. A redução de 16%
no tempo médio ainda deixa a maioria dos passos acima de 33 ms.
As assinaturas do estado coincidiram nos seis blocos de cada fase.

No computador, comparei os 540 quadros de 1024 × 600 da versão 0.25.1
com a 0.25.0, sem diferenças de pixels. O teste em `probe.cpp` também
compara a saída por faixas com a saída por linhas nos 540 quadros.
Ele executa o desenho em duas threads e simula 31 recusas do trabalho
paralelo. As paletas são verificadas em oito escalas, 1.951 posições da
câmera e cinco padrões de iluminação.

Na partida com o pacote Touch 0.25.1 na S31, em Cyberaqua 3 × 3 sem som,
o aquecimento marcou 25 FPS. Com movimento e tiro simultâneos, a posição X
passou de 6.626 para 5.540 e a BAKA47 passou de 31 tiros a zero. O contador
marcou 21 FPS nesse intervalo e 26 FPS no seguinte, com 30 tiros após a
recarga. A última amostra, de 16 FPS, inclui a pausa. Esses valores são
do app instalado e incluem o laço de toque e apresentação do CelerOS.

Na S31 com o pacote Touch 0.25.0 e som desligado, testei **Metropolis**
em Silo com **Repor**. A SZTURM começou com 46 tiros e chegou a zero.
Após a recarga manual, a arma tinha 46 tiros e o carregador na mochila
tinha 44. **Trocar** equipou a Rapier. O contador marcou 30 FPS antes
da rajada, 26 FPS ao esvaziar a arma e 30 FPS após a recarga.
Em Cyberaqua, a explosão de uma Force zerou a vida. O personagem voltou
com 100 de vida, SZTURM carregada, Rapier e uma Force. Pelo menu, voltei
ao Desarme PC na mesma arena e o aquecimento iniciou com seis personagens.

No computador, `probe.cpp` verificou as 28 armas do treino, os equipamentos
das duas equipes nos três mapas, a reposição opcional, o retorno em 30
passos e o encerramento aos 120 segundos.

Na S31 com o pacote Touch 0.24.0 e o firmware de bancada 0.23, em Silo
1 × 1, usei dois toques simultâneos para lançar uma Force e mirar. A
quantidade passou de duas para uma e a SZTURM continuou com 46 munições.
Em outro aquecimento, ao lançar a lâmina, a mochila passou de nove para
oito itens. No Desarme rápido, a seta alternou entre Force e Flash.
Com a Fury Thrower na mão e a Yellow Dagger guardada, **X2** deixou
dois objetos soltos e as mãos livres. A KEK9 permaneceu na barra.

No computador, `probe.cpp` verifica os quatro tipos de granada e o
lançamento de uma ou duas lâminas a partir da KEK9. Nesses casos o
motor devolveu a pistola à mão. `hid_test.js` troca a ordem dos dedos,
move o toque capturado até o menu e solta a granada antes de soltar a
mira. O teste também verifica que cruzar o botão com o dedo da mira
mantém o gesto inicial.

Na S31 com o pacote Touch 0.23.0, em Minilab 1 × 1 no Desarme rápido,
14 compras de munição para a KEK9 deixaram 880 créditos. A mochila mostrou
a pistola, a adaga e dez carregadores na primeira página e outros seis
na segunda. Cada carregador continha 19 munições. **Ant** restaurou a
primeira página. Em Silo 1 × 1 no aquecimento de Desarme PC, a SZTURM
passou de 46 para 32 munições depois de 14 tiros. Durante a recarga
ficou uma na câmara. A arma voltou a 46 e o carregador usado entrou na
reserva com 31, junto aos três de 45.

No computador, `shop_test.cpp` verifica as compras e a recarga nas duas
equipes dos três mapas. `probe.cpp` verifica três páginas com 25 itens
simulados, a redução da lista e a compatibilidade com o serviço anterior.

Com o firmware 0.21, o app 0.20.0 abriu Desarme PC em Minilab antes da
troca no SD. Depois, o pacote Touch 0.21.0 mostrou cinco avisos simultâneos
em Gun Game Solo em Cyberaqua. Em 21 janelas de três segundos, com a
Resistance, dez jogadores, sem som e sem movimentar o jogador local,
os resultados foram os seguintes. Cada linha representa uma partida.

| Compilação | FPS médio | Mediana | Pior janela | Tela por quadro | Passos |
|---|---:|---:|---:|---:|---:|
| 0.18.1 com árvore otimizada | 24,71 | 26 | 13 | 8,71 ms | 1.834 |
| 0.21.0 antes da correção de memória | 24,52 | 26 | 13 | 10,05 ms | 1.830 |
| 0.21.0 com as tabelas de piso menores | 24,19 | 25 | 13 | 10,24 ms | 1.829 |
| 0.21.0 com o cache de áudio dividido | 24,43 | 26 | 13 | 10,14 ms | 1.830 |
| 0.21.1 | 24,52 | 26 | 15 | 9,48 ms | 1.836 |
| 0.22.0 | 24,24 | 26 | 14 | 9,48 ms | 1.830 |

As 21 janelas cobrem aproximadamente os primeiros 63 segundos reais.
O retorno rápido do Gun Game normalmente acontece antes da ativação da
câmera. Esses números não medem o custo de desenhar a visão do espectador.

Em Minilab, Desarme PC com Metropolis 5 × 5, a 0.22.0 fez 1.649 passos
em 21 janelas. Usei o Touch sem som, sem comandos e sem capturas de tela
durante a partida. A média foi de 20,62 FPS e a mediana de 25, com
27,90 ms de tela por quadro. A sexta janela caiu para 6 FPS ainda no
aquecimento. Nela, os 20 quadros tiveram dois passos cada, com 97 ms
de espera pela simulação e 54 ms na chamada de tela por quadro.
Os dois tempos medem o que o app aguardou nas chamadas. O motor trabalha
em paralelo ao desenho e ao atendimento dos serviços do CelerOS.

Para comparar o som, usei só as primeiras 12 janelas de três segundos
de cada partida nas duas versões, com e sem áudio A2DP nas mesmas
condições. O CelerOS registrou envio de PCM. O teste não
mede o que se ouve nos fones.

| Saída | FPS médio | Faixa | Tela por quadro | Passos |
|---|---:|---:|---:|---:|
| 0.21.0 sem som | 24,08 | 13 a 30 | 12,33 ms | 1.034 |
| 0.21.0 Bluetooth | 12,42 | 6 a 25 | 40,92 ms | 746 |
| 0.21.1 sem som | 24,25 | 15 a 30 | 11,17 ms | 1.039 |
| 0.21.1 Bluetooth | 15,92 | 9 a 24 | 37,08 ms | 904 |

Com Bluetooth, a média subiu 28% e o motor avançou 158 passos a mais
nessas 12 janelas. A partir da 0.21.1, o tempo de tela inclui a espera
pelo primeiro passo durante a recuperação de atraso. Houve uma partida
por configuração. A sequência de eventos alcançada em cada janela
mudou com o ritmo da simulação. Os dados não isolam o ganho de cada
alteração. O app reabriu após as duas partidas sem reiniciar a placa.

Em duas janelas da 0.21.0 a 6 FPS, a chamada a `nativeScreen` levou em média
99 e 89 ms por quadro. Esses tempos incluem a espera pelo sistema.
O teste não separa a execução do desenho do tempo em que outras tarefas
usam a CPU. O som permanece opcional e desligado ao abrir.

Na S31 com o pacote Touch 0.20.0, os quatro ajustes persistiram depois
de fechar e reabrir o app. Em Desarme rápido 1 × 1 em Minilab, com
**Só mira** e **Silencioso** ativos, o toque injetado na arena durante
a rodada preservou as vinte balas da KEK9. Segurar **Tiro** esvaziou o
carregador. A validação das teclas foi feita com eventos simulados no
computador.

Na S31 com o pacote Touch 0.19.0, em Desarme PC 1 × 1 em Minilab,
o arrasto da KEK9 para a Yellow Dagger trocou os números 2 e 1. A KEK9
continuou equipada com vinte balas. Arrastar até o número 2 restaurou
a ordem anterior. O toque curto equipou a adaga e fechou o inventário.
O teste usou toques injetados pelo CelerOS. As capturas antes e depois
do cancelamento por segundo dedo coincidiram byte a byte. O teste do
mouse rodou no computador com eventos simulados.

O desenho direto preserva as partes estáticas dos controles e do inventário.
Quando o cenário muda sob um painel translúcido ou o CelerOS invalida
a imagem, o módulo recompõe as regiões afetadas. Em Gun Game, o radar
só pode ser reutilizado quando os marcadores permanecem nas mesmas
células e o setor de luz não mudou. O líder, a próxima arma, o relógio
e o controle secundário têm verificações independentes.

Na 0.18.1 o módulo do SD separa as áreas de bomba e os móveis visíveis
dos personagens e controles. Com a câmera parada, compara a ordem,
posição e rotação dos móveis em tela. O fundo permanece na memória do
painel e a luz invalida os blocos de 16 × 4 afetados. Se um personagem
sair de cima de uma cadeira, a imagem da cadeira volta a aparecer nesse
bloco. Fechar o inventário também restaura o cenário. Vida e munição,
placar, FPS e menu são atualizados separadamente. O firmware é o da 0.18.0.

Na 0.22.1, mover uma caixa já não exige redesenhar todos os controles.
Com a câmera parada, o módulo marca os blocos de 16 × 4 nas posições
anterior e atual de cada móvel ou item no chão. A marcação inclui a
sombra, o anel de coleta e as trocas de ordem entre objetos sobrepostos.
Os botões fora desses blocos podem conservar a imagem anterior. Granadas
no ar ou com o pavio aceso continuam na camada de frente.

`loader.hpp` guarda 14 sequências de poses compartilhadas entre personagens.
Cada linha omite as margens transparentes. Só o quadro em uso de cada
personagem precisa estar expandido. O banco de mídia é o mesmo da versão 0.5.1.
O módulo reserva 668.056 bytes de RAM estática, incluindo o painel de
512 × 300 e as 14 sequências de poses. A imagem com esses dados ocupa
1.038.848 bytes alinhados. O segundo bloco de 874 KiB inclui o mapa, a janela de
terreno, três clipes e 6 KiB para CelerIO e áudio. A janela só é preenchida depois da
leitura e garante a margem para a descompressão LZ4 no próprio bloco.
Os dois blocos alinhados somam 1.933.824 bytes na S31.

Na primeira compilação da 0.22.1, a S31 recusou duas vezes a reserva de
894 KiB após os ensaios de vídeo. A abertura seguinte funcionou sem
reiniciar a placa. Para reduzir as duas reservas, `Sequence::read` passou
a usar os primeiros 32.256 bytes do painel de composição durante a
descompressão. A troca de equipamento só ocorre fora do desenho. O
CelerOS mantém o quadro exibido e o módulo recompõe os blocos antes
de lê-los. Um dos clipes passou para o primeiro bloco, que agora guarda
cinco. A economia total em relação à 0.22.0 é de 29.888 bytes.

Com a reserva de 874 KiB, abri o pacote Touch pelo SD, rodei duas
partidas em Minilab 5 × 5 e fechei o app. Nas três reaberturas, testei
os aquecimentos de Silo e Cyberaqua com seis jogadores e voltei ao
menu inicial. As quatro capturas do menu coincidiram sem reiniciar
a S31. O teste cobre essa sequência de alocações. Ainda é possível
que a fragmentação impeça uma abertura.

Na 0.21.1, o carregador confere o fim de cada bloco de piso. A área livre
depois do último byte em uso guarda cópias dos sons do SD em um buffer
circular. As seis vozes continuam usando os oito clipes originais. Cada
troca de mapa invalida as cópias. Minilab tem espaço livre menor que dois
clipes longos e mantém a leitura anterior. Em 2.400 passos de Gun Game
Solo por mapa no computador, com dez participantes, o jogador parado e
o cache vazio no início, as leituras de amostras mudaram assim.

| Mapa | Área livre | Leituras na 0.21.0 | Leituras na 0.21.1 |
|---|---:|---:|---:|
| Minilab | 19.509 B | 593 | 593 |
| Silo | 335.427 B | 387 | 57 |
| Cyberaqua | 233.631 B | 119 | 43 |

Na 0.21.1, com som ligado e dois passos a simular, a CPU0 termina a
composição da cena antes de recolher o primeiro resultado. Guarda esse
estado intermediário e pede à CPU1 o segundo passo enquanto copia os
pixels para a tela. Os eventos dos dois passos entram em ordem após a
apresentação. Sem desenho, a chamada de conclusão ainda faz os dois passos.

No primeiro teste da 0.21.0, a reabertura após Gun Game Solo falhou.
O maior bloco de PSRAM disponível tinha 1.032.192 bytes e a imagem exigia
1.032.512. As tabelas que convertem coordenadas do piso agora cobrem
512 colunas e 300 linhas, em vez de 2.250 posições por eixo. Quando
a câmera muda, o motor recalcula só o eixo afetado. A reserva alinhada
diminuiu 11.200 bytes. O teste compara os índices com a fórmula
anterior em 1.951 origens e oito escalas. Na máquina de desenvolvimento
as saídas RGB565 antes e depois da redução coincidiram em 4.093 telas.

Depois de outra partida, o maior bloco caiu para 1.015.808 bytes e a
imagem de 1.021.312 bytes voltou a falhar. Na 0.21.0, o cache de oito clipes
foi dividido igualmente entre os dois blocos. Os clipes ficam fora da área
que recebe o mapa compactado. As seis vozes e a ordem de substituição
continuam iguais. A comparação com a divisão anterior reproduziu as
4.093 telas e 1.825.738 bytes de áudio PCM sem nenhuma diferença.

Sem reiniciar a S31 após a segunda falha, instalei o pacote Touch e
executei três sessões em Cyberaqua com dez participantes, uma sem som e
duas com Bluetooth. Fechei e reabri o aplicativo após cada sessão com
1.015.808 bytes no maior bloco livre. As três capturas do menu foram
idênticas à imagem inicial. O teste cobre essa sequência de alocações.
Se a PSRAM ficar mais fragmentada, a abertura ainda pode falhar.

Na 0.22, o comando 13 consulta o suporte a espectador. Os comandos 14 e 15
usam `spectate::Snapshot` de 5.192 bytes. Os quatro bytes adicionais
indicam o alvo, a disponibilidade dos controles, a restrição dos dados e
se é o último sobrevivente da equipe. O jogador local mantém o índice zero.
Sem o serviço novo, a câmera continua no jogador local. A S31 também
abriu a 0.21.1 em Minilab com o firmware novo antes da troca do app no SD.

`build.py` extrai `hide` e `advance` de `arena_spectator_gui` no código de PC.
O intervalo para aceitar comandos usa o relógio da simulação do Cosmos no
lugar do relógio de parede. O tempo fica parado durante a pausa. A seleção
usa `suitable_for_spectating` e `get_next_to_spectate` do modo de arena.

`spectator_test.cpp` compara 33.300 passos nos três mapas com os mesmos
comandos nos protocolos 0.21 e 0.22. Descontando a mira e a visibilidade
que acompanham a câmera, os dados comuns coincidiram byte a byte. Foram
14 trocas em cada sentido e 15 retornos. Em Minilab, os bots avisaram
11 vezes em cada protocolo que faltava um ponto de patrulha para
`letter=0`. Essa limitação permanece.

Na versão 0.21, o comando 10 detecta o serviço de histórico antes de
iniciar a tarefa da arena. Os comandos 11 e 12 recebem um `feed::Snapshot`
de 5.188 bytes. O serviço consulta `arena.get_current_round().knockouts`
e `damage_origin::on_tool_used`. Assim, o disparo continua associado à
arma que o originou quando o jogador já passou de nível. A janela segue
os valores de `arena_mode_gui_settings` da revisão de PC. Em firmware
anterior o app continua sem o histórico. O firmware novo também executa
os módulos antigos com o tamanho de quadro que cada um solicita.

`feed_test.cpp` compara 2.700 passos por mapa em Gun Game Solo e Desarme PC.
Os 4.980 bytes comuns aos dois formatos coincidiram em todos os 16.200
passos. Em 10.703 deles o serviço enviou avisos. O teste de vídeo confere a
região do histórico ao fechar o placar, trocar a arma e expirar o aviso.

O painel consulta o comando 7 antes de abrir a arena. Com o serviço 0.17,
os comandos 8 e 9 recebem um `gait::Snapshot` de 4.980 bytes, com oito bytes
por personagem após o `Frame`. Com firmware anterior, o painel volta aos
comandos 2 e 3 e à animação pelo relógio. Os aplicativos antigos continuam
a receber os 4.900 bytes originais. Em três partidas completas 5 × 5 no
computador, os 136.677 estados da parte comum coincidiram com a 0.16.0.

Ao ler uma sequência do SD, o painel calcula o raio que cobre os pixels
visíveis de cada pose em qualquer rotação, incluindo a sombra e os pés.
Somando uma ocorrência de cada uma das 672 poses, a área percorrida cai
de 2.839.200 para 1.463.568 pixels. Esse cálculo exclui o corte pelas bordas
da tela. Duas armas e ataques de lâmina continuam usando 65 × 65 pixels.

Na 0.15.1 a placa tinha mais de 5 MB livres depois de partidas 4 × 4 e
5 × 5 em Cyberaqua. A segunda alocação, de 911 KiB contínuos, falhou duas
vezes ao reabrir o jogo. Na 0.15.2 as poses passaram para o primeiro bloco
e a segunda reserva caiu para 812 KiB. A placa reabriu o jogo na mesma
sessão e novamente após outra partida 5 × 5. O total quase não mudou.
A fragmentação da PSRAM ainda pode impedir uma alocação.

Na 0.16.0, `routes.hpp` guarda os últimos 12 caminhos do A* original de
até 192 células na ilha fixa da partida. A chave é o par ordenado de células
já corrigidas pela física. O início e o fim dentro de obstáculos continuam
a ser resolvidos a cada consulta. Portais e ilhas com mais de 256 células
por eixo seguem o caminho original. Ao sair da partida, o serviço descarta
as rotas. Essa otimização exige o firmware HyperCore 0.16.

Na simulação de Desarme PC com Metropolis em Cyberaqua 5 × 5, os passos
1.416 a 1.465 fizeram 157 buscas entre 65 pares distintos. Em 12 repetições
no computador, a média desses passos caiu de 629 para 347 microssegundos
sem incluir o desenho. A comparação com a 0.15.2 percorreu partidas
completas de Resistance nos três mapas. Os 136.677 quadros de estado
coincidiram byte a byte, incluindo a troca de lados e o resultado final.

Na 0.17.1, `arena_grid.hpp` adapta a representação das células para
`augs::astar_find_path_weighted`. Uma célula na fila ocupa quatro bytes
antes dos campos de custo e desempate. A grade guarda um byte por célula
para as saídas permitidas pelo enumerador original, 16.482 bytes em
Cyberaqua. O A* visita os vizinhos na ordem original e usa os mesmos
pesos e heurística. Ao iniciar a próxima busca, o serviço esvazia a fila
de uma vez e limpa só os estados das células. Custos e pais passam a
valer quando a busca grava o novo valor. A otimização fica no firmware.
Na 0.17.1 o módulo de vídeo e o script eram os mesmos da 0.17.0.

Em 24 repetições por versão no computador, a média dos passos 1.416 a
1.465 de Cyberaqua caiu de 307,7 para 256,3 microssegundos. Foram dois
lotes de 12 por versão na mesma CPU em ordem alternada, com Metropolis,
sem desenho. Em três partidas completas com Resistance, a comparação dos
136.677 estados de 4.980 bytes incluiu todas as poses e coincidiu byte
a byte com a 0.17.0. Nos primeiros 1.650 passos com Metropolis em
Cyberaqua, o resultado também coincidiu com uma compilação que usou
`pathfinding.cpp` sem nenhuma alteração.

Na S31, a comparação usou Desarme PC, Cyberaqua, Metropolis, 5 × 5,
pacote Touch sem som e jogador parado. Cada linha resume as primeiras
21 janelas de três segundos do log. O script foi o mesmo em todas as versões.
O módulo de vídeo mudou na 0.17.0.

| Versão | FPS médio | Pior janela | Mediana | Passos | Espera média pelo motor na pior janela |
|---|---:|---:|---:|---:|---:|
| 0.15.2 | 26,90 | 8 FPS | 30 FPS | 1.820 | 76 ms |
| 0.16.0 | 27,29 | 11 FPS | 30 FPS | 1.839 | 45 ms |
| 0.17.0 | 27,52 | 11 FPS | 30 FPS | 1.844 | 43 ms |
| 0.17.1 | 28,00 | 14 FPS | 30 FPS | 1.856 | 33 ms |
| 0.17.1, repetição | 28,00 | 15 FPS | 30 FPS | 1.857 | 31 ms |

A queda mais forte ocorreu na 17ª janela. Nas duas execuções da 0.17.1,
ela foi menor que na captura da 0.17.0. A diferença é específica desse
cenário e o combate ainda fica abaixo de 30 FPS. Os valores
de espera excluem o tempo cedido ao CelerOS. As medições incluem o custo
de apresentar a tela e coletar os registros USB.

Na 0.18.0 os nascimentos e as patrulhas mudaram. As posições da câmera
e os combates diferem dos ensaios acima. A tabela a seguir registra o
novo cenário em Cyberaqua, com dez jogadores, sem comandos depois de
iniciar a partida, pacote Touch sem som e as primeiras 21 janelas de
três segundos. Cada linha corresponde a uma partida na S31.

| App | Modo e equipe | FPS médio | Pior janela | Mediana | Tela por quadro | Passos | X inicial no log |
|---|---|---:|---:|---:|---:|---:|---:|
| 0.18.0 | Gun Game Solo, Resistance | 22,86 | 13 FPS | 24 FPS | 18,19 ms | 1.814 | 2.519 |
| 0.18.1 | Gun Game Solo, Resistance | 24,52 | 13 FPS | 26 FPS | 9,29 ms | 1.831 | 2.519 |
| 0.18.0 | Desarme PC, Metropolis | 24,95 | 14 FPS | 27 FPS | 28,81 ms | 1.842 | 6.001 |
| 0.18.1 | Desarme PC, Metropolis | 27,81 | 18 FPS | 30 FPS | 12,29 ms | 1.858 | 6.001 |

O Solo registrou 47 ms de espera média pelo motor na terceira janela,
a mais lenta, nas duas versões. No Desarme PC a espera foi de 35 ms na
16ª janela, com 32 ms de tela na 0.18.0 e 8 ms na 0.18.1. Os dois núcleos
trabalham em paralelo. Os tempos de tela e de espera são médias dos
valores inteiros por janela informados pelo app.

Depois da coleta do Solo, a mesma sessão recebeu toques simultâneos de
movimento e tiro. O personagem chegou ao nível 2 e o inventário abriu
e fechou durante a partida. Houve janelas de 10 a 13 FPS nessa parte.
Na janela que terminou no passo 2.264, a espera pelo motor chegou a
86 ms por quadro, com 2 ms de tela. A otimização de vídeo não resolve
essa queda. A sequência de comandos difere do ensaio sem intervenção.

No computador, a comparação direta da saída RGB565 da 0.18.1 com a
0.18.0 coincidiu byte por byte em 12.340 quadros. Foram 1.850 quadros
por modo nos dois cenários acima e mais 720 em cada combinação dos
quatro modos e três arenas, com movimento, tiro, pausa e inventário.

### Consultas de colisão na S31

Na revisão do firmware para a 0.22.0, a consulta de pares descarta
formas do mesmo corpo e aplica `b2ContactFilter::ShouldCollide` antes de
inserir o par no vetor que o Box2D ordena. A arena usa o filtro padrão.
Desative a antecipação com `HYPER_NO_EARLY_PAIRS=1` se introduzir um
filtro próprio. Uma tabela de 128 bytes evita repetir a busca do mesmo
identificador na fila de movimentos. A partir do índice 1.024, a busca
continua sem a tabela. Não há limite novo de corpos ou de contatos.
O compilador RV32 indica 464 bytes de pilha para `UpdatePairs` com a
consulta incorporada. A ordem de entrega a `AddPair` permanece a do PC.

Depois de `test.sh`, rode `bash "$perfil/test_pairs.sh"` para comparar
as duas compilações no computador. O teste usa um arquivo temporário de
336.441.600 bytes. Os 64.800 estados de 5.192 bytes coincidiram nas 24
combinações de arena, modo e equipe, com e sem movimento e disparos.

#### Visibilidade e trajetórias

O índice de raios guarda as categorias dos objetos que cada ramo da
árvore do Box2D pode conter para consultas de visão e de projéteis.
Ele entra em uso a partir do oitavo raio compatível. Se nenhuma categoria
do ramo passa pela máscara do raio, a busca pula o ramo. O teste de
interseção, a ordem da travessia e o filtro do emissor continuam no motor.
Outras categorias, grupos de colisão diferentes de zero e árvores com
capacidade acima de 1.024 nós usam a busca anterior. O índice e a consulta
ativa ocupam 8.208 bytes estáticos na S31.

Para os dois pares mais frequentes de categoria e máscara, (1, 2) e
(64, 1955), o índice guarda também o próximo nó em que ambos os filhos
podem conter alvos, ou a única folha possível. Esses atalhos custam
4.096 bytes. A caixa de uma folha está contida nas caixas dos seus
antecessores. Quando o raio alcança uma folha, o motor repete o teste
do eixo separador dos nós pulados antes de consultar a forma. Assim,
um arredondamento na borda de uma caixa mantém a decisão do Box2D.

Remover ou inserir uma folha, reconstruir ou destruir a árvore e trocar
o filtro de uma forma invalidam o índice. O Box2D é acessado por uma
única tarefa na S31. No computador, a barreira entre passos também permite
que a simulação passe de uma thread para outra. Ambas precisam invalidar
o mesmo índice, inclusive quando a tarefa anterior já terminou.

Use `HYPER_NO_RAY_INDEX=1` para gerar a referência. Depois de `test.sh`,
rode `bash "$perfil/test_pairs.sh" --rays` para comparar os 64.800 estados.
Com `HYPER_VALIDATE_INDEX=1`, o host também percorre cada ramo descartado e
confere cada folha com `b2ContactFilter::ShouldCollide`. O teste direto
compara 4.816 pares de raios, incluindo a lista de candidatos e a
ordem, posição, normal e fração dos impactos. Há raios tangentes às
bordas, coordenadas vizinhas em ponto flutuante, 4.096 diagonais,
alterações de filtros em outra thread e árvores grandes.

Nos 450 primeiros passos de Minilab com Metropolis 5 × 5, sem comandos,
a contagem no computador deu 29.605 raios. O índice atendeu 25.227.
Os testes das caixas dos nós caíram de 4.283.755 para 2.454.654 com o
índice e para 2.077.595 com os atalhos. A travessia com atalhos visitou
2.106.819 nós, ante 2.857.495. Incluindo 37.810 verificações dos pais,
os testes do eixo separador passaram de 1.608.519 para 1.264.885. As
três execuções fizeram 37.584 testes geométricos nas formas.

Na placa, o mesmo HCTiming executou Desarme PC em Minilab, Metropolis
5 × 5, sem som. Cada linha cobre 540 passos, sem os atrasos voluntários
do app. As assinaturas dos seis blocos coincidiram nas doze execuções.

| Filtro | Desenho | Média por passo | Passos 361 a 450 | Acima de 33 ms |
|---|---|---:|---:|---:|
| Anterior | Desligado | 35,15 ms | 56,62 ms | 237 |
| Antecipado | Desligado | 34,94 ms | 55,87 ms | 237 |
| Antecipado e índice | Desligado | 33,85 ms | 53,03 ms | 227 |
| Antecipado e índice, 0.22.1 | Desligado | 33,80 ms | 53,32 ms | 229 |
| Com atalhos, 0.22.1 | Desligado | 33,70 ms | 52,76 ms | 225 |
| Com atalhos, 0.22.1, repetição | Desligado | 33,41 ms | 52,49 ms | 223 |
| Anterior | Paralelo | 45,94 ms | 73,03 ms | 410 |
| Antecipado | Paralelo | 45,63 ms | 72,66 ms | 409 |
| Antecipado e índice | Paralelo | 43,85 ms | 68,61 ms | 383 |
| Antecipado e índice, 0.22.1 | Paralelo | 41,59 ms | 63,40 ms | 367 |
| Com atalhos, 0.22.1 | Paralelo | 41,13 ms | 62,56 ms | 364 |
| Com atalhos, 0.22.1, repetição | Paralelo | 41,25 ms | 62,21 ms | 370 |

Nos passos 361 a 450, o desenho passou de 51,38 para 34,80 ms com a
0.22.1 e o mesmo firmware. A espera pelo fim da simulação passou de
17,22 para 28,59 ms. Parte do ganho de vídeo ocorre enquanto a outra
CPU ainda processa a partida. O pico nos 540 passos passou de 426 para
429 ms. Os atalhos reduziram o tempo médio de combate em cerca de
1 ms por passo, com o mesmo pico de 429 ms. A contagem de passos acima
de 33 ms variou nos dois sentidos.

No app Touch do SD, mantive o jogador parado e o som desligado
na mesma arena e equipe. As 21 primeiras janelas de três segundos
incluem o aquecimento e o início da partida.

| Firmware e app | FPS médio | Mediana | Pior janela | Tela por quadro | Passos |
|---|---:|---:|---:|---:|---:|
| Antes do filtro | 20,62 | 25 | 6 | 27,90 ms | 1.649 |
| Com filtro | 20,90 | 26 | 7 | 27,62 ms | 1.665 |
| Com filtro e índice, 0.22.0 | 21,71 | 23 | 7 | 27,19 ms | 1.691 |
| Com filtro e índice, 0.22.0, repetição | 21,57 | 23 | 7 | 27,19 ms | 1.690 |
| Com filtro e índice, 0.22.1 | 22,38 | 26 | 8 | 20,43 ms | 1.714 |
| Com filtro e índice, 0.22.1, repetição | 22,48 | 26 | 8 | 20,29 ms | 1.720 |
| Com atalhos, 0.22.1 | 22,62 | 26 | 9 | 20,05 ms | 1.722 |
| Com atalhos, 0.22.1, repetição | 22,52 | 26 | 9 | 20,19 ms | 1.723 |

Com a troca do app de 0.22.0 para 0.22.1 e o mesmo firmware, a média
das duas partidas subiu de 21,64 para 22,43 FPS. A mediana passou de
23 para 26 e a pior janela de 7 para 8 FPS. Com os atalhos no firmware
e o mesmo app 0.22.1, a média foi de 22,57 FPS e a pior janela ficou
em 9 FPS nas duas partidas. A amostra é pequena e os combates ocorrem em
instantes diferentes das janelas. O ensaio de passos fixos do HCTiming
ajuda a comparar o mesmo trecho. Mesmo sem desenho, o combate continua
acima do orçamento de 33,3 ms por passo.

#### Medições anteriores da árvore do Box2D

`collision.py` gera especializações das funções originais do Box2D no
diretório de build. A busca de pares de colisão e o traçado de raios
usam 64 índices locais na pilha. Se a altura da árvore chegar a 64,
o código aloca espaço para a altura mais um. A travessia em profundidade
mantém no máximo um irmão por nível e o próximo nó. As comparações
usam os limites das caixas diretamente, na mesma ordem. Um raio só
recalcula sua caixa se a fração de distância mudar. A ordenação de pares
usa o comparador original em uma função que o compilador pode incorporar.
Para gerar a referência, use `HYPER_NO_TREE=1` ao chamar o build.

No computador, a comparação das duas versões incluiu 132.934 estados
de três partidas de Desarme PC e 51.241 de seis partidas de Gun Game.
Os 4.980 bytes de cada estado coincidiram. Com ASan e UBSan, o teste
de 2.600 passos deu o mesmo resultado nas duas configurações de pilha
testadas. A primeira usou 64 índices. A segunda usou quatro para
exercitar a alocação adicional.

Os relatórios `.su` do compilador RV32 indicam que a pilha local de
`b2DynamicTree::RayCast` caiu de 1.232 para 448 bytes. A consulta de
pares usava 64 bytes em `UpdatePairs` mais 1.104 em `Query`. O compilador
incorporou a consulta a `UpdatePairs`, que passou a usar 304 bytes.
Esses valores dizem respeito a essas funções, sem incluir os callbacks.

Na S31, o mesmo HCTiming em Gun Game Solo, com dez participantes
em Cyberaqua e sem desenho, registrou os tempos abaixo. Uma execução
por firmware, com 2.700 passos e resumos idênticos nos 30 blocos.
O trecho final inclui as duas corridas com disparos.

| Firmware | Média por passo | Passos 1.981 a 2.700 | Passos acima de 33 ms | Pico |
|---|---:|---:|---:|---:|
| Referência | 30,13 ms | 37,84 ms | 745 | 332 ms |
| Consultas otimizadas | 29,68 ms | 37,09 ms | 691 | 331 ms |

A redução medida foi de 1,5% no conjunto e de 2,0% no trecho final.
O custo da simulação nesse trecho ainda excede o orçamento de 33,3 ms.
O tempo de espera voluntária do app fica fora do ensaio.

Com o app Touch 0.18.1, Gun Game Solo em Cyberaqua com Resistance,
dez participantes, sem som e sem tocar depois de iniciar, as primeiras
21 janelas de três segundos deram 24,71 FPS e 1.834 passos com a árvore
otimizada. A referência marcou 24,52 FPS e 1.831 passos. A mediana
continuou em 26 FPS e a pior janela em 13 FPS. Uma amostra por firmware
não permite concluir que a pequena diferença de FPS seja repetível.

O build acessa por referência o banco de animações em `melee_system.cpp`
para evitar copiá-lo a cada passo. A compilação usa `-O3` para o Box2D
e desativa a contração de operações de ponto flutuante nesse componente.
A otimização de visibilidade está no firmware 0.11. Em
`los_to_any_vertices_of`, o bot precisa saber se há algum bloqueio entre
a origem e cada vértice. O Box2D para assim que confirma um bloqueio.
Para o próximo vértice do mesmo alvo, `visibility_query.hpp` testa
primeiro a forma que acabou de bloquear a visão, com o novo segmento.
Se ela tiver vários filhos ou o segmento passar livre, o teste volta à
árvore dinâmica completa. A referência à forma só existe durante a
consulta ao alvo. Tiros e medições de distância continuam procurando
a interseção mais próxima.

Em seis partidas de Gun Game no computador, os 40.344 estados coletados
na interface `Frame` coincidiram byte a byte com os da 0.10.0. Em Cyberaqua
5 × 5, simular 1.080 passos sem desenho levou em média 156,3 ms contra
168,2 ms antes. Foram quatro lotes de 12 partidas por versão na mesma
CPU, alternando a ordem dos testes.

O perfil 0.8.0 altera as trajetórias e os resultados das partidas. Nos
testes das duas variantes de Gun Game, os dez participantes completaram
seis partidas com o abate final de adaga.

A partir da 0.13.0, o serviço usa a arquitetura RISC-V e o ajuste da CPU
do ESP-IDF para ESP32-S31. Nove arquivos da simulação usam `-O2`. O Box2D
continua com `-O3` e os demais módulos usam `-Os`. O módulo CLRN também
usa o perfil da S31. O firmware ficou 54.096 bytes menor.

Em um teste isolado de 1.080 passos no Cyberaqua 5 × 5, o mesmo módulo
de bancada foi executado com cada firmware. Sem desenho, a média caiu
de 22,72 para 19,68 ms por passo. Com o desenho anterior em paralelo,
caiu de 29,85 para 27,33 ms. O número de passos acima de 33 ms passou
de 187 para 124. As assinaturas dos 12 blocos coincidiram entre as
duas fases e os dois firmwares. O pico ainda chegou a 372 ms no início
da partida. O ensaio não inclui o tempo de espera voluntária do app.

No pacote Touch e firmware 0.14.0, o Gun Game Times 5 × 5 em Cyberaqua
sem som registrou média de 28,33 FPS e 1.062 passos nas primeiras doze
janelas de três segundos. As médias por janela variaram de 25 a 30 FPS.
O resultado ficou próximo ao da versão 0.13.2 nas mesmas condições.
Em Minilab, a KEK9 e a adaga trocaram de atalho pelo inventário. Em
outra partida, dois toques simultâneos equiparam KEK9 e AO44. A munição
da segunda mão caiu de sete para cinco e a principal ficou com vinte.
Duas Force Grenades compradas em sequência ocuparam o mesmo atalho.

No computador, a versão 0.14.0 passou na comparação de 2.160 quadros
com e sem reaproveitamento de blocos. A integração também testou a
ordem após compra, descarte e coleta, as duas equipes, os atalhos
simultâneos, a troca pelo solver e a contagem das granadas. O módulo
de vídeo anterior passou nos testes de integração da 0.13.2 com o
serviço novo. Com o serviço anterior, o módulo novo usou os índices
da mochila para alternar entre a KEK9 e a adaga.

No pacote Touch 0.13.2 com o firmware 0.13.0, o Gun Game Times 5 × 5
em Cyberaqua registrou 28,33 FPS sem som e 15,50 FPS com áudio Bluetooth.
As primeiras doze janelas de três segundos variaram de 25 a 30 FPS
sem som e de 11 a 24 FPS com som. A simulação chegou a 1.063 e 923
passos, respectivamente. Com Bluetooth, a versão 0.13.0 chegou a
893 passos e 14,50 FPS e a 0.13.1 a 926 passos e 15,17 FPS. Foi uma
partida com som por versão. Os registros confirmam envio de PCM por
A2DP, mas não medem a qualidade percebida nos fones.

Após reabrir a 0.13.2, uma seleção de Cyberaqua não foi registrada
e o teste começou em Minilab. Nesse mapa, o mesmo modo sem som registrou
22,25 FPS, de 11 a 29 FPS, com 1.010 passos. Antes de repetir a medição
em Cyberaqua, a seleção foi conferida no menu e no log da arena.

Com o pacote Touch e o serviço 0.13.0, duas partidas em Cyberaqua,
Gun Game Times 5 × 5 sem áudio, registraram médias de 28,42 e 28,25 FPS.
As primeiras 12 amostras de três segundos de cada partida variaram
de 25 a 30 FPS e somaram 1.063 e 1.062 passos, respectivamente. Essa
faixa descreve as médias por janela e pode ocultar quadros mais lentos.
Na pausa, só os dígitos do contador de FPS mudaram entre as capturas.
Em Minilab, o personagem se deslocou e a munição caiu de 38 para 27.
O app reabriu no mesmo boot e os oito arquivos relidos do SD coincidiram
byte a byte com o ZIP Touch. Uma versão preliminar do teste isolado
reiniciou a placa. Após incluir pausas para o CelerOS no script de teste,
o problema não se repetiu. A causa do reinício não foi confirmada.

O pacote Touch 0.12.0 com o serviço 0.11 registrou média de 24,8 FPS
em Cyberaqua, Gun Game Times 5 × 5 sem áudio. As primeiras 12 amostras
de três segundos variaram de 16 a 30 FPS e somaram 1.040 passos.
Na pior amostra, a espera pela simulação foi de 38 ms e o desenho
levou 21 ms. A diferença na média em relação à versão 0.10.0 é pequena.
O teste de reabertura partiu do mesmo boot em que as duas reservas maiores
falharam. O menu voltou após sair do 5 × 5 e após cada uma das três partidas
seguintes de desarme em Silo, Minilab e Cyberaqua. Os arquivos do SD
foram relidos e comparados com os oito arquivos do ZIP Touch.

Na S31 com o pacote Touch 0.11.0, duas partidas de Gun Game Times no
Cyberaqua (5 × 5, sem áudio) registraram médias de 25,0 e 25,2 FPS nas
primeiras 12 amostras de três segundos. Ambas chegaram a 1.040 passos
e 30 FPS no melhor trecho. Nas amostras mais lentas, a espera pela
simulação foi de 39 e 37 ms por quadro e o desenho levou 21 ms.
Os mínimos foram 16 e 17 FPS. O ganho observado é pequeno e essas duas
partidas não garantem o mesmo desempenho em outros cenários.

Na S31 com o pacote Touch 0.10.0, o ensaio de Gun Game Times no Cyberaqua
(5 × 5, sem áudio) registrou 15 a 30 FPS e média de 24,7 nas primeiras
12 amostras de três segundos. Foram 1.038 passos. Na amostra mais lenta,
a espera média pela simulação foi de 43 ms e o desenho levou 21 ms.
Em Minilab 1 × 1, a tela mostrou o passo silencioso ligado. Depois de
desligá-lo, o teste de dois toques para correr e dar impulso registrou
934 ms de recarga e 73% da reserva. A posição X mudou de 1.535 para
1.770 sem gastar munição. O teste dos periféricos usou entradas simuladas
no computador. Faltam ensaios com teclado, mouse e controle BLE físicos.

Na S31, em Gun Game Times no Cyberaqua (5 × 5, sem áudio), a versão 0.9.0
marcou de 15 a 30 FPS, média de 24,9 nas primeiras 12 amostras de três
segundos. O contador chegou a 1.038 passos, incluindo o aquecimento e o
início da partida. As maiores quedas coincidiram com espera pela simulação.
Em Minilab 1 × 1, com o personagem parado e sem áudio, o desenho caiu de
30–32 ms para 20–22 ms após a troca da consulta por pixel por uma seleção
direta de paleta. O jogo voltou a 30 FPS nessa situação. Para conferir
o ajuste da mira, a KEK9 permaneceu com 20 cartuchos ao virar e consumiu
munição ao segurar o botão de tiro.

Na S31, em Gun Game Times no Cyberaqua (5 × 5, sem áudio), a versão 0.8.0
marcou de 17 a 30 FPS, média de 25,4 nas primeiras 12 amostras de três
segundos. O contador registrou 1.044 passos. A placa informou 38 objetos
móveis em todas as amostras. O ensaio cobriu o aquecimento e o início da
partida. Em Silo, o toque na diagonal contra as cadeiras da Metropolis
deslocou uma delas em mais de 16 unidades do mapa. Também foi possível
trocar entre os três mapas e abrir novamente as partidas no mesmo boot.

Na S31, a versão 0.7.0 marcou de 20 a 30 FPS em Gun Game Times no Cyberaqua
(5 × 5, sem áudio). A média de 12 amostras de três segundos foi de 26,4 FPS
durante o aquecimento e o início da partida. Uma captura de tela via USB
ocorreu durante a medição. Em Minilab, o teste de bancada mostrou a KEK9
ao alcance no passo 314 e o tiro com 19 cartuchos restantes no passo 319.
Na segunda partida, a granada estava em voo no passo 326. O passo 349
mostrou a explosão, a eliminação e quatro itens soltos. O roteiro pausa
entre as etapas, portanto o FPS mostrado nessas capturas é fixo.

Na S31 a 320 MHz, sem áudio, a versão 0.6.1 iniciou Gun Game Times
em Cyberaqua (5 × 5) entre 21 e 30 FPS em sete amostras de três segundos.
Em Gun Game Solo em Minilab (dez participantes), o aquecimento variou
de 11 a 27 FPS em seis amostras. O contador atingiu 389 passos após
as primeiras cinco amostras, contra 366 no perfil anterior de dez jogadores.
São medições de partidas distintas. Tanto a simulação quanto a apresentação
podem ficar abaixo de 30 Hz, principalmente com vários bots em combate.

## Reproduzir a bancada

Use a raiz do CelerOS com o carregador CLRN v2/CelerIO, o construtor
`build_core.py` com `--io` e `--compact`, ESP-IDF 6.2-beta1 e o compilador
riscv32-esp-elf instalados. São usados Ninja, G++ com C++20, Python 3,
Node, rsync e Git. Os comandos abaixo produzem e testam o pacote local.

```bash
perfil=tools/native/hypersomnia/original
saida=build-hypersomnia/original
bash "$perfil/test.sh"
bash "$perfil/build_firmware.sh"
```

Para medir o jogo instalado, comece a coleta logo após tocar em **Jogar**.
O primeiro arquivo precisa conter o início da partida. Use uma pasta
nova por execução e mantenha a ordem das capturas. `frames.py` elimina
as amostras repetidas dos registros sobrepostos e recusa divergências.
A média usa os valores inteiros de FPS informados pelo app.

```bash
logs=$(mktemp -d)
for n in 01 02 03 04 05 06 07 08 09; do
    sleep 7
    python3 tools/celerctl.py -p /dev/ttyACM0 logcat --dump > "$logs/$n.log"
done
python3 "$perfil/frames.py" -n 21 "$logs"/*.log
```

Com o áudio Bluetooth ligado, o registro recebe também os eventos de
A2DP. Para comparar os primeiros 12 intervalos de duas partidas, colete
dez arquivos a cada quatro segundos por partida e passe `-n 12`. Se os
arquivos não tiverem amostras em comum, repita a coleta com um intervalo
menor. Não combine registros de partidas diferentes.

Para testar a câmera na S31, gere o pacote Touch com `test.sh` e mantenha
os mapas no SD. O app temporário HCWatch usa o mesmo `core.bin` do Touch,
sem pedir acesso aos periféricos. Ele pausa sete segundos na primeira
imagem de aliado e de rival para permitir capturas. Aguarde `HCWATCH OK`
e a saída automática antes de remover o teste.

```bash
porta=/dev/ttyACM0
bash "$perfil/build_spectator.sh"
python3 tools/celerctl.py -p "$porta" apps install --sd --run "$saida/HCWatch"
python3 tools/celerctl.py -p "$porta" logcat --dump | grep HCWATCH
# Apos o fim do ensaio
python3 tools/celerctl.py -p "$porta" apps rm --sd HCWatch
```

No ensaio de 3.700 passos em Minilab, Desarme PC, Metropolis 5 × 5,
a S31 acompanhou aliados em 106 passos e rivais em 144. Houve três
trocas para trás, cinco para a frente e três retornos ao jogador.
O roteiro pula desenhos durante a partida e não serve para medir FPS.

Para medir o firmware, rode `bash "$perfil/build_timing.sh"` após
`test.sh`. O app de teste `HCTiming` usa os mesmos mapas no SD e termina
sozinho. Não é incluído no ZIP. Use o mesmo binário de teste nos dois
firmwares para isolar o custo do motor. Capture o log ao longo do ensaio,
pois o buffer da placa não guarda a execução inteira. Um exemplo para
a placa já preparada segue abaixo.

```bash
porta=/dev/ttyACM0
python3 tools/celerctl.py -p "$porta" apps install --sd --run "$saida/HCTiming"
log="$saida/tempo.log"
: > "$log"
for i in $(seq 1 30); do
    sleep 4
    python3 tools/celerctl.py -p "$porta" logcat --dump | grep 'HCTIME ' >> "$log"
    if grep -qE 'HCTIME (OK|FALHA)' "$log"; then break; fi
done
python3 "$perfil/timing.py" "$log"
```

Para repetir o aquecimento de Minilab, use
`bash "$perfil/build_timing.sh" --minilab`. No exemplo acima, troque
`HCTIME` por `HCMINI` e passe `--minilab` a `timing.py`. O comando
`python3 "$perfil/timing.py" --minilab antes.log depois.log` compara os
dois firmwares e separa os tempos dos passos 361 a 450. No modo sem
desenho o passo é síncrono e a simulação entra no tempo de início.
No modo paralelo, a espera mede a parte que sobra após a chamada de tela.

Para visualizar os aquários, use `bash "$perfil/build_timing.sh" --water`
e filtre o log por `HCWATER`. O aplicativo de bancada aponta a câmera de
espectador para os tanques norte e sul de Minilab e depois para Cyberaqua.
Ele confere a população de cada mapa por 210 quadros em cada posição.
No quadro 120, registra separadamente as bolhas pequenas e as maiores.
A câmera de diagnóstico não altera a posição do jogador no Cosmos.

Para separar a abertura em etapas, use `bash "$perfil/build_timing.sh" --open`.
No exemplo, substitua `HCTIME` por `HCOPEN` e leia o log diretamente.
As linhas 0 e 1 são as aberturas consecutivas de Cyberaqua. As seguintes
correspondem às demais linhas da tabela de abertura, na ordem. Após o índice,
o roteiro registra, em ms, a preparação dos arquivos, a criação do mundo,
o primeiro passo e a preparação das poses dos atores. O último campo é
a quantidade de atores antes do ajuste da cota de bots.

Para repetir a corrida em Cyberaqua, use
`bash "$perfil/build_timing.sh" --run`, troque `HCTIME` por `HCRUN`
e compare com `python3 "$perfil/timing.py" --run antes.log depois.log`.
O teste usa Desarme PC 3 × 3 com Metropolis, sem som. Em cada fase,
o jogador muda de direção a cada 30 passos e atira em rajadas curtas.
Os 540 passos incluem o aquecimento e o início da rodada. O custo da
tela inclui a espera pelo segundo núcleo quando ele participa do desenho.

Para repetir a mesma corrida com recuperação de atraso, use
`bash "$perfil/build_timing.sh" --pace`, filtre por `HCPACE` e execute
`python3 "$perfil/timing.py" --pace antes.log depois.log`. Em cada grupo
de cinco passos o segundo e o terceiro compartilham a mesma entrada e o
mesmo quadro. O contador verifica os 540 passos em 432 quadros. Os resumos
incluem um estado por quadro, então compare apenas arquivos do mesmo roteiro.

Para medir Gun Game Solo, use `bash "$perfil/build_timing.sh" --solo`.
O app de bancada executa 2.700 passos sem desenho em Cyberaqua com
dez participantes. Corre e atira nos passos 2.012 a 2.042 e 2.147 a
2.177, em direções opostas. É uma sequência programada. No exemplo
acima troque `HCTIME` por `HCSOLO`, use 55 tentativas de leitura e
adicione `--solo` a `timing.py`. Use um log separado por execução.
O comparador informa também o tempo médio dos últimos 720 passos.

Passe dois arquivos a `timing.py` para comparar execuções. Cada linha
`HCTIME` indica fase (0 sem desenho e 1 com desenho), passo final do bloco,
milissegundos de início, desenho e espera, quantidade de passos acima de
33 ms, pico em ms e assinatura dos dados de `gait::Snapshot`. A partir
da 0.27.1, o último campo registra a CPU do app ao fim do bloco, fora
do intervalo medido. O leitor mostra `?` nos registros antigos. O teste
padrão não envia entradas. A assinatura é calculada após medir cada passo. O comparador
recusa blocos ausentes ou contraditórios. `pacing_test.js` verifica
a ordem da apresentação, da pausa e da espera pelo motor com e sem som,
inclusive após falha na saída de áudio. Em `probe.cpp`, a mistura de som
em paralelo produziu os mesmos 1.825.738 bytes de PCM da referência
sequencial em 540 quadros de Cyberaqua com 489 efeitos iniciados.
Os 540 estados também coincidiram. O caminho sequencial desativa as
cópias no piso e fez 61 leituras de poses e sons. O paralelo fez 37.
A referência percorre as seis vozes a cada amostra e não divide os
intervalos de 97 ms. A sequência inclui pausa, retomada e passos duplos.
O mesmo teste compara ainda 6.985.440 bytes de PCM por mapa, com e sem
a segunda camada do cache, ao longo de 2.400 passos de Gun Game Solo.
O teste de substituição força 65 voltas do buffer circular e confere as
amostras que continuam no cache e a integridade da área ocupada pelo piso.

Para comparar cada consulta otimizada com o resultado do motor original,
rode `HYPER_CHECK_RAYS=1 bash "$perfil/test.sh"`. Essa verificação extra só
roda no computador. O primeiro resultado diferente encerra o teste com as
coordenadas do segmento. Aguarde o empacotamento antes de executar outros
testes que abram os mapas, pois o script regrava esses arquivos.

Com `HYPER_CHECK_ROUTES=1 bash "$perfil/test.sh"`, o computador recalcula
as buscas na grade compacta e as rotas reutilizadas com o A* original.
Confere a existência da rota e cada célula em ordem. O teste de geometria
exercita os 41.472 pares ordenados nas 512 grades de 3 × 3, além das
grades de 256 e 257 células por eixo.
Use `HYPER_NO_ROUTES=1` para compilar sem a otimização de rotas.

`HYPER_CHECK_ROUTES=1` também compara cada vetor de distâncias da geração
de patrulhas com a busca original e cada candidato retirado da fila de
prioridade com a ordenação completa. `waypoint_grid_test.cpp` compara
193.536 vetores nas grades 3 × 3, 1 × 9 e 9 × 1, com origens repetidas,
inválidas e bloqueadas, sete limites e atualização incremental.
Use `HYPER_NO_WAYGRID=1` para desativar a máscara e a fila de prioridade.

`geometry_test.cpp` abre cada mapa no Cosmos e inspeciona os corpos e as
formas criadas pelo Box2D. Confere os materiais, os filtros de visão e
tiro e a presença de múltiplas formas nas oito peças compostas de
Cyberaqua. Nos 86 cantos recortados, testa um ponto dentro e outro fora
do polígono no Box2D, inclusive nas peças espelhadas.
Também compara uma parede e um vidro na mesma posição, verifica os limites
do setor e gira a mira para a esquerda e para cima. `probe.cpp` testa o
recorte parcial de um adversário e a visibilidade dos aliados.
`touch_test.js` executa o laço do aplicativo com duas ordens dos dedos
e confere as entradas enviadas ao módulo nativo. `hid_test.js` simula
os relatórios do barramento, inclusive clique sintético duplicado, zona
morta, atalhos, troca de aba, pausa e a ausência da permissão. Também
remapeia as 32 ações uma por vez para F12, reinicia o app e confere se
o motor recebe o comando esperado. Cobre conflitos entre teclas, valores
inválidos, restauração do padrão e falha ao gravar. Ambos os
testes rodam antes e depois da minificação. O teste nativo verifica o
deslocamento e a recarga do impulso, a caminhada silenciosa, a mira
analógica, o placar com a partida em andamento e a recuperação da arma.
`matrix.cpp` verifica o número de objetos em cada passo e
o deslocamento de pelo menos um deles por mapa. Em Silo o jogador corre
para a esquerda na base da Metropolis, na direção das cadeiras.

O teste percorre 87 combinações de mapa e equipamento e executa 6.000
passos por arena no teste integrado. Verifica a rejeição de uma cena alterada e
de uma extensão incompatível, o isolamento de sessões, os controles,
os projéteis, a recarga, o placar, a pausa e a reabertura. O teste da
loja cobre as duas equipes em cada arena, incluindo compras de arma e
munição, saldo insuficiente, troca de arma e recusa fora da zona. O perfil
`guition-s31` usa os mesmos arquivos de configuração de áudio e CLRN da
bancada. A imagem ocupa um slot OTA normal de 6.553.600 bytes.

`geometry_test.cpp` confere as posições dos dez jogadores no início das
nove combinações de arena e modo de PC. Valida o conjunto de marcadores,
as opções de patrulha e o descarte da tabela quando o mapa não corresponde.
`gungame_test.cpp` acompanha seis partidas de dez jogadores no computador até o abate final
com a adaga, nas duas variantes e nas três arenas. O teste de vídeo compara
6.975 quadros com o redesenho completo, pixel por pixel. São 3.180 nos
quatro modos, 900 na base de Metropolis em Cyberaqua 5 × 5, 1.800 em
Minilab 5 × 5, 96 com objetos nas bordas e sob os controles, 13 com
variações no histórico, 266 no teste de espectador e 720 em Gun Game Solo.
Estes últimos incluem 60 quadros com o jogador eliminado e o retorno à
arena. Antes de cada comparação, o teste preenche a área de expansão das
poses com padrões distintos para detectar leituras de pixels antigos.
No ensaio entre a 0.22.0 e a 0.22.1, os resumos SHA-256 dos 6.975 quadros
coincidiram. A comparação direta de 22.782.058 bytes de áudio PCM, somando
o teste paralelo e 2.400 passos por mapa, também passou.

O teste de loja
verifica as seis combinações de arena e equipe em Desarme PC. Confere
o equipamento, a compra recusada no aquecimento, a contagem regressiva,
a primeira compra e o começo do relógio de rodada.
`match_test.cpp` acompanha uma partida 5 × 5 por mapa até o resultado,
verifica a inversão do placar e a facção do jogador no primeiro passo
após o intervalo. A indicação vem de `arena_mode::is_halftime_summary`
e de `get_current_round().last_win`. Ocupa o byte de alinhamento antes
de `Frame::seconds`. O quadro base continua com 4.900 bytes. O teste de poses
compara os 672 quadros com os originais descompactados do banco. Verifica
também que dois personagens alternando entre duas armas por 100 passos
precisam de apenas duas leituras do banco. Verifica o raio de cada pose,
as passadas frontais e laterais, as inversões e o protocolo antigo.
O teste paralelo usa outra
thread para 360 quadros e verifica a imutabilidade do estado em exibição,
a recuperação de atraso, a pausa e o encerramento durante o passo.

O teste de feitiços compra os seis, confere a recarga e a recusa dos dois
restauradores com o personagem saudável. O teste de toque inclui a segunda
mão, a troca de mãos e a fila de cinco ondas de Fury of the Aeons.
Também verifica a coleta da KEK9 após descarte e arremesso, os rastros de
tiro e a compra, o lançamento e a detonação de uma Force Grenade.
`world_test.js` é um roteiro de bancada para uma cópia temporária do app.
Substitua apenas o `main.js` da cópia e toque para avançar cada etapa.
O roteiro usa o mesmo `core.bin` e registra os resultados como `HCWORLD`.
Reinstale o pacote normal para jogar.

`objective_test.cpp` executa duas partidas de Minilab com entradas programadas.
Na bancada 0.4.0 da S31, a Resistance plantou no passo 496 e a Metropolis desarmou na outra
partida no passo 765. O motor marcou 0–1 no passo seguinte. O teste de bancada
usa o serviço da imagem e comandos de jogo, sem simular o toque físico.
Para gerar o app separado `HCTest040` após o pacote principal, rode
`bash "$perfil/build_objective.sh"`. Os resultados saem no log como `HCBOARD`.
O teste não faz parte do ZIP jogável.

Para repetir a instalação apenas em uma Guition S31 já preparada com a mesma
tabela de partições, confira a identidade da placa e a porta. A OTA reinicia
a placa. O diretório `/sd/hypercore` é independente do HyperRV. Crie-o
no primeiro envio. O módulo e os arquivos de dados devem vir do mesmo build.

```bash
porta=/dev/ttyACM0
python3 tools/celerctl.py devices -l
python3 tools/celerctl.py -p "$porta" ota push "$saida/firmware/build62/CelerOS.bin"
python3 tools/celerctl.py -p "$porta" shell "mkdir /sd/hypercore"
for item in equipment v12_fy_minilab v12_de_silo v12_de_cyberaqua; do
    python3 tools/celerctl.py -p "$porta" push "$saida/$item.hc" "/sd/hypercore/$item.hc"
done
python3 tools/celerctl.py -p "$porta" apps install --sd --run "$saida/HyperCore"
python3 tools/celerctl.py -p "$porta" top
python3 tools/celerctl.py -p "$porta" logcat --dump
```

`HyperCore-S31.zip` contém a estrutura do SD com os mapas, o banco e o app. O pacote
`HyperCore-S31-Touch.zip` usa os mesmos dados e o mesmo módulo nativo.
O build remove a leitura de periféricos e deixa a lista de permissões vazia.
Instale apenas uma variante de cada vez. Para a variante
de toque use `"$saida/touch/HyperCore"` no último comando de instalação.
O firmware é separado. O arquivo `credits.json` registra a origem do código, as licenças
e os créditos. O trabalho foi mantido localmente para teste na bancada.
