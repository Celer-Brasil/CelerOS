// Compara a grade ao oraculo quadratico, inclusive empates e quinas.
#include "../../tools/native/common/celer_swarm.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>

static void check(const CelerAgent* a, unsigned n) {
    CelerSwarmGrid g;
    celerSwarmIndex(&g, a, n);
    CelerAgent out[CELER_SWARM_MAX], split[CELER_SWARM_MAX];
    celerSwarmRange(&g, a, 0, n, out);
    unsigned mid = n/3;
    celerSwarmRange(&g, a, mid, n, split+mid);
    celerSwarmRange(&g, a, 0, mid, split);
    assert(!memcmp(out, split, n*sizeof(*out)));
    for (unsigned i = 0; i < n; ++i) {
        int x=a[i].x, y=a[i].y, ax=0, ay=0, px=0, py=0, best=INT32_MAX;
        for (unsigned j = 0; j < n; ++j) {
            int dx=a[j].x-x, dy=a[j].y-y, d=dx*dx+dy*dy;
            if (d < 420*420) { ax-=dx; ay-=dy; }
            if (j%2 != i%2 && d < best) { best=d; px=dx; py=dy; }
        }
        int sign=i%2 ? -1 : 1;
        int vx=swarmLimit(a[i].vx+swarmLimit(ax/32+px*sign/96-x/1024,12),98);
        int vy=swarmLimit(a[i].vy+swarmLimit(ay/32+py*sign/96-y/1024,12),98);
        assert(out[i].x==swarmLimit(x+vx,8000) && out[i].y==swarmLimit(y+vy,4300));
        assert(out[i].vx==(out[i].x==x+vx ? vx : -vx*7/8));
        assert(out[i].vy==(out[i].y==y+vy ? vy : -vy*7/8));
        assert(out[i].z>=0 && out[i].z<=1800 && out[i].bank>=-904 && out[i].bank<=903);
    }
}

int main() {
    static_assert(sizeof(CelerAgent)==16);
    CelerAgent a[CELER_SWARM_MAX]{};
    a[1].x=1024; a[3].x=-1024;
    check(a,4);
    a[1].x=8000; a[0].x=-8000;
    check(a,2);
    check(a,1);
    check(a,CELER_SWARM_MAX);
    CelerSwarmGrid g;
    CelerAgent one{};
    celerSwarmIndex(&g,a,1);
    celerSwarmRange(&g,a,0,1,&one);
    assert(one.z==0 && one.vz==54 && one.phase==2000+13*7 && one.bank==int(one.phase)/32-512+28);
    std::mt19937 rng(7821);
    for (int k=0; k<350; ++k) {
        for (auto& v:a) {
            v.x=int(rng()%16001)-8000; v.y=int(rng()%8601)-4300;
            v.vx=int(rng()%197)-98; v.vy=int(rng()%197)-98;
            v.z=rng()%1801; v.vz=int(rng()%241)-120; v.phase=rng();
        }
        check(a,1+rng()%CELER_SWARM_MAX);
    }
    puts("LP game OK: grade, colisoes, animacao e particao");
}
