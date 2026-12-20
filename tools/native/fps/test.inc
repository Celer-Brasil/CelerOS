static FILE *fp;
static int32_t openW(void *ctx,const char *s) {
    if(!s) return fclose(fp);
    fp=fopen(s+4,"rb");
    if(!fp)return -1;
    fseek(fp,0,SEEK_END);
    return ftell(fp);
}
static int32_t readW(void *ctx,uint32_t pos,void *buf,uint32_t n) {
    fseek(fp,pos,SEEK_SET);
    return fread(buf,1,n,fp);
}
static void logW(const char *s){fprintf(stderr,"%s\n",s);}
static void yieldW(void){}
// Adia a leitura ate o join para detectar reutilizacao indevida do quadro.
static void (*task)(void*);
static void *job;
static int enqueue(void *ctx,void (*fn)(void*),void *arg) {
    if(task) abort();
    task=fn;
    job=arg;
    return 1;
}
static void complete(void *ctx) {
    if(!task) abort();
    task(job);
    task=NULL;
}
static byte scratch[4064*1024];
static uint16_t panel[1024*600];
int main(int argc,char**argv) {
    CelerIO ops={CELER_IO_V1,sizeof(ops),0,openW,readW,vsnprintf,logW,yieldW,enqueue,complete};
    memcpy(scratch,&ops,sizeof(ops));
    if(!core_fps(scratch,0,(4064<<16)|(argc>1?atoi(argv[1]):1)))return 1;
    CelerScreen target={panel+112,1024,800,600,0,1,NULL,NULL};
    memset(panel,0xa5,sizeof(panel));
    int route=argc>2;
    int audio=0, frames=0;
    do {
        for(int i=0;i<(route?8:120);i++) {
            target.arg=1024|(i>35?17:0)|(i==25 || i==30?256:0);
            if(!core_fps(scratch,1,(uintptr_t)&target))return 2;
            if(i==25 && !showMap) return 3;
            if(i==30 && showMap) return 4;
            for(int j=0;j<2520;++j) audio|=scratch[j];
            ++frames;
        }
        for(int y=0;y<600;y++) {
            for(int x=0;x<112;x++)
                if(panel[y*1024+x]!=0xa5a5 || panel[y*1024+912+x]!=0xa5a5) return 5;
        }
        if(!route) break;
        if(frames>320) return 6;
        G_ExitLevel();
        if(!core_fps(scratch,2,0)) return 7;
    } while(!won);
    if(!route && gamemap==1 && gameepisode==1 && (!audio || players[0].ammo[0]>=50))return 8;
    if(!route && gamemap==1 && gameepisode==1) {
        // 42 quadros, exatamente 35 passos, movimento fracionario nos extras.
        int start=gametic,extra=0;
        for(int i=0;i<42;i++) {
            int drawOnly=i%6==1;
            int before=gametic;
            angle_t a=viewangle;
            const byte *prior=ready;
            target.arg=(int32_t)((((i*5)%6)*65536u/6<<16)|8|(drawOnly?32768:0));
            if(!core_fps(scratch,1,(uintptr_t)&target) || task) return 9;
            if(drawOnly && (gametic!=before || viewangle==a)) return 10;
            if(drawOnly) extra++;
            for(int y=0;y<600;y+=17) for(int x=0;x<800;x+=7) {
                int u=2*(x/5)+(x%5>=2);
                if(panel[y*1024+112+x]!=palette[prior[320*(y/3)+u]]) return 11;
            }
        }
        if(gametic-start!=35 || extra!=7) return 12;
        // Um menu pode cobrir ate a barra de estado. Conferir a repintura
        // integral e a transicao entre o caminho paralelo e o sincrono.
        for(int i=0;i<3;i++) {
            if(i==2) io.forkFrame=NULL;
            memset(panel,0xa5,sizeof(panel));
            target.arg=i==0?16384:0;
            target.flags=i==0?1:3;
            const byte *prior=ready;
            if(!core_fps(scratch,1,(uintptr_t)&target) || task) return 13;
            const byte *visible=i==1?prior:ready;
            for(int y=0;y<600;y++) for(int x=0;x<800;x++) {
                int u=2*(x/5)+(x%5>=2);
                if(panel[y*1024+112+x]!=palette[visible[320*(y/3)+u]]) return 14;
            }
        }
    }
    W_CloseFile(&file);
    printf("OK %d %d %d\n",players[0].health,Z_FreeMemory(),frames);
}
