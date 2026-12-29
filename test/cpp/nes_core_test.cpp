// Contratos do core NES (tools/native/nes) fora da APU: o que um jogo de
// NES espera do hardware e que a bancada do 4848 (SMB) nao exercita.
// Cada CHECK aqui fixa uma correcao da caca (ou um comportamento do
// hardware que nao pode regredir):
//   - ROM truncada (header declara mais PRG/CHR que o arquivo) e recusada,
//     sem leitura fora do buffer (era segfault no CRC32);
//   - RESET quente PRESERVA o PRG-RAM do cartucho (save de bateria);
//     o zero so acontece no power-on (load);
//   - mascara da coluna esquerda ($2001 bits 1/2): fundo e sprites escondidos
//     nos 8 primeiros pixels quando os bits valem 0;
//   - sprite overflow ($2002 bit 5) so sobe quando um 9o sprite esta na
//     linha (com exatamente 8, nao sobe);
//   - mappers 2/3 mascaram o banco pelo tamanho da ROM (banco maior que o
//     cartucho nao le fora do PRG/CHR).
//
// g++ -std=c++17 -Wall -Wextra -DCELER_HOST_TEST -Itools/native/nes
//     -o nes_core_test test/cpp/nes_core_test.cpp tools/native/nes/NesCore.cpp
//     tools/native/nes/Nes.cpp && ./nes_core_test
#include "Nes.h"
#include "../../main/Runtime/NativeVideo.h"
#include "../../tools/native/common/emu_screen.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int g_fail = 0;

#define CHECK(cond, msg)                                                                       \
    do                                                                                         \
    {                                                                                          \
        if (cond) { printf("OK: %s\n", msg); }                                                 \
        else { printf("FALHA: %s\n", msg); g_fail++; }                                         \
    } while (0)

// iNES: 16 bytes de header + PRG + CHR (byte8 = 1: 8 KB de PRG-RAM)
std::vector<uint8_t> makeRom(uint8_t prgBanks, uint8_t chrBanks, uint8_t byte6, uint8_t byte7,
                             uint32_t prgBytes, uint32_t chrBytes)
{
    uint8_t h[16] = {'N', 'E', 'S', 0x1A, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    h[4] = prgBanks;
    h[5] = chrBanks;
    h[6] = byte6;
    h[7] = byte7;
    h[8] = 1;
    std::vector<uint8_t> rom;
    rom.insert(rom.end(), h, h + 16);
    rom.resize(rom.size() + prgBytes, 0xEA);  // NOPs no PRG
    rom.resize(rom.size() + chrBytes, 0x00);
    return rom;
}

// Escrita de registrador da PPU (o bus mascara $2000-$2007 antes de chamar o
// objeto; direto no objeto o endereco ja vai 0..7)
void regWrite(Ppu2C02& ppu, uint16_t reg, uint8_t v) { ppu.cpuWrite(reg & 7, v); }
uint8_t regRead(Ppu2C02& ppu, uint16_t reg) { return ppu.cpuRead(reg & 7); }

// $2006/$2007: aponta v e escreve um byte no espaco da PPU
void ppuAddrWrite(Ppu2C02& ppu, uint16_t addr, uint8_t v)
{
    regWrite(ppu, 0x2006, (uint8_t)(addr >> 8));
    regWrite(ppu, 0x2006, (uint8_t)addr);
    regWrite(ppu, 0x2007, v);
}

}  // namespace

// A ROM truncada e recusada sem ler fora do arquivo (bancada do executor: o
// CRC32 lia number_PRG_banks * 16K alem do fim e segfaultava no host; no
// blob seria leitura de PSRAM alheia depois do bloco da scratch)
int testTruncatedRom()
{
    // header declara 8 bancos PRG (128 KB), arquivo so tem 2 + 8 KB CHR
    std::vector<uint8_t> rom = makeRom(8, 1, 0x00, 0x00, 32 * 1024, 8 * 1024);
    nes::Nes n;
    const char* err = nullptr;
    bool ok = n.load(rom.data(), (uint32_t)rom.size(), nullptr, nullptr, &err);
    printf("  (truncada: declara 128K PRG, tem 32K) load=%d err=%s\n", ok ? 1 : 0, err ? err : "-");
    CHECK(!ok, "ROM truncada e recusada");
    return 0;
}

