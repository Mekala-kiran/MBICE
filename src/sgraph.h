// Shared signed-graph loader for siso (baseline) and abic (proposed).
// Input: lines "a b [w ...]", '%' or '#' comments. Sign = -1 iff the third column is
// present and negative, else +1 (so unsigned files load as all-positive).
// Self-loops dropped. Direction ignored. Repeated pairs: the first occurrence's sign is kept
// and repeated pairs with a different sign are counted in `conflicts`.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct SGraph {
    int n = 0;
    long long m = 0, mneg = 0, conflicts = 0;
    std::vector<std::vector<std::pair<int,int>>> adj;  // (neighbour, sign), sorted by neighbour
    std::vector<long long> deg;
    std::vector<long long> origId;
};

inline bool loadSigned(const char* path, SGraph& G) {
    FILE* f = fopen(path, "r"); if (!f) { perror("open"); return false; }
    std::unordered_map<long long,int> id; char buf[1 << 16];
    std::vector<std::pair<std::pair<int,int>,int>> E;
    auto gid = [&](long long x) { auto it = id.find(x); if (it != id.end()) return it->second;
        int k = (int)id.size(); id[x] = k; G.origId.push_back(x); return k; };
    while (fgets(buf, sizeof buf, f)) {
        if (buf[0] == '%' || buf[0] == '#') continue;
        long long a, b; double w = 1; int got = sscanf(buf, "%lld %lld %lf", &a, &b, &w);
        if (got < 2) { for (char* p = buf; *p; p++) if (*p == ',' || *p == ';') *p = ' ';
                       got = sscanf(buf, "%lld %lld %lf", &a, &b, &w); if (got < 2) continue; }
        if (got < 3) w = 1;
        if (a == b) continue;
        int x = gid(a), y = gid(b); int s = (w < 0) ? -1 : 1;
        if (x > y) std::swap(x, y);
        E.push_back({{x, y}, s});
    }
    fclose(f);
    // first occurrence wins: stable sort by pair
    std::stable_sort(E.begin(), E.end(), [](const auto& p, const auto& q) { return p.first < q.first; });
    G.n = (int)id.size(); G.adj.assign(G.n, {});
    for (size_t i = 0; i < E.size(); i++) {
        if (i > 0 && E[i].first == E[i-1].first) { if (E[i].second != E[i-1].second) G.conflicts++; continue; }
        // a pair can repeat more than twice; compare against the kept (first) one
        int x = E[i].first.first, y = E[i].first.second, s = E[i].second;
        G.adj[x].push_back({y, s}); G.adj[y].push_back({x, s}); G.m++; if (s < 0) G.mneg++;
    }
    for (auto& a : G.adj) std::sort(a.begin(), a.end());
    G.deg.resize(G.n); for (int i = 0; i < G.n; i++) G.deg[i] = (long long)G.adj[i].size();
    return true;
}
