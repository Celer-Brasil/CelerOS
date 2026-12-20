# Faróis 1.2.1 · Guition S31

Estratégia isométrica para um jogador. Proteja a vila azul e destrua o farol vermelho, escolte três comboios ou conquiste o mar em **Baía do Sol**, **Dois Estreitos** ou **Costa Rubra**. O relógio começa com a primeira ordem de trabalho, movimento, combate, navegação ou recrutamento. A primeira invasão vem depois de 90 segundos de simulação. As patrulhas da ponte reagem assim que você ocupar a rota.

## Instalação

Use uma **Guition S31** com tela 1024 × 600, cartão SD e CelerOS com CLRN nativo habilitado para ESP32-S31. Perfil de bancada testado no CelerOS 1.19.0. Use apenas módulos nativos de confiança nesse perfil.

Extraia o ZIP. Copie a pasta `sd/apps/Farois` para `/apps/Farois` na raiz do cartão e abra **Faróis** pelo launcher. O arquivo ZIP também inclui os fontes em `source`. O jogo funciona offline e contém todos os dados de que precisa.

Para instalar a partir da árvore do CelerOS, ajuste a porta ao dispositivo.

```sh
bash tools/native/farois/build.sh
python3 tools/celerctl.py -p /dev/ttyACM0 apps install build-aoe/Farois --sd
python3 tools/celerctl.py -p /dev/ttyACM0 apps run Farois
```

## Primeira expedição

Em **Baía do Sol**, toque em **Conselho**, escolha **Moinho**, toque em **Sugerir** e confirme. Quando terminar a obra, o moinho produz 6 alimentos a cada 3 segundos. Toque no farol azul da direita para recrutar guardas e arqueiros. Toque em **Ponte** para levar as tropas até o primeiro comboio.

Cada travessia exige 40 segundos de controle. Uma tropa aliada precisa ficar a até duas casas do centro da ponte. O tempo para quando a escolta sai e regride com inimigos na zona. A cada travessia chegam 30 de madeira, 30 de alimento, 20 de ouro e 15 de pedra. Três travessias garantem a vitória. Se preferir atacar, use **Tropas** e **Atacar**. O bastião chama reforços quando perde metade da vida.

## Vitória naval

Abra a **Carta** à esquerda, escolha uma ilha e toque em **Zarpar**. A carta pausa a simulação. A caravela viaja sozinha e você pode voltar à vila tocando no farol azul à direita. Para reencontrar o navio, escolha **Carta** e **Seguir navio**. Cada viagem acontece uma única vez por partida. A caravela parte da última escala.

| Destino | Requisito | Custo | Tempo | Recompensa |
| --- | --- | --- | --- | --- |
| Baía do Tesouro | Vila | 30 alimentos | 14 s | 80 de madeira e 50 de ouro |
| Recife Ametista | Porto | 35 de madeira e 45 alimentos | 21 s | 3 de ouro a cada 5 s |
| Forte do Sul | Porto | 55 de madeira e 50 alimentos | 26 s | Canhão costeiro |

Fundar um porto em **Conselho > Avanços** abre os dois últimos destinos. Para terminar pela rota naval, explore as três ilhas e reserve 80 de madeira e 45 de ouro. Em **Carta**, toque em **Armar frota**. Proteja o farol por 75 segundos de simulação enquanto três grupos de invasores desembarcam ao sul. As invasões normais continuam.

**Vila em risco** centraliza a câmera na ameaça mais próxima da base. Depois de recuperar o Forte do Sul, **Canhão** pausa o jogo e sugere um alvo perto da vila ou da ponte. Arraste a mira e toque separadamente em **Disparar**. A salva atinge apenas saqueadores a até duas casas do alvo, com 90 de dano e recarga de 30 segundos. Cancelar ou confirmar sem alvos preserva a carga.

## Conselho

O tempo para enquanto o Conselho está aberto. O valor embaixo de cada opção é o custo. Toque numa opção disponível para executar a ação. Obras têm uma etapa extra de confirmação do local.

- **Obras** oferece casas, torres, moinhos e enfermarias. A enfermaria restaura 6 de vida por segundo para cada aliado a até cinco casas.
- **Avanços** permite fundar um porto e depois erguer uma capital. Ferramentas elevam a coleta de 5 para 8 por vez. A forja acrescenta 5 de dano às tropas e torres. Chegar a capital repara o farol e libera o treinamento de balistas no mesmo botão. Use o alcance delas contra construções.
- **Comércio** abre no porto. Venda excedentes de madeira ou comida por ouro e compre pedra ou madeira.

## Como jogar

