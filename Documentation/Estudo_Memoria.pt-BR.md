# Fragmentação de memória e encerramento de apps no CelerOS

**Fase 1 implementada na API 71.** O firmware para placas com PSRAM mede a memória disponível, recupera caches, separa alocações dos serviços e pode pausar um serviço ocioso. O painel fica em **Ajustes → Sistema → Memória e serviços**. A MMU do S31 fica para a segunda fase.

O estudo começou sobre `df37eca2`, incluindo as mudanças em andamento no kernel, no launcher e no carregador. Reproduzimos a fragmentação no host e em uma carga controlada no S31. A causa do incidente original com o HyperCore continua em aberto.

## O que permanece na memória

| Recurso | Comportamento observado no código | Consequência |
|---|---|---|
| App em primeiro plano | [AppRunner](../main/Kernel/AppRunner.cpp) aceita um por vez. [CelerKernel::runFile](../main/Kernel/Core/CelerKernel.cpp) fecha o heap Duktape. [appExitCleanup](../main/Runtime/JSBindings.cpp) libera sprites, física, módulos nativos e outros recursos. | Usar a saída cooperativa para que o dono devolva os recursos. Apagar a task por fora pode pular essa limpeza. |
| Recentes | [Home.cpp](../main/Launcher/Home.cpp) remove entradas do histórico ou chama `launchEntry`. | Limpar cartões não encerra serviços nem recupera heaps dos apps anteriores. |
| Serviços JS | [AppServices](../main/Kernel/AppServices.cpp) usa um heap Duktape compartilhado e uma thread Duktape por serviço. Em placas com PSRAM continua ativo durante o app. Sem PSRAM, destrói o heap antes de abrir o app e volta a carregá-lo depois. | A contagem de tasks FreeRTOS não identifica os serviços JS. O heap de fundo e o do app preferem a mesma PSRAM no S31. Atribuir todo o heap de fundo a um serviço superestima a economia de pará-lo. |
| Tela do S31 | [Painel](../main/Boards/guition-s31/Board.cpp) com dois buffers, [canvas Kui](../main/UI/Kui.cpp) em tela cheia quando disponível e [quadro JS](../main/Display/FrameSprite.h) reutilizado entre apps. | Cada superfície RGB565 de 1024 × 600 consome 1.228.800 B. As quatro juntas podem manter 4,69 MiB em pixels. Comparar depois de aquecer a UI e abrir o primeiro app. O primeiro degrau persistente não prova vazamento. |
| Módulos nativos | [JsNative.cpp](../main/Runtime/JsNative.cpp) pede imagem com BSS e área de trabalho em blocos alinhados a 64 B. Para APP1 compatível, [NativeAppArena](../main/Runtime/NativeAppArena.h) já separa arenas RAM1/RAM2 e começa pelo maior pedido. | Medir cada etapa. Um primeiro bloco bem-sucedido pode impedir o segundo. Manter as reservas anteriores enquanto se repete o pedido que falhou. Desfazer as reservas parciais se a carga falhar. |

Um detalhe para os testes de troca de apps merece atenção. [scanLocalApps](../main/Launcher/LauncherUI.cpp) marca `svcDirty`. No próximo giro, o host solta as threads e redescobre os serviços. Comparar trocas normais e trocas com rescan em séries distintas. Um rescan pode mudar a ordem das alocações e o estado dos serviços.

## Evidência de bancada e limites

- Nesta sessão, `celerctl devices -l` encontrou SmartDisplay e CYD, ambas com API 70. Em repouso, as duas tinham três serviços ativos e nenhum app JS em primeiro plano. A SmartDisplay reportou 4.148.772 B livres na PSRAM e maior bloco de 3.997.696 B. Na CYD, o heap de 8 bits tinha 10.352 B livres e maior bloco de 5.120 B. São fotografias de placas diferentes. A CYD não tem PSRAM.
- No registro histórico local do S31, `build-hypersomnia/original/v223/ram.log`, o HyperCore informou 4.908.715 B livres após a compilação. Depois houve carga de serviços e falha no scratch de 894 KiB. Uma sonda menor, HCRam, conseguiu carregar imagem de 308.152 B, BSS de 638.604 B e scratch de 915.456 B. As cargas são diferentes. O primeiro valor agrega regiões e antecede o erro. Faltam o total e o maior bloco da PSRAM no exato pedido.
- [MemWatch](../main/Kernel/MemWatch.cpp) vigia apenas memória interna a 1 Hz. [DeviceStats](../main/Kernel/DeviceStats.cpp) já fornece `psram_free`, `psram_largest`, `int_free` e `int_largest`. `heap.low=0` não garante que caiba um sprite. `js.allocs` conta blocos vivos, inclusive do host de serviços, e não mede bytes por app.

