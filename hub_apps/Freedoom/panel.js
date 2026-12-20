// Controles para o painel de 1024 x 600. Os pixels 112..911 pertencem ao jogo.
var S = System, last = -1, held = 0, running = false, audio = true;
var black = 0x0801, steel = 0x4208, dark = 0x18c3, edge = 0x73ae;
var light = 0xef5a, amber = 0xfd43, red = 0xf961, rust = 0x9203;
var buttons = [
    [56,109,"MAPA",256], [56,190,"TURBO",512], [56,555,"SOM",1024],
    [968,109,"MENU",128], [968,190,"ARMA",64], [968,282,"USAR",32],
    [968,555,"SAIR",2048]
];
function label(x,y,str,col,f) {
    S.setTextColor(col);
    S.drawString(str,x-(S.textWidth(str,f)>>1),y-(S.fontHeight(f)>>1),f);
}
function bolt(x,y) {
    S.fillCircle(x,y,4,black);
    S.fillCircle(x,y-1,3,edge);
    S.drawLine(x-2,y+1,x+2,y-3,dark);
}
function casing(x) {
    S.fillRect(x,0,112,600,black);
    S.fillRect(x+3,2,106,596,steel);
    S.fillRect(x+5,4,102,592,dark);
    S.drawFastVLine(x+4,5,589,edge);
    for(var i=0;i<6;i++) {
        var a=x+9+i*15;
        for(var j=0;j<9;j++) {
            S.drawFastHLine(a+j,11+j,8,amber);
            S.drawFastHLine(a+8-j,581+j,8,amber);
        }
    }
    for(i=0;i<2;i++) {
        bolt(x+14+i*83,34);
        bolt(x+14+i*83,510);
    }
    for(i=0;i<3;++i) {
        var p=x+31+i*18;
        S.fillTriangle(p,33,p+13,33,p+6,59,red);
        S.fillTriangle(p+13,33,p+6,59,p+16,51,rust);
    }
    for(i=0;i<4;++i) {
        S.drawFastHLine(x+29,497+i*6,54,black);
        S.drawFastHLine(x+29,498+i*6,54,steel);
    }
}
function key(x,y,s,on) {
    var h=y===555?21:32;
    S.fillRoundRect(x-49,y-h,98,h*2+2,8,black);
    S.fillRoundRect(x-46,y-h+3,92,h*2-6,6,on?amber:edge);
    S.fillRoundRect(x-46,y-h+5,92,h*2-9,6,on?rust:steel);
    S.fillRect(x-13,y+h-10,26,3,on?amber:black);
    label(x,y-3,s,on?0xffff:light,2);
}
function arrows(mask) {
    S.fillRoundRect(33,238,46,164,6,black);
    S.fillRoundRect(7,294,98,52,6,black);
    S.fillTriangle(56,250,42,273,70,273,mask&1?amber:edge);
    S.fillTriangle(56,390,42,367,70,367,mask&2?amber:edge);
    S.fillTriangle(12,320,31,306,31,334,mask&4?amber:edge);
    S.fillTriangle(100,320,81,306,81,334,mask&8?amber:edge);
    S.fillSmoothCircle(56,320,20,steel);
    S.drawCircle(56,320,16,edge);
    S.fillCircle(56,320,5,mask&15?red:black);
    for(var i=0;i<2;i++) {
        var x=31+i*50, dir=i?1:-1;
        S.fillRoundRect(x-22,420,44,59,6,black);
        for(var j=-1;j<=1;j+=2) {
            var a=x+j*6;
            S.fillTriangle(a+dir*8,449,a-dir*3,438,a-dir*3,460,
                           mask&(4096<<i)?amber:edge);
        }
    }
}
function trigger(on) {
    S.fillSmoothCircle(968,409,51,black);
    S.fillSmoothCircle(968,409,47,on?0xffff:edge);
    S.fillSmoothCircle(968,409,43,on?amber:0x6800);
    S.fillSmoothCircle(968,405,39,on?red:0xc103);
    S.drawCircle(968,402,17,light);
    S.drawCircle(968,402,16,light);
    S.fillCircle(968,402,4,light);
    for(var i=-1;i<=1;i+=2) {
        S.fillRect(968+i*18-6,401,13,3,light);
        S.fillRect(967,402+i*18-6,3,13,light);
    }
    label(968,471,"ATIRAR",light,2);
}
function paint(mask) {
    var diff=mask^last;
    if(last<0) { casing(0); casing(912); diff=0xffff; }
    if(diff&12303) arrows(mask);
    if(diff&16) trigger(mask&16);
    for(var i=0;i<buttons.length;i++) {
        var b=buttons[i];
        if(diff&b[3]) key(b[0],b[1],b[2],mask&b[3]);
    }
    last=mask;
}
function controls(taps,pad) {
    var m=0;
    for(var i=0;i<taps.length;i++) {
        var x=taps[i].x,y=taps[i].y;
        if(x>=112 && x<912) continue;
        if(x<112 && y>=228 && y<413) {
            if(y<292) m|=1;
            if(y>348) m|=2;
            if(x<38) m|=4;
            if(x>74) m|=8;
        } else if(x<112 && y>=413 && y<490) m|=x<56?4096:8192;
        else if(x>=912 && y>=330 && y<490) m|=16;
        else for(var j=0;j<buttons.length;j++) {
            var b=buttons[j];
            if(Math.abs(x-b[0])<56 && Math.abs(y-b[1])<(b[1]===555?28:38)) m|=b[3];
        }
    }
    if(pad && pad.seq) {
        var a=pad.buttons,d=pad.dpad;
        if((d&1)||pad.ly< -42) m|=1;
        if((d&4)||pad.ly>42) m|=2;
        if((d&8)||pad.rx< -42) m|=4;
        if((d&2)||pad.rx>42) m|=8;
        if((a&16)||pad.lx< -42) m|=4096;
        if((a&32)||pad.lx>42) m|=8192;
        if(a&129) m|=16;
        if(a&2) m|=32;
        if(a&4) m|=64;
        if(a&512) m|=128;
        if(a&256) m|=256;
        if(a&8) m|=512;
    }
    var down=m&~held;
    held=m;
    if(down&512) running=!running;
    if(down&1024) audio=!audio;
    if((m&3)===3) m&=~3;
    if((m&12)===12) m&=~12;
    if((m&12288)===12288) m&=~12288;
    m=(m&~1536)|(running?512:0)|(audio?1024:0);
    if(m!==last) paint(m);
    return m;
}
module.exports=controls;
