// Teste host do nucleo do SNES (gate g++ do CI).
//
// O core e o LakeSnes (MIT) com o renderizador de linha, o escalonador por
// eventos, o barramento por paginas e o relogio inteiro da APU do CelerOS.
// A equivalencia pixel a pixel com o LakeSnes original foi conferida na
// bancada contra ROMs reais (golden por quadro); aqui vai o que roda sem ROM
// de terceiros: uma ROM SINTETICA original montada abaixo (65816 a mao) que
//   - espera o IPL da APU responder ($2140/$2141 = AA/BB: SPC700 + timers),
//   - soma 1..100 em 16 bits (CPU em modo nativo),
//   - monta modo 1 com um tile 4bpp em duas paletas e liga o BG1,
//   - a cada NMI anda o scroll horizontal e copia o auto-joypad.
// Cobre tambem: espelho da ROM fora de potencia de 2, mapa rapido de leitura
// x caminho original (todas as 2048 paginas), save/load deterministico e
// quadro pulado (frameskip) sem efeito na emulacao.

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <map>
#include <string>

#include "emu_compat.h"
#include "emu_screen.h"
// Adia o trabalho ate o join. Assim o teste detecta alteracoes na
// memoria compartilhada entre o envio da tarefa e a sincronizacao.
static void* s_videoCopy;
static uint32_t s_overlap;
static void (*pending)(void*);
static void* context;
static bool testFork(void (*fn)(void*), void* arg) {
    if (!s_videoCopy || pending) return false;
    pending = fn;
    context = arg;
    return true;
}
static void testJoin() {
    pending(context);
    pending = nullptr;
}
#define SNES_FORK(fn, arg) testFork(fn, arg)
#define SNES_JOIN() testJoin()
#include "SnesCore.cpp"

static int g_fails = 0, g_checks = 0;
#define CHECK(c, m)                                                       \
    do {                                                                  \
        g_checks++;                                                       \
        if (!(c)) {                                                       \
            g_fails++;                                                    \
            printf("FAIL %s (%s:%d)\n", m, __FILE__, __LINE__);           \
        }                                                                 \
    } while (0)

// ---------------------------------------------------------------- montador
// Bytes + rotulos; saltos relativos de 8 bits resolvidos no fim.
struct Asm {
    std::vector<uint8_t> b;
    uint16_t org = 0x8000;
    std::map<std::string, uint16_t> lab;
    std::vector<std::pair<size_t, std::string>> rel;
    void o(std::initializer_list<int> v) { for (int x : v) b.push_back((uint8_t)x); }
    uint16_t pc() const { return (uint16_t)(org + b.size()); }
    void L(const char* n) { lab[n] = pc(); }
    void br(int op, const char* n) { b.push_back((uint8_t)op); rel.push_back({b.size(), n}); b.push_back(0); }
    void sta(uint16_t a) { o({0x8D, a & 0xFF, a >> 8}); }        // sta abs
    void lda8(int v) { o({0xA9, v & 0xFF}); }                    // lda #imm (A 8 bits)
    void w8(uint16_t reg, int v) { lda8(v); sta(reg); }
    void fix()
    {
        for (auto& r : rel) {
            int d = (int)lab.at(r.second) - (int)(org + r.first + 1);
            b[r.first] = (uint8_t)(int8_t)d;
        }
    }
};

