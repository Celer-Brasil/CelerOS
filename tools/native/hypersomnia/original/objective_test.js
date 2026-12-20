(function(S){
    var h, t, n, status, crit, last, using, armed, score, step;
    S.keepAwake(true);
    try {
        S.setNativeCanvas(true);
        h=S.nativeLoad(S.appDir()+"/core.bin",874);
        if(h<=0 || !S.nativeCall(h,0,-5,874)) throw Error("Falta servico");
        for(t=0;t<2;t++){
            if(!S.nativeCall(h,0,-1,512 | t<<2)) throw Error("Falha ao abrir");
            last=-1;
            armed=using=score=0;
            for(n=0;n<1650;n++){
                status=S.nativeCall(h,1,-20,0);
                if(!status)throw Error("Falha no passo");
                crit=((status>>8)&255)-1;
                score=status>>16;
                if(status&4)armed++;
                if(crit>0 && (status&8))using++;
                if(n%90===0 || last!==crit || score){
                    step=S.nativeCall(h,0,-4,0);
                    S.print("HCBOARD time="+t+" n="+n+" x="+(step&65535)+" mun="+((step>>16)&255)+" bomba="+crit+" empunhada="+armed+" uso="+using+" placar="+(score>>4)+"-"+(score&15));
                }
                if(n%3===0 || last!==crit || score){
                    S.nativeScreen(h,0,-2,0,0,0,1024,600);
                    S.delay(1);
                }
                last=crit;
                if((!t && crit>0) || score)break;
            }
            S.print("HCBOARD fim time="+t+" resultado="+((t?(score===1 && using>100):(crit>0 && armed>0))?"OK":"FALHOU"));
            S.delay(1500);
            S.nativeCall(h,0,-8,0);
        }
    }catch(e){S.print("HCBOARD "+e);}
    finally{if(h>0)S.nativeFree(h); S.keepAwake(false);}
    S.exitApp();
})(System);
