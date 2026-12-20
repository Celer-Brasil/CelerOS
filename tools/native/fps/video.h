#pragma once
#include "../common/celer_screen.h"
#include <string.h>

// O S31 compartilha o barramento de PSRAM com o painel RGB.
// Escrever linhas inteiras em sequencia, sem estado do coprocessador.
static inline void tripleRow(uint16_t *a,int stride,const uint16_t *line) {
    uint16_t *b=a+stride, *c=b+stride;
    memcpy(a,line,1600);
    memcpy(b,line,1600);
    memcpy(c,line,1600);
}

/** Tela indexada de 320 x 200 com correcao de proporcao para 800 x 600.
 *  A paleta e fixa, em RGB565 com bytes invertidos. */
__attribute__((noinline,optimize("O3"))) static int fps_present(CelerScreen *screen, const uint8_t *src, const uint16_t *palette) {
    static uint16_t line[800] __attribute__((aligned(16)));
    if (!screen || !src || !palette || screen->w!=800 || screen->h!=600 ||
        (!screen->put && (!screen->px || screen->stride<800))) return 0;
    static const uint8_t *shown;
    static uint16_t *last;
    int reuse=last==screen->px && !(screen->flags&2) && !(screen->arg&16384);
    last=(screen->flags&1) && !screen->put?screen->px:NULL;
    const uint8_t *previous=shown;
    shown=src;
    for(int y=0;y<200;++y,src+=320) {
        if(reuse && last) {
            const uint32_t *old=(const uint32_t*)(previous+320*y);
            const uint32_t *now=(const uint32_t*)src;
            unsigned i=0;
            while(i<80 && old[i]==now[i] && old[i+1]==now[i+1] &&
                  old[i+2]==now[i+2] && old[i+3]==now[i+3]) i+=4;
            if(i==80) continue;
        }
        uint32_t *d=(uint32_t*)line;
        for(int i=0;i<320;i+=4,d+=5) {
            uint32_t a=palette[src[i]],b=palette[src[i+1]];
            uint32_t c=palette[src[i+2]],e=palette[src[i+3]];
            d[0]=a|(a<<16);
            d[1]=b|(b<<16);
            d[2]=b|(c<<16);
            d[3]=c|(e<<16);
            d[4]=e|(e<<16);
        }
        if(screen->put) {
            for(int j=3*y;j<3*y+3;++j) screen->put(screen->putCtx,j,line);
        } else tripleRow(screen->px+3*y*screen->stride,screen->stride,line);
    }
    return 1;
}
