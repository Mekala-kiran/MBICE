// D'Elia-SC: D'Elia, Finocchi, Patrignani (arXiv:2511.03525) run unchanged on the signed
// double cover (x,a)~(y,b) iff s(x,y)=a*b; a maximal cover clique is reported only if the
// copy of its minimum-original-id vertex is '+'. This enumerates every l-isolated maximal
// balanced clique exactly once (theory.md, Lemma 3). Derived from iso.cpp (16/16 Table 2).
//   mode ttt        : Tomita-style pivot enumeration, every maximal clique is
//                     tested for isolation (counts for many l in one pass)
//   mode size|degree|softcore|degeneracy|combo : pruning with Eq. (4)
//        prune node (C,P) if  dE(C,P) + |C||P| - l|C| >= w(P) * (l + |C|)
//        where dE(C,P) = sumdeg(C) - |C|(|C|-1) - |C||P|   (P is fully
//        adjacent to C), and w(P) is |P|, Delta(G[P])+1, tau(G[P]),
//        kappa(G[P])+1, or (combo) size test then softcore test.
// Top level: degeneracy order (Eppstein-Loeffler-Strash); below it Tomita
// pivoting exactly as Algorithm 1. l-isolated: dE(K) < l*|K|.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <cstring>
#include <cstdint>
#include "peakmem.h"
#include "sgraph.h"
using namespace std;
typedef long long ll;

static int n;
static vector<vector<int>> adj;
static vector<ll> deg;
enum Mode { M_TTT, M_SIZE, M_DEGREE, M_SOFTCORE, M_DEGEN, M_COMBO };
static Mode mode;
static ll L;                    // isolation factor for pruning modes
static vector<ll> Ls;           // factors reported by ttt
static vector<ll> cntL;         // counts per factor (ttt)
static ll nMax = 0, nIso = 0, calls = 0, pruned = 0;
// measurement only: non-canonical twins discarded, non-maximal leaves, isolation rejections, output hash
static const vector<long long>* gOrig = nullptr;   // original vertex ids, for LIST output
static ll twins = 0, nonmaxLeaves = 0, isoRej = 0; static unsigned long long hsum = 0, hxor = 0;
static inline unsigned long long mix64(unsigned long long x) { x += 0x9e3779b97f4a7c15ULL; x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL; x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL; return x ^ (x >> 31); }
static vector<ll> sizeHist;     // size histogram of isolated cliques
static vector<int> mark;        // scratch, value = stamp
static int stamp = 0;
static std::vector<int> Kst;      // current clique (cover vertices)
static FILE* listF = nullptr;

static void inter(const vector<int>& A, const vector<int>& B, vector<int>& out) {
    out.clear();
    if (A.size() * 16 < B.size()) {
        for (int x : A) if (binary_search(B.begin(), B.end(), x)) out.push_back(x);
    } else if (B.size() * 16 < A.size()) {
        for (int x : B) if (binary_search(A.begin(), A.end(), x)) out.push_back(x);
    } else {
        size_t i = 0, j = 0;
        while (i < A.size() && j < B.size()) {
            if (A[i] < B[j]) i++; else if (A[i] > B[j]) j++;
            else { out.push_back(A[i]); i++; j++; }
        }
    }
}

// degrees inside G[P]
static void degInP(const vector<int>& P, vector<int>& d) {
    ++stamp; for (int p : P) mark[p] = stamp;
    d.assign(P.size(), 0);
    for (size_t i = 0; i < P.size(); i++) {
        int c = 0; for (int w : adj[P[i]]) if (mark[w] == stamp) c++;
        d[i] = c;
    }
}
static ll boundDegree(const vector<int>& P) {
    vector<int> d; degInP(P, d); int mx = 0; for (int x : d) mx = max(mx, x); return mx + 1;
}
static ll boundSoftcore(const vector<int>& P) {
    // max k such that at least k vertices have degree >= k-1
    vector<int> d; degInP(P, d);
    int m = P.size(); vector<int> cnt(m + 2, 0);
    for (int x : d) cnt[min(x + 1, m + 1)]++;   // vertex supports k <= deg+1
    int acc = 0;
    for (int k = m + 1; k >= 1; k--) { acc += cnt[k]; if (acc >= k) return k; }
    return 0;
}
static ll boundDegen(const vector<int>& P) {
    // degeneracy of G[P] via bucket peeling, returns kappa+1
    vector<int> d; degInP(P, d);
    int m = P.size(); if (m == 0) return 0;
    unordered_map<int,int> idx; idx.reserve(m * 2);
    for (int i = 0; i < m; i++) idx[P[i]] = i;
    int md = 0; for (int x : d) md = max(md, x);
    vector<vector<int>> bucket(md + 1);
    for (int i = 0; i < m; i++) bucket[d[i]].push_back(i);
    vector<char> gone(m, 0); int k = 0, cur = 0, done = 0;
    while (done < m) {
        while (cur <= md && bucket[cur].empty()) cur++;
        if (cur > md) break;
        int i = bucket[cur].back(); bucket[cur].pop_back();
        if (gone[i] || d[i] != cur) continue;
        gone[i] = 1; done++; k = max(k, cur);
        for (int w : adj[P[i]]) {
            auto it = idx.find(w); if (it == idx.end()) continue;
            int j = it->second; if (gone[j]) continue;
            d[j]--; bucket[d[j]].push_back(j); if (d[j] < cur) cur = d[j];
        }
    }
    return (ll)k + 1;
}