static std::vector<uint8_t> buildTestRom()
{
    Asm a;
    // reset (modo emulacao -> nativo)
    a.o({0x78, 0x18, 0xFB});          // sei; clc; xce
    a.o({0xC2, 0x30});                // rep #$30
    a.o({0xA2, 0xFF, 0x1F, 0x9A});    // ldx #$1FFF; txs
    a.o({0xE2, 0x20});                // sep #$20 (A 8 bits, X/Y 16)
    a.w8(0x2100, 0x80);               // forced blank
    a.L("ipl");                       // espera o IPL da APU
    a.o({0xAD, 0x40, 0x21, 0xC9, 0xAA}); a.br(0xD0, "ipl");
    a.o({0xAD, 0x41, 0x21, 0xC9, 0xBB}); a.br(0xD0, "ipl");
    a.lda8(0x5A); a.sta(0x0000);      // marcador: APU respondeu
    a.w8(0x2105, 0x01);               // modo 1
    a.w8(0x2107, 0x04);               // BG1 tilemap @ palavra $0400
    a.w8(0x210B, 0x01);               // BG1 chr @ palavra $1000
    a.w8(0x2115, 0x80);               // VMAIN: incrementa apos o byte alto
    a.o({0xA2, 0x10, 0x10, 0x8E, 0x16, 0x21});  // ldx #$1010; stx $2116 (tile 1)
    a.o({0xA0, 0x08, 0x00});          // ldy #8
    a.L("tile");
    a.w8(0x2118, 0xFF);               // plano 0 = FF (pixel = 1)
    a.o({0x9C, 0x19, 0x21});          // stz $2119 (plano 1 = 0)
    a.o({0x88}); a.br(0xD0, "tile");  // dey; bne
    a.o({0xA2, 0x00, 0x04, 0x8E, 0x16, 0x21});  // tilemap (0,0)
    a.w8(0x2118, 0x01); a.o({0x9C, 0x19, 0x21});  // tile 1, paleta 0
    a.w8(0x2118, 0x00); a.o({0x9C, 0x19, 0x21});  // (1,0) vazio
    a.w8(0x2118, 0x01); a.w8(0x2119, 0x04);       // (2,0) tile 1, paleta 1
    a.o({0x9C, 0x21, 0x21});          // CGRAM 0
    a.o({0x9C, 0x22, 0x21, 0x9C, 0x22, 0x21});    // cor 0 = preto
    a.w8(0x2122, 0x1F); a.o({0x9C, 0x22, 0x21});  // cor 1 = vermelho
    a.w8(0x2121, 17);
    a.w8(0x2122, 0xE0); a.w8(0x2122, 0x03);       // cor 17 = verde
    a.w8(0x212C, 0x01);               // BG1 no main
    a.w8(0x2100, 0x0F);               // brilho cheio
    a.w8(0x4200, 0x81);               // NMI + auto-joypad
    a.o({0xC2, 0x20});                // rep #$20 (A 16)
    a.o({0xA9, 0x00, 0x00, 0xA2, 0x64, 0x00});    // lda #0; ldx #100
    a.L("sum");
    a.o({0x86, 0x12, 0x18, 0x65, 0x12, 0xCA});    // stx $12; clc; adc $12; dex
    a.br(0xD0, "sum");
    a.o({0x85, 0x10});                // sta $10 (5050)
    a.o({0xE2, 0x20});                // sep #$20
    a.L("main");
    a.o({0xCB}); a.br(0x80, "main");  // wai; bra
    a.L("nmi");
    a.o({0xEE, 0x02, 0x00});          // inc $0002 (contador de quadros)
    a.o({0xAD, 0x02, 0x00}); a.sta(0x210D); a.o({0x9C, 0x0D, 0x21});  // BG1 hscroll
    a.o({0xAD, 0x19, 0x42}); a.sta(0x0004);   // auto-joypad (B Y Sel St U D L R)
    a.o({0xAD, 0x18, 0x42}); a.sta(0x0003);   // (A X L R)
    a.o({0xAD, 0x10, 0x42});          // ack do NMI
    a.o({0x40});                      // rti
    a.L("irq");
    a.o({0x40});
    a.fix();

    std::vector<uint8_t> rom(0x8000, 0xFF);
    memcpy(rom.data(), a.b.data(), a.b.size());
    // cabecalho LoROM em $7FC0
    const char* name = "CELEROS SNES TEST    ";
    memcpy(&rom[0x7FC0], name, 21);
    rom[0x7FD5] = 0x20;  // LoROM, SlowROM
    rom[0x7FD6] = 0x00;  // so ROM
    rom[0x7FD7] = 0x05;  // 32 KB
    rom[0x7FD8] = 0x00;
    rom[0x7FD9] = 0x01;  // NTSC
    rom[0x7FDA] = 0x00;
    rom[0x7FDB] = 0x00;
    rom[0x7FDC] = 0x34; rom[0x7FDD] = 0x12;  // complemento + checksum = FFFF
    rom[0x7FDE] = 0xCB; rom[0x7FDF] = 0xED;
    auto vec = [&](int at, uint16_t v) { rom[at] = (uint8_t)v; rom[at + 1] = (uint8_t)(v >> 8); };
    vec(0x7FEA, a.lab["nmi"]);   // NMI nativo
    vec(0x7FEE, a.lab["irq"]);   // IRQ nativo
    vec(0x7FE6, a.lab["irq"]);   // BRK nativo
    vec(0x7FFC, 0x8000);         // RESET (emulacao)
    vec(0x7FFE, a.lab["irq"]);
    return rom;
}

