// Adaptador monojogador do Crispy Doom para CelerOS. GPL-2.0-or-later.
#include "config.h"
#include "doomdef.h"
#include "doomstat.h"
#include "p_local.h"
#include "p_tick.h"
#include "p_setup.h"
void R_ExecuteSetViewSize(void);
#include "g_game.h"
#include "v_video.h"
#include "w_wad.h"
#include "z_zone.h"
#include "i_system.h"
#include "s_sound.h"
#include "s_musinfo.h"
#include "sounds.h"
#include "m_menu.h"
#include "video.h"
#include "../common/celer_io.h"
#include <stdlib.h>
#include <stdarg.h>
#ifndef CELER_HOST_TEST
#include "../runtime.c"
#endif
static CelerIO io;
#ifndef CELER_HOST_TEST
#include "libc.inc"
#endif
static intptr_t recovery[5];
static byte *zone;
static int zoneUsed,zoneBytes;
// Tres paginas: ultima exibida, pronta para ampliar e destino do motor.
// A comparacao de linhas nao precisa de uma copia extra de 64 KB.
static byte frames[3][320*200] __attribute__((aligned(16)));
static uint16_t palette[256];
static int page;
pixel_t *I_VideoBuffer=frames[0];
void R_InitBuffer(int width,int height);
static const byte *ready;
static int delivered;
static void paintFrame(void *target) {
    delivered=fps_present((CelerScreen*)target,ready,palette);
}
int SCREENWIDTH=320, SCREENHEIGHT=200, HIRESWIDTH=320, DELTAWIDTH, SCREENHEIGHT_4_3=240;
int gametic, ticdup=1, screenblocks=10, detailLevel;
boolean menuactive, automapactive;
gamestate_t wipegamestate;
int showMessages=1,oldleveltime,st_keyorskull[3];
fixed_t fractionaltic;
boolean nomonsters,respawnparm,fastparm,singletics;
char *nervewadfile;
void AM_Stop(void){}
void ST_Start(void){}
void HU_Start(void){}
void ST_refreshBackground(void){}
void V_BeginRead(size_t n){}
void M_SizeDisplay(int choice){}
void I_Tactile(int a,int b,int c){}
boolean I_ConsoleStdout(void){return false;}
int I_GetSfxLumpNum(sfxinfo_t *s){return -1;}
const char *DEH_String(const char *s){return s;}
void DEH_snprintf(char *s,size_t n,const char *fmt,...) {
    va_list ap;va_start(ap,fmt);io.format(s,n,fmt,ap);va_end(ap);
}
musinfo_t musinfo;
static wad_file_t file;
static char error[192];
void I_Error(const char *fmt,...) {
    va_list ap;
    va_start(ap,fmt);
    io.format(error,sizeof(error),fmt,ap);
    va_end(ap);
    io.log(error);
    __builtin_longjmp(recovery,1);
}
byte *I_ZoneBase(int *size) {
    if(zoneUsed++) I_Error("Zona cheia");
    *size=zoneBytes;
    return zone;
}
// Estruturas persistentes do renderizador nao podem dividir o maior
// bloco livre da zona ao trocar de fase. Reserva separada, alinhada a 8.
#define ARENA_KB 544
typedef struct Chunk { uint32_t len,used; } Chunk;
static byte heap[ARENA_KB*1024] __attribute__((aligned(8)));
static Chunk *arena;
static byte *arenaEnd;
static Chunk *nextChunk(Chunk *c) {
    return (Chunk*)((byte*)(c+1)+c->len);
}
void *fps_alloc(size_t n) {
    if(n>ARENA_KB*1024) I_Error("Pedido de memoria invalido");
    n=(n+7)&~(size_t)7;
    for(Chunk *c=arena;(byte*)c<arenaEnd;c=nextChunk(c)) {
        if(c->used) continue;
        Chunk *next=nextChunk(c);
        while((byte*)next<arenaEnd && !next->used) {
            c->len+=sizeof(*c)+next->len;
            next=nextChunk(c);
        }
        if(c->len<n) continue;
        if(c->len>=n+sizeof(*c)+8) {
            size_t rem=c->len-n-sizeof(*c);
            c->len=n;
            *nextChunk(c)=(Chunk){rem,0};
        }
        c->used=1;
        return c+1;
    }
    I_Error("Arena cheia (%u)",(unsigned)n);
}
char *fps_copy(const char *s) {
    size_t n=strlen(s)+1;
    return memcpy(fps_alloc(n),s,n);
}
void *fps_zero(size_t count,size_t len) {
    if(len && count>SIZE_MAX/len) I_Error("Tamanho invalido");
    size_t n=count*len;
    return memset(fps_alloc(n),0,n);
}
void fps_free(void *p) {
    if(p) ((Chunk*)p)[-1].used=0;
}
void *I_Realloc(void *ptr,size_t len) {
    if(ptr && ((Chunk*)ptr)[-1].len>=len) return ptr;
    void *p=fps_alloc(len);
    if(ptr) {
        memcpy(p,ptr,((Chunk*)ptr)[-1].len);
        fps_free(ptr);
    }
    return p;
}
boolean I_GetMemoryValue(unsigned int off,void *p,int n) { memset(p,0,n);return true; }
#include "index.inc"
wad_file_t *W_OpenFile(const char *name) {
    int size=io.open(io.ctx,name);
    if(size<12) I_Error("Arquivo indisponivel");
    file.length=size; file.path=(char*)name;
    return &file;
}
size_t W_Read(wad_file_t *w,unsigned int off,void *p,size_t len) {
    static unsigned count;
    if((++count&31)==0) io.yieldCPU();
    if(io.read(io.ctx,off,p,len)!=(int)len) I_Error("Leitura de WAD em %u",off);
    if(count<=2) verifyLump(count-1,p,len);
    return len;
}
void W_CloseFile(wad_file_t *w) { io.open(io.ctx,NULL); }
#include "sfx.inc"
#include "hud.inc"
void S_ResumeSound(void){}
void S_ParseMusInfo(const char *s){}
void T_MusInfo(void){}
void NetUpdate(void){}
void G_PlayerFinishLevel(int player);
void G_DoLoadLevel(void);
extern boolean secretexit;
extern gameaction_t gameaction;
static unsigned previous, turning;
static int showMap, won;
static void begin(int arg) {
    int phase=arg&255, stage=arg>>8;
    if((phase!=1 && phase!=2) || stage<0 || stage>=(phase==1?36:32))
        I_Error("Mapa invalido");
    crispy->hires=0;
    crispy->uncapped=1;
    precache=false;
    gamemode=phase==1?retail:commercial;
    gamemission=phase==1?doom:doom2;
    gameversion=phase==1?exe_ultimate:exe_doom_1_9;
    playeringame[0]=true;
    Z_Init();
    W_AddFile(phase==1?"/sd/freedoom/freedoom1.wad":"/sd/freedoom/freedoom2.wad");
    W_GenerateHashTable();
    V_Init();
    V_RestoreBuffer();
    byte *rgb=W_CacheLumpName("PLAYPAL",PU_STATIC);
    for(int i=0;i<256;++i,rgb+=3) palette[i]=__builtin_bswap16(((rgb[0]>>3)<<11)|((rgb[1]>>2)<<5)|(rgb[2]>>3));
    io.log("Texturas");
    R_Init();
    P_Init();
    R_ExecuteSetViewSize();
    io.log("Mapa");
    G_InitNew(sk_medium,phase==1?stage/9+1:1,phase==1?stage%9+1:stage+1);
    io.log("Pronto");
}

