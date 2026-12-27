# Croqui CAD para o Guition S31

O Croqui abre com uma planta de exemplo editável. Toque em **Novo** para começar uma folha vazia ou em **Abrir** para recuperar um projeto salvo. Os desenhos da versão 1.0 continuam funcionando. O asterisco indica alterações em aberto.

## Desenhar e editar com IA

Conecte o S31 ao Wi-Fi e cadastre o serviço `openrouter` em **Ajustes > Segurança > Chaveiro**. O CelerOS usa o token sem revelar a chave ao Croqui. O desenho manual funciona sem conexão.

1. Comece em **Novo** ou abra um projeto. Para modificar um objeto específico, selecione-o em **Editar**. Conclua ou cancele qualquer traço em andamento.
2. Toque uma vez em **Falar IA**, na barra superior. Diga “Faça um lote de 15 metros de frente e 30 metros de fundo” e faça uma pausa. A gravação termina após cerca de 0,9 segundo de silêncio depois da fala, com limite de 10 segundos.
3. Acompanhe **Ouvindo**, **Transcrevendo** e **Desenhando**. O STT do CelerOS transcreve em português e o Croqui pede o desenho automaticamente. Para escrever, toque em **Texto IA**. O teclado do sistema abre imediatamente. Confirme o texto, revise o pedido e toque em **Gerar**.
4. Confira o pedido transcrito, as medidas e a contagem de alterações na prévia. Use **Ver original** para comparar e **Ver prévia** para voltar. Se uma medida saiu errada, toque em **Revisar pedido**, corrija o texto e gere outra proposta.
5. Toque em **Aplicar** para alterar a planta ou **Descartar** para mantê-la como estava. **Desfazer** reverte a proposta inteira. Salve o projeto quando quiser manter o resultado.

Na voz, o OpenRouter recebe o áudio para a transcrição. Para gerar o desenho, o Croqui envia o pedido, a seleção e os objetos da planta, incluindo nomes e coordenadas em metros, ao modelo `~deepseek/deepseek-flash-latest` pelo OpenRouter. As duas chamadas podem consumir saldo. **Cancelar** durante a escuta descarta o áudio. Depois do envio, cancelar ignora o resultado. O app não salva o áudio nem os pedidos no projeto.

Texto requer a API 66. Voz requer microfone e STT a partir da API 67, na qual o Croqui estima a pausa pelo nível de áudio. A API 68 oferece parada automática no sistema. Se a transcrição funcionar e o desenho retornar HTTP 400, use um firmware com a correção do cabeçalho HTTP `Host` em conexões reutilizadas.

O Croqui só aceita operações de desenho válidas. Confira também se a distribuição atende ao que você pediu. Os testes de geometria não garantem que os ambientes caibam dentro do terreno ou que respeitem recuos e normas.

## Desenhar um lote de 12,50 × 20 m

1. Toque em **Novo** e mantenha **Terreno** selecionado.
2. Toque em **Retângulo** e digite `12,50`. Use **Próximo**, digite `20` e confirme. A prévia mostra 250 m² e perímetro de 65 m. Toque em **Aplicar**. O canto inferior esquerdo fica em (0, 0), a menos que você já tenha colocado um ponto.
3. Escolha **Cômodo** e arraste na diagonal entre dois cantos opostos. Para entrar com valores exatos, toque no primeiro canto e em **Medidas**.
4. Escolha **Editar**, toque dentro do cômodo e use **Nome** para identificá-lo. O desenho mostra o nome e a área onde houver espaço.
5. Para cotar um recuo, escolha **Cota**. Toque no canto do cômodo e depois no lado do terreno para medir a perpendicular. Toque onde a linha de cota deve ficar ou use **Afastamento** para digitar a distância em metros. **Inverter lado** troca o sinal e mantém as pontas fixas.
6. Toque em **Salvar** e dê um nome ao projeto. Salve antes de fechar pelo sistema. O app não salva automaticamente.

## Mais, Trim e Split

Abra **Mais** no canto direito da barra de desenho. Mantenha o dedo sobre o traço para ver a prévia, deslize para ajustar e solte para executar. Solte fora da folha para cancelar. Cada corte pode ser desfeito em uma etapa.

