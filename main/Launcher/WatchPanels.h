#ifndef CELEROS_WATCH_PANELS_H
#define CELEROS_WATCH_PANELS_H

// Paineis de sistema (API 15), ativos com BoardProfile::watchGestures
// (watch + placas com touch: smartdisplay, cyd). Uma regra por borda, como
// num tablet Android:
//   - borda de cima, largura inteira, arrastar para baixo -> bandeja. No
//     perfil com Inicio (LAUNCHER_HOME) ela ja traz os atalhos (Wi-Fi, Nao
//     perturbe, Lanterna, Ajustes) e a lista de notificacoes; arrastar para
//     baixo de novo expande os Ajustes rapidos (brilho, volume, AOD*,
//     lanterna). Fora desse perfil a bandeja e a Central de notificacoes e o
//     segundo arrasto sobe os Ajustes rapidos. Arrastar para cima recolhe
//     e fecha. [* so no watch, com a maquina de estados de tela];
//   - app em tela cheia com a topbar retratil OCULTA: o primeiro arrasto so
//     revela a faixa (barra transitória, como no modo imersivo do Android);
//     o seguinte abre a bandeja. Tela nativa nao abre painel por tap;
//   - borda de baixo, largura inteira -> navegacao, nunca painel. Em app JS
//     com a barra de botoes oculta, arrastar para cima a revela (AppNavigation);
//     no Inicio, arrastar para cima abre a gaveta de apps e SEGURAR depois de
//     subir abre Recentes;
//   - borda esquerda, arrastar p/ direita -> sai do app JS (telas nativas ja
//     tinham o voltar).
//
// Telas nativas recebem os gestos pelo hook do Navigator (edgeGesture). Com
// app JS aberto (sincrono, dono do loop) o runtime detecta a borda no
// pollAppChrome, pede o painel (request) e encerra o app pelo caminho limpo
// do X; service() no loop da UI empilha o painel. Fechar um painel aberto a
// partir do app casa (watchface) volta direto para ele.

#include "../UI/Kui.h"
#include <stdint.h>
#if CONFIG_CELEROS_LAUNCHER_HOME
#include "Navigation.h"
#endif

namespace WatchPanels {

enum class Panel : uint8_t { None, Quick, Notifications };

void init();  // registra o hook de gestos (no-op sem watchGestures)
bool enabled();

// Qualquer task. returnHome = ao fechar, relanca o app casa.
void request(Panel p, bool returnHome);
void service();  // loop da UI

// Borda tocada (coordenadas fisicas): 1 cima, 2 baixo, 3 esquerda, 0 nada.
int edgeAt(int x, int y);

// Espessura das bordas de cima e de baixo (px fisicos). E tambem a zona que,
// com a barra de navegacao oculta, revela os botoes (AppNavigation).
int edgeZone();

}  // namespace WatchPanels

#endif  // CELEROS_WATCH_PANELS_H