static bool pruneTest(ll c, ll sumdegC, const vector<int>& P) {
    if (mode == M_TTT || c == 0) return false;
    ll lhs = sumdegC - c * (c - 1) - L * c;   // dE(C,P)+|C||P|-l|C|
    auto test = [&](ll w) { return lhs >= w * (L + c); };
    switch (mode) {
        case M_SIZE: return test((ll)P.size());
        case M_DEGREE: return test(boundDegree(P));
        case M_SOFTCORE: return test(boundSoftcore(P));
        case M_DEGEN: return test(boundDegen(P));
        case M_COMBO: return test((ll)P.size()) || test(boundSoftcore(P));
        default: return false;
    }
}

static void report(ll k, ll sumdeg) {
    int mn = -1; for (int v : Kst) if (mn < 0 || (v >> 1) < (mn >> 1)) mn = v;
    if (mn & 1) { twins++; return; }    // non-canonical lift: its twin is reported
    nMax++;
    ll out = sumdeg - k * (k - 1);
    if (mode == M_TTT) {
        for (size_t i = 0; i < Ls.size(); i++) if (out < Ls[i] * k) cntL[i]++;
    } else if (out < L * k) {
        nIso++;
        { vector<int> t = Kst; sort(t.begin(), t.end(), [](int a, int b) { return (a >> 1) < (b >> 1); });   // same hash as ABIC
          unsigned long long h = 0x12345; for (int v : t) h = mix64(h ^ ((unsigned long long)(v >> 1) * 2 + (v & 1))); hsum += h; hxor ^= h; }
        if (listF) { vector<int> s = Kst; sort(s.begin(), s.end());
            for (size_t i = 0; i < s.size(); i++) fprintf(listF, "%s%lld%c", i ? " " : "", (*gOrig)[s[i] >> 1], (s[i] & 1) ? '-' : '+');   // original vertex ids
            fprintf(listF, "\n"); }
        if ((ll)sizeHist.size() <= k) sizeHist.resize(k + 1, 0);
        sizeHist[k]++;
    } else isoRej++;
}