// Decode do mapper: iNES e NES 2.0 poem o nibble alto nos bits 4-7 do byte 7
int testMapperDecode()
{
    {
        std::vector<uint8_t> rom = makeRom(32, 0, 0x50, 0x40, 32 * 16384, 0);  // iNES 0x45
        nes::Nes n;
        uint8_t mapper = 0;
        n.load(rom.data(), (uint32_t)rom.size(), nullptr, &mapper, nullptr);
        CHECK(mapper == 69, "mapper 69 no iNES (byte7 = 0x40)");
    }
    {
        std::vector<uint8_t> rom = makeRom(32, 0, 0x50, 0x48, 32 * 16384, 0);  // NES 2.0
        nes::Nes n;
        uint8_t mapper = 0;
        n.load(rom.data(), (uint32_t)rom.size(), nullptr, &mapper, nullptr);
        CHECK(mapper == 69, "mapper 69 no NES 2.0 (byte7 = 0x48)");
    }
    {
        // NES 2.0 com mapper 1 (nibble alto 0): o marcador 0x08 nao pode
        // vazar para o numero do mapper
        std::vector<uint8_t> rom = makeRom(2, 1, 0x10, 0x08, 2 * 16384, 8 * 1024);
        nes::Nes n;
        uint8_t mapper = 0;
        bool ok = n.load(rom.data(), (uint32_t)rom.size(), nullptr, &mapper, nullptr);
        CHECK(ok && mapper == 1, "NES 2.0 com mapper baixo (byte7 = 0x08)");
    }
    return 0;
}

// RESET quente preserva o PRG-RAM (save de bateria em $6000-$7FFF)
int testBatteryReset()
{
    std::vector<uint8_t> rom = makeRom(2, 1, 0x10, 0x00, 2 * 16384, 8 * 1024);  // mapper 1
    nes::Nes n;
    CHECK(n.load(rom.data(), (uint32_t)rom.size(), nullptr, nullptr, nullptr), "load mapper 1");
    CHECK(n.openScreen(), "openScreen");
    n.reset();  // monta as tabelas de pagina (fluxo do CORE_LOAD)
    n.cpu.bus.cpuWrite(0x6000, 0xAB);
    n.reset();
    uint8_t v = n.cpu.bus.cpuRead(0x6000);
    printf("  ($6000 apos RESET) = 0x%02X\n", v);
    CHECK(v == 0xAB, "PRG-RAM preservado no RESET quente");
    return 0;
}