static void nextMap(void) {
    static const int afterSecret[]={4,6,7,3};
    int next=gamemap+1;
    showMap=0;
    if(gamemode==commercial) {
        if(gamemap==30) { won=1; return; }
        if(secretexit && gamemap==15) next=31;
        else if(secretexit && gamemap==31) next=32;
        else if(gamemap>=31) next=16;
    } else {
        if(gamemap==8) {
            if(gameepisode==4) won=1;
            else G_InitNew(gameskill,gameepisode+1,1);
            return;
        }
        if(secretexit) next=9;
        else if(gamemap==9) next=afterSecret[gameepisode-1];
    }
    G_PlayerFinishLevel(0);
    gamemap=next;
    G_DoLoadLevel();
}
static void tick(int mask) {
    player_t *p=&players[0];
    unsigned press=mask&~previous;
    previous=mask;
    if(gameaction==ga_completed || gameaction==ga_victory) {
        nextMap();
        return;
    }
    if(p->playerstate==PST_REBORN || (p->health<=0 && (press&48))) {
        showMap=0;
        G_InitNew(gameskill,gameepisode,gamemap);
        return;
    }
    if(press&256) showMap=!showMap;
    int run=mask&512;
    ticcmd_t *c=&p->cmd;
    memset(c,0,sizeof(*c));
    c->forwardmove=((mask&1)!=0)-((mask&2)!=0);
    c->forwardmove*=run?50:25;
    c->sidemove=((mask&8192)!=0)-((mask&4096)!=0);
    c->sidemove*=run?40:24;
    int dir=((mask&4)!=0)-((mask&8)!=0);
    turning=dir?turning+1:0;
    c->angleturn=dir*(turning<6?320:run?1280:640);
    if(mask&16) c->buttons|=BT_ATTACK;
    if(mask&32) c->buttons|=BT_USE;
    if(press&64) for(int i=1;i<NUMWEAPONS;i++) {
        int w=(p->readyweapon+i)%NUMWEAPONS;
        if(p->weaponowned[w]) { p->pendingweapon=w; break; }
    }
    oldleveltime=leveltime;
    P_Ticker();
    ++gametic;
}

