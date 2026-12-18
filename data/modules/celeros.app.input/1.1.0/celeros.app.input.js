



















var A=require('celeros.app');

A.input={
version:'1.1.0',
_kb:false,
_top:320,
_last:null,



open:function(o){
o=o||{};
A.input._last=o;
var d=false;
try{d=!!System.keypadOpen({field:false,maxLen:o.maxLen||256});}
catch(e){d=false;}
A.input._kb=d;
A.input._top=320;
if(d){
try{
var r=System.keypadRect();
if(r&&r.y)A.input._top=r.y;
}catch(e2){}
if(o.chips)A.input.chips(o.chips);
}
return d;
},


top:function(){return A.input._top;},
ativo:function(){return A.input._kb;},


text:function(){
try{return System.keypadText()||'';}catch(e){return'';}
},



poll:function(){
if(!A.input._kb)return null;
var g=null;
try{g=System.keypadPoll();}catch(e){return null;}
if(!g)return null;
if(g.type==='cancel'){
A.input.open(A.input._last);
UI.invalidate();
}
return g;
},



redraw:function(t){
if(t&&A.input._kb){
try{System.keypadDraw();}catch(e){}
}
},



line:function(v,f){
var T=A.T||System.theme();
var x=f?f.x:6,w=f?f.w:228;
var y=A.input._top-36;
UI.card(x,y,w,30,{radius:15,stroke:true});
var s=A.input.text(),q=Math.floor(System.millis()/500)%2?'_':' ';

var h=0,j=s&&UI.measure(s+'_')>w-24?s.length:0;
while(h<j){
var k=(h+j)>>1;
if(UI.measure(s.slice(k)+'_')>w-24)h=k+1;
else j=k;
}
UI.text(s?s.slice(h)+q:v||'Mensagem',
x+12,y+(30-UI.lineHeight('body'))/2,
{color:s?T.text:T.textDim,w:w-24,id:1});
UI.cardEnd();
},


chips:function(u){
if(typeof System.topbarButtons==='function')System.topbarButtons(u);
},
chip:function(){
if(typeof System.topbarPop!=='function')return null;
try{return System.topbarPop();}catch(e){return null;}
},

close:function(){
A.input._kb=false;
try{if(System.keypadClose)System.keypadClose();}catch(e){}
}
};

A._mods.push('input');

module.exports=A;
