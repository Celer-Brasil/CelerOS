

var A=require('celeros.app');
require('celeros.app.caps');

function a(I){
return isFinite(I)?Math.max(0,Math.floor(I)):0;
}



function m(U,z,C,i){
return Math.floor((U-(z-1)*C)*i/z)+C*i;
}


function B(V,n,P){
if(n===1)return 0;
return Math.min(P,Math.max(0,Math.floor((V-n)/(n-1))));
}

A.layout={
version:'1.2.0',



widthForHeight:function(S){
var c=A.caps.probe();
return a(Math.round(S*c.h*System.screenWidth()/(c.w*System.screenHeight())));
},


constrain:function(k,X){
var W=Math.max(1,a(X*System.screenWidth()/A.caps.probe().w));
var w=Math.min(W,k.w);
return{x:k.x+Math.floor((k.w-w)/2),y:k.y,w:w,h:k.h};
},

bounds:function(o){
o=o||{};
var l=A.caps.probe();
var w=System.screenWidth(),h=System.screenHeight();
var s=o.pad===undefined?4:a(o.pad);
var T=Math.ceil(l.inset*w/240);
var E=Math.ceil(l.inset*l.w/240*h/l.h);
var x=Math.min(Math.floor(w/2),Math.max(s,T));
var y=Math.min(h,Math.max(E,a(o.top)+s));
var O=Math.max(E,a(o.bottom)+s+(A.gesture||0));
return{x:x,y:y,w:w-2*x,h:Math.max(0,h-y-O)};
},


columns:function(_,Z,Q){
var $=A.caps.probe().w/System.screenWidth();
var G=a(Q);
var Y=Math.max(1,Math.ceil(a(Z)/$));
return Math.max(1,Math.floor((_.w+G)/(Y+G)));
},

cell:function(e,b,f,j,R){
if(b!==a(b)||f!==a(f)||!b||!f||
j!==a(j)||j>=b*f){
throw new RangeError('layout.cell: grade ou indice invalido');
}
var v=j%b,F=Math.floor(j/b);
var H=a(R);
var p=B(e.w,b,H);
var q=B(e.h,f,H);
var x=m(e.w,b,p,v),y=m(e.h,f,q,F);
return{x:e.x+x,y:e.y+y,
w:m(e.w,b,p,v+1)-p-x,
h:m(e.h,f,q,F+1)-q-y};
}
};

A._mods.push('layout');
module.exports=A;
