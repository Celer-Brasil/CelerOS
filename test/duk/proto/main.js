// prototype criado sob demanda (celeros_patch.py): o app nao pode notar diferenca.
var r=[]; function ok(n,c){ if(!c) r.push(n); }
function A(x){this.x=x} A.prototype.g=function(){return this.x}; var a=new A(5);
ok('new',a.g()===5&&a instanceof A&&a.constructor===A);
function B(){} ok('ident',B.prototype===B.prototype&&B.prototype.constructor===B);
var d=Object.getOwnPropertyDescriptor(function(){},'prototype'); ok('desc',d&&d.writable&&!d.enumerable&&!d.configurable&&typeof d.value==='object');
ok('cdesc',(function(){var e=Object.getOwnPropertyDescriptor(B.prototype,'constructor');return e.writable&&!e.enumerable&&e.configurable})());
ok('own',(function(){}).hasOwnProperty('prototype')); ok('in','prototype' in function(){});
ok('names',Object.getOwnPropertyNames(function q(){}).sort().join()==='length,name,prototype'); ok('keys',Object.keys(function(){}).length===0);
function C(){} C.prototype={z:1}; ok('assign',new C().z===1&&!('constructor' in C.prototype&&C.prototype.constructor===C));
function D(){} ok('delete',delete D.prototype===false&&D.prototype.constructor===D);
function E1(){} Object.freeze(E1); var p0=E1.prototype; E1.prototype={}; ok('freeze',E1.prototype===p0&&Object.isFrozen(E1));
function G(){} Object.defineProperty(G,'prototype',{value:{k:2},writable:false}); G.prototype=1; ok('defprop',new G().k===2);
function H(){} H.prototype=Object.create(A.prototype); H.prototype.constructor=H; var h=new H(); h.x=3; ok('inherit',h instanceof A&&h instanceof H&&h.g()===3);
ok('nonctor',!('prototype' in Math.sin)); ok('getter',(function(){var o={get v(){return 1}};var g=Object.getOwnPropertyDescriptor(o,'v').get;return !g.hasOwnProperty('prototype')})());
ok('bind',!(function(){}).bind(null).hasOwnProperty('prototype')); ok('proto-only',(function(){var o=Object.create(function(){});return o.prototype!==undefined&&!o.hasOwnProperty('prototype')})());
ok('len',(function(a,b,c){}).length===3&&(function nm(){}).name==='nm'); ok('strict',(function(){'use strict';var f=function(a){'use strict'};return f.length===1&&f.hasOwnProperty('caller')&&f.prototype.constructor===f})());
var F2=Function('a','return a+1'); ok('Function',F2(1)===2&&F2.prototype.constructor===F2);
ok('recur',(function f(n){return n?n+f(n-1):0})(10)===55); ok('props',(function(){var f=function(){};for(var i=0;i<50;i++)f['k'+i]=i;return f.k49===49&&f.prototype.constructor===f&&Object.keys(f).length===50})());
ok('args',(function(a){a=9;return arguments[0]})(1)===9); ok('closure',(function(){var s=0,fs=[];for(var i=0;i<100;i++)fs.push((function(j){return function(){return j}})(i));for(i=0;i<100;i++)s+=fs[i]();return s})()===4950);
for(var i=0;i<20000;i++){var t=function(){return i};if(i%997===0)t.prototype.a=1}
Duktape.gc(); if(r.length) { System.print('ERRO: '+r.join()); } else System.print('prototype ok');