static void rec(ll c, ll sumdegC, vector<int>& P, vector<int>& X) {
    calls++;
    if (P.empty()) { if (X.empty()) report(c, sumdegC); else nonmaxLeaves++; return; }
    if (pruneTest(c, sumdegC, P)) { pruned++; return; }
    // pivot in P u X maximising |N(u) n P|
    ++stamp; for (int p : P) mark[p] = stamp;
    int piv = -1, best = -1;
    auto scan = [&](const vector<int>& S) {
        for (int u : S) {
            if ((int)adj[u].size() <= best) continue;
            int cnt = 0; for (int w : adj[u]) if (mark[w] == stamp) cnt++;
            if (cnt > best) { best = cnt; piv = u; }
        }
    };
    scan(P); scan(X);
    vector<int> cand;
    {
        ++stamp; for (int w : adj[piv]) mark[w] = stamp;
        for (int p : P) if (mark[p] != stamp) cand.push_back(p);
    }
    vector<int> P2, X2;
    for (int v : cand) {
        inter(P, adj[v], P2); inter(X, adj[v], X2);
        Kst.push_back(v);
        rec(c + 1, sumdegC + deg[v], P2, X2);
        Kst.pop_back();
        P.erase(lower_bound(P.begin(), P.end(), v));
        X.insert(lower_bound(X.begin(), X.end(), v), v);
    }
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: iso <edgefile> <mode> [l | l1,l2,...]\n"); return 1; }
    string m = argv[2];
    if (m == "ttt") mode = M_TTT; else if (m == "size") mode = M_SIZE; else if (m == "degree") mode = M_DEGREE;
    else if (m == "softcore") mode = M_SOFTCORE; else if (m == "degeneracy") mode = M_DEGEN; else if (m == "combo") mode = M_COMBO;
    else { fprintf(stderr, "bad mode\n"); return 1; }
    string lstr = argc > 3 ? argv[3] : "1,10,20,30,40,50,100,150,200,250";
    { stringstream ss(lstr); string t; while (getline(ss, t, ',')) Ls.push_back(stoll(t)); }
    L = Ls[0];
    auto t0 = chrono::steady_clock::now();
    SGraph G; if (!loadSigned(argv[1], G)) return 1;
    gOrig = &G.origId;
    double tread = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    if (getenv("LIST")) listF = fopen(getenv("LIST"), "w");
    n = 2 * G.n; adj.assign(n, {});
    for (int x = 0; x < G.n; x++) for (auto& e : G.adj[x]) {
        int y = e.first, s = e.second;
        adj[2*x].push_back(2*y + (s > 0 ? 0 : 1));
        adj[2*x+1].push_back(2*y + (s > 0 ? 1 : 0));
    }
    ll mm = 0;
    for (auto& a : adj) { sort(a.begin(), a.end()); mm += a.size(); }
    mm /= 2; deg.resize(n); for (int i = 0; i < n; i++) deg[i] = adj[i].size();
    mark.assign(n, 0);
    // degeneracy order
    vector<int> order; order.reserve(n); vector<int> pos(n);
    {
        int md = 0; for (int i = 0; i < n; i++) md = max(md, (int)deg[i]);
        vector<int> d(n); vector<vector<int>> bucket(md + 1);
        for (int i = 0; i < n; i++) { d[i] = deg[i]; bucket[d[i]].push_back(i); }
        vector<char> gone(n, 0); int cur = 0, kmax = 0;
        while ((int)order.size() < n) {
            while (bucket[cur].empty()) cur++;
            int v = bucket[cur].back(); bucket[cur].pop_back();
            if (gone[v] || d[v] != cur) continue;
            gone[v] = 1; kmax = max(kmax, cur); pos[v] = order.size(); order.push_back(v);
            for (int w : adj[v]) if (!gone[w]) { d[w]--; bucket[d[w]].push_back(w); if (d[w] < cur) cur = d[w]; }
        }
        fprintf(stderr, "cover n=%d m=%lld maxdeg=%d degeneracy=%d\n", n, mm, md, kmax);
    }
    double tload = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    cntL.assign(Ls.size(), 0);
    auto t1 = chrono::steady_clock::now();
    for (int v : order) {
        vector<int> P, X;
        for (int w : adj[v]) (pos[w] > pos[v] ? P : X).push_back(w);
        Kst.assign(1, v);
        rec(1, deg[v], P, X);   // P, X sorted (adjacency sorted)
    }
    double trun = chrono::duration<double>(chrono::steady_clock::now() - t1).count();
    printf("graph=%s n=%d m=%lld mneg=%lld conflicts=%lld cover_n=%d mode=%s load=%.2fs time=%.3fs calls=%lld pruned=%lld maximal_reported=%lld\n",
           argv[1], G.n, G.m, G.mneg, G.conflicts, n, m.c_str(), tload, trun, calls, pruned, nMax);
    if (listF) fclose(listF);
    if (mode == M_TTT) {
        for (size_t i = 0; i < Ls.size(); i++) printf("l=%lld isolated=%lld (%.2f%%)\n", Ls[i], cntL[i], 100.0 * cntL[i] / max(1LL, nMax));
    } else {
        printf("l=%lld isolated=%lld\n", L, nIso);
    }
    printf("read_s=%.3f cover_s=%.3f twins_discarded=%lld nonmax_leaves=%lld iso_rejected=%lld outhash=%016llx:%016llx\n", tread, tload - tread, twins, nonmaxLeaves, isoRej, hsum, hxor);
    printf("vmhwm_kb=%ld\n", peak_mem_kb());
    return 0;
}
