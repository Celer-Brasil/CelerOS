#pragma once
namespace rv_display {
static int pointer;
static bool guide, touchGuide;
static void drawPointer() {
    if (!pointer)
        return;
    int x = pointer & 511, y = (pointer >> 9) & 511;
    ring(x, y, 6, Black);
    ring(x, y, 5, Gold);
    disk(x, y, 1, White);
}
static void help() {
    label(22, 32, "CONTROLES", White, 3);
    label(428, 39, "VOLTAR", Ice);
    if (touchGuide) {
        if (hasBelt)
            label(22, 59, "PILHA   SEGURE O ATALHO E TOQUE NO SINAL DE MAIS PARA USAR AS DUAS MAOS", Gold);
        const char *tips[][2] = {{"MOVIMENTO", "ARRASTE O DIRECIONAL ESQUERDO PARA ANDAR OU CORRER"},
                                 {"SILENCIO", "TOQUE PARA ANDAR DEVAGAR E DE NOVO PARA CORRER"},
                                 {"IMPULSO", "USE OUTRO DEDO ENQUANTO SE MOVE"},
                                 {"MIRA E TIRO", "TOQUE NO CENARIO PARA MIRAR E DISPARAR"},
                                 {"SO MIRA", "ALTERNE O MODO ACIMA E USE TIRO PARA DISPARAR"},
                                 {"SECUNDARIO", "DISPARE A ARMA DA OUTRA MAO"},
                                 {"INVENTARIO", "ESCOLHA UMA ARMA OU PREPARE A SEGUNDA MAO"},
                                 {"USAR", "PEGUE ITENS OU SEGURE PARA DESARMAR A BOMBA"},
                                 {"BOMBA", "PARE NO ALVO E SEGURE PLANTAR"},
                                 {"GUN GAME", "ALTERNE ENTRE ARMA E LAMINA NA BARRA INFERIOR"},
                                 {"PAUSA", "CONSULTE O PLACAR DA PARTIDA"},
                                 {"ANTERIOR", "RECUPERE A SELECAO DAS DUAS MAOS"}};
        const int spacing = hasRecall ? 17 : 18;
        for (int i = 0; i < (hasRecall ? 12 : 11); ++i) {
            int y = 73 + i * spacing;
            if (!(i & 1))
                rect(20, y - 5, 471, spacing, Steel);
            label(26, y, tips[i][0], Ice);
            label(150, y, tips[i][1], White);
        }
        label(23, 277, "LANCAR   SEGURE A GRANADA E SOLTE PARA LANCAR. X2 LANCA DUAS LAMINAS", Gold);
        return;
    }
    const char *rows[][3] = {{"ACAO", "TECLADO E MOUSE", "CONTROLE BT"},
                             {"MOVER / MIRAR", "WASD / MOUSE", "ANALOGICOS ESQ E DIR"},
                             {"TIRO / SECUNDARIO", "BOTOES ESQ E DIR", "R2 / L2"},
                             {"CORRER / SILENCIO", "SHIFT / CTRL + DIRECAO", "INCLINAR ATE O FIM / LS"},
                             {"IMPULSO / USAR", "ESPACO / E", "B / A"},
                             {"RECARREGAR / BOMBA", "R / C", "X / CIMA"},
                             {"LOJA / INVENTARIO", "B / I", "SELECT / L1"},
                             {"EQUIPAR / ANTERIOR", "1 A 0 / Q", "ESQ OU DIR / Y"},
                             {"SOLTAR / GUARDAR", "G / H", "BAIXO / RS"},
                             {"PLACAR / PAUSA", "TAB / ESC", "R1 / START"},
                             {"NAVEGAR / CONFIRMAR", "SETAS / ENTER", "DIRECIONAL / A"}};
    for (int i = 0; i < 11; i++) {
        int y = 73 + 18 * i;
        if (!(i & 1))
            rect(20, y - 5, 471, 18, Steel);
        for (int j = 0; j < 3; j++)
            label(26 + 152 * j, y, rows[i][j], !i ? Gold : j ? White : Ice);
    }
    label(23, 277, "INVENTARIO   ARRASTE OU USE Q OU Y PARA ORDENAR OS ATALHOS", Fog);
}
static void menu() {
    layer = {};
    for (auto &m : layer.tiles)
        m = ~0u;
    rect(0, 0, W, H, Black);
    if (settingsView & 1) {
        settingsPanel();
        return;
    }
    if (guide) {
        help();
        return;
    }
    rect(339, 30, 96, 25, Steel);
    label(360, 39, "CONTROLES", White);
    label(22, 32, "HYPERSOMNIA", White, 3);
    rect(230, 30, 96, 25, Steel);
    label(257, 39, "AJUSTES", Ice);
    label(462, 39, "SAIR", Red);
    static constexpr const char *titles[] = {"FY MINILAB", "DE SILO", "DE CYBERAQUA"};
    for (int i = 0; i < 3; i++) {
        bool chosen = (options & 3) == i;
        int x = 24 + 160 * i;
        rect(x - 2, 76, 148, 105, chosen ? Gold : Steel);
        for (int y = 0; y < 80; y++)
            std::copy_n(previews[i][y], 144, &frame[78 + y][x]);
        label(x + 6, 165, titles[i], chosen ? Black : White);
        if (chosen)
            label(x + 116, 165, "OK", Black);
    }
    auto team = options & 4;
    int gun = (options >> 3) & 31;
    auto mode = options >> 12;
    label(22, 198, mode == GunFree ? "FACCAO" : "EQUIPE", Fog);
    rect(22, 212, 142, 29, team ? Ice : Gold);
    label(32, 220, team ? "METROPOLIS" : "RESISTANCE", Black, 2);
    if (mode == PcDefusal) {
        label(178, 198, "AQUECIMENTO 15 S    TROCA NO RAPIDO", Fog);
        rect(178, 212, 212, 29, 0x1084);
        label(192, 222, team ? "BAKA47" : "SZTURM", Ice);
        line(236, 225, 252, 225, White);
        line(248, 221, 252, 225, White);
        line(248, 229, 252, 225, White);
        label(262, 222, team ? "SN69" : "KEK9", White);
        label(336, 222, "ALTERAR", Gold);
    } else if (mode == GunFree || mode == GunTeams) {
        label(178, 198, "PROGRESSAO", Fog);
        rect(178, 212, 212, 29, 0x1084);
        label(192, 222, "25 ARMAS E YELLOW DAGGER", White);
    } else {
        label(178, 198, mode == QuickTest ? "TESTE SOLO   ARMA INICIAL" : "ARMAMENTO INICIAL", Fog);
        rect(178, 212, 212, 29, Steel);
        rect(212, 212, 144, 29, 0x1084);
        label(189, 222, "ANT", White);
        const char *initial = "PADRAO DA EQUIPE";
        if (mode == QuickTest)
            initial = team ? ((options & 3) == 0 ? "MAPA  BAKA47" : "MAPA  SZTURM")
                           : ((options & 3) == 2 ? "MAPA  MAOS LIVRES" : "MAPA  BAKA47");
        label(223, 222, gun ? guns[gun - 1] : initial, White);
        label(363, 222, "PROX", White);
    }
    label(405, 198, "AUDIO", Fog);
    rect(405, 212, 85, 29, Steel);
    label(415, 222, options & 256 ? "SOM LIGADO" : "SEM SOM", options & 256 ? Ice : White);
    static constexpr const char *modes[] = {"DESARME RAPIDO", "GUN GAME SOLO", "GUN GAME TIMES", "DESARME PC",
                                            "TESTE DO EDITOR"};
    static constexpr const char *teams[] = {"AUTO", "1 X 1", "2 X 2", "3 X 3", "4 X 4", "5 X 5"};
    static constexpr const char *players[] = {"AUTO", "2", "4", "6", "8", "10"};
    rect(22, 253, 188, 34, Steel);
    label(31, 259, "MODO", Fog);
    label(31, 273, modes[mode], White);
    if (mode == PcDefusal) {
        number(145, 273, maps[options & 3].pcSeconds, Ice);
        label(169, 273, "S", Ice);
    } else
        label(145, 273,
              mode == QuickTest    ? "120 S"
              : mode               ? "30 MIN"
              : (options & 3) == 2 ? "100 S"
                                   : "120 S",
              Ice);
    line(198, 265, 202, 269, Gold);
    line(202, 269, 198, 273, Gold);
    rect(218, 253, 109, 34, Steel);
    label(227, 259, mode == QuickTest ? "MUNICAO" : mode == GunFree ? "JOGADORES" : "TIMES", Fog);
    int size = (options >> 9) & 7;
    label(227, 273,
          mode == QuickTest ? (size ? "REPOR" : "NORMAL")
          : mode == GunFree ? players[size]
                            : teams[size],
          White);
    line(313, 265, 317, 269, Gold);
    line(317, 269, 313, 273, Gold);
    rect(336, 253, 154, 34, Gold);
    label(385, 263, "JOGAR", Black, 2);
}
static void scoreboard() {
    if (state.mode == QuickTest) {
        rect(112, 99, 288, 96, Black);
        label(136, 115, state.summary ? "FIM DO TESTE" : "TESTE DO EDITOR", Ice, 2);
        label(136, 143, state.actor[0].team ? "METROPOLIS" : "RESISTANCE", White);
        label(234, 143, options & 512 ? "REPOR MUNICAO" : "MUNICAO NORMAL", Gold);
        label(136, 166, state.summary ? "USE MENU PARA ESCOLHER NOVO TESTE" : "SEM BOTS   RETORNO EM 1 S",
              Fog);
        return;
    }
    rect(125, 60, 262, 202, Black);
    if (state.result == Result::Halftime) {
        label(143, 70, "INTERVALO", White, 2);
        label(264, 74, "TROCA DE LADO EM", Ice);
        number(365, 74, state.seconds, White);
    } else {
        label(143, 70, state.summary ? "RESULTADO" : "PLACAR", White, 2);
        if (state.result == Result::Final) {
            const auto r = state.score[0], m = state.score[1];
            label(268, 74,
                  r == m  ? "EMPATE"
                  : r > m ? "RESISTANCE VENCEU"
                          : "METROPOLIS VENCEU",
                  r == m  ? White
                  : r > m ? Gold
                          : Ice);
        }
    }
    label(143, 94, "JOGADOR", Fog);
    label(265, 94, "ABATES", Fog);
    label(320, 94, "MORTES", Fog);
    for (unsigned i = 0; i < state.actors; i++) {
        const auto &a = state.actor[i];
        int y = 111 + 15 * i;
        if (!i)
            rect(135, y - 4, 242, 15, Steel);
        label(143, y, a.name, a.team ? Ice : Gold);
        number(277, y, a.kills, White);
        number(332, y, a.deaths, White);
    }
}
} // namespace rv_display
