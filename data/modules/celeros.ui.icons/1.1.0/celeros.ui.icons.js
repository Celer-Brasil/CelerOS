










var S=System;
var K={x:0,y:0,w:0,h:0};



var Da,mx=0,my=0,kx=1,ky=1;
function g(x){return mx+(x-mx)*kx;}
function h(y){return my+(y-my)*ky;}
function e(x1,y1,x2,y2,c,w){
x1=g(x1);y1=h(y1);x2=g(x2);y2=h(y2);
if(w>1&&S.drawWideLine)S.drawWideLine(x1,y1,x2,y2,w,c);
else S.drawLine(x1,y1,x2,y2,c);
}
function t(Q,R,r,c){
Q=g(Q);R=h(R);
if(S.fillSmoothCircle)S.fillSmoothCircle(Q,R,r,c);
else S.fillCircle(Q,R,r,c);
}
function tr(x1,y1,x2,y2,x3,y3,c){
S.fillTriangle(g(x1),h(y1),g(x2),h(y2),g(x3),h(y3),c);
}
function xb(cx,cy,r0,r1,c){
for(var i=0;i<10;i++){
var a0=-Math.PI/2+i*Math.PI/5;
var a1=a0+Math.PI/5;
var $a=(i&1)?r1:r0;
var cb=(i&1)?r0:r1;
tr(cx,cy,
cx+Math.cos(a0)*$a,cy+Math.sin(a0)*$a,
cx+Math.cos(a1)*cb,cy+Math.sin(a1)*cb,c);
}
}


function W(M){
return function(x,y,s,c,w){
var d=s/12;
for(var i=2;i<M.length;i+=2){
e(x+d*M[i-2],y+d*M[i-1],
x+d*M[i],y+d*M[i+1],c,w);
}
};
}

var ha={
bluetooth:W([2,3,9,9,6,11,6,1,9,3,2,9]),
shield:W([6,1,10,3,10,6,9,8,6,11,3,8,2,6,2,3,6,1]),
monitor:W([6,8,1,8,1,2,11,2,11,8,6,8,6,10,4,10,8,10]),
speaker:W([2,5,4,5,7,2,7,10,4,7,2,7,2,5]),
clock:function(x,y,s,c,w){
var V=x+s/2,my=y+s/2;
S.drawCircle(V,my,Math.round(s*.42),c);
e(V,my,V,y+s*.24,c,w);
e(V,my,x+s*.68,y+s*.61,c,w);
},
apps:function(x,y,s,c){
for(var i=0;i<4;i++)
t(x+s*(.3+.4*(i%2)),y+s*(i<2?.3:.7),.15*s,c);
},
dot:function(x,y,s,c){t(x+s/2,y+s/2,s*.18,c);},
play:function(x,y,s,c){
tr(x+s*.28,y+s*.16,x+s*.28,y+s*.84,
x+s*.84,y+s*.50,c);
},
back:function(x,y,s,c,w){
e(x+s*.60,y+s*.20,x+s*.32,y+s*.50,c,w);
e(x+s*.32,y+s*.50,x+s*.60,y+s*.80,c,w);
e(x+s*.32,y+s*.50,x+s*.82,y+s*.50,c,w);
},
close:function(x,y,s,c,w){
e(x+s*.28,y+s*.28,x+s*.72,y+s*.72,c,w);
e(x+s*.72,y+s*.28,x+s*.28,y+s*.72,c,w);
},
check:function(x,y,s,c,w){
e(x+s*.22,y+s*.52,x+s*.43,y+s*.72,c,w);
e(x+s*.43,y+s*.72,x+s*.78,y+s*.28,c,w);
},
gear:function(x,y,s,c,w){
var cx=x+s/2,cy=y+s/2,r0=s*.20,r1=s*.42;
S.drawCircle(cx,cy,Math.round(r0),c);
for(var k=0;k<8;k++){
var a=k*Math.PI/4;
e(cx+Math.cos(a)*r0,cy+Math.sin(a)*r0,
cx+Math.cos(a)*r1,cy+Math.sin(a)*r1,c,w);
}
},
wifi:function(x,y,s,c){
var cx=x+s/2,cy=y+s*.78;
S.fillArc(g(cx),h(cy),s*.38,s*.46,225,315,c);
S.fillArc(g(cx),h(cy),s*.24,s*.32,225,315,c);
t(cx,cy,Math.max(1,s*.07),c);
},
star:function(x,y,s,c){xb(x+s/2,y+s/2,s*.46,s*.20,c);},
search:function(x,y,s,c,w){
S.drawCircle(g(x+s*.44),h(y+s*.42),Math.round(s*.22),c);
e(x+s*.60,y+s*.60,x+s*.82,y+s*.82,c,w);
},
menu:function(x,y,s,c,w){
e(x+s*.22,y+s*.32,x+s*.78,y+s*.32,c,w);
e(x+s*.22,y+s*.50,x+s*.78,y+s*.50,c,w);
e(x+s*.22,y+s*.68,x+s*.78,y+s*.68,c,w);
},
heart:function(x,y,s,c){
var r=s*.22;
t(x+s*.30,y+s*.32,r,c);
t(x+s*.70,y+s*.32,r,c);
tr(x+s*.08,y+s*.34,x+s*.92,y+s*.34,
x+s*.50,y+s*.86,c);
},
info:function(x,y,s,c,w){
S.drawCircle(x+s/2,y+s/2,Math.round(s*.36),c);
e(x+s*.50,y+s*.46,x+s*.50,y+s*.68,c,w);
t(x+s*.50,y+s*.32,Math.max(1,s*.05),c);
},
alert:function(x,y,s,c,w){
S.drawTriangle(g(x+s*.50),h(y+s*.12),g(x+s*.12),h(y+s*.86),
g(x+s*.88),h(y+s*.86),c);
e(x+s*.50,y+s*.38,x+s*.50,y+s*.62,c,w);
t(x+s*.50,y+s*.72,Math.max(1,s*.05),c);
}
};

module.exports={
version:'1.1.0',
map:ha,
draw:function(vb,x,y,eb,o){
o=o||{};
var s=eb===undefined?16:eb;
var th=S.theme()||{};
var c=o.color===undefined?(th.text===undefined?65535:th.text):o.color;
var w=o.w===undefined?Math.max(1,Math.round(s*.12)):o.w;
if(!Da){
var Xa=S.getInfo()||{};
Da=(Xa.screenH||320)/(Xa.screenW||240);
}
var db=Da*S.screenWidth()/S.screenHeight();
mx=x+s/2;my=y+s/2;
kx=Math.min(1,db);ky=Math.min(1,1/db);
(ha[vb]||ha.dot)(x,y,s,c,w);
kx=ky=1;
K.x=x;K.y=y;K.w=s;K.h=s;
return K;
}
};
