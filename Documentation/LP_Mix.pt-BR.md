# Síntese antecipada no coprocessador RISC-V

O perfil experimental `sdkconfig.lp-mix` antecipa um bloco de 256 amostras de
`System.playMusic` enquanto a tarefa `celermusic` entrega o bloco anterior ao
I2S ou Bluetooth. O app e o restante do sistema continuam nos núcleos
principais (HP). Não há mudança na API JS.

Na SmartDisplay a 44,1 kHz, um bloco dura 5,8 ms. O ULP perdeu todos os
prazos do primeiro teste com apenas um bloco de antecedência. Agora o HP
prepara até dois blocos intermediários em PSRAM, usando uma cópia do estado,
e pede o terceiro ao ULP. O prazo chega a 17,4 ms. A fila ocupa cerca de
5,4 KiB. Volume e efeitos continuam aplicados na entrega de cada bloco.

O [ULP RISC-V do S3](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/ulp-risc-v.html)
acessa a memória RTC. O [LP Core do S31](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/system/ulp-lp-core.html)
também pode acessar SRAM HP com o sistema ativo. Os dois usam o mesmo
programa C e uma reserva de 6 KiB em RTC, incluindo código, pilha e 2.672 bytes
compartilhados. Na S31, quando o perfil do IDF já permite acessar a SRAM
principal, o LP grava as amostras em um buffer estático de 512 bytes nessa
SRAM. Com a proteção de memória LP ativa, o resultado permanece na RTC,
como no S3. O perfil preserva as proteções existentes. Não há ponteiros
para a PSRAM nem acesso do LP aos drivers.
O relógio e o Spotpear Dog mantêm seus programas de sono e não aceitam este
perfil. A opção vem desligada por padrão.

## Compilação e teste

Com ESP-IDF 6.2-beta1 e diretórios de build novos, use o comando da placa.

```bash
idf.py -B build-mix-s3 -DIDF_TARGET=esp32s3 -DCELEROS_BOARD=smartdisplay \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/smartdisplay/sdkconfig.defaults;sdkconfig.lp-mix" build
idf.py -B build-mix-s31 -DIDF_TARGET=esp32s31 -DCELEROS_BOARD=guition-s31 \
  -DSDKCONFIG_DEFAULTS="sdkconfig.defaults;boards/guition-s31/sdkconfig.defaults;sdkconfig.lp-mix" build
```

Com a imagem instalada, identifique a porta com `python3 tools/celerctl.py devices -l`.
Execute `python3 tools/celerctl.py -p PORTA shell 'lpmix 16000'` e repita
com `44100`. O comando requer a saída de áudio livre e não envia som.
Cada execução compara 96 blocos de quatro vozes na cadência nominal,
incluindo percussão e mudanças de nota. As somas de tempo em microssegundos
excluem a espera de reprodução e a conferência dos resultados.

- `lp` conta os blocos efetivamente usados. Ataques, finais de notas, viradas
  de loop e vozes simultâneas que compartilham o gerador de ruído podem
  permanecer no HP. Uma resposta atrasada é descartada sem bloquear o HP.
- `erros` conta blocos com diferença no PCM, na fase ou no estado do ruído.
  O comando devolve erro se houver diferença ou nenhum bloco entregue pelo LP.
- `hp_us` mede o renderizador original. `paralelo_us` mede o trabalho no HP
  com a antecipação, incluindo cópia, volume, envio e blocos locais.
  `local_us` mede o mesmo algoritmo inteiro do LP executado no HP.
  Para isolar o benefício da execução paralela, compare
  `1 - paralelo_us / local_us`.
  `inicio_us` mede à parte a carga do binário e a preparação das tabelas.
  Para incluir a partida, calcule `1 - (paralelo_us + inicio_us) / hp_us`.

O LP permanece ativo durante a trilha. Se o trabalho continuar atrasado por
12 verificações sem acerto, o sistema encerra o LP até a próxima trilha.
O teste de host em `test/cpp/lp_mix_test.cpp` cobre respostas tardias,
variações de volume, retomadas, pausas e loops.

## Bancada

Médias por bloco, seis execuções de 96 blocos por frequência em cada placa.
Os três caminhos são cronometrados em sequência a cada bloco, com o LP
ativo durante todo o ensaio. Os tempos incluem eventuais interrupções no HP
e excluem a partida. A coluna de ganho do LP
compara a execução paralela com a mesma matemática inteira executada no HP.
Essa comparação separa o benefício do coprocessador da economia obtida
ao simplificar o cálculo de cada voz.

| Placa | Frequência | Blocos LP | HP original | HP otimizado | HP com LP | Ganho do LP | Divergências |
|---|---:|---:|---:|---:|---:|---:|---:|
| Guition S31 | 16 kHz | 528/576 | 595,76 µs | 118,55 µs | 86,69 µs | 26,87% | 0 |
| Guition S31 | 44,1 kHz | 538/576 | 696,57 µs | 103,01 µs | 79,96 µs | 22,38% | 0 |
| SmartDisplay S3 | 16 kHz | 521/576 | 1.131,51 µs | 188,09 µs | 201,02 µs | −6,87% | 0 |
| SmartDisplay S3 | 44,1 kHz | 174/576 | 1.237,72 µs | 162,71 µs | 160,36 µs | 1,44% | 0 |

Na S31, o retorno pela memória RTC custava 150,23 µs por bloco a 16 kHz
e 140,57 µs a 44,1 kHz, já contando a preparação e o consumo de cada bloco.
A gravação direta na SRAM principal eliminou esse gargalo. A partida
custou cerca de 2,05 ms por execução. A 16 kHz, mesmo cobrando toda a partida
do LP e isentando o controle local, a economia foi de 8,88% nos 96 blocos.

Na SmartDisplay a 44,1 kHz, a economia média de 2,35 µs por bloco é pequena.
Com a partida de 1,76 ms, o ensaio de 96 blocos leva 9,83% mais tempo no HP
que a versão local já inicializada. A 16 kHz, uma rodada com 81 acertos
e 29,72 ms de trabalho no HP inverteu o resultado agregado. Mantivemos essa
rodada na média. A maior economia no S3 veio do cálculo por voz.

O firmware cresceu 13.808 bytes na
Guition e 6.080 bytes na SmartDisplay em relação ao mesmo código com a opção
desligada, incluindo o diagnóstico. O ensaio não mede consumo elétrico,
qualidade na saída física, FPS do app ou o custo total do sistema.