static uint32_t crc(const void* p, size_t n)
{
    return emu_crc32(p, n);
}

static uint16_t g_fb[256 * 239];

static void testRom()
{
    std::vector<uint8_t> rom = buildTestRom();
    static uint8_t snapq[64 * 1024];
    CHECK((size_t)ppu_snapQueueBytes() <= sizeof(snapq), "fila de linhas cabe");
    Snes* s = snes_init();
    ppu_setSnapBuffer(s->ppu, snapq);  // renderizacao adiada (caminho do blob)
    CHECK(snes_loadRom(s, rom.data(), (int)rom.size()), "ROM sintetica carrega (LoROM)");
    CHECK(s->cart->type == 1 && s->cart->romSize == 0x8000, "tipo/tamanho do cart");
    snes_setFrameBuffer(s, g_fb);
    for (int i = 0; i < 4; i++) snes_runFrame(s);
    CHECK(s->ram[0] == 0x5A, "IPL da APU respondeu AA/BB (SPC700 rodando)");
    CHECK((s->ram[0x10] | (s->ram[0x11] << 8)) == 5050, "soma 1..100 em 16 bits = 5050");
    CHECK(s->ram[2] >= 2, "NMI conta quadros");

    // tile vermelho (paleta 0) e verde (paleta 1) na linha 0, andando com o
    // scroll que o NMI do quadro anterior escreveu
    int hs = s->ram[2] - 1;
    const uint16_t RED = 0x00F8, GREEN = 0xE007;  // RGB565 com bytes trocados
    int reds = 0, greens = 0, firstRed = -1;
    for (int x = 0; x < 256; x++) {
        uint16_t p = g_fb[x];
        if (p == RED) { reds++; if (firstRed < 0) firstRed = x; }
        if (p == GREEN) greens++;
    }
    CHECK(reds == 8 && greens == 8, "8 px vermelhos + 8 verdes na linha 0");
    int expect = (256 - (hs & 0xFF)) & 0xFF;
    if (expect > 248) expect = 0;  // tile cortado pela borda esquerda
    CHECK(firstRed == expect || hs == 0, "tile anda com o scroll horizontal");
    CHECK(g_fb[255 * 0 + 128] == 0x0000, "fundo = cor 0 (preto)");

    // auto-joypad: B (bit 0 do estado) aparece no bit 7 de $4219
    s->input1->currentState = 1;
    snes_runFrame(s);
    snes_runFrame(s);
    CHECK((s->ram[4] & 0x80) != 0, "auto-joypad le B em $4219.7");
    s->input1->currentState = 0x100;  // A -> $4218.7
    snes_runFrame(s);
    snes_runFrame(s);
    CHECK((s->ram[3] & 0x80) != 0 && (s->ram[4] & 0x80) == 0, "auto-joypad le A em $4218.7");
    s->input1->currentState = 0;

    // mapa rapido x caminho original em todas as paginas mapeadas
    int mapped = 0, bad = 0, badT = 0;
    for (int p = 0; p < 2048; p++) {
        uint32_t adr = ((uint32_t)p << 13) | 0x0123;
        if (s_rdMap[p] != nullptr) {
            mapped++;
            if (s_rdMap[p][0x0123] != snes_rread(s, adr)) bad++;
        }
        if (s_accTime[p] != 0 && s_accTime[p] != snes_getAccessTime(s, adr)) badT++;
    }
    CHECK(mapped > 1000 && bad == 0, "pagina rapida le o mesmo byte do caminho original");
    CHECK(badT == 0, "tempo de acesso tabelado = snes_getAccessTime");

    // save/load deterministico
    std::vector<uint8_t> st(512 * 1024);
    int n = snes_saveStateTo(s, st.data(), (int)st.size());
    CHECK(n > 256 * 1024, "save state serializa WRAM/VRAM/ARAM");
    CHECK(snes_saveStateTo(s, st.data(), 1000) == 0, "buffer pequeno = 0 (sem estourar)");
    n = snes_saveStateTo(s, st.data(), (int)st.size());
    uint32_t a[20];
    for (int i = 0; i < 20; i++) { snes_runFrame(s); a[i] = crc(g_fb, 256 * 224 * 2) ^ crc(s->ram, 0x20000); }
    CHECK(snes_loadState(s, st.data(), n), "load state aceita o proprio save");
    static Ppu mirror;
    s_videoCopy = &mirror;
    bool same = true;
    for (int i = 0; i < 20; i++) {
        snes_runFrame(s);
        if ((crc(g_fb, 256 * 224 * 2) ^ crc(s->ram, 0x20000)) != a[i]) same = false;
    }
    CHECK(same, "20 quadros apos o load = mesmos quadros apos o save");
    CHECK(s_overlap == 3 && !pending, "prefixo e vblank sincronizados no fim do quadro");
    Ppu* p = s->ppu;
    for (int i = 1; i <= 64; i++) ppu_runLine(p, i);
    CHECK(pending != nullptr, "desenho em andamento");
    ppu_write(p, 0x18, 0xCC);
    CHECK(!pending && !p->snapCount && !p->snapStart, "VRAM espera o desenho anterior");
    s_videoCopy = nullptr;
    st[20] ^= 0xFF;
    CHECK(!snes_loadState(s, st.data(), n - 7), "state truncado e recusado");

    snes_free(s);

    // quadro pulado: a emulacao segue identica (UMA instancia por vez: o
    // mapa de paginas e estatico, como no blob)
    static uint16_t fb2[256 * 239];
    static uint8_t ramA[0x20000];
    uint64_t cycA;
    uint32_t apuA, audioA;
    {
        Snes* t = snes_init();
        snes_loadRom(t, rom.data(), (int)rom.size());
        snes_setFrameBuffer(t, fb2);
        for (int i = 0; i < 60; i++) snes_runFrame(t);
        memcpy(ramA, t->ram, sizeof(ramA));
        cycA = t->cycles;
        apuA = t->apu->cycles;
        audioA = crc(t->apu->dsp->sampleBuffer, sizeof(t->apu->dsp->sampleBuffer));
        snes_free(t);
    }
    {
        Snes* u = snes_init();
        snes_loadRom(u, rom.data(), (int)rom.size());
        snes_setFrameBuffer(u, nullptr);
        s_overlap = 0;
        s_videoCopy = &mirror;
        for (int i = 0; i < 60; i++) {
            u->ppu->renderOn = (i % 2) == 0;
            snes_runFrame(u);
        }
        CHECK(memcmp(ramA, u->ram, sizeof(ramA)) == 0 && cycA == u->cycles,
              "frameskip nao muda a emulacao (WRAM e ciclos iguais)");
        CHECK(s_overlap == 4 && !pending && apuA == u->apu->cycles &&
              audioA == crc(u->apu->dsp->sampleBuffer, sizeof(u->apu->dsp->sampleBuffer)),
              "lotes de audio no frameskip conservam ciclos e amostras");
        s_videoCopy = nullptr;
        snes_free(u);
    }
}

