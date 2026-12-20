// Efeitos DMX mono. Um canal guarda o indice do lump, nunca um endereco
// do cache entre tics. O gerenciador de memoria pode descarta-lo.
typedef struct {
    void *origin;
    int lump;
    unsigned position, step, end;
} Voice;
static Voice voices[6];
static unsigned cursor;
static int soundEnabled;
void S_Start(void) { memset(voices,0,sizeof(voices)); }
void S_StopSound(mobj_t *p) {
    for(unsigned i=0;i<6;++i) if(voices[i].origin==p) voices[i].end=0;
}
void S_UnlinkSound(mobj_t *p) {
    for(unsigned i=0;i<6;++i) if(voices[i].origin==p) voices[i].origin=NULL;
}
void S_StartSound(void *p,int sound) {
    if(!soundEnabled || sound<=0 || sound>=NUMSFX) return;
    sfxinfo_t *s=&S_sfx[sound];
    if(s->link) s=s->link;
    char name[9]="DS";
    strncpy(name+2,s->name,6);
    int lump=W_CheckNumForName(name);
    if(lump<0 || W_LumpLength(lump)<41) return;
    byte *d=W_CacheLumpNum(lump,PU_CACHE);
    unsigned hz=d[2]+(d[3]<<8), n=d[4]+(d[5]<<8)+(d[6]<<16);
    if(d[0]!=3 || d[1] || !hz || d[7] || n<33 || n>W_LumpLength(lump)-8) return;
    if(p) S_StopSound(p);
    Voice *v=&voices[cursor++%6];
    *v=(Voice){p,lump,16<<12,(hz<<12)/44100,(n-16)<<12};
}
void S_StartSoundOnce(void *p,int sound) {
    for(unsigned i=0;i<6;++i) if(voices[i].end && voices[i].origin==p) return;
    S_StartSound(p,sound);
}
static void mix(int16_t *samples) {
    memset(samples,0,1260*sizeof(*samples));
    for(unsigned i=0;i<6;++i) {
        Voice *v=&voices[i];
        if(!v->end) continue;
        const byte *d=(byte*)W_CacheLumpNum(v->lump,PU_CACHE)+8;
        for(int j=0;j<1260 && v->position<v->end;++j,v->position+=v->step)
            samples[j]+=(d[v->position>>12]-128)*42;
        if(v->position>=v->end) v->end=0;
    }
}
