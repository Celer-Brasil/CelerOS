// Freedoom 0.13.0 para Guition S31. O motor executa 35 tics por segundo.
(function (S) {
    var controls=require("panel"), h=0, kb=0, phase=1, stage=0, held=0, touching=false;
    var black=0x0801, steel=0x4208, paper=0xef5a, amber=0xfd43, red=0xc103;
    var menu=true, paused=false, won=false, dirty=true;
    function label(s,x,y,c,f) {
        S.setTextColor(c);
        S.drawString(s,x-(S.textWidth(s,f)>>1),y-(S.fontHeight(f)>>1),f);
    }
    function frame(x,y,w,height,on) {
        S.fillRoundRect(x,y,w,height,8,on?amber:steel);
        S.fillRoundRect(x+3,y+3,w-6,height-6,6,on?0x6800:0x18c3);
        S.fillRect(x+14,y+height-7,w-28,2,on?red:black);
    }
    function logo() {
        var rows=[[31,16,30,16,16],[30,17,30,18,17],[31,16,30,16,31],
            [31,16,30,16,31],[30,17,17,17,30],[14,17,17,17,14],
            [14,17,17,17,14],[17,27,21,17,17]];
        for(var i=0;i<8;i++) for(var y=0;y<5;y++) for(var x=0;x<5;x++)
            if(rows[i][y]&(16>>x)) {
                var u=230+i*72+x*12,v=60+14*y;
                S.fillRect(u,v,12,21,0x6800);
                S.fillRect(u,v,12,14,[0xffda,0xfec6,amber,0xfaa1,0xf961][y]);
            }
    }
    function stageName() {
        return phase===1?"E"+(1+Math.floor(stage/9))+"M"+(stage%9+1):
            "MAP"+(stage<9?"0":"")+(stage+1);
    }
    function drawMenu() {
        S.fillRect(112,0,800,600,black);
        logo();
        label(won?"CAMPANHA CONCLUÍDA":paused?"PAUSA":"SELECIONE A CAMPANHA",512,172,paper,2);
        for(var i=1;i<=2;i++) {
            var x=i===1?185:525;
            frame(x,213,314,114,i===phase);
            label("PHASE "+i,x+157,250,i===phase?amber:paper,4);
            label(i===1?"36 MAPAS":"32 MAPAS",x+157,290,paper,2);
        }
        frame(185,350,94,71,false);
        frame(745,350,94,71,false);
        S.fillTriangle(221,385,242,370,242,400,amber);
        S.fillTriangle(805,385,784,370,784,400,amber);
        label(stageName(),512,384,paper,4);
        frame(185,451,paused?314:654,82,true);
        label(paused?"NOVO JOGO":"JOGAR",paused?342:512,491,paper,4);
        if(paused) {
            frame(525,451,314,82,false);
            label("CONTINUAR",682,491,paper,4);
        }
        label("FREEDOOM  0.13.0    /    GUITION S31",512,566,0x9cd3,2);
        S.present();
        dirty=false;
    }
    function release() {
        if(h>0) S.nativeFree(h);
        h=0;
    }
    function failure() {
        throw Error(S.nativeRead(h,0,190).split(String.fromCharCode(0))[0] || "Falha no motor");
    }
    function start() {
        var cmd=h>0?3:0;
        S.fillRect(112,0,800,600,black);
        logo();
        label("PHASE "+phase+"    /    "+stageName(),512,272,amber,4);
        label("Lendo o cartão SD...",512,336,paper,2);
        S.present();
        if(!cmd) {
            for(kb=4064;kb>=2528;kb-=256) {
                h=S.nativeLoad(S.appDir()+"/fps.bin",kb);
                if(h>0) break;
            }
        }
        if(h<1) throw Error("Falha ao carregar o motor na PSRAM");
        if(!cmd && S.nativeRead(h,0,4)!=="CIO1") throw Error("Atualize o firmware CLRN com CIO1");
        var t=S.millis();
        if(!S.nativeCall(h,0,cmd,phase+stage*256+kb*65536)) failure();
        S.print("Freedoom fase="+phase+" mapa="+stageName()+" carga="+(S.millis()-t));
        menu=paused=won=false;
    }
    function select(tap,press) {
        var x=tap?tap.x:0,y=tap?tap.y:0;
        if(press&128 && paused || paused && y>=451 && y<534 && x>524 && x<840) {
            menu=paused=false;
            return;
        }
        if(press&16 && paused) { menu=paused=false; return; }
        if(press&48 || y>=451 && y<534 && x>=185 && x<840) {
            start();
            return;
        }
        var p=phase;
        if(y>=213 && y<327 && x>=185 && x<840) p=x<512?1:2;
        if(press&3) p=3-phase;
        if(p!==phase) { phase=p; stage=0; dirty=true; }
        var dir=press&4?-1:press&8?1:0;
        if(y>=350 && y<=421 && x>=185 && x<840) dir=x<279?-1:x>=745?1:0;
        if(dir) {
            var n=phase===1?36:32;
            stage=(stage+n+dir)%n;
            dirty=true;
        }
        if(dirty) drawMenu();
    }
    function run() {
        var info=S.getInfo();
        if(info.board!=="guition-s31" || !info.hasNative) throw Error("Requer Guition S31 com CLRN");
        if(!S.setNativeCanvas(true) || S.screenWidth()!==1024 || S.screenHeight()!==600)
            throw Error("Requer tela de 1024 x 600");
        S.keepAwake(true);
        var next=0,frames=0,t=0,steps=0,pcm=false,last=0,carry=1000,pending=0;
        while(true) {
            var taps=S.getTouches(),pad=typeof Input!=="undefined"?Input.padState():null;
            var b=controls(taps,pad),press=b&~held,tap=!touching && taps.length?taps[0]:null;
            touching=taps.length>0;
            held=b;
            if(press&2048) break;
            if(!menu && press&128) {
                menu=paused=dirty=true;
                press=0;
            }
            if(pcm && (menu || !(b&1024))) { S.nativeAudioStop(h); pcm=false; }
            if(menu) {
                select(tap,press);
                next=t=last=S.millis();
                pending=frames=steps=0;
                carry=1000;
                S.delay(16);
                continue;
            }
            // Tempo real em milesimos de tic. Nunca acelerar a fisica
            // nem duplicar PCM para exibir quadros entre os 35 tics/s.
            var sample=S.millis(),dt=(sample-last)>>>0;
            last=sample;
            carry+=Math.min(100,dt)*35;
            pending|=press&368;
            var status=1,keys=b|pending;
            while(carry>=2000) {
                status=S.nativeCall(h,0,2,keys);
                if(!status) failure();
                if(status===2) break;
                if(b&1024) pcm=S.nativeAudio(h,0,2520);
                carry-=1000;
                pending=0;
                keys=b;
                steps++;
            }
            if(status===2) { won=menu=dirty=true; continue; }
            var advance=carry>=1000;
            if(advance) { carry-=1000; pending=0; steps++; }
            var packed=keys|(advance?0:32768)|(frames?0:16384)|((carry*65536/1000)<<16);
            status=S.nativeScreen(h,0,1,packed,112,0,800,600);
            if(!status) failure();
            if(status===2) { won=menu=dirty=true; continue; }
            if(status>3) throw Error("Tela nativa indisponível");
            if(advance && b&1024) pcm=S.nativeAudio(h,0,2520);
            if(status===3) {
                S.fillRect(232,216,560,62,black);
                label("ATIRAR para reiniciar",512,247,amber,4);
            }
            frames++;
            var now=S.millis();
            if(t>=0 && now-t>=5000) {
                S.print("Freedoom video="+frames+" tics="+steps+" ms="+(now-t)+" pcm="+pcm);
                t=-1;
            }
            if(Math.abs(next-now)>48) next=now-1000/42;
            next+=1000/42;
            // Mesmo atrasado, chamar present via delay(0). Garantir uma
            // espera real a cada quatro quadros para o idle e o watchdog.
            S.delay(Math.max((frames&3)?0:1,Math.round(next-now)));
        }
    }
    try { run(); }
    catch(e) {
        if(e==="OS_EXIT" || (e && e.celerExit)) throw e;
        S.print("Freedoom "+e);
        S.fillScreen(black);
        label(String(e.message || e),S.screenWidth()>>1,S.screenHeight()>>1,paper,2);
        S.present();
        S.delay(4000);
    } finally {
        release();
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
