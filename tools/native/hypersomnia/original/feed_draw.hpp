#pragma once
namespace rv_display {
static Ink participantColor(const feed::Participant &p) {
    if (state.mode == GunFree)
        return p.flags & feed::Participant::Local ? Gold : White;
    return p.flags & feed::Participant::Metro ? Ice : Gold;
}
static int nameLength(const feed::Participant &p, int limit) {
    int n = 0;
    while (n < limit && p.name[n])
        ++n;
    return n;
}
static void feedName(int x, int y, const feed::Participant &p, int n) {
    char name[12]{};
    __builtin_memcpy(name, p.name, n);
    label(x, y, name, participantColor(p));
}
static void feedRow(const feed::Entry &e, int y) {
    const bool self = e.flags & feed::Entry::Suicide;
    const bool head = e.flags & feed::Entry::Headshot, wall = e.flags & feed::Entry::Wallbang;
    const int assist = nameLength(e.assist, 7), limit = assist ? 7 : 11;
    const int left = self ? 0 : nameLength(e.killer, limit), right = nameLength(e.victim, limit);
    const int width = (left + right + assist) * 6 + (assist ? 11 : 0) + 41 + head * 16 + wall * 9;
    int x = 408 - width;
    panel(x, y, width, 11);
    const bool lost = e.victim.flags & feed::Participant::Local;
    if (lost || ((e.killer.flags | e.assist.flags) & feed::Participant::Local))
        rect(x, y, 2, 11, lost ? Red : Gold);
    x += 5;
    feedName(x, y + 2, e.killer, left);
    x += left * 6;
    if (assist) {
        rect(x + 2, y + 5, 5, 1, Fog);
        rect(x + 4, y + 3, 1, 5, Fog);
        feedName(x + 11, y + 2, e.assist, assist);
        x += 11 + assist * 6;
    }
    x += 4;
    if (e.tool >= 0 && e.tool < feed::SpellBase + SpellCount) {
        // A reducao por cobertura preserva o cano e a lamina mesmo com um pixel.
        const auto &a = icons[e.tool];
        for (int v = 0; v < 18; v += 2)
            for (int u = 0; u < 48; u += 2)
                if (a[v][u] | a[v][u + 1] | a[v + 1][u] | a[v + 1][u + 1])
                    frame[y + 1 + v / 2][x + u / 2] = White;
    } else
        label(x + 6, y + 2, "KO", White);
    x += 28;
    if (head) {
        label(x, y + 2, "HS", Red);
        x += 16;
    }
    if (wall) {
        label(x, y + 2, "P", Fog);
        x += 9;
    }
    feedName(x, y + 2, e.victim, right);
}
static void drawFeed(bool stable) {
    auto &previous = hud.displayed;
    auto &recent = state.recent;
    unsigned n = std::min<unsigned>(recent.count, feed::Limit);
    if (!n) {
        hud.feed.valid = false;
        return;
    }
    // A area termina antes da barra de armas. Nao reutilize blocos que mudaram de luz.
    bool same =
        previous.count == n && !__builtin_memcmp(recent.entries, previous.entries, n * sizeof(feed::Entry));
    if (hud.feed.reuse(stable && same, 192, 407, 176, 235, state.mode))
        return;
    if (!same)
        previous = recent;
    for (unsigned i = 0; i < n; ++i)
        feedRow(recent.entries[i], 225 - int(i) * 12);
}
static const feed::Entry *lastLoss() {
    for (unsigned i = 0; i < state.recent.count && i < feed::Limit; ++i)
        if (state.recent.entries[i].victim.flags & feed::Participant::Local)
            return &state.recent.entries[i];
    return nullptr;
}
} // namespace rv_display