## Experimento reproduzível

[fragmentation.c](../test/duk/fragmentation.c) usa o Duktape com o patch do CelerOS e o TLSF em C do ESP-IDF v6.2-beta1. Compilado para 32 bits em Linux. É uma carga sintética de dois heaps lógicos sobre um pool de 5 MiB. Não executa o firmware, a implementação da ROM, os drivers nem o fallback para SRAM.

O app A aloca sete blocos temporários de tamanho igual, entre 256 e 640 KiB. O serviço retém sete buffers de 8 KiB. A sai e libera tudo que possui. B inicia e pede 947.200 B para uma imagem de teste e depois 894 KiB para scratch. Cada combinação começa com um pool novo. O teste verifica a integridade do TLSF e a recuperação do pool ao destruir todos os donos.

### Resultado com temporários de 512 KiB

As medidas abaixo são do pool principal depois da reserva da imagem, imediatamente antes do scratch. O maior bloco usa `tlsf_fit_size`, como no IDF. Alinhamento e metadados ainda podem afetar o pedido real.

| Cenário | Livre em bytes | Maior bloco em KiB | Scratch de 894 KiB | Serviço |
|---|---:|---:|---|---|
| Serviço aloca antes de A | 4.225.464 | 4.096 | Cabe | Ativo |
| Alocações intercaladas | 4.225.436 | 528 | Falha | Ativo |
| Intercaladas com GC | 4.225.436 | 528 | Falha | Ativo |
| Serviço solta os buffers e roda GC | 4.284.628 | 4.096 | Cabe | Ativo |
| Serviço em arena separada de 256 KiB | 4.026.756 | 3.904 | Cabe | Ativo |
| Arenas dinâmicas da fase 1 | 4.190.580 | 2.048 | Cabe | Ativo |
| Destruição de todo o heap de serviços | 4.288.904 | 4.096 | Cabe | Encerrado |

**A ordem das alocações mudou o resultado com apenas 28 B de diferença no total livre.** O GC preservou os buffers ainda referenciados. Ao soltar essas referências, o TLSF voltou a unir espaços vizinhos. Destruir o heap de serviços inteiro recuperou mais 4.276 B que o descarte seletivo, sem melhorar o maior bloco neste caso. Essa última variante representa o limite de recuperação do host inteiro, não o efeito de `svc stop` em um único pacote.

Nos sete tamanhos, a carga intercalada passou em quatro. Com 512 e 576 KiB falhou o scratch. Com 640 KiB falhou a própria imagem. Pré-carga, descarte e isolamento passaram nos sete. Um pedido independente de 4.800 KiB passou com pré-carga e falhou com a reserva fixa de 256 KiB. Portanto, dimensionar qualquer reserva com picos medidos e prever devolução de blocos ociosos. Os 256 KiB são um parâmetro experimental.

**Com as arenas dinâmicas, a imagem e o scratch couberam nos sete tamanhos.** O [adaptador](../test/duk/fragmentation_arena.cpp) executa a classe de produção e os callbacks do host com o TLSF do IDF. A primeira versão aceitava até 4 KiB por alocação e repetiu as três falhas porque os buffers de 8 KiB iam para o heap geral. O limite de 12 KiB cobre esses buffers com seus cabeçalhos. O pedido independente de 4.800 KiB ainda falha com as arenas dinâmicas. O agrupamento reduz a intercalação, mas não garante um bloco contíguo arbitrário.

### Como repetir

