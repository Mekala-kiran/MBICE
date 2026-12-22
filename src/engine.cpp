// mce_base: maximal-clique-enumeration baselines for MBICE, applied per anchor to the
// compatibility graph H_u (anchor gauge), followed by the exact isolation test.
//
// usage: mce_base <signed edge file> <l>
//   MCE=bk      Bron-Kerbosch with pivoting (pivot = first vertex of P u X)
//   MCE=tomita  Tomita-Tanaka-Takahashi pivot (maximise |P n N(p)| over P u X)
//   MCE=els     Eppstein-Loeffler-Strash: degeneracy order of H_u, outer loop, Tomita inside
//   MCE=tomiso  Tomita + the two isolation bounds of ABIC (budget, degree-sum) as pruning
//   MCE=abicb   ABIC's own search (rules R1-R6, R4, max-dd branching, same tie-breaking and anchor setup)
//               re-implemented in this engine's pooled bitsets, for a same-engine comparison with tomiso.
//   AF=1        also apply ABIC's anchor-level feasibility filter (r >= 0, deg(u) <= core(u)+l-1)
//   LIST=<file> write the cliques in the same canonical format as abic / siso
//
// Reduction (anchor gauge). Order V by pi = (deg, id). A maximal balanced clique C has a unique
// pi-minimum u (its anchor). Put sigma(u)=+ and sigma(x)=s(u,x) for x in N(u). Then
//   C = {u} u K  with  K a clique of H_u, the graph on S = N>(u) where x~y iff (x,y) in E and
//   s(x,y) = sigma(x)sigma(y);
//   C is maximal balanced in G  iff  K is maximal in H_u  and  no lower neighbour x in N<(u) is
//   compatible with all of K (only neighbours of u can extend C; their side is forced to sigma(x)).
// The lower neighbours therefore enter Bron-Kerbosch as the initial exclusion set X. Every maximal
// clique produced is a maximal *balanced* clique of G (not a maximal clique of the unsigned graph),
// and each is produced exactly once (unique anchor, Bron-Kerbosch is duplicate-free).
// Isolation is then tested exactly: sum_{v in C} deg(v) - k(k-1) < l k  (k = |C|).
#include "sgraph.h"
#include <chrono>
#include <cstring>
#include "peakmem.h"
using namespace std;
typedef long long ll; typedef unsigned long long u64;

static SGraph G; static ll L; static vector<int> rnk;
static int mode = 1; static bool AF = false; static FILE* listF = nullptr;
static ll nAnch = 0, nFeas = 0, nNodes = 0, nMax = 0, nIsoRej = 0, nOut = 0, nNonMaxS = 0, nNonMaxL = 0,
          prBudget = 0, prSum = 0, maxS = 0, maxL = 0;
static unsigned long long hsum = 0, hxor = 0;

// per-anchor data
static int U, s, nl, WS, WL; static ll rB, degU;
static vector<int> Sv, fac; static vector<ll> sdeg;
static vector<u64> cS, cSL, cLS;          // S-S, S-lower, lower-S compatibility rows
static vector<u64> pool; static vector<int> Rv;
static vector<u64> incS, incXv;            // abicb: I-rows inside S (no self) and lower-neighbour blocker rows
static ll prR2 = 0, prR4 = 0, prR5 = 0, prR6 = 0, nLeaves = 0;
static inline bool tb(const u64* a, int i) { return a[i >> 6] >> (i & 63) & 1; }
static inline void sb(u64* a, int i) { a[i >> 6] |= 1ULL << (i & 63); }
static inline void rb(u64* a, int i) { a[i >> 6] &= ~(1ULL << (i & 63)); }
static inline int pc(const u64* a, int W) { int c = 0; for (int i = 0; i < W; i++) c += __builtin_popcountll(a[i]); return c; }
static inline int pcAnd(const u64* a, const u64* b, int W) { int c = 0; for (int i = 0; i < W; i++) c += __builtin_popcountll(a[i] & b[i]); return c; }
static inline bool anyW(const u64* a, int W) { for (int i = 0; i < W; i++) if (a[i]) return true; return false; }
static inline u64 mix64(u64 x) { x += 0x9e3779b97f4a7c15ULL; x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL; x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL; return x ^ (x >> 31); }