static void testMirror()
{
    // ROM de 96 KB (3 bancos LoROM de 32 KB): expande para 128 KB espelhando
    // o banco 2 no 3 — como o LakeSnes fazia copiando, aqui por tabela
    std::vector<uint8_t> rom = buildTestRom();
    std::vector<uint8_t> big(3 * 0x8000);
    memcpy(&big[0], rom.data(), 0x8000);  // so o banco 0 tem cabecalho
    for (int bk = 0; bk < 3; bk++) big[bk * 0x8000 + 0x10] = (uint8_t)(0xB0 + bk);
    Snes* s = snes_init();
    CHECK(snes_loadRom(s, big.data(), (int)big.size()), "ROM de 96 KB carrega");
    CHECK(s->cart->romSize == 0x20000, "romSize = proxima potencia de 2 (128 KB)");
    CHECK(snes_read(s, 0x008010) == 0xB0 && snes_read(s, 0x018010) == 0xB1 &&
          snes_read(s, 0x028010) == 0xB2, "bancos 0-2 diretos");
    CHECK(snes_read(s, 0x038010) == 0xB2, "banco 3 espelha o 2 (expansao do LakeSnes)");
    CHECK(snes_read(s, 0x048010) == 0xB0, "banco 4 volta ao 0 (mascara)");
    CHECK(s_rdMap[(0x03 << 3) | 4] != nullptr && s_rdMap[(0x03 << 3) | 4][0x10] == 0xB2,
          "pagina rapida do banco 3 aponta para o espelho");
    snes_free(s);
}

