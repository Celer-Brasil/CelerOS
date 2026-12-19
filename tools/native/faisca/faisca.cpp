// Faisca - jogo nativo da Guition S31, 60 passos/s, PCM mono de 44100 Hz.
#ifndef CELER_HOST_TEST
#define EMU_BLOB 1
#define CORE_ARENA_BYTES 1024
#include "../runtime.c"
#endif
#include "../common/emu_screen.h"

namespace {
using Byte = uint8_t;
constexpr int W = 256, H = 240, Q = 256;
alignas(4) Byte frame[H][W];
emu::ScreenComposer screen;
uint16_t base[1024], mix[1024], col[257], pal[64];
enum Mode { Menu, Play, Pause, Clear, Lost, Won };
struct Island {
    int x, y, w, bot, dir;
    unsigned gems;
};
struct Game {
    Mode mode;
    int stage, lives, count, collected, saved, checkpoint, cam;
    int x, y, vx, vy, facing, grace, jump, force, fall, support, last, invul;
    int age, anim, fx, note, burst, bx, by;
    unsigned wave, bass, lead;
    Island land[28];
} g;

// Uma letra por ilha. Cada degrau sobe 16 pixels e maiuscula tem sentinela.
constexpr char routes[][29] = {
    "aabBcbabCcbAbcba", "abbCdcbAabCdcBaab", "bcaBcdDeccBaBcDcb",
    "aBcdeDcBbcAabBcDcb", "cDbCaBcdEdbCaBccDe",
    "abCdbEcBcaBcdDeCdCba", "abCdEcDcbAaBcDeCcDeCba",
    "aBcDeCdEcBaBcdEcDeDbCaBa"
};
constexpr char names[][15] = {"BRISA", "MIRANTE", "ALVORADA", "DUNAS",
                               "LAGOA", "AURORA", "NEBLINA", "ZENITE"};
constexpr int stages = sizeof(routes)/sizeof(routes[0]);
int absn(int v) { return v < 0 ? -v : v; }
int min2(int a, int b) { return a < b ? a : b; }
int max2(int a, int b) { return a > b ? a : b; }
int tri(int v, int h) { return absn(v % (h * 2) - h); }
void chime(int hz, int duration) { g.note = hz; g.fx = duration; g.wave = 0; }
void sparks(int x, int y) { g.burst = 15; g.bx = x; g.by = y; }
void spawn(bool respawn) {
    const Island& p = g.land[g.checkpoint];
    g.x = (p.x + 24) * Q;
    g.y = p.y * Q;
    g.facing = 1;
    g.support = g.checkpoint;
    g.vx = g.vy = g.jump = g.burst = 0;
    g.force = g.fall = 112;
    g.grace = 0;
    g.cam = max2(0, g.x / Q - 68);
    g.invul = respawn ? 75 : 0;
}
void level(int stage) {
    g.stage = stage;
    g.age = g.collected = g.count = g.checkpoint = 0;
    int x = 0;
    for (int i = 0; routes[stage][i]; ++i) {
        char c = routes[stage][i];
        bool enemy = c < 'a';
        int height = (enemy ? c - 'A' : c - 'a') * 16;
        int w = !i ? 132 : !routes[stage][i+1] ? 144 : 72 + ((stage*3+i*5)%4)*16;
        g.land[i] = {x, 198-height, w, enemy ? x+w/2+16 : -1, -1, 7};
        g.count++;
        x += w + 22 + (stage*7 + i*13) % (14 + 3*stage);
    }
    spawn(false);
}
void damage() {
    chime(135, 20);
    if (--g.lives <= 0) g.mode = Lost;
    else spawn(true);
}
void advance(int buttons) {
    int press = buttons & ~g.last;
    g.last = buttons;
    if (g.mode != Pause) ++g.anim;
    if (g.mode == Menu || g.mode == Won || g.mode == Lost) {
        if (press & (4|64|128)) {
            level((g.stage + ((press & 64) ? stages-1 : 1)) % stages);
            g.mode = Menu;
            chime(620, 7);
        }
        if (press & (8|1)) {
            g.saved = 0;
            g.lives = 3;
            level(g.mode == Won ? 0 : g.stage);
            g.mode = Play;
            chime(880, 14);
        }
        return;
    }
    if (g.mode == Clear) {
        if (press & (8|1)) {
            g.saved += g.collected;
            level(g.stage + 1);
            g.mode = Play;
        }
        return;
    }
    if (press & 8) {
        g.mode = g.mode == Play ? Pause : Play;
        return;
    }
    if (g.mode == Pause) {
        if (press & 4) { g.mode = Menu; level(g.stage); }
        return;
    }
    ++g.age;
    if (g.invul) --g.invul;
    if (g.burst) --g.burst;
    int dir = !!(buttons & 128) - !!(buttons & 64);
    if (dir) g.facing = dir;
    // Mesmas velocidades de caminhada e corrida do port. Fracao em 1/256 px.
    int limit = (buttons & 2) ? 640 : 384;
    int accel = (buttons & 2) ? 14 : 10;
    if (dir * g.vx < 0) accel *= 2;
    int target = dir * limit;
    if (dir || g.support >= 0) g.vx += max2(-accel, min2(accel, target - g.vx));
    if (g.support >= 0) g.grace = 6;
    else if (g.grace) --g.grace;
    if (press & 1) g.jump = 7;
    else if (g.jump) --g.jump;
    if (g.jump && g.grace) {
        int speed = absn(g.vx);
        g.vy = (speed >= 400 ? -5 : -4) * Q;
        g.force = speed >= 400 ? 40 : speed >= 256 ? 30 : 32;
        g.fall = speed >= 400 ? 144 : speed >= 256 ? 96 : 112;
        g.jump = g.grace = 0;
        chime(435, 11);
    }
    g.x = max2(8*Q, min2(g.x+g.vx, (g.land[g.count-1].x+124)*Q));
    int x = g.x/Q, old = g.y;
    g.y += g.vy;
    if (!(buttons & 1) || g.vy >= 0) g.force = g.fall;
    g.vy = min2(5*Q, g.vy + g.force);
    g.support = -1;
    for (int i = 0; i < g.count; ++i) {
        Island& p = g.land[i];
        if (p.bot >= 0 && !(g.age & 1)) {
            p.bot += p.dir;
            if (p.bot <= p.x+p.w/2-16 || p.bot >= p.x+p.w/2+16) p.dir = -p.dir;
        }
        if (x < p.x-5 || x >= p.x+p.w+5) continue;
        if (old <= p.y*Q && g.y >= p.y*Q) {
            g.support = i;
            g.y = p.y*Q;
            g.vy = 0;
            if (i >= g.count/2 && !g.checkpoint) {
                g.checkpoint = g.count/2;
                chime(1060, 20);
            }
        }
        int feet = g.y / Q;
        for (int k = 0; k < 3; ++k) {
            int cx = p.x+p.w/2+(k-1)*17, cy = p.y-26-(k==1 ? 8 : 0);
            if ((p.gems & (1u<<k)) && absn(x-cx)<11 && absn(feet-10-cy)<15) {
                p.gems &= ~(1u<<k);
                if (++g.collected % 30 == 0) g.lives = min2(9, g.lives+1);
                sparks(cx,cy);
                chime(880+k*150, 8);
            }
        }
        if (p.bot >= 0 && absn(p.bot-x)<12 && feet>p.y-15 && feet<p.y+15) {
            if (old <= (p.y-12)*Q && g.vy >= 0) {
                p.bot = -1;
                g.vy = -3*Q;
                g.force = 44;
                g.grace = 0;
                sparks(x,feet);
                chime(260, 9);
            } else if (!g.invul) { damage(); return; }
        }
    }
    if (g.y > 260*Q) { damage(); return; }
    g.cam = max2(0, min2(g.land[g.count-1].x + 144 - W,
                          min2(x-68, max2(g.cam, x-103))));
    if (g.support == g.count-1 && x >= g.land[g.count-1].x+84) {
        g.mode = g.stage+1 == stages ? Won : Clear;
        chime(1240,28);
    }
}

// Tres osciladores, sem carregar bancos de amostras.
void audio(int16_t* dst) {
    static constexpr int tune[] = {659,0,784,880,0,988,880,784,587,0,740,880,0,740,659,494,
                                   523,659,784,0,1047,988,784,659,587,740,880,988,1175,0,880,0};
    static constexpr int low[] = {165,196,147,185,131,165,147,220};
    int beat = g.anim / 10, pitch = tune[(beat+8*(g.stage%4))%32];
    for (int i=0; i<735; ++i) {
        int value = 0;
        if (g.mode != Pause) {
            g.bass += low[(beat/4)%8];
            g.lead += pitch;
            g.wave += g.note + (28-g.fx)*12;
            if (g.bass >= 44100) g.bass -= 44100;
            if (g.lead >= 44100) g.lead -= 44100;
            if (g.wave >= 44100) g.wave -= 44100;
            value = (absn((int)g.bass-22050)-11025)/9;
            if (pitch) value += (g.lead < 14500 ? 170 : -84) * (10-g.anim%10);
            if (g.fx) value += (g.wave < 22050 ? 240 : -240) * min2(g.fx,14);
        }
        dst[i] = value;
    }
    if (g.fx && g.mode != Pause) --g.fx;
}

// Paleta de 6 bits. Cada grupo de quatro cores no fim e um ceu.
constexpr unsigned colors[] = {
    0x141932,0x262246,0x46315f,0x67446b,0x96576c,0xd17b67,0xffac62,0xffdf86,
    0xffffdd,0xffffff,0x77f3ed,0x27c5d4,0x247899,0x203962,0x4e599b,0x8679bc,
    0x143e4f,0x126765,0x22a475,0x70d974,0xd8f55b,0xff6424,0xff9827,0xffd54f,
    0xc63246,0x8b2945,0xf55184,0xff91a3,0x8a43a5,0xbc63df,0x523067,0x33436f,
    0x303780,0x5262be,0xad8fd1,0xffbd99, 0x154084,0x226fa2,0x3db8bb,0xb6efd5,
    0x49247c,0xcb558b,0xfd8a77,0xffce8c, 0x35316d,0x955580,0xee9365,0xffdd94,
    0x1f3760,0x286395,0x38cfc4,0xffe7bb, 0x251957,0x59339e,0xb25ed0,0xffaac1,
    0x223868,0x4f6798,0x789bb6,0xc4e1de, 0x16142b,0x31267d,0x5547b4,0x43b7b7
};
void rect(int x,int y,int w,int h,int c) {
    int l=max2(0,x), r=min2(W,x+w);
    if (l>=r) return;
    for (int j=max2(0,y); j<min2(H,y+h); ++j) memset(frame[j]+l,c,r-l);
}
void dot(int x,int y,int c) {
    if ((unsigned)x<W && (unsigned)y<H) frame[y][x]=c;
}
void star(int x,int y,int s,int c) {
    rect(x-s,y,2*s+1,1,c);
    rect(x,y-s,1,2*s+1,c);
    if(s>2) rect(x-1,y-1,3,3,c);
}
void disc(int x,int y,int r,int color) {
    int w=r;
    for(int j=0;j<=r;++j) {
        while(w*w+j*j>r*r) --w;
        rect(x-w,y+j,2*w+1,1,color);
        rect(x-w,y-j,2*w+1,1,color);
    }
}

// Fonte original de 5 x 7, colunas de cima para baixo.
constexpr Byte glyph[][5] = {
    {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
    {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
    {65,65,127,65,65},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
    {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
    {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
    {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
    {3,4,120,4,3},{97,81,73,69,67},
    {62,81,73,69,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},
    {24,20,18,127,16},{39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},
    {54,73,73,73,54},{38,73,73,73,62}
};
void text(int x,int y,const char* str,int c,int size=1,int thick=0) {
    int n=0;
    while(str[n]) ++n;
    x-=(6*n-1)*size/2;
    for(int i=0;i<n;++i,x+=6*size) {
        if(str[i]==' ') continue;
        int k=str[i]>='A'?str[i]-'A':26+str[i]-'0';
        if((unsigned)k>=36) continue;
        for(int u=0;u<5;++u) for(int v=0;v<7;++v)
            if(glyph[k][u]&(1<<v))
                rect(x+u*size-thick,y+v*size-thick,size+2*thick,size+2*thick,c);
    }
}
void num(int x,int y,int n,int digits) {
    char s[5]={};
    while(digits) { s[--digits]='0'+n%10; n/=10; }
    text(x,y,s,8);
}
void fox(int x,int y,int dir,int z,int step) {
    static constexpr char art[][25]={
        "         kk       kk    ",
        "         kok     kok    ",
        "         koakkkkkkaok   ",
        "         koooooooook    ",
        "  kkk   kooooooyyyoak   ",
        " kwwwk  koooooowwkook   ",
        " kwwookkkooooowwwkookk  ",
        " kwook  kwoooowwwwwwwkk ",
        " koook   kwwwwwwwwwwkk  ",
        "  koookkkkbbbbbbbbbkk   ",
        "  kaooobbbttttttttk     ",
        "   kaaobkkkwooowwk      ",
        "    kkookoooooowwk      ",
        "      kkaaoooowwk       ",
        "        kkkkkkkk        "
    };
    for(int j=0;j<15;++j) for(int i=0;i<24;++i) {
        char a=art[j][i];
        if(a==' ') continue;
        int c=a=='k'?0:a=='o'?21:a=='a'?24:a=='w'?8:a=='y'?22:a=='b'?10:11;
        int lift=i<7 && step==1 ? 1 : 0;
        rect(x+(dir>0?i-13:12-i)*z,y+(j-17-lift)*z,z,z,c);
    }
    for(int d=-1;d<=1;d+=2) {
        int px=x+(d*(step==1?6:step==2?2:4)-2)*z;
        rect(px,y-3*z,z*5,z*3,0);
        rect(px+z,y-3*z,z*3,z*2,22);
    }
}
void gem(int x,int y) {
    for(int i=-6;i<=6;i++) {
        int w=4-absn(i)*2/3;
        rect(x-w-1,y+i,2*w+3,1,0);
        rect(x-w,y+i,w+1,1,i<0?8:23);
        rect(x+1,y+i,w,1,i<0?23:22);
    }
    star(x-2,y-2,1,9);
}
void sky() {
    int hue=32+4*g.stage;
    for(int j=0;j<H;++j) {
        int band=min2(3,j/46);
        memset(frame[j],hue+band,W);
        if(band<3 && j%46>28)
            for(int i=(j&1);i<W;i+=2) if(((i*37)^(j*19))%17 < j%46-28) frame[j][i]=hue+band+1;
    }
    for(int i=0;i<44;++i) {
        int x=(i*79+23-g.cam/9)&255, y=5+i*i*13%108;
        star(x,y,(g.anim/18+i)%8==0?2:0,8);
    }
    int sun=205-g.cam/18;
    disc(sun,99,26,7);
    disc(sun,99,22,8);
    for(int i=0;i<6;++i) {
        int x=(i*121+500-g.cam/6-g.anim/5)%390;
        if(x<0) x+=390;
        x-=76;
        int y=70+i*15;
        rect(x,y,66,3,8); rect(x+14,y-4,34,5,8);
        rect(x+23,y-8,14,4,8); rect(x+34,y+5,40,2,7);
    }
    for(int i=0;i<W;++i) {
        int z=i+g.cam/5;
        int h=152-(tri(z,57)*3+tri(z,23))/4;
        rect(i,h,1,H-h,z%114<57?15:14);
        z=i+g.cam/3;
        h=175-(tri(z+37,46)+tri(z,13))/2;
        rect(i,h,1,H-h,31);
        z=i+g.cam/2;
        h=213-(tri(z,32)+tri(z,15))/2;
        rect(i,h,1,H-h,13);
    }
    for(int i=0;i<18;++i) {
        int x=((i*89+3200-g.cam/2)%320)-10;
        int y=177+i*11%58;
        rect(x,y,5,65,13); rect(x+2,y-5,1,6,13); dot(x+2,y+2,7);
    }
}
void island(int x,int y,int w,int seed) {
    if(x>W || x+w<0) return;
    for(int i=0;i<w;i+=8) {
        int h=20+min2(i,w-i)/3+(i*7+seed*3)%11;
        rect(x+i,y+5,8,h,1);
        rect(x+i+1,y+8,6,h-6,(i/8+seed)%3?2:3);
        rect(x+i+1,y+8,2,h-8,3);
        rect(x+i,y+7,8,4,16);
        rect(x+i,y+3,6,6+(i*3)%7,17);
        if((i+seed)%5==1) {
            rect(x+i+3,y+8,1,h+6,18);
            rect(x+i+1,y+h+7,3,3,19);
        }
    }
    rect(x,y,w,5,18); rect(x,y,w,2,20);
    for(int i=4;i<w-4;i+=7) {
        rect(x+i,y-2,2,3,19);
        if ((i+seed)%3==0) rect(x+i+2,y-4,2,5,20);
        if ((i+seed)%5==0) {rect(x+i,y-5,1,6,18); star(x+i,y-6,1,27);}
    }
}
void bot(int x,int y) {
    int s=(g.anim/9)&1;
    rect(x-7,y-4,5,4,0); rect(x+2,y-4,5,4,0);
    rect(x-9,y-12+s,18,10,0); rect(x-7,y-15+s,14,4,0);
    rect(x-7,y-12+s,14,8,28); rect(x-6,y-13+s,12,3,29);
    rect(x-6,y-10+s,12,5,1);
    rect(x-4,y-9+s,3,3,26); rect(x+1,y-9+s,3,3,26);
    rect(x-1,y-19+s,2,5,0); star(x,y-19+s,1,27);
}
void beacon(int x,int y,bool lit) {
    rect(x-7,y-38,14,38,1); rect(x-5,y-37,10,36,14);
    rect(x-2,y-34,4,28,lit?10:13);
    rect(x-11,y-46,22,9,0); rect(x-8,y-44,16,4,5);
    for(int d=-1;d<=1;d+=2) rect(x+d*7-1,y-60,3,16,1);
    rect(x-10,y-62,21,4,1); rect(x-6,y-65,13,3,0);
    disc(x,y-52,5,lit?23:12); star(x,y-52,lit?9:3,8);
}
void banner(int y,const char* s,int size=1) {
    rect(43,y-5,170,10+7*size,0);
    rect(46,y-6,164,1,10);
    text(128,y,s,8,size);
}
void paint() {
    sky();
    if(g.mode==Menu) {
        island(34,168,188,g.stage);
        fox(130,168,1,4,(g.anim/18)&1);
        gem(62,138+tri(g.anim/4,5)); gem(194,138+tri(g.anim/4,5));
        text(128,32,"FAISCA",0,6,3);
        text(128,28,"FAISCA",0,6,2);
        text(128,30,"FAISCA",24,6);
        text(128,27,"FAISCA",23,6);
        for(int i=0;i<6;++i) rect(103+i,21-i,9,2,23);
        for(int y=27;y<42;++y) for(int x=0;x<W;++x) if(frame[y][x]==23) frame[y][x]=8;
        star(12,47,4,8); star(244,47,4,8);
        text(128,83,"ILHAS DE LUZ",1,2,1);
        text(128,82,"ILHAS DE LUZ",8,2);
        rect(34,181,188,48,0);
        text(81,188,"ILHA",10); num(104,188,g.stage+1,1);
        text(162,188,names[g.stage],8);
        text(128,205,"APERTE START",g.anim%80<60?23:8,2);
        return;
    }
    for(int i=0;i<g.count;++i) {
        const Island& p = g.land[i];
        int x=p.x-g.cam;
        if(x+p.w<0 || x>W) continue;
        island(x,p.y,p.w,i);
        if(i==g.count-1) beacon(x+94,p.y,g.mode==Clear || g.mode==Won);
        if(i==g.count/2) beacon(x+14,p.y,g.checkpoint!=0);
        if(p.bot>=0) bot(p.bot-g.cam,p.y);
        for(int k=0;k<3;++k) if(p.gems & (1u<<k))
            gem(x+p.w/2+(k-1)*17,p.y-28-(k==1?8:0)+tri(g.anim/5+k,3));
    }
    if(!g.invul || g.invul>55 || g.anim%6<4 || g.support<0)
        fox(g.x/Q-g.cam,g.y/Q,g.facing,1,g.support<0?1:g.vx?(g.anim/6)%3:0);
    if(g.burst) {
        int r=16-g.burst;
        for(int u=-1;u<=1;u++) for(int v=-1;v<=1;v++)
            if(u || v) star(g.bx-g.cam+u*r,g.by+v*r,g.burst/7,23);
    }
    rect(0,0,W,26,0); rect(0,25,W,1,12);
    text(24,9,"ILHA",10); num(44,9,g.stage+1,1);
    text(87,9,names[g.stage],8);
    gem(153,12); num(176,9,g.collected+g.saved,3);
    fox(221,21,1,1,0); num(240,9,max2(0,g.lives),1);
    if(g.mode==Pause) {
        banner(83,"PAUSA",2); banner(111,"FASE VOLTA AO MENU");
    } else if(g.mode!=Play) {
        banner(80,g.mode==Lost?"FIM DE JOGO":g.mode==Won?"ILHAS ACESAS":"FAROL ACESO",2);
        banner(110,g.mode==Clear?"START PARA SEGUIR":"START PARA RECOMECAR");
    }
}
}

extern "C" uint32_t core_faisca(void* scratch, int32_t cmd, uintptr_t arg) {
    if(cmd==0) {
        if(!scratch || arg<4) return 0;
        g={};
        level(0);
        for(int i=0;i<64;i++) {
            unsigned c=colors[i];
            uint16_t rgb=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);
            pal[i]=__builtin_bswap16(rgb);
        }
        screen.init((Byte*)scratch,0,0,0,0,base,mix,col);
        return screen.setScale(W,H,640,600);
    }
    if(cmd==4) return g.mode==Pause;
    if(cmd!=1 && cmd!=2) return 0;
    auto* out=cmd==1?(emu::NativeScreen*)arg:nullptr;
    if(cmd==1 && !out) return 0;
    advance(out?out->arg:(int)arg);
    audio((int16_t*)scratch);
    if(out) {
        if(!screen.begin(out)) return 0;
        paint();
        for(int y=0;y<H;++y) screen.rowIndexed(y,frame[y],pal,g.stage);
        screen.end();
    }
    return 1470;
}
