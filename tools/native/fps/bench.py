"""Gera um main.js separado para medir o app sem alterar o pacote instalavel."""

import argparse
from pathlib import Path

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("phase", type=int, choices=[1, 2])
parser.add_argument("--turns", type=int, default=7, choices=range(1, 21))
args = parser.parse_args()

s = (here / "app/main.js").read_text()


def replace(old, new):
    global s
    if s.count(old) != 1:
        raise SystemExit("Atualize o teste para este main.js")
    s = s.replace(old, new)


replace(
    "        while(true) {",
    """        controls([],null); drawMenu();
        phase=%d;
        start(); last=next=t=S.millis();
        var mode=0, wall=t;
        while(true) {"""
    % args.phase,
)
replace(
    "            if(press&2048) break;",
    """            if(press&2048) break;
            b=mode>0 && mode<=%d?1032:1024; press=0;"""
    % args.turns,
)
i = s.index("            if(t>=0 && now-t>=5000)")
j = s.index("            if(Math.abs(next-now)", i)
s = (
    s[:i]
    + """            if(now-wall>=3500) {
                var us=[];
                for(var j=0;j<5;j++) us.push(Math.round(S.nativeCall(h,0,4,j)/(j<2?steps:frames)));
                S.print("FD bench="+mode+" frames="+frames+" tics="+steps+" ms="+(now-wall)+" us="+us+" pcm="+pcm);
                wall=now; frames=steps=0;
                if(++mode===%d) break;
            }
"""
    % (args.turns + 2)
    + s[j:]
)
out = here.parents[2] / "build-doom/bench-main.js"
out.parent.mkdir(exist_ok=True)
out.write_text(s)
print(out)