__attribute__((aligned(4))) uint32_t core_fps(void *scratch,int32_t cmd,uintptr_t arg) {
#ifndef CELER_HOST_TEST
    // O audio e os servicos do OS podem fragmentar a PSRAM durante a partida.
    // Guarda a .data ja relocada para trocar de IWAD no mesmo bloco do CLRN.
    if(cmd==0 || cmd==3) {
        extern byte __clrn_data[], __clrn_bss[], __clrn_end[];
        size_t len=(uintptr_t)__clrn_bss-(uintptr_t)__clrn_data;
        byte *saved=(byte*)scratch+4096;
        if(len>188*1024) return 0;
        if(cmd==0) memcpy(saved,__clrn_data,len);
        else {
            memcpy(scratch,&io,sizeof(io));
            memcpy(__clrn_data,saved,len);
            memset(__clrn_bss,0,(uintptr_t)__clrn_end-(uintptr_t)__clrn_bss);
            cmd=0;
        }
    }
#endif
    if(__builtin_setjmp(recovery)) {
        memcpy(scratch,error,sizeof(error));
        return 0;
    }
    if(!cmd) {
        memcpy(&io,scratch,sizeof(io));
        if(io.magic!=CELER_IO_V1 || io.size<CELER_IO_BASE_SIZE) return 0;
        if(io.size<sizeof(io)) { io.forkFrame=NULL; io.joinFrame=NULL; }
        zone=(byte*)scratch+192*1024;
        unsigned kb=arg>>16;
        if(kb<2528 || kb>4064) I_Error("Scratch invalida");
        arena=(Chunk*)heap;
        arenaEnd=heap+sizeof(heap);
        *arena=(Chunk){ARENA_KB*1024-sizeof(Chunk),0};
        zoneBytes=(kb-192)*1024;
        begin(arg&65535);
        return 1;
    }
#ifndef CELER_HOST_TEST
    static uint32_t costs[5];
    if(cmd==4) {
        if(arg>=5) return 0;
        uint32_t usec=costs[arg]/320;
        costs[arg]=0;
        return usec;
    }
    uint32_t mark=ccount();
#define PROFILE(i) do { uint32_t now=ccount(); costs[i]+=now-mark; mark=now; }while(0)
#else
#define PROFILE(i) ((void)0)
#endif
    CelerScreen *out=cmd==1?(CelerScreen*)arg:NULL;
    // Bits 0..13: botoes. 14: forcar repintura. 15: so video.
    // Metade alta: fracao do tic para a interpolacao nativa do Crispy.
    uint32_t packed=out?(uint32_t)out->arg:(uint32_t)arg;
    int advance=!(packed&32768);
    int mask=packed&16383;
    fractionaltic=packed>>16;
    // Enquanto a CPU do jogo produz um quadro, a outra amplia o anterior.
    // Nunca passar os dados mutaveis do motor para a tarefa de video.
    int painting=0;
    if(out && ready && io.forkFrame && io.joinFrame && (out->flags&1) &&
       !(packed&16384) && !out->put) {
        painting=io.forkFrame(io.ctx,paintFrame,out);
    }
    if(out && ready) {
        page=(page+1)%3;
        I_VideoBuffer=frames[page];
        V_RestoreBuffer();
        R_InitBuffer(320,168);
    }
    soundEnabled=mask&1024;
    if(!soundEnabled) S_Start();
    if(advance) tick(mask);
    PROFILE(0);
    if(won) {
        if(painting) io.joinFrame(io.ctx);
        return 2;
    }
    if(advance && soundEnabled) mix(scratch);
    PROFILE(1);
    if(out) {
        if(showMap) mapView(players[0].mo);
        else R_RenderPlayerView(&players[0]);
        PROFILE(2);
        hud(&players[0]);
        PROFILE(3);
        if(painting) {
            io.joinFrame(io.ctx);
            if(!delivered) return 0;
        } else if(!fps_present(out,I_VideoBuffer,palette)) return 0;
        ready=I_VideoBuffer;
        PROFILE(4);
    }
    return players[0].health<=0?3:1;
}
#ifdef CELER_HOST_TEST
#include "test.inc"
#endif
