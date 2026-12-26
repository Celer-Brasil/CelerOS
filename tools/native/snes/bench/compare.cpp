// Core novo x golden do LakeSnes original. Uso: newh ROM FRAMES GOLD.txt [dumpdir]
// Sai 0 se todos os quadros (video e audio) batem.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef SNES_BENCH_SCREEN
#define CELER_HOST_TEST
#include "../../common/emu_screen.h"
// A referencia do LakeSnes termina antes da escala. Confere o compositor
// incremental contra uma expansao integral, fora do tempo do core.
static bool checkScreen(const uint16_t* src) {
  static emu::ScreenComposer composer;
  static uint16_t panel[600][1024], base[1024], mix[1024], col[257];
  static uint32_t hashes[224 * 8];
  static bool ready = false;
  if(!ready) {
    composer.init(nullptr, 0, 0, 0, 0, base, mix, col);
    ready = composer.setScale(256, 224, 686, 600);
  }
  CelerScreen target{panel[0], 1024, 1024, 600, 0, 1, nullptr, nullptr};
  if(!ready || !composer.begin(&target)) return false;
  for(int y = 0; y < 224; y++) composer.row256(y, src + y * 256, hashes);
  composer.end();
  uint16_t expected[1024] = {};
  int last = -1;
  for(int y = 0; y < 600; y++) {
    int sy = y * 224 / 600;
    if(sy != last) {
      int x = 169;
      for(int sx = 0; sx < 256; sx++) {
        int end = 169 + (sx + 1) * 686 / 256;
        while(x < end) expected[x++] = src[sy * 256 + sx];
      }
      last = sy;
    }
    if(memcmp(panel[y], expected, sizeof(expected))) return false;
  }
  return true;
}
#endif
#ifdef SNES_BENCH_THREADS
#include <thread>
#include <stdint.h>
// Reproduz o contrato forkFrame/joinFrame com uma tarefa real no host.
#define SNES_FORK(fn, arg) benchFork(fn, arg)
#define SNES_JOIN() worker.join()
#include "ppu.h"
static Ppu mirror;
static void* s_videoCopy = &mirror;
static uint32_t s_overlap;
static std::thread worker;
static bool benchFork(void (*fn)(void*), void* arg) {
  worker = std::thread(fn, arg);
  return true;
}
#endif
#include "SnesCore.cpp"

static uint32_t crc32b(const void* d, size_t n, uint32_t crc) {
  const uint8_t* p = (const uint8_t*) d; crc = ~crc;
  while(n--) { crc ^= *p++; for(int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1)); }
  return ~crc;
}
static uint16_t script(int f) {
  uint16_t b = 0;
  if((f >= 150 && f < 156) || (f >= 600 && f < 606) || (f >= 900 && f < 906) || (f >= 1200 && f < 1206) || (f >= 1420 && f < 1426)) b |= 1 << 3;
  if(f >= 1600) {
    b |= 1 << 7;
    if((f % 90) < 20) b |= 1;
    if((f % 240) > 200) b |= 1 << 1;
  }
  return b;
}
static void dump(const char* nm, const uint16_t* fb) {
  FILE* o = fopen(nm, "wb"); fprintf(o, "P6 256 224 255\n");
  for(int k = 0; k < 256 * 224; k++) { uint16_t q = fb[k]; fputc((q >> 11) << 3, o); fputc(((q >> 5) & 63) << 2, o); fputc((q & 31) << 3, o); }
  fclose(o);
}
int main(int c, char** v) {
  if(c < 3 || atoi(v[2]) <= 0) return 2;
  FILE* f = fopen(v[1], "rb"); if(!f) return 2;
  fseek(f, 0, 2); long n = ftell(f); fseek(f, 0, 0);
  uint8_t* b = (uint8_t*) malloc(n); if(fread(b, 1, n, f) != (size_t) n) return 2; fclose(f);
  int frames = atoi(v[2]);
  FILE* g = c > 3 ? fopen(v[3], "r") : NULL;
  if(c > 3 && !g) { perror(v[3]); return 2; }
  Snes* s = snes_init(); if(!snes_loadRom(s, b, n)) return 1;
  static uint8_t snapq[64 * 1024]; if(!getenv("SNES_NODEFER")) ppu_setSnapBuffer(s->ppu, snapq);
  alignas(4) static uint16_t fbs[256 * 239], fb[256 * 224]; static int16_t smp[2 * 800];
  snes_setFrameBuffer(s, fbs);
  int bad = 0, badA = 0, first = -1;
  const bool skip = getenv("SNES_SKIP") != NULL;
  int drawn = 0;
  double tot = 0;
  for(int i = 0; i < frames; i++) {
    s->ppu->renderOn = !skip || i % 3 == 0;
    if(s->ppu->renderOn) drawn++;
    uint16_t bt = script(i);
    for(int k = 0; k < 12; k++) snes_setButtonState(s, 1, k, (bt >> k) & 1);
    struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
    snes_runFrame(s); snes_setSamples(s, smp, 534);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    tot += (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
#ifdef SNES_BENCH_SCREEN
    if(s->ppu->renderOn && !checkScreen(fbs)) {
      fprintf(stderr, "Diferenca no painel ampliado no quadro %d\n", i);
      return 1;
    }
#endif
    for(int k = 0; k < 256 * 224; k++) fb[k] = (uint16_t) ((fbs[k] >> 8) | (fbs[k] << 8));
    uint32_t cv = crc32b(fb, sizeof(fb), 0), ca = crc32b(smp, 534 * 4, 0);
    if(g) {
      int gi; unsigned gv, ga;
      if(fscanf(g, "%d %x %x", &gi, &gv, &ga) != 3 || gi != i) {
        fprintf(stderr, "Referencia incompleta ou fora de ordem no quadro %d\n", i);
        return 2;
      }
      if(s->ppu->renderOn && gv != cv) { if(first < 0) { first = i; if(c > 4) { char nm[600]; snprintf(nm, sizeof nm, "%s/bad%05d.ppm", v[4], i); dump(nm, fb); } } bad++; }
      if(ga != ca) badA++;
    }
  }
  printf("%-70s %.3f ms/q  video %d/%d ruins (1o %d)  audio %d/%d\n", v[1], tot / frames, bad, drawn, first, badA, frames);
#ifdef SNES_BENCH_THREADS
  printf("Mascara de paralelismo %u\n", s_overlap);
#endif
  return (bad || badA) ? 1 : 0;
}