Na raiz do repositório, usar GCC com suporte a 32 bits e bibliotecas de desenvolvimento multilib. O teste é separado do CI. O TLSF desta versão falhou na checagem de integridade no ensaio de 64 bits, por isso o programa exige ponteiros de 32 bits.

```bash
(
  set -eu
  idf="${IDF_PATH:-$HOME/esp/v6.2-beta1/esp-idf}"
  tlsf="$idf/components/heap/tlsf"
  duk=components/duktape
  t=$(mktemp -d)
  trap 'rm -rf "$t"' EXIT
  python3 test/duk/run.py  # prepara o trecho real de AppServices e os headers de teste
  b=test/duk/.build
  opts=(-m32 -O1 -I"$b/inc" -I"$duk" -I"$tlsf/include")
  python3 "$duk/celeros_patch.py" "$duk/duktape.c" "$t/duk.c"
  g++ "${opts[@]}" -std=c++17 -fno-exceptions -I"$b" -I"$b/memory_inc" -Imain/Kernel \
    -c test/duk/fragmentation_arena.cpp -o "$t/arena.o"
  gcc "${opts[@]}" -std=c11 test/duk/fragmentation.c "$t/duk.c" \
    "$tlsf/tlsf.c" "$t/arena.o" -lm -o "$t/bench"
  "$t/bench"
)
```

A primeira coluna é o tamanho por temporário em KiB. `livre`, `maior` e `blocos` descrevem o pool antes da imagem. `+I` indica a medição depois da tentativa de reservar a imagem. `pag` conta as páginas reservadas com a imagem viva, ou −1 se a imagem falhou. `4800K` é o pedido independente depois de devolver imagem e scratch.

## Política implementada

1. **Diagnóstico.** [MemoryManager](../main/Kernel/MemoryManager.cpp) mede separadamente RAM interna e PSRAM de 8 bits. A fragmentação exibida por Ajustes e `celerctl stats` é a porcentagem da PSRAM livre que fica fora do maior bloco. O indicador vale zero quando não há memória livre. Várias regiões podem elevar esse valor. Conferir o pedido no log `[mem]` com dono, etapa, bytes, alinhamento e medidas antes e depois. Se o total bastava e o maior bloco era menor que o pedido, faltou continuidade. Para criação do heap JS o tamanho é uma estimativa de 8 KiB, pois há várias alocações.
2. **Recuperação.** A carga do fonte enxuto, a criação do heap do app, o quadro, o sprite de 16 bits e as reservas em PSRAM do carregador nativo têm uma segunda tentativa. A limpeza dos ícones acontece fora do alocador. Se ainda faltar um bloco contíguo, o host tenta coletar lixo. O carregador nativo mantém as reservas já feitas e limita a recuperação a uma por carga. O painel ativo, o quadro em uso e os recursos do app continuam sob controle dos seus donos.
3. **Separação por tempo de vida.** [ServiceArena](../main/Kernel/ServiceArena.h) usa até quatro blocos de 32 KiB, adquiridos sob demanda. O último objeto devolve o bloco inteiro. Pedidos acima de 12 KiB, transbordo ou falha na arena seguem o alocador existente. O painel informa a reserva conjunta das arenas. O heap de serviços é compartilhado e não há medição exata de bytes por serviço.
4. **Controle de serviços.** [AppServices](../main/Kernel/AppServices.cpp) pausa no máximo um serviço por recuperação, entre callbacks, se ainda faltar espaço contíguo. Escolhe o elegível há mais tempo sem callback, com mínimo de 10 s desde a carga ou o último callback. Exclui instalação, OTA, recarga e espera por falha. A Loja participa. Outros serviços precisam declarar `"serviceRestartable": true` na raiz do manifesto e tolerar reinício a frio. Os demais serviços de sistema, a Sentinela e os que declaram entrada, USB, GPIO, câmera ou microfone ficam protegidos. Um timer muito frequente pode impedir a pausa.