| Gesto | Resultado |
| --- | --- |
| Toque em madeira, alimento, ouro ou pedra na barra superior | Envia um colono para a coleta. Dá preferência a colonos livres. |
| Toque no botão 1x | Alterna entre 2x, pausa tática e velocidade normal. Durante a pausa tática, dê as ordens e toque em Voltar para executá-las. |
| Toque em Ponte | Convoca todas as tropas para a escolta. Depois de lutar, elas voltam à formação. |
| Toque em uma unidade e depois no chão | Move para o destino. Toque em um inimigo para atacar. |
| Toque duas vezes na mesma unidade | Seleciona todas as unidades do mesmo tipo. |
| Segure por 0,4 s e arraste | Seleciona os aliados dentro do retângulo. |
| Arraste de imediato | Desloca a câmera. O minimapa aceita toque e arraste. |
| Faça pinça com dois dedos ou toque em + e − | Alterna entre três escalas. A pinça mantém o mapa sob os dedos. |
| Toque numa árvore, fruta ou jazida | Envia os colonos selecionados. Sem colono selecionado, o jogo procura um livre por perto. |
| Toque no farol azul | Abre o recrutamento. Toque em até cinco unidades para formar uma fila. O X na fila remove a última ordem e devolve o custo. As construções azuis e vermelhas à direita centralizam a câmera nas bases. |
| Toque em Colonos, Casa ou Torre, depois no terreno | Mostra uma prévia. Confirme em solo livre perto da vila. Uma casa amplia em quatro o limite de população. |
| Toque em Tropas e depois em Atacar | Envia guardas, arqueiros e balistas ao farol inimigo. Recuar chama o grupo de volta. |
| Toque na pausa no alto à direita | Abre o guia, o som, o seletor de mapa e o salvamento. Use as setas e Nova partida para trocar de ilha. |

**Salvar e sair** grava uma partida em `/sd/farois.sav`. Ao reabrir, toque em **Continuar**. A versão 1.2 importa partidas da 1.0 e da 1.1 e grava no formato novo ao salvar. Guarde uma cópia se quiser voltar à versão anterior. Viagens, recarga do canhão e tempo de defesa são preservados. Há uma única vaga e o salvamento é manual. Sair pelo menu de fim de jogo encerra a partida gravada. O jogo abre uma partida nova se o arquivo for inválido.

## Compilação e testes

Na raiz do CelerOS ou em `source/` do ZIP, execute `bash tools/native/farois/build.sh`. Requer Bash, Python 3 com Pillow, Lato Heavy em `/usr/share/fonts/truetype/lato/Lato-Heavy.ttf`, g++ com C++17 e a ferramenta riscv32-esp-elf do ESP-IDF com suporte ao S31. O construtor procura o compilador no PATH e em `~/.espressif/tools`. No repositório completo, o build também usa o Node.js para validar o app.

O script gera o atlas e o ícone, executa os testes de host de `check.cpp`, monta o módulo CLRN e cria `build-aoe/Farois-S31.zip`. Os testes exercitam os gestos, as ordens, a economia, as construções, o carregamento e a rejeição de saves inválidos, a equivalência entre quadros parciais e completos e os quatro resultados nos três mapas (derrota e vitórias militar, comercial e naval).

O JS lê os contatos físicos e encaminha os dois primeiros ao código nativo. A simulação avança em passos de 100 ms. O renderizador monta o quadro em uma área privada da PSRAM e só então envia as linhas prontas ao painel. Usa a função `put` do sistema quando disponível e copia as linhas diretamente nos demais casos. Menus parados mantêm o último quadro. Se o sistema usar a tela, o jogo pode reapresentar esse quadro sem reconstruir a cena.

O terreno usa índices de 8 bits para as cores RGB565 originais. O jogo mantém o fundo visível em cache, restaura os blocos de 32 × 16 pixels alterados e refaz o fundo quando a câmera ou a escala muda. O módulo usa cerca de 3,18 MiB de PSRAM para imagem, dados e área de trabalho, além do runtime do sistema. Os testes também verificam que a composição preserva o conteúdo do painel, que os menus em repouso dispensam redesenho e que o quadro pode ser restaurado após uma intervenção do sistema.

## Origem

Os arquivos em `tools/native/farois/aoe/` adaptam [folkertvanverseveld/aoe](https://github.com/folkertvanverseveld/aoe/tree/8894335d54371648b46d3c18bb2c6283fd2a604d), sob Apache-2.0, com a licença em `aoe/LICENSE`. A adaptação usa uma grade de tamanho fixo, terrenos com subimagens e vizinhança para desenhar a costa. A economia usa Resources com inicialização constante e correção dos limites de clamp.

As regras de combate, mapas, arte, sons, interface e controles são próprios do Faróis. Não há campanhas comerciais, arquivos de Age of Empires nem multijogador. Glifos de Lato de Łukasz Dziedzic, SIL OFL 1.1, conforme `LATO.txt`. A licença do CelerOS acompanha o código em `source/LICENSE` no ZIP.
