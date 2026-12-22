// n, m, m+, m-, max degree, degeneracy (Matula-Beck bucket peeling) of a signed graph as loaded by sgraph.h
#include "sgraph.h"
#include <cstdio>
#include <algorithm>
int main(int c, char** v) {
    SGraph G; if (!loadSigned(v[1], G)) return 1;
    int n = G.n; long long D = 0; for (auto d : G.deg) D = std::max(D, d);
    std::vector<int> deg(n), pos(n), vert(n); std::vector<int> bin(D + 2, 0);
    for (int i = 0; i < n; i++) { deg[i] = (int)G.deg[i]; bin[deg[i]]++; }
    int s = 0; for (int d = 0; d <= D; d++) { int t = bin[d]; bin[d] = s; s += t; }
    for (int i = 0; i < n; i++) { pos[i] = bin[deg[i]]++; vert[pos[i]] = i; }
    for (int d = D; d >= 1; d--) bin[d] = bin[d - 1]; bin[0] = 0;
    int degen = 0;
    for (int i = 0; i < n; i++) {
        int x = vert[i]; degen = std::max(degen, deg[x]);
        for (auto& e : G.adj[x]) { int y = e.first;
            if (deg[y] > deg[x]) { int dy = deg[y], py = pos[y], pw = bin[dy], w = vert[pw];
                if (y != w) { pos[y] = pw; vert[py] = w; pos[w] = py; vert[pw] = y; }
                bin[dy]++; deg[y]--; } }
    }
    printf("n=%d m=%lld mpos=%lld mneg=%lld maxdeg=%lld degeneracy=%d\n", n, G.m, G.m - G.mneg, G.mneg, D, degen);
}