A pausa automática solta timers e dependências da thread e destrói o heap se ela era a última. O cache de [require()](../main/Runtime/JsModules.cpp) pertence ao ambiente global de cada serviço. Assim a coleta de lixo pode liberar os módulos do serviço parado mesmo com o restante do host ativo. A retomada aguarda a saída do app, pelo menos 15 s desde a pausa e folga de 128 KiB livres com bloco de 32 KiB. Sem folga o host aguarda outros 15 s. Uma parada manual em Ajustes vale até iniciar o serviço ou reiniciar o aparelho, inclusive após nova varredura de apps. Placas sem PSRAM mantêm a suspensão do host durante o app. Os métodos opcionais estão no [guia da API](JS_API_Guide.pt-BR.md).

O teste [memory.cpp](../test/duk/memory.cpp) executa 30 ciclos com Duktape real e interfaces simuladas do dispositivo. Verifica falhas de realocação sem perda do bloco antigo, transbordo, devolução integral, seleção por ociosidade, exclusão de callbacks concorrentes e retomada com volta do contador de milissegundos. O teste de módulos em [run.py](../test/duk/run.py) recria dez vezes o ambiente de um serviço e verifica se o vizinho conserva seu estado. O teste falhou com o cache no heap compartilhado e passou com o cache por ambiente.

## Onde a MMU do S31 pode ajudar

A [Guition usada no projeto](../boards/guition-s31/README.md) tem 16 MiB físicos de PSRAM. O S31 oferece [até 64 MiB de espaço virtual para PSRAM](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-guides/external-ram.html). A configuração local usa páginas de 64 KiB e XIP da PSRAM. O [driver de mapeamento](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/system/mm.html) permite solicitar endereço virtual alinhado com `esp_mmu_map_virt`. Cada chamada recebe um trecho físico contíguo. O heap padrão não se reorganiza automaticamente com essa API.

Com a imagem viva nos dois casos de falha de scratch, o teste reservou **14 blocos alinhados de 64 KiB** em cada caso, totalizando 896 KiB para 894 KiB úteis. O teste não mapeou os blocos. A solução só é interessante se o consumidor exigir um ponteiro linear. Para leitura por partes, uma tabela de blocos já evita a dependência da MMU.

