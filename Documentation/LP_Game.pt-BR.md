# Simulação de enxames no LP do S31

O perfil experimental `boards/guition-s31/sdkconfig.lp-game` acrescenta a
extensão SWM1 ao final do quadro APP1. O jogo pede simulação explicitamente.
O LP liga no primeiro lote, sem abrir o áudio, e desliga ao encerrar a sessão
ou chamar `stop`. Apps antigos continuam usando o prefixo da mesma estrutura.
O teste de referência está em `examples/enxame` no repositório C3D.
O [ensaio VenturiLP](../open_apps/projects/Venturi/bench/README.md) usa o
mesmo perfil para comparar um voo de 20 mil faces com e sem o LP.

## Bancada

Use ESP-IDF 6.2-beta1. O perfil [nativo da Guition](../boards/guition-s31/README.md)
permite escrita e execução na PSRAM. Use o ensaio apenas em bancada com
armazenamento e aplicativos confiáveis. Os perfis de fábrica não mudam.

```bash
idf.py -B build-s31-swarm -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;boards/guition-s31/sdkconfig.lp-game;boards/guition-s31/sdkconfig.clrn" build
grep -x CONFIG_CELEROS_LP_GAME=y build-s31-swarm/sdkconfig
g++ -std=c++17 -O2 -Wall -Wextra -o /tmp/lp_game test/cpp/lp_game_test.cpp
/tmp/lp_game
```

O perfil reserva 16 KiB de RTC para o programa, a grade, a cópia dos agentes
e a pilha. A sessão pede 12 KiB de SRAM interna na primeira submissão e os
devolve ao parar. A proteção de memória do LP precisa permitir esse acesso.
Para incluir também a [síntese LP](LP_Mix.pt-BR.md), insira
`sdkconfig.lp-mix;` imediatamente antes de `boards/guition-s31/sdkconfig.lp-game`
em um novo diretório de build. Os programas compartilham o coprocessador por
exclusão mútua. Se o áudio já está no LP, o jogo calcula localmente e pode
tentar de novo no quadro seguinte. Se o jogo chegou primeiro, uma nova
trilha usa o sintetizador dos núcleos principais até o fim da trilha.

## Contrato do jogo

Consulte [celer_app.h](../tools/native/common/celer_app.h),
[celer_io.h](../tools/native/common/celer_io.h) e
[celer_swarm.h](../tools/native/common/celer_swarm.h). Em APP1, teste `base.bytes`,
`swarmAbi` e os callbacks antes do uso. Em módulos CLRN v2 com `CIO1`, teste
`io->magic == CELER_IO_V1`, `io->size >= CELER_IO_SWARM_SIZE` e os ponteiros
`swarmSubmit`, `swarmTake` e `swarmStop`. Somente o dono do quadro chama o
serviço. Use um passo de 20 ms e dois vetores de até 512 agentes, com
posições em milímetros na arena de 16 × 8,6 m. Os índices pares perseguem
o adversário mais próximo e os ímpares fogem. A busca por anéis na grade
também reúne os contatos no plano horizontal. A altura segue um salto
balístico. Fase e inclinação variam com a velocidade.

1. Envie o estado atual e quantos agentes iniciais delegar, até 256.
   `submit` copia a entrada, devolve um identificador ou zero se indisponível.
2. Os dois HP podem dividir o restante com `celerSwarmIndex` e
   `celerSwarmRange`. Renderize o estado atual enquanto o LP calcula o novo.
3. No próximo quadro, chame `take` com o identificador e o tamanho originais.
   Se não estiver pronto, recalcule a faixa inicial no HP. Troque os vetores
   somente depois dessa decisão. A resposta vencida não substitui dados novos.

O LP nunca recebe ponteiros da PSRAM do aplicativo. O protocolo admite um
lote em voo e usa publicação e leitura atômicas. Em pausas longas, chame
`stop` para liberar o LP, que consulta a fila continuamente enquanto ativo.