// Mascara da coluna esquerda ($2001 bit1: fundo; bit2: sprites)
int testLeftColumnMask()
{
    std::vector<uint8_t> rom = makeRom(2, 1, 0x00, 0x00, 2 * 16384, 8 * 1024);  // mapper 0
    nes::Nes n;
    CHECK(n.load(rom.data(), (uint32_t)rom.size(), nullptr, nullptr, nullptr), "load mapper 0");
    CHECK(n.openScreen(), "openScreen");
    n.reset();
    Ppu2C02& ppu = n.cpu.bus.ppu;

    // CHR: tile 1 com todos os pixels = cor 3 (lo = hi = 0xFF)
    memset(rom.data() + 16 + 2 * 16384 + 16, 0xFF, 16);

    // paleta: $3F00 = backdrop (0x00), $3F03 = cor 3 (0x30)
    ppuAddrWrite(ppu, 0x3F00, 0x00);
    ppuAddrWrite(ppu, 0x3F03, 0x30);
    // nametable: linha 0, tiles 0..1 = tile 1 (sem transparencia)
    ppuAddrWrite(ppu, 0x2000, 0x01);
    ppuAddrWrite(ppu, 0x2001, 0x01);
    // t -> $2000, scroll fino 0 (depois das escritas de nametable)
    regWrite(ppu, 0x2006, 0x20);
    regWrite(ppu, 0x2006, 0x00);
    regWrite(ppu, 0x2005, 0x00);
    regWrite(ppu, 0x2005, 0x00);

    // fundo ligado, coluna esquerda cortada: $2001 = 0b00001000
    regWrite(ppu, 0x2001, 0x08);
    ppu.renderScanline(0);
    printf("  (bit1=0) px[0]=0x%02X px[7]=0x%02X px[8]=0x%02X\n", ppu.ptr_buffer[0],
           ppu.ptr_buffer[7], ppu.ptr_buffer[8]);
    CHECK(ppu.ptr_buffer[0] == 0x00 && ppu.ptr_buffer[7] == 0x00,
          "coluna esquerda = backdrop quando bit1 de $2001 = 0");
    CHECK(ppu.ptr_buffer[8] == 0x30, "resto da linha com o tile");

    // coluna esquerda mostrada: $2001 = 0b00001010
    regWrite(ppu, 0x2001, 0x0A);
    ppu.renderScanline(0);
    CHECK(ppu.ptr_buffer[0] == 0x30, "coluna esquerda com tile quando bit1 de $2001 = 1");

    // sprite na coluna esquerda com bit2 = 0: nao desenha nem marca hit
    uint8_t* o = ppu.ptr_sprite;
    o[0] = 4;  // y (linha 5)
    o[1] = 1;  // tile 1 (cor 3)
    o[2] = 0;  // attribute: frente, sem flip
    o[3] = 0;  // x = 0: invade a coluna cortada
    ppu.clearVBlank();
    regWrite(ppu, 0x2001, 0x18);  // fundo + sprite, colunas cortadas (bits 1/2 = 0)
    ppu.renderScanline(5);
    printf("  (bit2=0, sprite x=0) px[0]=0x%02X px[7]=0x%02X px[8]=0x%02X\n", ppu.ptr_buffer[0],
           ppu.ptr_buffer[7], ppu.ptr_buffer[8]);
    CHECK(ppu.ptr_buffer[0] == 0x00 && ppu.ptr_buffer[7] == 0x00 && ppu.ptr_buffer[8] == 0x30,
          "sprite nao pinta a coluna esquerda quando bit2 de $2001 = 0");
    return 0;
}

// Sprite overflow: o flag ($2002 bit 5) so sobe com um 9o sprite na linha
int testSpriteOverflow()
{
    std::vector<uint8_t> rom = makeRom(2, 1, 0x00, 0x00, 2 * 16384, 8 * 1024);  // mapper 0
    nes::Nes n;
    CHECK(n.load(rom.data(), (uint32_t)rom.size(), nullptr, nullptr, nullptr), "load mapper 0");
    CHECK(n.openScreen(), "openScreen");
    n.reset();
    Ppu2C02& ppu = n.cpu.bus.ppu;
    memset(rom.data() + 16 + 2 * 16384 + 16, 0xFF, 16);  // tile 1 nao transparente

    // OAM fora da tela (y = 0xF8), como os jogos preenchem
    for (int i = 0; i < 64; i++) ppu.ptr_sprite[i * 4] = 0xF8;
    for (int i = 0; i < 8; i++)
    {
        uint8_t* o = ppu.ptr_sprite + i * 4;
        o[0] = 4;  // sprite_y = 5
        o[1] = 1;
        o[2] = 0;
        o[3] = (uint8_t)(10 + i * 8);
    }
    regWrite(ppu, 0x2000, 0x00);  // sprites 8x8 na tabela $0000
    regWrite(ppu, 0x2001, 0x10);  // sprites ligados
    ppu.renderScanline(5);
    uint8_t st = regRead(ppu, 0x2002);
    printf("  (8 sprites na linha) overflow = %d\n", (st >> 5) & 1);
    CHECK(((st >> 5) & 1) == 0, "8 sprites nao setam overflow");

    uint8_t* o = ppu.ptr_sprite + 8 * 4;
    o[0] = 4;
    o[1] = 1;
    o[2] = 0;
    o[3] = 90;
    ppu.clearVBlank();
    ppu.renderScanline(5);
    st = regRead(ppu, 0x2002);
    printf("  (9 sprites na linha) overflow = %d\n", (st >> 5) & 1);
    CHECK(((st >> 5) & 1) == 1, "9 sprites setam overflow");
    return 0;
}

