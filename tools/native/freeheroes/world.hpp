static void site(Site kind, int x, int y, int size) {
    auto p = atlas + sitesOffset + int(kind) * 44 * 44 * 2;
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            auto q = p + 2 * ((j * 44 / size) * 44 + i * 44 / size);
            Color c = q[0] | q[1] << 8;
            if (c)
                pixel(x + i - size / 2, y + j - size / 2, c);
        }
}
static void book() {
    rect(0, 0, 1024, 600, ink, 158);
    box(184, 83, 656, 451, navy, bronze);
    center(512, 125, "Livro de magia", gold, 2);
    bool spent = adv.castRound == game.round;
    center(512, 155,
           spent ? "Você já lançou um feitiço nesta rodada."
                 : "Um feitiço por rodada, sem gastar a vez da tropa.",
           mint);
    const char *labels[] = {"Raio", "Muralha", "Tempestade"};
    for (int i = 0; i < 3; i++) {
        int y = 176 + i * 85;
        bool off = spent || adv.mana < adv.spellCost(i);
        box(213, y, 598, 75, panel, off ? panel : bronze);
        text(238, y + 32, labels[i], off ? muted : gold, 1);
        int right = number(694, y + 32, adv.spellCost(i), blue, 1);
        text(right + 8, y + 32, "mana", blue);
        if (i == 1)
            text(238, y + 58, "+2 de defesa para as suas tropas até o fim da batalha.", muted);
        else
            text(number(238, y + 58, i ? adv.power() / 2 : adv.power(), light), y + 58,
                 i ? " de dano a cada tropa rival." : " de dano ao rival com mais vida.", muted);
    }
    button(378, 445, 268, "Voltar");
}
static void title() {
    panorama(true);
    for (int x = 0; x < 660; x++)
        rect(x, 0, 1, 600, ink, x < 408 ? 188 : (660 - x) * 188 / 252);
    diamond(72, 78, 15, gold);
    diamond(72, 78, 9, navy);
    diamond(72, 78, 5, mint);
    text(103, 85, "FREEHEROES", light, 1);
    auto &c = adv.c;
    if (adv.page == Title || adv.page == Confirm) {
        text(60, 148, "A Coroa de Cinzas", gold, 2);
        rect(60, 170, 320, 1, bronze);
        button(60, 205, 320, "Continuar", adv.active, !adv.active);
        button(60, 282, 320, "Nova campanha", !adv.active);
        button(60, 359, 320, "Batalha livre");
        button(60, 436, 320, "Sair");
        if (adv.active)
            number(text(text(60, 550, chapters[c.chapter], light) + 18, 550, "Dia ", muted), 550, c.days,
                   gold);
        if (adv.page == Confirm) {
            rect(0, 0, 1024, 600, ink, 140);
            box(222, 164, 580, 278, navy, bronze);
            center(512, 236, "Nova campanha", gold, 2);
            center(512, 291, "Substituir o progresso salvo?", light, 1);
            button(270, 349, 225, "Voltar");
            button(525, 349, 225, "Começar", true);
        }
        return;
    }
    bool lost = adv.page == Loss, won = adv.page == Victory, final = won && c.chapter == 2;
    text(60, 171,
         lost    ? "Aurora caiu"
         : final ? "Rainha de Aurora"
         : won   ? "Terra libertada"
                 : chapters[c.chapter],
         gold, 2);
    number(text(60, 215, "CAPÍTULO   ", mint), 215, 1 + c.chapter, mint);
    if (lost) {
        text(60, 264, "A guarda rubra tomou a capital.", light);
        text(60, 294, "Intercepte a patrulha e avance mais cedo.", light);
        button(60, 374, 330, "Menu");
    } else if (won) {
        text(60, 269, final ? "As três fronteiras estão livres." : "A cidadela se rendeu.", light, 1);
        text(60, 311, final ? "A coroa volta a Aurora." : "Lia leva seus talentos e relíquias", light);
        text(60, 340, final ? "Sua campanha chegou ao fim." : "para a próxima fronteira.", light);
    } else {
        const char *story[] = {"Lia parte de Aurora. A guarda rubra", "O rio dividiu nossos aliados.",
                               "A coroa está na última fortaleza."};
        text(60, 263, story[c.chapter], light);
        text(60, 291,
             c.chapter == 0   ? "tomou a estrada para a cidadela."
             : c.chapter == 1 ? "Reconquiste as duas margens."
                              : "A patrulha marcha sobre Aurora.",
             light);
        text(60, 337,
             c.chapter == 2 ? "Duas torres, tesouro e cidadela."
             : c.chapter    ? "Duas torres, Pedra Alta e cidadela."
                            : "Tome a torre oeste e a cidadela.",
             gold);
        number(text(60, 368, "Prazo em dias   ", muted), 368, c.deadline(), light);
        text(60, 404, "Toque em uma construção para viajar.", light);
    }
    button(60, 455, 330, lost ? "Recomeçar" : final ? "Menu" : won ? "Próximo capítulo" : "Explorar", true);
}
static void header() {
    auto &c = adv.c;
    rect(0, 0, 1024, 64, navy);
    rect(0, 62, 1024, 2, bronze);
    text(22, 41, chapters[c.chapter], gold, 2);
    int day = number(text(300, 39, "Dia  ", muted), 39, c.days, light, 1);
    number(text(day, 39, " / ", muted), 39, c.deadline(), light);
    number(text(432, 39, "Marcha  ", muted), 39, c.army.hero.movePointsRemain, mint, 1);
    number(text(631, 39, "Ouro  ", muted), 39, c.kingdom.currentResources.gold, gold, 1);
    number(text(826, 39, "Madeira  ", muted), 39, c.kingdom.currentResources.wood, light, 1);
}
static void visit() {
    auto &c = adv.c;
    int i = adv.target, cost = c.marchCost(i);
    bool combat = c.hostile(i), ok = adv.allowed(i);
    rect(0, 0, 1024, 600, ink, 148);
    box(202, 120, 620, 363, navy, bronze);
    site(locations[i].kind, 282, 207, 106);
    text(365, 187, names[i], gold, 2);
    if (cost >= 0)
        number(text(365, 228, "Custo de marcha   ", muted), 228, cost, mint, 1);
    else
        text(365, 228, c.locked(i) ? "Portão fechado" : "Caminho bloqueado", red);
    if (combat) {
        for (int n = 0; n < 3; n++) {
            sprite(foeId(c.chapter, n), 337 + n * 132, 289, 60);
            number(374 + n * 132, 300, c.foes(i, n), light, 1);
        }
    } else {
        const char *desc[] = {"Administre Aurora e recrute tropas.",
                              "Renda diária de 90 moedas.",
                              "Recupere a mana e ganhe 450 de experiência.",
                              "Estrada livre.",
                              "450 moedas e uma relíquia permanente.",
                              "4 madeiras agora e mais 2 por dia.",
                              "Torre conquistada.",
                              "Cidadela conquistada."};
        center(512, 298, c.owns(i) ? "Local sob seu controle." : desc[locations[i].kind], light, 1);
    }
    const char *tip = ok                      ? (i == c.danger() ? "Derrote a patrulha que ameaça Aurora."
                                                 : combat        ? "Comande as tropas ou resolva automaticamente."
                                                                 : "Sua expedição pode seguir.")
                      : c.where == c.danger() ? "Enfrente a patrulha no local da heroína."
                      : c.locked(i)           ? mission[c.chapter]
                      : cost < 0              ? "Visite primeiro os locais ligados pela estrada."
                                              : "Marcha insuficiente. Encerre o dia ou vá mais perto.";
    int next = adv.detour();
    if (next >= 0) {
        text(text(295, 354, "Próxima parada   ", muted, 1), 354, names[next], gold, 1);
    } else
        center(512, 354, tip, ok ? mint : gold);
    button(238, 386, 160, "Voltar");
    if (ok && combat)
        button(410, 386, 176, "Automático");
    if (ok || next >= 0 || c.army.hero.movePointsRemain < 700)
        button(598, 386, 188,
               ok          ? (combat ? "Batalhar" : "Visitar")
               : next >= 0 ? "Ver parada"
                           : "Fim do dia",
               true);
}
static void mapView() {
    auto &c = adv.c;
    panorama(false);
    header();
    for (auto &road : roads) {
        if (!c.roadOpen(road[0], road[1]))
            continue;
        auto a = c.location(road[0]), b = c.location(road[1]);
        int n = std::max(absval(b.x - a.x), absval(b.y - a.y)) / 12;
        for (int k = 1; k < n; k++) {
            int x = a.x + (b.x - a.x) * k / n, y = a.y + (b.y - a.y) * k / n;
            diamond(x, y, 4, ink);
            diamond(x, y, 2, c.owns(road[0]) || c.owns(road[1]) ? gold : muted);
        }
    }
    for (int i = 0; i < places; i++) {
        auto l = c.location(i);
        bool enemy = c.hostile(i);
        int x = l.x, y = l.y;
        if (adv.allowed(i) && i != c.where) {
            for (int j = -12; j <= 12; j++) {
                int w = 44 - j * j / 4;
                rect(x - w, y + 23 + j, w * 2, 1, mint, 130);
            }
        }
        site(l.kind, x, y - 8, i == 0 || i == last ? 94 : 73);
        if (i == c.where) {
            box(x - 49, y - 30, 51, 54, panel, gold);
            sprite(0, x - 23, y - 3, 49);
        }
        if (i == c.danger()) {
            box(x + 9, y - 48, 47, 46, navy, red);
            sprite(foeId(c.chapter, 0), x + 32, y - 26, 45);
        }
        if (c.owns(i) || enemy || i == c.where) {
            const char *tag = i == c.where      ? "Lia"
                              : i == c.danger() ? "Patrulha"
                              : i == last       ? "Cidadela"
                              : c.owns(i)       ? "Aliado"
                              : l.kind == Tower ? "Torre"
                                                : "Guarda";
            int w = text(0, 0, tag, light, 0, true) / 2 + 11;
            box(x - w, y + 24, 2 * w, 28, ink, i == c.where ? gold : enemy ? red : mint);
            center(x, y + 44, tag, i == c.where ? gold : enemy ? red : mint);
        }
    }
    rect(0, 502, 1024, 98, navy);
    rect(0, 502, 1024, 2, bronze);
    button(12, 519, 185, "Cidade");
    button(207, 519, 181, c.points ? "Heroína +" : "Heroína", c.points);
    button(400, 519, 171, "Missão");
    button(582, 519, 230, "Fim do dia", true);
    button(825, 519, 185, "Menu");
    if (adv.notice == 3) {
        box(342, 67, 340, 34, ink, gold);
        center(512, 90, "Nova semana! Recrutas disponíveis.", gold);
    }
    if (adv.page == Visit)
        visit();
    if (adv.page == Pause) {
        rect(0, 0, 1024, 600, ink, 140);
        box(210, 130, 604, 358, navy, bronze);
        center(512, 188, "Campanha", gold, 2);
        center(512, 248, "O progresso é salvo após cada ação no mapa.", light, 1);
        center(512, 292, "Combates em andamento recomeçam no mapa.", muted);
        center(512, 341, adv.error ? "Falha ao salvar. Confira o cartão SD." : "Progresso salvo no SD",
               adv.error ? red : mint);
        button(252, 386, 160, "Título");
        button(429, 386, 160, "Salvar");
        button(606, 386, 166, "Voltar", true);
    }
}
static void detail() {
    auto &c = adv.c;
    auto &h = c.army.hero;
    panorama(true);
    rect(0, 0, 1024, 600, ink, 196);
    header();
    if (adv.page == Town) {
        text(39, 124, "Recrutar", gold, 2);
        text(528, 124, "Construir", gold, 2);
        const char *builds[] = {"Mercado", "Quartel", "Torre arcana"};
        const char *effect[] = {"+100 de ouro por dia", "Dobra a reserva semanal",
                                "+10 de mana e +3 por dia"};
        for (int i = 0; i < 3; i++) {
            int y = 153 + i * 104;
            box(38, y, 460, 92, navy, panel);
            sprite(c.ally(i), 88, y + 46, 72);
            text(139, y + 36, troop[c.ally(i)].name, light, 1);
            number(text(139, y + 67, "Disponíveis  ", muted), y + 67, c.stock[i]);
            int right = number(302, y + 36, price[i], gold, 1);
            text(right + 7, y + 36, "ouro", gold);
            number(text(302, y + 67, "Em campo  ", muted), y + 67, c.army.squad.stacks[i].count);
            diamond(468, y + 46, 17, c.stock[i] ? mint : panel);
            center(468, y + 53, "+", ink, 1);
            box(525, y, 458, 92, navy, c.built(i) ? mint : panel);
            text(548, y + 36, builds[i], light, 1);
            text(548, y + 67, effect[i], muted);
            if (c.built(i))
                text(850, y + 40, "Pronto", mint);
            else {
                text(number(810, y + 36, buildingCost[i].gold, gold), y + 36, " ouro", gold);
                text(number(810, y + 67, buildingCost[i].wood), y + 67, " madeiras");
            }
        }
        button(528, 506, 205, "Academia", c.built(1));
        text(45, 547,
             adv.notice == 1   ? "Concluído."
             : adv.notice == 2 ? "Indisponível. Confira custos e estoque."
                               : "O quartel libera as promoções na academia.",
             adv.notice == 2 ? red : mint);
    } else if (adv.page == Hero) {
        text(50, 122, "Lia de Aurora", gold, 2);
        box(44, 151, 460, 300, navy, bronze);
        number(text(73, 200, "Nível   ", muted, 1), 200, h.level(), gold, 1);
        number(text(233, 200, "Experiência   ", muted), 200, h.experience);
        int r = number(text(73, 241, "Mana   ", muted, 1), 241, h.mana, mint, 1);
        number(text(r, 241, " / "), 241, h.estimated.maxMana);
        number(text(271, 241, "Relíquias   ", muted), 241, c.relics);
        for (int i = 0; i < 3; i++) {
            sprite(c.ally(i), 137 + i * 138, 326, 86);
            number(121 + i * 138, 410, c.army.squad.stacks[i].count, light, 1);
        }
        number(text(540, 120, "Pontos disponíveis   ", mint, 1), 120, c.points, gold, 1);
        const char *stat[] = {"Ataque", "Defesa", "Inteligência"};
        const char *hint[] = {"+1 de ataque para cada tropa", "+1 de defesa para cada tropa",
                              "+10 de mana máxima"};
        for (int i = 0; i < 3; i++) {
            int y = 151 + i * 105;
            box(540, y, 420, 90, navy, c.points ? mint : panel);
            text(568, y + 36, stat[i], light, 1);
            text(568, y + 67, hint[i], muted);
            number(839, y + 37, i == 0 ? h.attack : i == 1 ? h.defense : h.intelligence, gold, 1);
            if (c.points)
                center(923, y + 52, "+", mint, 2);
        }
        text(50, 546, "Na batalha, toque no retrato da tropa para lançar magia.", mint);
    } else {
        text(41, 116, "Objetivos", gold, 2);
        text(211, 114, "Toque para consultar a rota", muted);
        for (int i = 0; i < 4; i++) {
            int goal = goals[c.chapter][i], y = 143 + i * 84;
            if (goal < 0)
                continue;
            bool done = c.owns(goal);
            box(40, y, 490, 75, navy, done ? mint : bronze);
            site(locations[goal].kind, 84, y + 37, 61);
            text(132, y + 46, names[goal], light, 1);
            int next = c.waypoint(goal);
            text(351, y + 44,
                 done                ? "Concluído"
                 : c.locked(goal)    ? "Bloqueado"
                 : adv.allowed(goal) ? "Ao alcance"
                 : next >= 0         ? "Ver rota"
                                     : "Longe",
                 done ? mint : gold);
        }
        text(560, 116, "Defesa de Aurora", gold, 2);
        bool safe = c.patrol < 0;
        box(558, 143, 427, 195, navy, safe ? mint : red);
        if (safe) {
            center(770, 227, "Patrulha derrotada", mint, 1);
            center(770, 270, "O caminho até Aurora está seguro.", light);
        } else {
            sprite(foeId(c.chapter, 0), 617, 200, 89);
            text(681, 186, "Patrulha inimiga", red);
            text(681, 222, names[c.danger()], light, 1);
            if (c.patrol < 6) {
                int r = number(text(586, 271, "Dia ", muted), 271, c.days + 3 - c.days % 3, gold);
                text(text(r, 271, "   Avança para ", muted), 271, names[invasion[c.patrol + 1]], light);
            }
            text(586, 310, "Intercepte antes que alcance Aurora.", gold);
        }
        box(558, 351, 427, 119, navy, panel);
        int r = number(text(586, 394, "Por dia   ", muted), 394, c.kingdom.dayIncome.gold, gold, 1);
        r = number(text(r, 394, " ouro   ", gold), 394, c.kingdom.dayIncome.wood, mint, 1);
        text(r, 394, c.kingdom.dayIncome.wood == 1 ? " madeira" : " madeiras", mint);
        number(text(586, 440, "Semana   ", muted), 440, c.kingdom.currentDate.week, light, 1);
        text(42, 545, "Cada trecho custa 700 de marcha. O fim do dia restaura a marcha e parte da mana.",
             mint);
    }
    button(750, 506, 240, "Voltar ao mapa", true);
}
static void arena() {
    panorama(true);
    rect(0, 0, 1024, 600, ink, 188);
    center(512, 58, "Batalha livre", gold, 2);
    center(512, 86, "Escolha uma arena. A campanha permanece salva.", light);
    for (int i = 0; i < 4; i++) {
        int x = 42 + i % 2 * 478, y = 104 + i / 2 * 191;
        box(x, y, 460, 172, navy, i < 2 ? bronze : i == 2 ? blue : red);
        center(x + 230, y + 37, arenas[i], gold, 1);
        for (int n = 0; n < 3; n++)
            sprite(foeId(std::max(0, i - 1), n), x + 116 + n * 114, y + 88, 86);
        center(x + 230, y + 154,
               i == 0   ? "Exército inicial"
               : i == 1 ? "Inimigos reforçados"
                        : "Lidere as três tropas de elite",
               i < 2 ? muted : mint);
    }
    button(390, 504, 244, "Voltar");
}
static void academy() {
    auto &c = adv.c;
    panorama(true);
    rect(0, 0, 1024, 600, ink, 200);
    header();
    text(42, 115, "Academia", gold, 2);
    text(246, 113, "Promova uma tropa e todos os seus reforços até o fim do capítulo.", light);
    for (int i = 0; i < 3; i++) {
        int x = 41 + 318 * i, mid = x + 151;
        auto &u = troop[i + 6];
        bool done = c.built(i + 3);
        auto cost = c.promotionCost(i);
        box(x, 141, 302, 238, navy, done ? mint : bronze);
        sprite(i + 6, mid, 205, 110);
        center(mid, 285, u.name, gold, 1);
        center(mid, 315, perks[u.trait], light);
        if (done)
            center(mid, 353, "Promoção ativa", mint);
        else {
            int r = number(x + 55, 353, cost.gold, gold, 1);
            r = number(text(r, 353, " ouro     ", gold), 353, cost.wood, mint, 1);
            text(r, 353, " madeiras", mint);
        }
        bool ready = c.built(1) && !done && c.kingdom.currentResources.gold >= cost.gold &&
                     c.kingdom.currentResources.wood >= cost.wood;
        box(x, 390, 302, 62, ready ? rgb(0x13615f) : panel, ready ? gold : panel);
        if (done)
            center(mid, 429, "Promovida", mint, 1);
        else
            center(mid, 429,
                   i == 0   ? "Promover Guarda"
                   : i == 1 ? "Promover Arqueira"
                            : "Promover Ferreiro",
                   ready ? gold : muted, 1);
    }
    text(43, 514,
         !c.built(1)       ? "Construa o quartel para promover suas tropas."
         : adv.notice == 1 ? "Tropa promovida. Os novos recrutas já chegam treinados."
         : adv.notice == 2 ? "Faltam recursos para essa promoção."
                           : "Toque para promover. O custo é pago uma única vez.",
         adv.notice == 2 ? red : light, 1);
    int r = number(text(43, 558, "Desconto das relíquias   ", muted), 558, c.relics * 35, gold);
    text(r, 558, " ouro por promoção", gold);
    button(750, 506, 240, "Voltar à cidade", true);
}
static void world() {
    if (adv.page == Arena) {
        arena();
        return;
    }
    if (adv.page == Academy) {
        academy();
        return;
    }
    if (adv.page == World || adv.page == Visit || adv.page == Pause)
        mapView();
    else if (adv.page == Town || adv.page == Hero || adv.page == Guide)
        detail();
    else
        title();
}
