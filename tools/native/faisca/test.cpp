#define CELER_HOST_TEST
#include "faisca.cpp"
#include <cassert>
#include <png.h>
static int16_t samples[2048];
static uint16_t panel[600][1024];

static void png(const char* path, int w, int h) {
    static Byte rgb[H][W*3];
    for(int y=0;y<h;++y) for(int x=0;x<w;++x) {
        unsigned c=colors[frame[y][x]];
        for(int i=0;i<3;++i) rgb[y][3*x+i]=c>>(16-8*i);
    }
    png_image im={};
    im.version=PNG_IMAGE_VERSION;
    im.width=w; im.height=h; im.format=PNG_FORMAT_RGB;
    assert(png_image_write_to_file(&im,path,0,rgb,W*3,nullptr));
}
static void tick(int buttons,bool draw=false) {
    emu::NativeScreen screenTarget={&panel[0][192],1024,640,600,buttons,1,nullptr,nullptr};
    assert(core_faisca(samples,draw?1:2,draw?(uintptr_t)&screenTarget:buttons)==1470);
}

// Busca uma sequencia de comandos reais por salto. Reproduz o caminho escolhido
// pela entrada do blob e exige que cada fase termine sem perder vidas.
static void traverse() {
    for(int i=0;i<g.count-1;++i) {
        Game start=g;
        int best=-100000, delay=-1, hold=0, frames=0;
        for(int d=1;d<=85;++d) {
            g=start;
            for(int j=0;j<d;++j) advance(130);
            if(g.lives<start.lives || g.mode!=Play || g.x/Q>g.land[i].x+g.land[i].w+18) break;
            Game takeoff=g;
            for(int t=5;t<=35;t+=3) {
                g=takeoff;
                for(int k=0;k<70;++k) {
                    advance(k<t?131:130);
                    if(g.lives<start.lives || g.mode!=Play) break;
                    if(g.support==i+1) {
                        int score=10*(g.collected-start.collected)-absn(g.x/Q-g.land[i+1].x-34);
                        if(g.land[i+1].bot<0 || g.x/Q>g.land[i+1].bot+12) score+=200;
                        if(score>best) { best=score; delay=d; hold=t; frames=k+1; }
                        break;
                    }
                }
            }
        }
        g=start;
        if(delay<0) { fprintf(stderr,"sem rota na fase %d, salto %d (x=%d)\n",g.stage+1,i,g.x/Q); abort(); }
        for(int k=0;k<delay;++k) tick(130);
        for(int k=0;k<frames;++k) tick(k<hold?131:130,k%10==0);
        assert(g.support==i+1);
    }
    for(int j=0;j<120 && g.mode==Play;++j) tick(130,true);
    assert(g.mode==(g.stage==stages-1?Won:Clear));
    assert(g.checkpoint && g.lives>=3);
    printf("Ilha %d: %d quadros, %d cristais\n",g.stage+1,g.age,g.collected);
}
int main() {
    assert(core_faisca(samples,0,4)==1);
    tick(0,true);
    png("titulo.png",W,H);
    for(int j=0;j<64;++j) rect(0,j,64,1,32+j/16);
    fox(36,49,1,2,1); star(13,12,4,8); star(55,14,2,23);
    png("icon.png",64,64);
    tick(4); tick(0);
    assert(g.mode==Menu && g.stage==1);
    tick(64); tick(0);
    assert(g.stage==0);
    tick(8); tick(0); tick(8);
    assert(core_faisca(samples,4,0)==1);
    int x=g.x;
    tick(131,true);
    assert(g.x==x && g.mode==Pause);
    for(int i=0;i<735;++i) assert(!samples[i]);
    tick(4);
    assert(g.mode==Menu);
    tick(0); tick(8); tick(0);
    for(int n=0;n<3;++n) {
        for(int i=0;i<160 && g.lives==3-n;++i) tick(130);
        assert(g.lives==2-n);
    }
    assert(g.mode==Lost);
    tick(0); tick(8);
    for(int i=0;i<51;++i) tick(130);
    for(int i=0;i<13;++i) tick(131,true);
    png("salto.png",W,H);
    assert(samples[1] || samples[2]);
    assert(core_faisca(samples,0,4)==1);
    for(int i=0;i<stages;++i) {
        tick(0); tick(8);
        assert(g.mode==Play && g.stage==i);
        traverse();
    }
    tick(0); tick(8);
    assert(g.mode==Play && g.stage==0);
    puts("OK");
}