// Mappers 2/3 mascaram o banco pelo tamanho da ROM
int testBankMask()
{
    {
        // CNROM com 8 bancos de CHR: banco 7 (o & 0x03 antigo limitava a 4)
        std::vector<uint8_t> rom = makeRom(4, 8, 0x30, 0x00, 4 * 16384, 8 * 8192);  // mapper 3
        nes::Nes n;
        CHECK(n.load(rom.data(), (uint32_t)rom.size(), nullptr, nullptr, nullptr), "load mapper 3");
        CHECK(n.openScreen(), "openScreen");
        n.reset();
        memset(rom.data() + 16 + 4 * 16384 + 7 * 8192, 0x33, 32);
        n.cpu.bus.cpuWrite(0x8000, 7);  // seleciona banco 7
        Ppu2C02& ppu = n.cpu.bus.ppu;
        regWrite(ppu, 0x2006, 0x00);
        regWrite(ppu, 0x2006, 0x10);          // tile 1, row 0
        regRead(ppu, 0x2007);                 // $2007 le bufferizado: 1a devolve lixo
        uint8_t v = regRead(ppu, 0x2007);
        printf("  (banco CHR 7) tile 1 lo[0] = 0x%02X\n", v);
        CHECK(v == 0x33, "mapper 3 enxerga bancos de CHR acima de 4");
    }
    {
        // UNROM com 8 bancos de PRG: banco 7 (o & 0x0F deixava, mas com 4
        // bancos escolheria fora do cartucho)
        std::vector<uint8_t> rom = makeRom(4, 0, 0x20, 0x00, 4 * 16384, 0);  // mapper 2, CHR-RAM
        nes::Nes n;
        CHECK(n.load(rom.data(), (uint32_t)rom.size(), nullptr, nullptr, nullptr), "load mapper 2");
        CHECK(n.openScreen(), "openScreen");
        n.reset();
        memset(rom.data() + 16 + 3 * 16384, 0x5A, 32);  // marca o banco 3 (ultimo)
        n.cpu.bus.cpuWrite(0x8000, 3);
        uint8_t v = n.cpu.bus.cpuRead(0x8000);
        printf("  (banco PRG 3) $8000 = 0x%02X\n", v);
        CHECK(v == 0x5A, "mapper 2 troca para o banco pedido");
    }
    return 0;
}

// A casca do Anemoia usa a duracao do PCM como relogio. Uma ROM de
// teste com JMP $8000 e os tres vetores em $8000 dispensa o cartucho real.
static void testFrameAudioClock()
{
    auto rom = makeRom(2, 1, 0, 0, 32768, 8192);
    uint8_t* prg = rom.data() + 16;
    prg[0] = 0x4C; prg[1] = 0; prg[2] = 0x80;
    for (int i = 32762; i < 32768; i += 2) {
        prg[i] = 0;
        prg[i + 1] = 0x80;
    }
    static size_t samples;
    size_t full = 0;
    for (int period : {1, 2, 3}) {
        nes::Nes n;
        if (!n.load(rom.data(), rom.size(), nullptr, nullptr, nullptr) || !n.openScreen()) {
            CHECK(false, "iniciar ROM de teste do relogio");
            return;
        }
        n.setAudioSink([](const uint8_t*, uint32_t bytes) { samples += bytes / 2; });
        n.reset();
        samples = 0;
        bool regular = true;
        for (int i = 0; i < 600; i++) {
            const size_t before = samples;
            n.frame(0, i % period == 0);
            regular &= samples - before == 733 || samples - before == 734;
        }
        CHECK(regular, "PCM sem oscilacao de um bloco entre quadros");
        CHECK(n.cpu.PC == 0x8000 && n.cpu.cycles == 2, "fase do JMP apos 8 ciclos de reset");
        if (period == 1) full = samples;
        printf("  (desenha 1/%d) %zu amostras em 600 quadros\n", period, samples);
        CHECK(samples == full, "pular o desenho preserva a duracao do audio");
        CHECK(samples == 440282, "600 quadros NTSC a 44,1 kHz (~60,10 fps)");

        // NMI troca o PC na fronteira da linha 241 e retorna ao JMP.
        prg[0x10] = 0xE6; prg[0x11] = 0; prg[0x12] = 0x40;  // INC $00, RTI
        prg[32762] = 0x10;
        regWrite(n.cpu.bus.ppu, 0x2000, 0x80);
        n.frame(0, true);
        CHECK(n.cpu.bus.RAM[0] == 1 && n.cpu.PC == 0x8000, "NMI interrompe a espera e retorna");
        prg[32762] = 0;
    }
}