static void emit() {
    nOut++;
    vector<pair<int,int>> t; t.push_back({U, 1});
    for (int i : Rv) t.push_back({Sv[i], fac[i]});
    sort(t.begin(), t.end()); int fl = t[0].second < 0 ? -1 : 1; u64 h = 0x12345;
    for (auto& p : t) h = mix64(h ^ ((u64)p.first * 2 + (p.second * fl > 0 ? 0 : 1)));
    hsum += h; hxor ^= h;
    if (!listF) return;
    for (size_t i = 0; i < t.size(); i++) fprintf(listF, "%s%lld%c", i ? " " : "", G.origId[t[i].first], t[i].second * fl > 0 ? '+' : '-');   // original vertex ids
    fprintf(listF, "\n");
}

// level d holds P (WS words), XS (WS), XL (WL) at pool offset d*(2WS+WL)
static void rec(int d, ll sumR) {
    nNodes++;
    int stride = 2 * WS + WL;
    u64* P = &pool[(size_t)d * stride]; u64* XS = P + WS; u64* XL = XS + WS;
    int np = pc(P, WS);
    if (np == 0) {
        if (anyW(XS, WS)) { nNonMaxS++; return; }
        if (anyW(XL, WL)) { nNonMaxL++; return; }
        nMax++;
        ll k = 1 + (ll)Rv.size(), sum = degU + sumR;
        if (sum - k * (k - 1) < L * k) emit(); else nIsoRej++;
        return;
    }
    if (mode == 4) {
        ll excl = (ll)s - (ll)Rv.size() - np;
        if (excl > rB) { prBudget++; return; }
        // degree-sum bound: S is indexed by (deg,id), so ascending bits give the t smallest degrees
        ll k0 = 1 + (ll)Rv.size(), base = degU + sumR, acc = 0, tmin = max(0LL, (ll)s - rB - (ll)Rv.size());
        bool ok = false; ll t = 0;
        if (tmin == 0 && base - k0 * (k0 - 1) < L * k0) ok = true;
        for (int w = 0; w < WS && !ok; w++) for (u64 m = P[w]; m && !ok; m &= m - 1) {
            int v = w * 64 + __builtin_ctzll(m); acc += sdeg[v]; t++;
            ll k = k0 + t; if (t >= tmin && base + acc - k * (k - 1) < L * k) ok = true; }
        if (!ok) { prSum++; return; }
    }
    // pivot
    const u64* nb = nullptr;
    if (mode == 1) {
        int p = -1;
        for (int w = 0; w < WS && p < 0; w++) if (P[w] | XS[w]) p = w * 64 + __builtin_ctzll(P[w] | XS[w]);
        if (p >= 0) nb = &cS[(size_t)p * WS];
        else { for (int w = 0; w < WL; w++) if (XL[w]) { p = w * 64 + __builtin_ctzll(XL[w]); break; } nb = &cLS[(size_t)p * WS]; }
    } else {
        int best = -1;
        for (int w = 0; w < WS; w++) for (u64 m = P[w] | XS[w]; m; m &= m - 1) {
            int v = w * 64 + __builtin_ctzll(m); int c = pcAnd(P, &cS[(size_t)v * WS], WS);
            if (c > best) { best = c; nb = &cS[(size_t)v * WS]; if (c == np) goto chosen; } }
        for (int w = 0; w < WL; w++) for (u64 m = XL[w]; m; m &= m - 1) {
            int v = w * 64 + __builtin_ctzll(m); int c = pcAnd(P, &cLS[(size_t)v * WS], WS);
            if (c > best) { best = c; nb = &cLS[(size_t)v * WS]; if (c == np) goto chosen; } }
    }
    chosen:
    vector<u64> cand(WS); for (int w = 0; w < WS; w++) cand[w] = P[w] & ~nb[w];
    u64* P2 = P + stride; u64* XS2 = P2 + WS; u64* XL2 = XS2 + WS;
    for (int w = 0; w < WS; w++) for (u64 m = cand[w]; m; m &= m - 1) {
        int v = w * 64 + __builtin_ctzll(m);
        if (mode == 4 && (ll)s - (ll)Rv.size() - pc(P, WS) > rB) { prBudget++; return; }
        const u64* cv = &cS[(size_t)v * WS]; const u64* cvl = &cSL[(size_t)v * WL];
        for (int i = 0; i < WS; i++) { P2[i] = P[i] & cv[i]; XS2[i] = XS[i] & cv[i]; }
        for (int i = 0; i < WL; i++) XL2[i] = XL[i] & cvl[i];
        Rv.push_back(v); rec(d + 1, sumR + sdeg[v]); Rv.pop_back();
        rb(P, v); sb(XS, v);
    }
}