static void testIdle()
{
    // Mesmo laco com acesso lento e FastROM. O passo do depurador serve
    // de referencia, com e sem H-IRQ antes do pedido de HDMA.
    auto rom = buildTestRom();
    uint8_t loop[] = {0xad, 0x34, 0x01, 0xf0, 0xfb}; // LDA $0134, BEQ -5
    memcpy(rom.data(), loop, sizeof(loop));
    for (int scenario = 0; scenario < 4; scenario++)
    for (int fast = 0; fast < 2; fast++) {
        Snes* s = snes_init();
        snes_loadRom(s, rom.data(), (int)rom.size());
        s->fastMem = fast;
        snes_buildMemMap(s);
        Cpu* cpu = s->cpu;
        cpu->resetWanted = false;
        cpu->mf = true;
        cpu->k = 0x80;
        cpu->pc = 0x8000;
        s->vPos = 10;
        bool late = scenario >= 2;
        s->hIrqEnabled = scenario == 1;
        s->vIrqEnabled = scenario == 3;
        s->vTimer = 11;
        s->hTimer = 128;
        s->hPos = late ? 1140 : 30;
        s->nextEv = late ? 1362 : 512;
        s->ram[0x134] = 0;
        snes_frameStep(s);
        uint64_t start = s->cycles;
        snes_frameStep(s);
        uint64_t end = s->cycles;
        uint16_t h = s->hPos;
        uint16_t v = s->vPos;
        bool limit = scenario == 1 ? h <= 512 : scenario == 3 ? h > 1140 && h <= 1362 : h > 536 && h <= 1104;
        CHECK(end > start + 100 && limit && v == (scenario == 2 ? 11 : 10) && cpu->pc == 0x8000,
              "espera em WRAM respeita H-IRQ, V-IRQ e HDMA");
        s->vPos = 10;
        s->hPos = late ? 1140 : 30;
        s->nextEv = late ? 1362 : 512;
        s->cycles = 0;
        while (s->cycles < end) cpu_runOpcode(cpu);
        CHECK(s->cycles == end && s->vPos == v && s->hPos == h && cpu->pc == 0x8000 && cpu->z && s->openBus == 0xfb,
              "lote de LDA/BEQ conserva ciclos, flags e barramento");
        s->vPos = 10;
        s->hPos = 30;
        s->nextEv = 512;
        s->ram[0x134] = 1;
        snes_batchPoll(s);
        CHECK(s->hPos == 30, "mudanca da WRAM impede lote");
        s->ram[0x134] = 0;
        s->dma->hdmaRunRequested = true;
        snes_batchPoll(s);
        CHECK(s->hPos == 30, "HDMA pendente impede lote");
        s->dma->hdmaRunRequested = false;
        cpu->waiting = true;
        snes_frameStep(s);
        CHECK(s->hPos == 510 && cpu->waiting, "WAI avanca em multiplos de seis");
        cpu_nmi(cpu);
        snes_frameStep(s);
        CHECK(!cpu->waiting && cpu->intWanted, "NMI desperta o WAI");
        snes_free(s);
    }
}

