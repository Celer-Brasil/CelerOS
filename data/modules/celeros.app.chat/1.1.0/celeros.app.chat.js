


















var A=require('celeros.app');
require('celeros.app.text');

A.chat={
version:'1.1.0',


new:function(o){
o=o||{};
var T=A.T||System.theme();
var X=o.area?o.area.x:0;
var W=o.area?o.area.w:System.screenWidth();

var D=o.lead||0;
var r=o.pad||8;
var t={
view:[],
busy:false,
max:o.max||60,
bw:Math.min(W-16,o.bw||180),
top:o.top===undefined?4:o.top,
height:0
};

function q(k,s,J){
s=A.text.fit(s);
var p={k:k,s:s,c:J};
if(k==='note'){
p.h=UI.measureWrap(s,W-24,'caption');
}else{
var G=UI.measure(s,'body')+2*r;
p.bw=G<t.bw?Math.max(G,40):t.bw;
p.h=UI.measureWrap(s,p.bw-2*r,'body')+12;
}
t.view.push(p);
if(t.view.length>t.max)t.view.shift();
UI.scrollTo('kit:chat',1e6);
}

t.push=q;
t.user=function(s){q('user',s);};
t.bot=function(s){q('assistant',s);};
t.note=function(s,z){q('note',s,z===undefined?T.textDim:z);};
t.err=function(s){q('note',s,T.err);};
t.clear=function(){t.view=[];UI.invalidate();};



t.draw=function(v,h){
var y=D+6;
var i,b;
for(i=0;i<t.view.length;i++)y+=t.view[i].h+8;
if(t.busy)y+=36;
var u=y;
t.height=u;
var n=Math.max(1,h===undefined?System.screenHeight()-t.top-44:h);
var F=UI.scrollBegin('kit:chat',X,t.top,W,n,Math.max(n,u));


if(typeof __harness!=='undefined'){
__harness.chatOff=F;
__harness.chatMax=Math.max(0,u-n);
}
y=t.top+D+6-F;
for(i=0;i<t.view.length;i++){
b=t.view[i];
var H=y+b.h>=t.top&&y<t.top+n;
if(b.k==='note'){
if(v&&H){
UI.text(b.s,X+W/2,y,{role:'caption',align:'center',
color:b.c,w:W-24,lines:64,id:i});
}
}else{
var E=b.k==='user';
var x=X+(E?W-8-b.bw:8);
var w=E?T.accentD:T.raised;
if(v&&H){
System.fillRoundRect(x,y,b.bw,b.h,12,w);
UI.text(b.s,x+r,y+6,{w:b.bw-2*r,lines:64,bg:w,id:i});
}
}
y+=b.h+8;
}
if(t.busy){
if(v)System.fillRoundRect(X+8,y,64,28,12,T.raised);
UI.spinner(X+40,y+14,9);
}else if(!t.view.length&&v){
UI.text('Sem mensagens',X+W/2,t.top+n/2-8,
{role:'caption',align:'center',color:T.textDim});
}
UI.scrollEnd();
return u;
};

return t;
}
};

A._mods.push('chat');

module.exports=A;
