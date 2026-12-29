









































var A={version:'1.2.0'};


A.BACK='..';
A.EXIT='\u0001';

A._mods=[];
A._stack=[];
A._marks={};
A._cs={};
A._ctx={full:false,now:0,entered:false};




A.T=null;
A.L=null;
A.full=false;
A.init=function(T){
A.T=System.theme();

var i={};
try{i=System.getInfo()||i;}catch(e){}
var m=Math.round((i.inset||0)/2);


A.navigation=(T&&T.navigation&&i.navigationBarHeight)||0;
A.gesture=A.navigation&&i.screenH&&i.appHeight===i.screenH?
Math.ceil(A.navigation*80/i.screenH):0;


A.L={x:8+m,y:48,w:224-2*m,top:48,
bottom:312-m-A.gesture,cx:120};
return A;
};










A.custom=function(M,x,y,w,h,F,v,o){
if(typeof v!=='function')return false;
if(UI.extras&&typeof UI.custom==='function'){
return UI.custom(M,x,y,w,h,F,v,o);
}
var O='c'+M;
if(!A.full&&A._cs[O]===F)return false;
A._cs[O]=F;
o=o||{};
if(!A.full&&o.clear!==false){
System.fillRect(x,y,w,h,
o.bg===undefined?(A.T||System.theme()).card:o.bg);
}
v(x,y,w,h);
return true;
};

A.run=function(E,L,u){
if(!A.T)A.init();
u=u||{};
var l=A._stack,b=L,D,c=A._ctx;
l.length=0;
for(;;){
var s=E[b];
if(!s){
b=L;
s=E[b];
if(!s)return;
}
c.entered=b!==D;
if(c.entered){
D=b;
UI.invalidate();
}
c.now=System.millis();
A.full=c.full=UI.begin(A.T.bg);
var r=s(c);
UI.end(typeof u.fps==='number'?u.fps:(s.fps||20));
if(r===A.EXIT||(r===A.BACK&&!l.length))return A.exit();
if(r===A.BACK){
b=l.pop();
D=null;
continue;
}
if(typeof r==='string'&&r!==b&&E[r]){
if(l.length>=8)l.shift();
l.push(b);
b=r;
}

}
};




A.header=function(ca,o){
return UI.header(ca,{sub:o&&o.sub,back:!o||o.back!==false});
};




A.busy=function(_){
A.progress(-1,_||'Aguarde...');
};


A.progress=function(p,$){
UI.invalidate();
UI.begin();
UI.header($||'Baixando...');
if(p>=0){
UI.progress(40,150,160,12,p);
UI.text((p|0)+'%',120,174,{align:'center',role:'caption',color:A.T.textDim});
}else{
UI.spinner(120,160,18);
}
UI.end(10);
};

function K(da,h){
UI.invalidate();
UI.begin(A.T.bg);
if(UI.header(da,{back:!!A.navigation})){
UI.end(0);
return true;
}
UI.card(20,90,200,h);
}



A._result=function(ea,g,J){
if(typeof g==='string')g=[g];
var S=System;
for(;;){
if(K('',160))return;
S.fillCircle(120,130,18,J);
if(J===A.T.err){
S.drawWideLine(112,122,128,138,3,65535);
S.drawWideLine(128,122,112,138,3,65535);
}else{
S.drawWideLine(110,130,117,140,3,65535);
S.drawWideLine(117,140,133,119,3,65535);
}
UI.text(ea,120,160,{align:'center',w:176,lines:2});
if(g&&g.length){
UI.text(g.join(' '),120,190,{align:'center',w:176,lines:4,
role:'caption',color:A.T.textDim});
}
UI.cardEnd();
if(UI.button('OK',70,264,100,34))return;
UI.end(15);
}
};
A.error=function(fa,W){A._result(fa,W,A.T.err);};
A.ok=function(ga,X){A._result(ga,X,A.T.ok);};




A.wifiWait=function(aa){
for(;;){
var R;
try{R=Net.isConnected();}catch(e){return false;}
if(R)return true;
if(K('Wi-Fi',120))return false;
UI.spinner(120,128,14);
UI.text(aa||'Esperando a rede voltar...',120,154,{align:'center',w:176,
lines:3,role:'caption',color:A.T.textDim});
UI.cardEnd();
if(UI.button('Cancelar',70,264,100,34))return false;
UI.end(8);
}
};





A.now=function(){return System.millis();};
A.every=function(Y,V){
var Q=A.now(),k=V||'_',P=A._marks[k];
if(P===undefined||Q-P>=Y){A._marks[k]=Q;return true;}
return false;
};


A.toast=function(ba,Z){UI.toast(ba,Z);};
A.exit=function(){System.exitApp();};

module.exports=A;