- **Trim** remove o trecho da linha aberta em que você tocou. Linhas, lados de terrenos e paredes de cômodos funcionam como limites. Com um cruzamento, toque na sobra. Com dois, toque entre eles para abrir um vão. Sem cruzamentos a linha permanece inteira.
- **Split** separa uma linha em duas no ponto escolhido. O encaixe prioriza os cruzamentos, depois o meio e a grade. No contorno de um terreno, insere um vértice que pode ser arrastado em **Editar**. Os cômodos permanecem retangulares.
- Toque em **Concluir** para voltar à edição. Os cortes usam a precisão de um centímetro do desenho.

## Cotas vinculadas

Escolha **Cota** na barra inferior ou no menu **Mais**.

- Para medir um lado inteiro, arraste a partir do meio da linha ou da parede até onde quer a cota. Também pode tocar no lado e depois em **Aceitar**, na folha para posicionar ou em **Afastamento** para digitar a distância.
- Para medir entre cantos, toque em cada um. Para um recuo, toque no canto e depois no interior da linha de referência. Se a perpendicular cair dentro do segmento, a cota acompanha essa projeção. Para medir metade de um lado, toque no canto e depois no ponto médio do mesmo lado.
- As pontas vinculadas acompanham os objetos ao mover ou redimensionar, inclusive ao reabrir o projeto. Ao apagar um objeto, a ponta correspondente permanece na última posição. Uma cota de comprimento total continua entre os extremos externos depois de um Split.
- Em **Editar**, arraste a linha laranja para afastá-la. Arrastar um canto vinculado edita a planta. Para tornar uma cota independente, selecione a linha laranja e toque em **Soltar**. Para começar sem criar vínculos, desative **Vincular cotas** antes do primeiro ponto. As cotas antigas permanecem livres.

## Redimensionar pela cota

1. Na planta de exemplo, toque em **8,00 m** abaixo da sala. Digite **9,50** no teclado do CelerOS e confirme para ver a **Prévia**.
2. A ponta azul fica fixa. Use **A** ou **B** para escolher qual lado deve permanecer no lugar. Com A fixa, a parede direita da sala avança 1,50 m. A cozinha e o quarto ficam mais estreitos.
3. **Manter uniões** acompanha cantos coincidentes e trechos de paredes horizontais ou verticais sobrepostos. Desative para mexer só no objeto da ponta móvel. Confira possíveis vãos e sobreposições na prévia.
4. Use **Ver original** e **Ver prévia** para comparar na mesma escala. Confira a diferença de comprimento e quantos objetos vão mudar. **Aplicar** recalcula a planta, as áreas e as cotas vinculadas. **Desfazer** restaura o conjunto em um toque.

Toque no número azul de um lado do terreno ou no valor laranja de uma cota vinculada. Se estiver criando uma cota, escolha as pontas e toque no comprimento no painel lateral para ajustar o desenho e criar a cota de uma vez. **Afastar** continua movendo apenas a anotação. Em uma cota livre, a mudança afeta só a própria cota.

Os cálculos usam centímetros inteiros, inclusive nas diagonais. Se a medida fizer o contorno se cruzar, zerar outra cota ou for incompatível com a ponta fixa, a prévia avisa e bloqueia **Aplicar**.

## Travar uma medida

Toque no valor de uma cota com as duas pontas vinculadas ou em um lado azul do terreno. Mantenha o comprimento ou digite outro. Escolha **Travar medida** e depois **Aplicar**. O cadeado roxo identifica a medida protegida. **Salvar** conserva as travas no projeto. O DXF inclui apenas a representação gráfica da cota.

- **Mais > Travas** lista as medidas protegidas. Toque em uma para ver as pontas. Para liberar o comprimento, desative **Travada** e toque em **Aplicar**. A cota continua vinculada.
- Toque no cadeado da planta para digitar um novo comprimento. A trava passa a proteger o novo valor. Para apenas mudar a posição da anotação, arraste a linha de cota.
- Ao redimensionar pela cota, o Croqui pode deslocar as duas pontas de outra medida travada entre vértices para preservar o comprimento. Se uma operação alterar uma distância protegida ou romper um vínculo, o Croqui mantém a planta anterior. Isso vale para arrasto, corte, exclusão e propostas de IA. Confira a prévia, especialmente em recuos e diagonais.