static void testSplitMode1()
{
    Snes* s = snes_init();
    snes_reset(s, true);
    Ppu* p = s->ppu;
    p->mode = 1;
    p->bg3priority = p->addSubscreen = p->mathEnabled[5] = true;
    p->layer[0].mainScreenEnabled = p->layer[4].mainScreenEnabled = true;
    p->layer[1].subScreenEnabled = p->layer[2].subScreenEnabled = true;
    p->forcedBlank = false;
    uint32_t seed = 42;
    auto word = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 16; };
    for (auto& w : p->vramData) w = word();
    for (auto& w : p->cgram) w = word();
    for (auto& w : p->oam) w = word();
    bool same = true;
    for (int y = 1; y <= 239; y++) {
        p->brightness = (y / 11) & 15;
        p->halfColor = y & 4;
        p->subtractColor = y & 8;
        p->fixedColorG = y & 31;
        p->addSubscreen = y & 16;
        p->layer[1].mainScreenEnabled = p->layer[2].mainScreenEnabled = !p->addSubscreen;
        for (auto& bg : p->bgLayer) {
            bg.tilemapAdr = word() & 0x7c00;
            bg.tilemapWider = y & 1;
            bg.tilemapHigher = y & 2;
            bg.hScroll = word() & 1023;
            bg.vScroll = word() & 1023;
        }
        // Janelas desligadas. Habilitar a mascara seleciona a composicao
        // geral sem cortar pixels. Muda a paleta entre duas linhas.
        ppu_write(p, 0x21, y % 3);
        ppu_write(p, 0x22, y);
        ppu_write(p, 0x22, y >> 1);
        p->layer[0].mainScreenWindowed = true;
        ppu_runLineImpl(p, y);
        uint16_t ref[256];
        memcpy(ref, s_line, sizeof(ref));
        p->layer[0].mainScreenWindowed = false;
        ppu_runLineImpl(p, y);
        if (memcmp(ref, s_line, sizeof(ref))) same = false;
    }
    CHECK(same, "modo 1 com BG3 prioritario equivale a composicao geral");
    // BG1 transparente. Testa os quatro casos de BG2 e BG3, incluindo
    // o fundo de cor fixa e o recorte fino nas bordas dos tiles.
    memset(p->vram, 0, sizeof(p->vramData));
    p->brightness = 15;
    p->palDirty = true;
    p->addSubscreen = true;
    p->layer[1].mainScreenEnabled = p->layer[2].mainScreenEnabled = false;
    for (int i = 0; i < 3; ++i) {
        p->bgLayer[i] = {};
        p->bgLayer[i].tileAdr = (i + 1) * 0x1000;
        p->bgLayer[i].hScroll = i + 1;
    }
    for (int mask = 0; mask < 4; ++mask) {
        p->vram[0x2000] = mask & 1 ? 0x007f : 0;
        p->vram[0x3000] = mask & 2 ? 0xaa55 : 0;
        p->layer[0].mainScreenWindowed = true;
        ppu_runLineImpl(p, 8);
        uint16_t ref[256];
        memcpy(ref, s_line, sizeof(ref));
        p->layer[0].mainScreenWindowed = false;
        ppu_runLineImpl(p, 8);
        CHECK(!memcmp(ref, s_line, sizeof(ref)), "camadas transparentes preservam o resultado do modo 1");
    }
    snes_free(s);
}

