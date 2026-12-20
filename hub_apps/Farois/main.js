// Coordenadas fisicas. Zero e ausencia de contato.
(function(S){
    var h=0, save="/sd/farois.sav";
    function point(p){
        return p && p.x>=0 && p.x<1024 && p.y>=0 && p.y<600 ? 1+p.x+p.y*1024 : 0;
    }
    try {
        var info=S.getInfo();
        if(info.board!=="guition-s31" || !info.hasNative)
            throw Error("Requer Guition S31 com CLRN");
        if(!S.setNativeCanvas(true) || S.screenWidth()!==1024 || S.screenHeight()!==600)
            throw Error("Requer painel de 1024 x 600");
        h=S.nativeLoad(S.appDir()+"/farois.bin",1216);
        if(h<1)throw Error("PSRAM insuficiente");
        S.keepAwake(true);
        var saved=S.nativeLoadFile(h,0,save);
        if(S.nativeCall(h,0,0,0x4d000000+Math.max(0,saved))!==1)
            throw Error("Versão incompatível do módulo");
        var start=S.millis(),prev=start,frames=0,polls=0,drawMs=0;
        while(true){
            var now=S.millis(),dt=Math.max(1,Math.min(200,now-prev)),p=S.getTouches();
            prev=now;
            var state=S.nativeCall(h,0,(dt<<20)|point(p[0]),point(p[1]));
            polls++;
            if(state===5){
                if(S.nativeScreen(h,0,-4,0,0,0,1024,600)!==1)throw Error("Falha na tela nativa");
            }else if(state===1 || state===3){
                var before=S.millis();
                if(S.nativeScreen(h,0,-3,0,0,0,1024,600)!==1)throw Error("Falha na tela nativa");
                drawMs+=S.millis()-before;
                frames++;
            }
            if(state===2){
                var size=S.nativeCall(h,0,-1,0);
                if(S.nativeSaveFile(h,0,size,save))break;
                S.nativeCall(h,0,-2,0);
            }else if(state===3){
                S.nativeAudio(h,0,6144);
            }else if(state!==1 && state!==4 && state!==5)throw Error("Falha no motor");
            if(now-start>=5000){
                S.print("Farois quadros="+frames+" ms="+(now-start)+" toque="+polls+" desenho="+drawMs);
                start=now;frames=polls=drawMs=0;
            }
            S.delay(Math.max(1,15-(S.millis()-now)));
        }
    }catch(e){
        if(e==="OS_EXIT" || (e && e.celerExit))throw e;
        S.print("Farois "+e);
        S.fillScreen(0x10e6);
        S.setTextColor(0xffff);
        S.drawString(String(e.message||e),24,100,2);
        S.present();S.delay(3000);
    }finally{
        if(h>0)S.nativeFree(h);
        S.keepAwake(false);
    }
    S.exitApp();
})(System);