## Teclado e medidas

O Croqui usa o teclado do CelerOS. No S31 com teclado dividido, as duas metades numéricas funcionam ao mesmo tempo e o desenho no centro acompanha o campo ativo. A tecla de confirmação avança para o segundo campo e depois abre a prévia. Com um teclado físico, use Enter. Os botões **Próximo** e **Prévia** também funcionam.

- Toque em um campo e digite para substituir o valor. Use **Vírgula** para os decimais ou digite ponto ou vírgula no teclado físico. O Croqui aceita até duas casas decimais.
- **Igual à largura** cria um quadrado. Na prévia, **Trocar lados** inverte a largura e a profundidade. Toque em um valor para corrigi-lo.
- **Aplicar** confirma o desenho. **Cancelar** descarta a proposta e preserva os pontos que você já tinha marcado.

## Desenho e edição

- **Terreno** aceita o primeiro lado por arrasto e vértices por toque. Para fechar, toque no ponto verde ou em **Fechar**. Se dois lados se cruzarem, use **Desfazer** para voltar um ponto.
- Ao desenhar, aproxime o dedo de um vértice ou do ponto médio de um lado. O marcador verde identifica o encaixe mesmo fora da grade. Vértices têm prioridade.
- **Orto** alinha os lados do terreno e as linhas à horizontal ou à vertical. O encaixe de fechamento leva ao primeiro vértice. As medidas digitadas prevalecem sobre a grade e o modo ortogonal.
- Use **Lado e ângulo** em Terreno ou **Medidas** em Linha para informar comprimento e ângulo absoluto. Use 0° para a direita, 90° para cima, 180° para a esquerda e 270° para baixo. Use **+/-** para inverter o sinal. As coordenadas são arredondadas ao centímetro.
- **Editar** mantém o último objeto selecionado. Toque na borda ou no interior de outro objeto para selecioná-lo. Arraste um vértice para mudar o contorno ou arraste pelo centro para mover o objeto. **Duplicar** cria uma cópia deslocada. **Medidas** redimensiona cômodos, terrenos retangulares alinhados aos eixos e linhas.
- **Editar > Unir** começa ativo. Arraste o canto de um cômodo para ajustar também os vizinhos que compartilham um trecho de parede. Para mover um canto isoladamente, desative **Unir**. O arrasto pelo centro sempre move só o cômodo escolhido.
- Mover o terreno preserva a posição dos cômodos. **Cotas** mostra ou oculta as cotas azuis automáticas. Uma cota laranja vinculada ao lado inteiro substitui a automática desse lado na folha e no DXF.
- **Mover** desloca a folha sem perder o traço em andamento. Toque de novo para continuar desenhando. **+** e **-** mudam o zoom. **Ajustar** enquadra o desenho. **Grade** alterna o passo do encaixe. Em escalas menores, a tela omite algumas linhas da grade e cotas de lados curtos. Aproxime para vê-las.
- Cada arquivo admite até 80 objetos, 256 pontos armazenados e 64 vértices por terreno. O histórico mantém as últimas 24 operações concluídas na sessão. Desfazer e refazer também recuperam a seleção.

## Arquivos e instalação

Em **Abrir > Buscar**, digite parte do nome do projeto. A busca ignora diferenças entre maiúsculas e minúsculas. **Limpar busca** mostra a lista completa.

O app solicita acesso aos arquivos, à rede e ao microfone. O projeto editável fica em `/local/data/celeros.croqui/<nome>.json`. **DXF** cria uma cópia para CAD em formato ASCII R12, com uma unidade por metro. Os nomes saem sem acentos na camada NOMES. As cotas são linhas e textos, sem vínculos paramétricos. A visibilidade das cotas do lote também controla sua inclusão no DXF. Para copiar um arquivo chamado Lote para o computador, use `python3 tools/celerctl.py pull /local/data/celeros.croqui/Lote.dxf Lote.dxf`.

Instale pela loja do CelerOS ou a partir da raiz deste repositório com `python3 tools/celerctl.py apps install hub_apps/Croqui`. O app dispensa o carregador de código nativo. Para visualizar a tela inicial no emulador, execute `node tools/sdk/celer.js emu hub_apps/Croqui --out /tmp/croqui.png`.
