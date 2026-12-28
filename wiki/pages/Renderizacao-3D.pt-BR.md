# Renderização 3D na Guition S31

[English](/Celer-Brasil/CelerOS/wiki/3D-Rendering) | **Português (BR)**

O que cabe em um quadro de **21,55 ms** no ESP32-S31? No Venturi, dá tempo de projetar o vale, desenhar a nave e os arcos e entregar a imagem para a próxima atualização do painel. Salmoura e Visor 3D usam o mesmo espaço de tela de outras formas. As quatro capturas abaixo preservam os **1024 × 600 pixels** da tela da Guition JC1060F570C.

Código e instruções de compilação para [Venturi](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Venturi), [Salmoura](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Salmoura) e [Visor 3D](https://github.com/Celer-Brasil/CelerOS-OpenApps/tree/main/projects/Visor3D).

> **Protótipos de bancada.** Os testes usam o [perfil nativo experimental CLRN](../../boards/guition-s31/README.md#experimental-clrn-loader-from-microsd-or-littlefs) com troca sincronizada de quadros (SWP1). O firmware padrão mantém o carregador desativado. O perfil experimental permite executar código privilegiado. Use apenas apps e cartões microSD confiáveis.

## Venturi · voo a 46,4 FPS

![Venturi em pausa com a nave inclinada no arco e o contador marcando 46,4 FPS](../../Documentation/assets/imgs/s31-venturi.png)

A câmera segue a nave. A cada curva, os dois núcleos projetam partes diferentes do vale. O motor pinta primeiro o que está perto e marca os pixels já cobertos. Quando chega às montanhas distantes, pode pular os trechos escondidos. Na área maior, o motor atualizou cerca de **65.800 dos 475.136 pixels** por quadro ao comparar a imagem com a última gravada no mesmo buffer.

### Medições na placa

CelerOS 1.22.0, CPU a 320 MHz, PSRAM a 200 MHz e painel configurado com `rgb_hz=46`. As medições do Venturi 0.5.0 usam o perfil SIMD em janelas de cerca de dois segundos após a mudança de resolução. A captura mostra um voo pausado. A tabela reúne medições em movimento.

| Área de voo | Tempo médio de desenho | Pico de desenho | Quadros por segundo |
| --- | ---: | ---: | ---: |
| 512 × 288 | 7,3 a 7,7 ms | 9,1 ms | 46,4 |
| 704 × 396 | 10,0 a 11,3 ms | 12,5 ms | 46,4 |
| 1024 × 464 | 14,5 a 15,7 ms | 17,2 ms | 46,4 |

O tempo de desenho exclui a espera pela troca de buffer. Por isso, reduzir a área liberou tempo de CPU e a taxa continuou no limite do painel. Em 1024 × 464, duas sequências de 1.000 atualizações do painel registraram 997 e 1.000 trocas. A mudança de resolução chegou a levar 43 ms.

## Experimente a C3D

Os três projetos agora usam a [C3D](https://github.com/Celer-Brasil/C3D/blob/main/README.pt-BR.md). O Venturi usa [renderização ordenada](https://github.com/Celer-Brasil/C3D/blob/main/ordered.h) porque a rota de voo determina a ordem de desenho. Salmoura combina personagens animados com cenários pré-renderizados. O Visor 3D usa um buffer de profundidade para permitir a rotação livre dos modelos. Os números acima são da medição anterior com o Venturi 0.5.0. Para experimentar a engine no Linux, siga o guia do repositório da C3D. A cena Orbit gera os modelos no computador e compara 400 quadros.

Se você já clonou o CelerOS, obtenha a versão da engine usada por esta revisão com o comando abaixo.

```sh
git submodule update --init tools/native/c3d
```

## Salmoura · profundidade na sala de máquinas

![Dalva entre a escada em caracol e o gerador, com o mapa e os controles nas laterais](../../Documentation/assets/imgs/s31-salmoura.png)

Repare nas pernas de Dalva atrás do gerador. Para cada câmera fixa, o Blender prepara uma imagem e um mapa de profundidade. O Celer 3D anima e desenha a personagem na placa e compara a profundidade de cada pixel com a do cenário. Assim, o gerador encobre parte de Dalva quando ela passa atrás dele.

O jogo usa 27 câmeras em 12 ambientes. A cena ocupa **704 × 528** pixels no centro. Os controles ficam nas laterais e o mapa gira com a câmera. O motor redesenha apenas os blocos de 16 × 8 pixels afetados pelo movimento.

## Visor 3D · do microSD à tela cheia

![Águia do cume com 7.660 triângulos e painel do Visor 3D marcando 15,0 FPS](../../Documentation/assets/imgs/s31-aguia.png)

O Visor 3D lê modelos GLB de `/sd/modelos`. Arraste para girar ou use dois dedos para ampliar. A **Águia do cume** tem 7.660 triângulos. Neste ângulo, o painel registra 3.404 faces e 15,0 FPS na área de 736 × 600. É uma leitura pontual deste modelo. A geometria, a resolução e o método de desenho mudam entre os três exemplos.

![Caravela do poente com velas vermelhas e brancas em tela cheia](../../Documentation/assets/imgs/s31-caravela.png)

Em tela cheia, o painel lateral desaparece e a **Caravela do poente** ocupa uma área de desenho de 1024 × 600 pixels.

Para registrar uma cena na sua placa, consulte o [guia do celerctl](/Celer-Brasil/CelerOS/wiki/celerctl-USB-(Português)) e procure por `screencap`.
