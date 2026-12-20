// Incluido no smbcore.c preparado pelo build, junto aos helpers privados.
#include "common/celer_screen.h"

static u8 tables[] = {
#include "assets.inc"
};
static struct SMB_romdata rom;
static struct SMB_state game;
static struct SMB_pattern tiles[512];
static u8 pixels[240][256] __attribute__((aligned(4)));
static const u8 *colors;
static intptr_t recovery[5];
static bool ready;

void output_init(void *scratch);
void sound_write(void *unused, u16 addr, u8 data);
u32 output_finish(CelerScreen *screen, const u8 *frame);

void game_fail(void) {
    __builtin_longjmp(recovery, 1);
}

static void palette(void *unused, const u8 *indices) {
    (void)unused;
    colors = indices;
    memset(pixels, colors[16] & 63, sizeof(pixels));
}

static void draw(void *unused, const struct SMB_tile *t) {
    (void)unused;
    if (t->tileidx >= 512 || t->paletteidx >= 8 || t->x <= -8 || t->x >= 256 ||
        t->y <= -8 || t->y >= 240) return;
    const struct SMB_pattern *p = &tiles[t->tileidx];
    const u8 *pal = colors + t->paletteidx * 4;
    for (int y = 0; y < 8; y++) {
        if ((unsigned)(t->y + y) >= 240) continue;
        const u8 *row = p->pixel[t->flip_vert ? 7-y : y];
        u8 *out = pixels[t->y + y];
        for (int x = 0; x < 8; x++) {
            u8 v = row[t->flip_horz ? 7-x : x];
            if (v && (unsigned)(t->x + x) < 256) out[t->x + x] = pal[v] & 63;
        }
    }
}

// Comandos 0 = iniciar, 1 = quadro com tela, 2 = so logica e audio.
// O retorno de cada quadro e o numero de bytes PCM na scratch.
u32 core_smb(void *scratch, i32 cmd, uintptr_t arg) {
    if (__builtin_setjmp(recovery)) {
        ready = false;
        return 0;
    }
    if (!cmd) {
        ready = false;
        if (arg < 4 || !SMB_state_init(&game)) return 0;
        rom.loaded_rom_buffer = tables;
        rom.smb1_prg1_offset = 0x4000;
        rom.smb1_chr_offset = 0x8000;
        load_smb1_consts(&rom);
        decode_chrrom_patterns(tiles, tables + 0x8000, 512);
        game.opts.consts = &rom.consts;
        game.opts.which_game = GAME_SMB1;
        game.opts.apu_write_register = sound_write;
        output_init(scratch);
        ready = true;
        return 1;
    }
    if (!ready) return 0;
#ifdef CELER_HOST_TEST
    if (cmd == 5) {
        SMB_start_on_level(&game, arg >> 8, arg & 255);
        return 1;
    }
    if (cmd == 6) return (game.vars.WorldNumber + 1) * 256 + game.vars.LevelNumber + 1;
#endif
    if (cmd == 3) return game.vars.Player.x | ((u32)game.vars.Player.y << 16);
    if (cmd == 4) return game.vars.GamePauseStatus & 1;
    if (cmd != 1 && cmd != 2) return 0;
    CelerScreen *screen = cmd == 1 ? (CelerScreen *)arg : NULL;
    unsigned b = screen ? (unsigned)screen->arg : (unsigned)arg;
    struct SMB_buttons buttons = {.a=!!(b&1), .b=!!(b&2), .select=!!(b&4), .start=!!(b&8),
                                  .u=!!(b&16), .d=!!(b&32), .l=!!(b&64), .r=!!(b&128)};
    SMB_state_set_buttons(&game, &buttons);
    game.opts.update_palette = screen ? palette : NULL;
    game.opts.draw_tile = screen ? draw : NULL;
    if (!SMB_tick(&game)) return 0;
    return output_finish(screen, &pixels[0][0]);
}