**Limites conferidos no IDF v6.2-beta1.** O [boot da PSRAM](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_psram/system_layer/esp_psram.c) reserva a faixa virtual do heap. O [driver](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_mm/esp_mmu_map.c) rejeita endereços na faixa reservada e usa SRAM interna para os registros de mapeamento. Um trecho contido em mapeamento já registrado pode devolver o endereço existente com `ESP_ERR_INVALID_STATE`, inclusive com a flag de compartilhamento. A reserva de boot e a lista dinâmica são mecanismos distintos. O [PMP do S31](https://github.com/espressif/esp-idf/blob/v6.2-beta1/components/esp_hw_support/port/esp32s31/cpu_region_protect.c) delimita a faixa de leitura e escrita do heap no perfil protegido. Uma janela virtual livre no driver não garante acesso pela CPU. Manter as proteções do perfil padrão.

**Experimento de viabilidade.** Em firmware de bancada separado, verificar a faixa permitida pelo PMP e o espaço virtual disponível. Só prosseguir se houver uma janela válida. Começar com duas páginas de dados exclusivas e não adjacentes, com dono único, sem código executável, DMA ou uso simultâneo pelo endereço original. Confirmar os endereços físicos e virtuais, testar padrões cruzando a fronteira, sincronização de cache nos dois núcleos e falha parcial. Desmapear somente as entradas criadas pelo experimento antes de devolver a memória. Medir custo interno, latência e recuperação após cada ciclo. Se a janela exigir enfraquecer o PMP, manter a solução por blocos.

## Bancada no Guition S31 com API 71

CelerOS 1.22.0, perfil CLRN com apps nativos, jobs e NimBLE. O firmware foi instalado por OTA e confirmado na partição app0. O painel foi validado com Ajustes 2.10.0.

**Troca de apps.** Na mesma inicialização, 15 pares de Atol 0.1.0 no armazenamento interno e NArchipel 0.1.0 no SD. O comando `run` solicita uma nova varredura do launcher. Para cada abertura, a coleta esperou pela tarefa de vídeo nativo, registrou três amostras em intervalos de 650 ms com avanço no contador de apresentações, pediu `exit` e mediu 1,2 s após o fim da atividade JS e do vídeo. A execução de um app nativo pode manter o indicador JS em zero. A série tem 302 amostras e 30 saídas completas, sem reinício nem pausa automática registrada.

| App | Menor PSRAM livre por execução, mediana | Livre após sair, mediana | Recuperação por saída, mediana |
|---|---:|---:|---:|
| Atol | 4.355.236 B | 7.745.072 B | 3.389.860 B |
| NArchipel | 2.599.336 B | 7.746.412 B | 5.147.072 B |

A recuperação é a diferença entre a leitura após a saída e o mínimo das três amostras ativas da mesma execução. A primeira abertura cria o quadro persistente. Depois da primeira saída havia 7.751.804 B livres e o maior bloco era de 7,25 MiB. Após a 30ª saída e mais 4 s de repouso havia 7.747.964 B livres e o maior bloco era de 4 MiB, com 45,87% fora dele. O menor bloco máximo após sair foi de 3,1875 MiB nas saídas 22 e 26. A partir da 21ª saída o maior bloco permaneceu em até 4 MiB. O total disponível quase voltou ao valor aquecido, mas a perda de continuidade ainda merece investigação. A série mede aberturas curtas e não estima o pico durante partidas completas.

**Teste do encerramento automático.** Um serviço temporário sem permissões, declarado reiniciável, reteve uma string de 1.572.864 bytes. Após 34 s o app reservou sprites RGB565 de 1024 pixels de largura, três de altura 640 e um de altura 448. Pediu então um bloco 64 KiB maior que o maior disponível, limitado a 1.408 KiB. O pedido de 720 KiB falhou com 1.272.820 B livres e maior bloco de 656 KiB. O gerenciador pausou o serviço temporário, a PSRAM livre chegou a 2.946.044 B e o maior bloco a 1.856 KiB. A segunda tentativa funcionou. A Loja, o Controle BT e o Núcleo permaneceram ativos. O serviço temporário voltou após a saída do app e o prazo de retomada. O acionamento manual por Ajustes também foi medido, em outro boot, com ganho de 1.618.268 B na parada e retomada confirmada pelo host.

Na repetição após um novo boot, o pedido de 816 KiB encontrou 1.245.532 B livres, com maior bloco de 752 KiB. Após a pausa, havia 2.886.308 B livres e o maior bloco era de 1.856 KiB. A repetição teve sucesso e o serviço voltou. Os contadores de Ajustes registraram uma pausa e uma recuperação em uma tentativa nesse boot. A tela foi corrigida para repintar o formulário inteiro ao entrar em Memória. O app temporário foi removido e o inventário conferido. A medição final nesse segundo boot, com os três serviços originais ativos e sem app em primeiro plano, registrou 7.694.660 B de PSRAM livre e 7.471.104 B no maior bloco. Essa leitura não faz parte da série de 30 aberturas.

## Próximas medições

1. Identificar placa, build e perfil. Aquecer o launcher e o quadro JS. Registrar `python3 tools/celerctl.py -p PORTA stats --json` e `python3 tools/celerctl.py -p PORTA svc list`.
2. Na mesma inicialização, alternar o par de apps que apresenta o sintoma por 30 ciclos. Medir antes do lançamento, no pico, na falha, logo após a saída e após 5 s de repouso. Repetir com rescan em série separada. Comparar a mesma carga, versões, serviços e estado de rede.
3. Se o total cair continuamente após o repouso, rastrear retenção por dono. Se o total se recuperar e o maior bloco encolher, investigar o que ficou entre os blocos. Se a queda estabilizar após a primeira abertura, contabilizar os buffers persistentes.
4. Comparar a referência, o descarte seletivo e a separação de serviços. Exigir que o par complete os ciclos sem falha de alocação, reinício ou perda de serviço essencial. Relatar o menor bloco máximo observado, falhas por etapa, tempo de abertura e retomada. Conferir separadamente SmartDisplay e CYD, preservando a política sem PSRAM.

Referência para interpretar as métricas de heap e as capacidades de alocação no [ESP-IDF para o S31](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/system/mem_alloc.html).
