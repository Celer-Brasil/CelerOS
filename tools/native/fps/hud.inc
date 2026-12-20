#include "d_items.h"
#include "r_state.h"
#include "doomdata.h"

static void patchAt(const char *name,int x,int y) {
    patch_t *p=W_CacheLumpName(name,PU_CACHE);
    V_DrawPatch(x+p->leftoffset,y+p->topoffset,p);
}
static void number(int x,int y,int n,int small) {
    char name[9]="STTNUM0";
    if(small) memcpy(name,"STYSNUM0",9);
    if(n<0) n=0;
    do {
        name[small?7:6]='0'+n%10;
        x-=small?4:14;
        patchAt(name,x,y);
    } while((n/=10)>0);
}
static void hud(player_t *p) {
    // O motor so escreve as primeiras 168 linhas. A barra persiste
    // ate que algum valor efetivamente visivel mude.
    static int cache[3][13];
    int *saved=cache[page];
    int flags=0;
    for(int i=0;i<6;++i) {
        if(p->cards[i]) flags|=1<<i;
        if(p->weaponowned[i+1]) flags|=64<<i;
    }
    int now[13]={1,p->health,p->armorpoints,p->readyweapon,flags};
    for(int i=0;i<4;++i) { now[5+i]=p->ammo[i]; now[9+i]=p->maxammo[i]; }
    if(!memcmp(saved,now,sizeof(now))) return;
    memcpy(saved,now,sizeof(now));
    patchAt("STBAR",0,168);
    int ammo=weaponinfo[p->readyweapon].ammo;
    if(ammo<NUMAMMO) number(44,171,p->ammo[ammo],0);
    number(90,171,p->health,0);
    number(221,171,p->armorpoints,0);
    patchAt("STTPRCNT",90,171);
    patchAt("STTPRCNT",221,171);
    patchAt("STARMS",104,168);
    for(int i=0;i<6;++i) {
        char key[]="STKEYS0";
        key[6]+=i;
        if(p->cards[i]) patchAt(key,239,171+i%3*10);
        if(p->weaponowned[i+1]) number(115+i%3*12,172+i/3*10,i+2,1);
    }
    char face[]="STFST00";
    if(p->health<100 && p->health>0) face[5]+=(100-p->health)/20;
    patchAt(p->health<=0?"STFDEAD0":face,143,168);
    for(int i=0;i<4;++i) {
        int y=173+(i<2?i:5-i)*6;
        number(288,y,p->ammo[i],1);
        number(314,y,p->maxammo[i],1);
    }
}
static void segment(int x,int y,int u,int v,int color) {
    if((x<0 && u<0)||(y<0 && v<0)||(x>=320 && u>=320)||(y>=168 && v>=168)) return;
    int dx=abs(u-x),dy=-abs(v-y),sx=x<u?1:-1,sy=y<v?1:-1,err=dx+dy;
    for(;;) {
        if((unsigned)x<320 && (unsigned)y<168) I_VideoBuffer[y*320+x]=color;
        if(x==u && y==v) break;
        int e=err*2;
        if(e>=dy) { err+=dy; x+=sx; }
        if(e<=dx) { err+=dx; y+=sy; }
    }
}
static void mapView(mobj_t *mo) {
    memset(I_VideoBuffer,0,320*168);
    int x=160-(mo->x>>19),y=84+(mo->y>>19);
    for(int i=0;i<numlines;i++) {
        line_t *l=&lines[i];
        if(!(l->flags&ML_MAPPED) || l->flags&ML_DONTDRAW) continue;
        segment(x+(l->v1->x>>19),y-(l->v1->y>>19),
                x+(l->v2->x>>19),y-(l->v2->y>>19),l->special?231:l->backsector?99:176);
    }
    unsigned a=mo->angle>>ANGLETOFINESHIFT;
    int dx=(finecosine[a]*8)>>16,dy=-(finesine[a]*8>>16);
    segment(160-dy/2,84+dx/2,160+dx,84+dy,4);
    segment(160+dy/2,84-dx/2,160+dx,84+dy,4);
}