// Compara a saida direta com os blocos RGB565 reescalados do zero.
// Exercita a PPU real, inclusive scroll fino, enfase e DMA de sprites.
static void testDirectVideo()
{
    auto rom = makeRom(2, 1, 0, 0, 32768, 8192);
    for (int i = 0; i < 8192; i++) rom[16 + 32768 + i] = (i * 57) ^ (i >> 5);
    nes::Nes n;
    if (!n.load(rom.data(), rom.size()) || !n.openScreen()) {
        CHECK(false, "iniciar ROM de video");
        return;
    }
    n.reset();
    n.setByteSwap(true);
    auto& ppu = n.cpu.bus.ppu;
    for (int i = 0; i < 32; i++) ppuAddrWrite(ppu, 0x3F00 + i, i * 11);
    for (int i = 0; i < 256; i++) n.cpu.bus.RAM[512 + i] = i * 43;
    n.cpu.OAM_DMA(0x0A);
    CHECK(!memcmp(ppu.ptr_sprite, n.cpu.bus.RAM + 512, 256), "DMA respeita o espelho da RAM");
    regWrite(ppu, 0x2006, 0x20);
    regWrite(ppu, 0x2006, 0);
    static emu::ScreenComposer direct;
    emu::ScreenComposer ref;
    alignas(4) uint16_t base[2][1024], mix[2][1024], col[2][321];
    alignas(4) uint8_t scratch[4096] = {};
    memset(scratch + 512, 0x7F, 512);
    direct.init(scratch, 0, 512, 1024, 3072, base[0], mix[0], col[0]);
    ref.init(scratch, 0, 512, 1024, 3072, base[1], mix[1], col[1]);
    CHECK(direct.stampMake(0, 16, 16) && ref.stampMake(0, 16, 16), "overlay translucido");
    for (int width : {240, 256, 384, 410, 480, 512, 640, 686, 768, 800, 1024}) {
        const int w = width >= 512 || width == 384 ? 1024 : width, stride = w + 2;
        std::vector<uint16_t> a(stride * 20, 0xABCD), b = a;
        emu::NativeScreen target{a.data(), stride, w, 20, 0, 1, nullptr, nullptr};
        direct.setScale(256, 8, width, 18);
        ref.setScale(256, 8, width, 18);
        bool equal = true;
        for (int f = 0; f < 12; f++) {
            const int x = (w - width) / 2 - 5 + (f == 10 ? 13 : 0);
            const int slot = f == 11 ? 63 << 4 : ((x + 256) << 10) | (258 << 20);
            direct.stampPlace(slot);
            ref.stampPlace(slot);
            auto render = [&] {
                regWrite(ppu, 0x2005, f < 8 ? f : 7);
                regWrite(ppu, 0x2005, 0);
                regWrite(ppu, 0x2001, f < 8 ? 0x1E : 0xBE);
                for (int y = 0; y < 8; y++) ppu.renderScanline(y);
            };
            target.px = a.data();
            direct.begin(&target);
            n.setIndexedSink([](int y, const uint8_t* src, const uint16_t* pal, int emphasis) {
                direct.rowIndexed(y, src, pal, emphasis);
            });
            render();
            direct.end();

            target.px = b.data();
            ref.invalidate();
            ref.begin(&target);
            n.setChunkSink([](void* ctx, const uint16_t* rows, int y, int count) {
                auto& sc = *static_cast<emu::ScreenComposer*>(ctx);
                for (int i = 0; i < count; i++) sc.row(y + i, rows + i * 256);
            }, &ref);
            render();
            ref.end();
            equal &= a == b;
        }
        printf("  (largura %d) ", width);
        CHECK(equal, "video direto == referencia RGB565 com controles");
    }
}

