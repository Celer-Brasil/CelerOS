



















var A=require('celeros.app');
var S=System;

A.rows={
version:'1.1.0',


formRow:function(r,x,y,w,h,st){
if(!r||!r.k)return;
var T=(A.style&&A.style.T)||A.T||S.theme()||{};
var G=r.k==='info'||r.k==='secao';
var m=UI.lineHeight('body');
var z=UI.lineHeight('caption');


var g;
if(r.k==='choice'){
var l=r.opts||[],I=r.get()|0;
var v=l.length?l[((I%l.length)+l.length)%l.length]:'';
g=String(v===undefined?'':v);
}else if(r.k==='picker')g=String(r.items[r.get()]||'');
else if(r.k==='info')g=String(r.right);
var D=r.k==='toggle'?50
:r.k==='gauge'?88
:r.k==='stepper'?112
:g!==undefined?Math.min(Math.floor(w*.62),UI.measure(g,'caption')+6)
:0;
var n=w-8-D;
if(n<8)n=8;


var E=y+Math.round((h-(r.sub?m+1+z:m))/2);
UI.text(String(r.label===undefined?'':r.label),x,E,
{role:'body',color:G?T.textDim:T.text,w:n,lines:1});
if(r.sub){
UI.text(String(r.sub),x,E+m+1,
{role:'caption',color:T.textDim,w:n,lines:1});
}
if(r.k==='toggle'){
var C=!!r.get();
var B=UI.toggle(x+w-44,y+Math.round((h-24)/2),C);
if(B!==C)r.set(B);
}else if(r.k==='gauge'){
var H=r.get();
var f=(H-r.min)/(r.max-r.min);
if(!(f>=0))f=0;
if(f>1)f=1;
var t=x+w-84,u=y+Math.round(h/2)-4;
S.fillRoundRect(t,u,76,8,4,T.card);
if(f>.01){
S.fillRoundRect(t,u,Math.max(2,Math.round(76*f)),8,4,
r.color===undefined?T.accent:r.color);
}
}else if(r.k==='stepper'){
var o=r.get();




if(UI.button('-',x+w-108,y+2,28,h-4,{style:'ghost'})){
var q=o-r.step;
if(q<r.min)q=r.min;
r.set(q);
}
if(UI.button('+',x+w-32,y+2,28,h-4,{style:'ghost'})){
var s=o+r.step;
if(s>r.max)s=r.max;
r.set(s);
}



UI.text(String(r.fmt?r.fmt(o):o),x+w-56,
y+Math.round((h-m)/2),
{role:'body',align:'center',color:T.text,w:44,lines:1});
}else if(g!==undefined){
UI.text(g,x+w-4,y+Math.round((h-z)/2),
{role:'caption',align:'right',
color:r.rightColor===undefined?T.textDim:r.rightColor,
w:Math.max(1,D-4),lines:1});
}
}
};

A._mods.push('rows');

module.exports=A;