// ---------- abicb: ABIC's search (theory.md section 5) in pooled bitsets ----------
// level d holds In, D, Fr, CA (CA = AND of compatibility rows of In over S), each WS words
static void abicRec(int d, ll b, ll sumIn, int cIn) {
    nNodes++;
    int st = 4 * WS; u64* In = &pool[(size_t)d * st]; u64* D = In + WS; u64* Fr = D + WS; u64* CA = Fr + WS;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int w = 0; w < WS; w++) { u64 m = Fr[w] & ~CA[w]; if (m) { D[w] |= m; Fr[w] &= ~m; b -= __builtin_popcountll(m); changed = true; } }  // R1
        if (b < 0) { prR2++; return; }                                                                                                          // R2
        for (int w = 0; w < WS; w++) for (u64 m = Fr[w]; m; m &= m - 1) {                                                                          // R3
            int x = w * 64 + __builtin_ctzll(m); const u64* ix = &incS[(size_t)x * WS]; bool any = false;
            for (int i = 0; i < WS && !any; i++) if (ix[i] & (In[i] | Fr[i])) any = true;
            if (!any) { rb(Fr, x); sb(In, x); sumIn += sdeg[x]; cIn++; const u64* cx = &cS[(size_t)x * WS]; for (int i = 0; i < WS; i++) CA[i] &= cx[i]; changed = true; }
        }
    }
    for (int w = 0; w < WS; w++) for (u64 m = D[w]; m; m &= m - 1) {                                                                              // R5
        int y = w * 64 + __builtin_ctzll(m); const u64* iy = &incS[(size_t)y * WS]; bool any = false;
        for (int i = 0; i < WS && !any; i++) if (iy[i] & (In[i] | Fr[i])) any = true;
        if (!any) { prR5++; return; }
    }
    for (int x = 0; x < nl; x++) { const u64* bx = &incXv[(size_t)x * WS]; bool any = false;                                                     // R6
        for (int i = 0; i < WS && !any; i++) if (bx[i] & (In[i] | Fr[i])) any = true;
        if (!any) { prR6++; return; } }
    int f = pc(Fr, WS); ll c = 1 + cIn, SF = degU + sumIn;
    {   // R4 (Lemma 8); free vertices in index order are sorted by degree
        ll tlo = max(0LL, (ll)f - b), pre = 0; ll t = 0; bool ok = false;
        if (tlo == 0) { ll k = c; if (SF - k * (k - 1) < L * k) ok = true; }
        for (int w = 0; w < WS && !ok; w++) for (u64 m = Fr[w]; m && !ok; m &= m - 1) {
            int x = w * 64 + __builtin_ctzll(m); t++; pre += sdeg[x];
            if (t < tlo) continue;
            ll k = c + t; ll lb = max(pre, t * (k - 1));
            if (SF + lb - k * (k - 1) < L * k) ok = true; }
        if (!ok) { prR4++; return; }
    }
    if (f == 0) {   // leaf
        nLeaves++; nMax++;
        ll k = c; if (SF - k * (k - 1) < L * k) { Rv.clear(); for (int w = 0; w < WS; w++) for (u64 m = In[w]; m; m &= m - 1) Rv.push_back(w * 64 + __builtin_ctzll(m)); emit(); }
        else nIsoRej++;
        return;
    }
    int bx = -1, bd = -1;
    for (int w = 0; w < WS; w++) for (u64 m = Fr[w]; m; m &= m - 1) { int x = w * 64 + __builtin_ctzll(m); int dd = pcAnd(&incS[(size_t)x * WS], Fr, WS); if (dd > bd) { bd = dd; bx = x; } }
    u64* N = In + st; u64* ND = N + WS; u64* NF = ND + WS; u64* NC = NF + WS;
    // branch A: bx -> D
    for (int i = 0; i < st; i++) N[i] = In[i];
    rb(NF, bx); sb(ND, bx); abicRec(d + 1, b - 1, sumIn, cIn);
    // branch B: bx -> In, its free incompatible vertices -> D
    for (int i = 0; i < st; i++) N[i] = In[i];
    rb(NF, bx); sb(N, bx); { const u64* ib = &incS[(size_t)bx * WS]; const u64* cb = &cS[(size_t)bx * WS];
      for (int i = 0; i < WS; i++) { u64 m = ib[i] & NF[i]; ND[i] |= m; NF[i] &= ~m; NC[i] &= cb[i]; } }
    abicRec(d + 1, b - bd, sumIn + sdeg[bx], cIn + 1);
}