static void testScreenBlocks()
{
    emu::ScreenComposer a, b;
    alignas(4) uint16_t src[3][256] = {}, panel[2][9][1024] = {};
    alignas(4) uint16_t base[2][1024], mix[2][1024], col[2][257];
    alignas(4) uint8_t scratch[2][512] = {};
    uint32_t hashes[3 * 8] = {};
    for (int i = 0; i < 2; ++i) {
        auto& comp = i ? b : a;
        comp.init(scratch[i], 0, 64, 128, 384, base[i], mix[i], col[i]);
        CHECK(comp.stampMake(0, 8, 2), "carimbo de teste");
    }
    bool same = true;
    for (int width : {686, 512, 768, 1024, 257}) {
        a.setScale(256, 3, width, 9);
        b.setScale(256, 3, width, 9);
        for (int f = 0; f < 40; ++f) {
            if (f < 2) src[1][3] = src[1][27] = f ? 0xc320 : 0xe320;
            else if (f < 34) src[f % 3][(f * 31) % 256] ^= 0xffff;
            if (f == 8 || f == 35) {
                int arg = f == 8 ? ((256 + 500) << 10) | ((256 + 2) << 20) : (63 << 4);
                a.stampPlace(arg);
                b.stampPlace(arg);
            }
            CelerScreen target{panel[0][0], 1024, 1024, 9, 0, 1, nullptr, nullptr};
            a.begin(&target);
            for (int y = 0; y < 3; y++) a.row256(y, src[y], hashes);
            a.end();
            target.px = panel[1][0];
            b.invalidate();
            b.begin(&target);
            for (int y = 0; y < 3; y++) b.row(y, src[y]);
            b.end();
            if (memcmp(panel[0], panel[1], sizeof(panel[0]))) same = false;
        }
    }
    CHECK(same, "blocos de 32 pixels equivalem ao redesenho integral com escala e carimbos");
}

static void testSpriteBands()
{
    Snes* s = snes_init();
    snes_reset(s, true);
    Ppu* p = s->ppu;
    for (int i = 0; i < 256; i++) p->oam[i] = (uint16_t)(i * 1447);
    memset(p->highOam, 0x99, sizeof(p->highOam));
    memset(p->vram, 0x35, sizeof(p->vramData));
    bool same = true;
    for (int mode = 0; mode < 16; mode++) {
        p->objSize = mode & 7;
        p->objInterlace = mode >= 8;
        p->objPriority = true;
        p->oamAdr = (uint8_t)(mode * 23);
        ppu_indexSprites(p);
        int key = s_objKey;
        for (int y = 0; y < 239; y++) {
            auto draw = [&](int index) {
                s_objKey = index;
                p->timeOver = p->rangeOver = false;
                memset(p->objPixelBuffer, 0, 256);
                memset(p->objPriorityBuffer, 0, 256);
                ppu_evaluateSprites(p, y);
                return crc(p->objPixelBuffer, 256) ^ crc(p->objPriorityBuffer, 256) ^
                       (p->timeOver ? 1u : 0u) ^ (p->rangeOver ? 2u : 0u);
            };
            uint32_t ref = draw(-1);
            if (ref != draw(key)) same = false;
        }
    }
    s_objKey = -1;
    CHECK(same, "indice de sprites equivale a varredura da OAM, inclusive volta em Y e interlace");
    snes_free(s);
}

int main()
{
    testRom();
    testMirror();
    testIdle();
    testSplitMode1();
    testScreenBlocks();
    testSpriteBands();
    printf("snes_test: %d checks, %d falhas\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