// O canal DMC le o cartucho e ocupa ciclos da CPU. Compara o lote com
// clock() individual, inclusive o bloco parcial entregue no fim.
static void testDmc()
{
    auto rom = makeRom(2, 1, 0, 0, 32768, 8192);
    static std::vector<uint8_t> pcm;
    std::vector<uint8_t> ref;
    int cycles = 0;
    for (bool batch : {false, true}) {
        nes::Nes n;
        if (!n.load(rom.data(), rom.size())) {
            CHECK(false, "iniciar ROM para DMC");
            return;
        }
        n.reset();
        pcm.clear();
        n.setAudioSink([](const uint8_t* p, uint32_t len) { pcm.insert(pcm.end(), p, p + len); });
        auto& apu = n.cpu.apu;
        apu.cpuWrite(0x4010, 0x4F);
        apu.cpuWrite(0x4012, 0);
        apu.cpuWrite(0x4013, 2);
        apu.cpuWrite(0x4015, 0x10);
        if (batch) apu.clockN(60000);
        else for (int i = 0; i < 60000; i++) apu.clock();
        apu.flushAudio();
        if (!batch) {
            ref = pcm;
            cycles = n.cpu.cycles;
        } else {
            CHECK(cycles > 8 && n.cpu.cycles == cycles, "DMC em lote preserva ciclos de DMA");
            CHECK(!pcm.empty() && pcm == ref, "DMC em lote preserva o PCM");
        }
    }
}

static void testSwapOverlay()
{
    NativeVideo::Overlay<2> overlay;
    uint16_t canvas[7*4] = {}, pages[2][8*4] = {};
    for (int i = 0; i < 28; ++i) canvas[i] = i + 1;
    celer::DirtyRect view{1, 1, 4, 2};
    bool expectRetained = false;
    auto check = [&](int page, const celer::ClippedRect* boxes = nullptr, int n = 0) {
        auto* dst = pages[page];
        for (int y = view.t; y <= view.b; ++y)
            for (int x = view.l; x <= view.r; ++x) dst[y*8+x] = 123;
        if (overlay.compose(dst, 8, canvas, 7, 6, 4, view, boxes, n) != expectRetained) return false;
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 8; ++x) {
                bool inside = y >= view.t && y <= view.b && x >= view.l && x <= view.r;
                if (dst[y*8+x] != (x >= 6 ? 0 : inside ? 123 : canvas[y*7+x])) return false;
            }
        }
        return true;
    };
    CHECK(check(0) && check(1), "SWP1 preserva a cena e o padding dos dois buffers");
    const celer::ClippedRect edits[] = {{0,1,5,1}, {1,3,1,3}};
    canvas[7] = 42; canvas[12] = 71; canvas[22] = 99;
    expectRetained = true;
    CHECK(check(0, edits, 2) && check(1) && check(0), "SWP1 repete o HUD no buffer seguinte");
    expectRetained = false;
    view = {2, 1, 2, 2};
    CHECK(check(1) && check(0), "SWP1 restaura as faixas ao reduzir a cena");
    overlay.reset();
    canvas[0] = 555;
    CHECK(check(1) && check(0), "SWP1 invalida a moldura ao sair do modo de troca");
}

