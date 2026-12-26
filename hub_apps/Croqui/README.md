# Croqui CAD para o Guition S31

O app abre com um exemplo editável na tela de 1024 × 600. Toque em **Novo** para começar uma folha vazia ou em **Abrir** para recuperar um projeto salvo. O asterisco indica alterações em aberto.

## Desenhar um lote de 12,50 × 20 m

1. Toque em **Novo** e mantenha **Terreno** selecionado.
2. Toque em **Retângulo**. Digite `12,50` para a largura e `20` para a profundidade. Sem ponto inicial, o canto inferior esquerdo fica em (0, 0). A área será de 250 m² e o perímetro de 65 m.
3. Para marcar um cômodo, escolha **Ambiente** e toque em dois cantos opostos. Também é possível tocar no primeiro canto e escolher **Medidas** para digitar largura e profundidade.
4. Para cotar um recuo, escolha **Cota**. Toque nos dois extremos da distância e, em seguida, onde a linha de cota deve ficar.
5. Toque em **Salvar** e dê um nome ao projeto. Salve antes de fechar pelo sistema. O app não salva automaticamente.

## Terrenos irregulares e edição

- Em **Terreno**, toque em cada vértice na ordem do contorno. Toque de novo no primeiro ou escolha **Fechar**. Se dois lados se cruzarem, use **Desfazer** para voltar um ponto.
- **Medidas** desenha cada lado ou **Linha** por comprimento e ângulo absoluto. Use 0° para a direita, 90° para cima, 180° para a esquerda e 270° para baixo. Aceita ponto ou vírgula decimal. As coordenadas são arredondadas ao centímetro.
- **Editar** seleciona um objeto pelo lado e permite arrastar um vértice ou excluir o objeto. Cada objeto é independente. As cotas azuis acompanham o terreno. As cotas manuais em laranja mantêm os próprios extremos, que também podem ser arrastados.
- Arraste o fundo para navegar. **+** e **-** mudam o zoom. **Ajustar** enquadra o desenho. **Grade** alterna o passo do encaixe. Quando a grade fica densa, o app desenha só parte das linhas e mantém o passo escolhido. Aproxime para ver as cotas de lados curtos.
- Cada arquivo admite até 80 objetos, 256 pontos armazenados e 64 vértices por terreno. O histórico mantém as últimas 24 operações concluídas na sessão.

## Arquivos e instalação

O app usa apenas a permissão de arquivos. O projeto editável fica em `/local/data/celeros.croqui/<nome>.json`. **DXF** cria uma cópia para CAD em formato ASCII R12, com uma unidade por metro. As cotas são linhas e textos, sem vínculos paramétricos. O botão de visibilidade das cotas do lote também controla sua inclusão no DXF. Para copiar um arquivo chamado Lote para o computador, use `python3 tools/celerctl.py pull /local/data/celeros.croqui/Lote.dxf Lote.dxf`.

Instale pela loja do CelerOS ou a partir da raiz deste repositório com `python3 tools/celerctl.py apps install hub_apps/Croqui`. O app dispensa o carregador de código nativo. Para visualizar a tela inicial no emulador, execute `node tools/sdk/celer.js emu hub_apps/Croqui --out /tmp/croqui.png`.