static double tSetup = 0, tSearch = 0;   // measurement only
static long long lazySkipped = 0;
static vector<int> loc, stampv; static int stamp = 0;
static int signOf(int a, int b) { const auto& A = G.adj[a]; auto it = lower_bound(A.begin(), A.end(), make_pair(b, -2));
    return (it != A.end() && it->first == b) ? it->second : 0; }

static void anchor(int u, vector<int>& Sin, vector<pair<int,int>>& low) {
    auto tp0 = chrono::steady_clock::now();
    U = u; degU = G.deg[u]; Sv = Sin; s = (int)Sv.size(); nl = (int)low.size();
    maxS = max(maxS, (ll)s); maxL = max(maxL, (ll)nl);
    if (s == 0) { tSetup += chrono::duration<double>(chrono::steady_clock::now() - tp0).count(); return; }   // {u} alone is never maximal (deg(u) >= 1)
    if (getenv("LAZY") && mode >= 4) {   // construction-free root test (degree-sum bound with In = {}, P = S)
        ll tlo = max(0LL, (ll)s - rB), pre = 0, SF = degU; bool ok = (tlo == 0 && SF < L);
        for (int t = 1; t <= s && !ok; t++) { pre += G.deg[Sv[t-1]]; if (t < tlo) continue; ll k = 1 + t; if (SF + pre - k * (k - 1) < L * k) ok = true; }
        if (!ok) { lazySkipped++; tSetup += chrono::duration<double>(chrono::steady_clock::now() - tp0).count(); return; }
    }
    WS = (s + 63) / 64; WL = max(1, (nl + 63) / 64);
    fac.assign(s, 0); sdeg.assign(s, 0); ++stamp;
    for (int i = 0; i < s; i++) { loc[Sv[i]] = i; stampv[Sv[i]] = stamp; fac[i] = signOf(u, Sv[i]); sdeg[i] = G.deg[Sv[i]]; }
    cS.assign((size_t)s * WS, 0); cSL.assign((size_t)s * WL, 0); cLS.assign((size_t)max(1, nl) * WS, 0);
    for (int i = 0; i < s; i++) { int w = Sv[i];
        if ((ll)G.adj[w].size() <= 4LL * s) { for (auto& e : G.adj[w]) if (stampv[e.first] == stamp) { int j = loc[e.first]; if (e.second == fac[i] * fac[j]) sb(&cS[(size_t)i * WS], j); } }
        else for (int j = 0; j < s; j++) if (j != i) { int sg = signOf(w, Sv[j]); if (sg != 0 && sg == fac[i] * fac[j]) sb(&cS[(size_t)i * WS], j); } }
    for (int x = 0; x < nl; x++) { int xv = low[x].first, fx = low[x].second; u64* row = &cLS[(size_t)x * WS];
        if ((ll)G.adj[xv].size() <= 4LL * s) { for (auto& e : G.adj[xv]) if (stampv[e.first] == stamp) { int j = loc[e.first]; if (e.second == fx * fac[j]) sb(row, j); } }
        else for (int j = 0; j < s; j++) { int sg = signOf(xv, Sv[j]); if (sg != 0 && sg == fx * fac[j]) sb(row, j); }
        for (int j = 0; j < s; j++) if (tb(row, j)) sb(&cSL[(size_t)j * WL], x); }
    if (mode == 5) {
        incS.assign((size_t)s * WS, 0); incXv.assign((size_t)max(1, nl) * WS, 0);
        for (int i = 0; i < s; i++) for (int j = 0; j < s; j++) if (j != i && !tb(&cS[(size_t)i * WS], j)) sb(&incS[(size_t)i * WS], j);
        for (int x = 0; x < nl; x++) { bool any = false;
            for (int j = 0; j < s; j++) if (!tb(&cLS[(size_t)x * WS], j)) { sb(&incXv[(size_t)x * WS], j); any = true; }
            if (!any) { prR6++; tSetup += chrono::duration<double>(chrono::steady_clock::now() - tp0).count(); return; } }      // ABIC: x compatible with all of S -> anchor dead, no search node
        pool.assign((size_t)(s + 3) * 4 * WS, 0);
        u64* Fr = &pool[2 * WS]; u64* CA = Fr + WS;
        for (int j = 0; j < s; j++) { sb(Fr, j); sb(CA, j); }
        { auto tp1 = chrono::steady_clock::now(); tSetup += chrono::duration<double>(tp1 - tp0).count();
          abicRec(0, rB, 0, 0); tSearch += chrono::duration<double>(chrono::steady_clock::now() - tp1).count(); }
        return;
    }
    int stride = 2 * WS + WL; pool.assign((size_t)(s + 3) * stride, 0); Rv.clear();
    auto tp1 = chrono::steady_clock::now(); tSetup += chrono::duration<double>(tp1 - tp0).count();
    struct SearchTimer { chrono::steady_clock::time_point t; ~SearchTimer() { tSearch += chrono::duration<double>(chrono::steady_clock::now() - t).count(); } } stimer{tp1};
    if (mode != 3) {
        u64* P = &pool[0]; u64* XL = P + 2 * WS;
        for (int j = 0; j < s; j++) sb(P, j);
        for (int x = 0; x < nl; x++) sb(XL, x);
        rec(0, 0);
    } else {
        // degeneracy order of H_u, then one Tomita call per vertex with later neighbours as P
        vector<int> dg(s), pos(s), ordv; vector<char> gone(s, 0);
        for (int i = 0; i < s; i++) dg[i] = pc(&cS[(size_t)i * WS], WS);
        for (int it = 0; it < s; it++) { int b = -1; for (int i = 0; i < s; i++) if (!gone[i] && (b < 0 || dg[i] < dg[b])) b = i;
            gone[b] = 1; pos[b] = it; ordv.push_back(b);
            for (int j = 0; j < s; j++) if (!gone[j] && tb(&cS[(size_t)b * WS], j)) dg[j]--; }
        for (int v : ordv) {
            nNodes++;   // the outer-loop step counts as a node
            u64* P = &pool[(size_t)1 * stride]; u64* XS = P + WS; u64* XL = XS + WS;
            const u64* cv = &cS[(size_t)v * WS]; const u64* cvl = &cSL[(size_t)v * WL];
            for (int i = 0; i < WS; i++) { P[i] = 0; XS[i] = 0; }
            for (int j = 0; j < s; j++) if (tb(cv, j)) { if (pos[j] > pos[v]) sb(P, j); else sb(XS, j); }
            for (int i = 0; i < WL; i++) XL[i] = cvl[i];
            Rv.push_back(v); rec(1, sdeg[v]); Rv.pop_back();
        }
        nNodes -= 0;
    }
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: mce_base <edgefile> <l>\n"); return 1; }
    const char* m = getenv("MCE"); string ms = m ? m : "tomita";
    mode = ms == "bk" ? 1 : ms == "tomita" ? 2 : ms == "els" ? 3 : ms == "tomiso" ? 4 : ms == "abicb" ? 5 : -1;
    if (mode < 0) { fprintf(stderr, "MCE must be bk|tomita|els|tomiso|abicb\n"); return 1; }
    AF = getenv("AF") != nullptr; if (getenv("LIST")) listF = fopen(getenv("LIST"), "w");
    auto t0 = chrono::steady_clock::now();
    if (!loadSigned(argv[1], G)) return 1;
    L = atoll(argv[2]); int n = G.n;
    vector<int> ord(n); for (int i = 0; i < n; i++) ord[i] = i;
    sort(ord.begin(), ord.end(), [](int a, int b) { return G.deg[a] != G.deg[b] ? G.deg[a] < G.deg[b] : a < b; });
    rnk.assign(n, 0); for (int i = 0; i < n; i++) rnk[ord[i]] = i;
    vector<int> core(n, 0);
    { ll md = 0; for (int i = 0; i < n; i++) md = max(md, G.deg[i]);
      vector<int> d(n); vector<vector<int>> bucket(md + 1); for (int i = 0; i < n; i++) { d[i] = (int)G.deg[i]; bucket[d[i]].push_back(i); }
      vector<char> gone(n, 0); int cur = 0, cnt = 0, dgn = 0;
      while (cnt < n) { while (bucket[cur].empty()) cur++; int v = bucket[cur].back(); bucket[cur].pop_back();
        if (gone[v] || d[v] != cur) continue; gone[v] = 1; cnt++; dgn = max(dgn, cur); core[v] = dgn;
        for (auto& e : G.adj[v]) { int w = e.first; if (!gone[w] && d[w] > cur) { d[w]--; bucket[d[w]].push_back(w); } } } }
    loc.assign(n, -1); stampv.assign(n, 0);
    double tload = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    auto t1 = chrono::steady_clock::now();
    for (int u = 0; u < n; u++) {
        nAnch++;
        vector<int> Sin; vector<pair<int,int>> low;
        for (auto& e : G.adj[u]) { if (rnk[e.first] > rnk[u]) Sin.push_back(e.first); else low.push_back(e); }
        rB = L - 1 - (ll)low.size();
        if ((AF || mode >= 4) && (rB < 0 || G.deg[u] > core[u] + L - 1)) continue;
        nFeas++;
        sort(Sin.begin(), Sin.end(), [](int x, int y) { return rnk[x] < rnk[y]; });
        anchor(u, Sin, low);
    }
    double trun = chrono::duration<double>(chrono::steady_clock::now() - t1).count();
    if (listF) fclose(listF);
    long hwm = peak_mem_kb();
    printf("graph=%s n=%d m=%lld mode=%s AF=%d l=%lld load=%.2fs time=%.3fs anchors=%lld/%lld max_s=%lld max_low=%lld nodes=%lld "
           "maximal_balanced=%lld iso_rejected=%lld nonmax_leaf_S=%lld nonmax_leaf_low=%lld prune_budget=%lld prune_sum=%lld "
           "setup_s=%.3f search_s=%.3f leaves=%lld prune_R2=%lld prune_R4=%lld prune_R5=%lld prune_R6=%lld outhash=%016llx:%016llx vmhwm_kb=%ld\n", argv[1], n, G.m, ms.c_str(), (int)AF, L, tload, trun, nFeas, nAnch, maxS, maxL, nNodes,
           nMax, nIsoRej, nNonMaxS, nNonMaxL, prBudget, prSum, tSetup, tSearch, nLeaves, prR2, prR4, prR5, prR6, hsum, hxor, hwm);
    printf("lazy_skipped=%lld\n", lazySkipped);
    printf("l=%lld isolated=%lld\n", L, nOut);
    return 0;
}