static void testNativeVideo()
{
    using namespace NativeVideo;
    CelerVideoOp op{CELER_VIDEO_COPY, 8, 16, 128, 64, 64, 160, 128, 64, 0};
    const size_t bytes = 64 + 2 * 160 * 64;
    CHECK(valid(op, 136, 80, bytes) && !valid(op, 135, 80, bytes) &&
          !valid(op, 136, 79, bytes) && !valid(op, 136, 80, bytes - 1),
          "DMA2D respeita retangulo e padding da ultima linha");
    CelerVideoOp zoom{CELER_VIDEO_SCALE2, 0, 0, 1024, 600, 64, 512, 512, 300, 0};
    CHECK(valid(zoom,1024,600,307264) && !valid(zoom,1024,600,307263) &&
          !valid(zoom,1023,600,307264), "PPA exige origem e destino completos");
    zoom.h--;
    CHECK(!valid(zoom,1024,600,307264), "PPA somente 2x nos dois eixos");
    op.srcOffset = 0xffffffc0u;
    CHECK(!valid(op, 136, 80, bytes), "offset da origem nao da a volta");
    op.srcOffset = 63;
    CHECK(!valid(op, 136, 80, bytes), "origem desalinhada recusada");
    op.srcOffset = 64;
    op.w = 256;
    CHECK(!valid(op, 300, 80, bytes), "copia nao redimensiona");
    op.w = 128;
    op.op = CELER_VIDEO_FILL | CELER_VIDEO_COPY;
    CHECK(!valid(op, 300, 80, bytes), "recusa operacoes combinadas");
    op.op = CELER_VIDEO_COPY;
    op.srcStride = 127;
    CHECK(!valid(op, 300, 80, bytes), "stride menor que a largura");
    op.op = CELER_VIDEO_FILL;
    CHECK(valid(op, 300, 80, 0), "fill dispensa origem");
    CHECK(!rowsValid(1, UINT32_MAX, 600) && !rowsValid(UINT32_MAX, 1, 600) &&
          rowsValid(0, 0, 600) && rowsValid(599, 1, 600), "faixa de writeback limitada");

    alignas(4) uint16_t fb[8][8] = {}, base[8], mix[8], col[9], pix[4][4] = {};
    CelerVideo video{sizeof(CelerVideo), 0, nullptr, nullptr, 0, 8};
    CelerScreen screen{fb[0], 8, 8, 8, 0, 1, nullptr, &video};
    celer_video_rows(&screen, 0, 0);
    CHECK(!celer_video(&screen) && video.rowCount == 8, "ABI antiga ignora putCtx");
    screen.flags |= CELER_SCREEN_VIDEO;
    CHECK(celer_video(&screen) && !celer_video_ext(&screen), "VID1 anterior ao sufixo");
    emu::ScreenComposer sc;
    sc.init(nullptr, 0, 0, 0, 0, base, mix, col);
    sc.setScale(4, 4, 8, 8);
    auto frame = [&] {
        sc.begin(&screen);
        for (int i = 0; i < 4; ++i) sc.row(i, pix[i]);
        sc.end();
    };
    frame();
    CHECK(!video.firstRow && video.rowCount == 8, "primeira pintura completa");
    frame();
    CHECK(!video.rowCount, "quadro estatico dispensa writeback");
    pix[2][0] = 0xcdef;
    frame();
    CHECK(video.firstRow == 4 && video.rowCount == 2 && fb[5][1] == 0xcdef, "so as linhas escaladas mudaram");
    screen.flags |= 2;
    frame();
    CHECK(!video.firstRow && video.rowCount == 8, "repintura apos o sistema tocar o painel");
}

int main()
{
    testSwapOverlay();
    testNativeVideo();
    testFrameAudioClock();
    testDirectVideo();
    testDmc();
    testMapperDecode();
    testTruncatedRom();
    testBatteryReset();
    testLeftColumnMask();
    testSpriteOverflow();
    testBankMask();
    if (g_fail)
    {
        printf("\n%s (%d falhas)\n", "FALHAS", g_fail);
        return 1;
    }
    printf("\nOK: contratos do core NES\n");
    return 0;
}
