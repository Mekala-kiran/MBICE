#include <cstring>
// ABIC-3: ABIC + round-3 extensions (theory_v3.md): EXT_SPX = SP-tree profile enumeration (Thm S4/S5),
// EXT_ADA = adaptive switching rule (Thm A1). Also prints an order-independent output hash and peak RSS.
// ABIC-X: ABIC + extensions (theory_ext.md). ABIC itself is unchanged in ../mbice/abic.cpp.
// Env switches (all off = exactly ABIC): EXT_W (Lemma E4 witness propagation), EXT_CB (Lemma E3
// clique-partition degree-sum bound), EXT_PP (Theorem E5 component product phase with exact
// extension oracle), EXT_DA (Theorem E7 double anchoring). Original header follows.
// ABIC: Anchored Budgeted Isolated balanced Clique enumeration (theory.md, Section 5).
// usage: abic <signed edge file> <l>        env LIST=<file> writes the cliques
// For each feasible anchor u (pi = (deg,id) order; |N<(u)| <= l-1, deg(u) <= core(u)+l-1):
//   S = N>(u) with factions s(u,.), incompatibility graph I_u on S, budget r = l-1-|N<(u)|;
//   enumerate minimal vertex covers D of I_u with |D| <= r by branching (x->D | x->In, I(x)->D)
//   with reductions R1-R6 and the degree-sum bound (Lemma 8); output {u} u (S\D) if l-isolated.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <functional>
#include <cmath>
#include "peakmem.h"
#include "sgraph.h"
using namespace std;
typedef long long ll;
typedef uint64_t u64;

static SGraph G;
static ll L;
static vector<int> rnk;               // position in pi
static vector<int> loc, stampv; static int stamp = 0;
static FILE* listF = nullptr;
// stats
static ll nAnchors = 0, nFeasible = 0, nNodes = 0, nLeaves = 0, nOut = 0, nMaximalLeaves = 0;
static ll prR2 = 0, prR4 = 0, prR5 = 0, prR6 = 0;
// ablation switches (env): NOR4 = no degree-sum bound; NOBUDGET = no anchor budget/feasibility
// (every vertex is an anchor, r = infinity: plain minimal-cover enumeration + leaf isolation check);
// NOCORE = drop the deg(u) <= core(u)+l-1 feasibility test only.
static bool optR4 = true, optBudget = true, optCore = true, optDelia = false;
static bool extW = false, extCB = false, extPP = false, extDA = false;
static bool extPPG = false; static long long ppgDeclined = 0; static const double GAMMA = 4.0; // EXT_PPG: product-gain entry rule
static ll ppEntries = 0, ppNodes = 0, ppSkipped = 0, wForced = 0;
static ll curSumIn0 = 0; static int curCIn0 = 0;   // In fixed at subproblem start (DA forces v)
// DELIA = replace R4 by D'Elia et al.'s Eq.(4) with the size bound (w = |Free|); used with NOBUDGET
// to compare the two bounds inside the same engine.

struct BS {  // fixed-width bitset, width set per anchor
    static int W;
    vector<u64> w;
    BS() : w(W, 0) {}
    void set(int i) { w[i >> 6] |= 1ULL << (i & 63); }
    void reset(int i) { w[i >> 6] &= ~(1ULL << (i & 63)); }
    bool test(int i) const { return w[i >> 6] >> (i & 63) & 1; }
    bool any() const { for (u64 x : w) if (x) return true; return false; }
    int count() const { int c = 0; for (u64 x : w) c += __builtin_popcountll(x); return c; }
};
int BS::W = 1;
static inline bool andAny(const BS& a, const BS& b) { for (int i = 0; i < BS::W; i++) if (a.w[i] & b.w[i]) return true; return false; }
static inline bool andAny3(const BS& a, const BS& b, const BS& c) { for (int i = 0; i < BS::W; i++) if (a.w[i] & (b.w[i] | c.w[i])) return true; return false; }
static inline int andCount(const BS& a, const BS& b) { int c = 0; for (int i = 0; i < BS::W; i++) c += __builtin_popcountll(a.w[i] & b.w[i]); return c; }

// per-anchor data
static int U, s;
static vector<int> Sv; static vector<int> fac; static vector<ll> sdeg;
static vector<BS> inc;                // incompatibility inside S
static vector<BS> incX;               // for x in N<(u): S-vertices incompatible with x

static int signOf(int a, int b) {   // sign of edge (a,b), 0 if absent
    const auto& A = G.adj[a];
    auto it = lower_bound(A.begin(), A.end(), make_pair(b, -2));
    if (it != A.end() && it->first == b) return it->second;
    return 0;
}

static unsigned long long hsum = 0, hxor = 0;
static inline unsigned long long mix64(unsigned long long x) { x += 0x9e3779b97f4a7c15ULL; x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL; x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL; return x ^ (x >> 31); }
static void emit(const BS& In) {
    nOut++;
    { vector<pair<int,int>> t; t.push_back({U, 1});
      for (int i = 0; i < s; i++) if (In.test(i)) t.push_back({Sv[i], fac[i]});
      sort(t.begin(), t.end()); int fl = t[0].second < 0 ? -1 : 1; unsigned long long h = 0x12345;
      for (auto& p : t) h = mix64(h ^ ((unsigned long long)p.first * 2 + (p.second * fl > 0 ? 0 : 1)));
      hsum += h; hxor ^= h; }
    if (!listF) return;
    vector<pair<int,int>> t; t.push_back({U, 1});
    for (int i = 0; i < s; i++) if (In.test(i)) t.push_back({Sv[i], fac[i]});
    sort(t.begin(), t.end());
    int flip = t[0].second < 0 ? -1 : 1;
    for (size_t i = 0; i < t.size(); i++) fprintf(listF, "%s%lld%c", i ? " " : "", G.origId[t[i].first], t[i].second * flip > 0 ? '+' : '-');   // original vertex ids
    fprintf(listF, "\n");
}


static void emit(const BS& In);
// ---------------- Theorem E5: component product phase with exact extension oracle ----------------
static const int TAU = 16, KAPPA = 10;
struct Opt { ll t, w; unsigned beta; u64 lo; vector<int> verts; };
static void emitSet(const BS& In, const vector<vector<Opt>>& opts, const vector<int>& pick);
static bool productPhase(const BS& In, const BS& D, const BS& Fr, ll b, ll sumIn, int cIn) {
    // components of I[Free]
    // word-parallel BFS over the free set (same components, same order as a scalar scan)
    vector<vector<int>> comps; vector<u64> rem = Fr.w;
    for (int wi = 0; wi < BS::W; wi++) while (rem[wi]) {
        int x = wi * 64 + __builtin_ctzll(rem[wi]); rem[wi] &= rem[wi] - 1;
        vector<int> st{x}, mem;
        while (!st.empty()) { int y = st.back(); st.pop_back(); mem.push_back(y);
            if ((int)mem.size() > TAU) { ppSkipped++; return false; }
            for (int wj = 0; wj < BS::W; wj++) { u64 nb = inc[y].w[wj] & rem[wj]; rem[wj] &= ~nb;
                while (nb) { st.push_back(wj * 64 + __builtin_ctzll(nb)); nb &= nb - 1; } } }
        sort(mem.begin(), mem.end()); comps.push_back(mem);
    }
    // pending covering constraints: P_X (lower neighbours not yet blocked) and P_D (drops without witness)
    vector<const BS*> pend;
    for (auto& ix : incX) if (!andAny(ix, In)) pend.push_back(&ix);
    for (int y = 0; y < s; y++) if (D.test(y) && !andAny(inc[y], In)) pend.push_back(&inc[y]);
    int P = (int)pend.size(); if (P > KAPPA) { ppSkipped++; return false; }
    int q = (int)comps.size(); ll T = 0; for (auto& c2 : comps) T += (ll)c2.size();
    if ((ll)(q + 1) * (1LL << P) * (T + 1) > 4000000LL) { ppSkipped++; return false; }
    if (extPPG) { // ADA rule for the one-level phase: enter only if the DP table is no larger than
        // ABIC's own worst-case leaf bound for this node (Theorem A1 with the PP cost in place of SPX).
        double abicB = min(pow(2.0, (double)b), pow(1.4656, (double)T)) * (double)(T + 1);
        double dpB = (double)(q + 1) * (double)(1LL << P) * (double)(T + 1);
        if (dpB > abicB) { ppgDeclined++; return false; } }
    ppEntries++;
    // options: maximal independent sets of I[C] (= maximal cliques of the compatibility graph on C)
    vector<vector<Opt>> opts(q);
    for (int ci = 0; ci < q; ci++) {
        auto& mem = comps[ci]; int z = (int)mem.size();
        vector<unsigned> comp_ok(z, 0);   // compatible-within-component masks
        for (int i = 0; i < z; i++) for (int j = 0; j < z; j++) if (i != j && !inc[mem[i]].test(mem[j])) comp_ok[i] |= 1u << j;
        // Bron-Kerbosch with pivot on <=16-bit masks
        vector<unsigned> res;
        function<void(unsigned, unsigned, unsigned)> bk = [&](unsigned R, unsigned Pm, unsigned Xm) {
            if (!Pm && !Xm) { res.push_back(R); return; }
            unsigned ux = Pm | Xm; int piv = __builtin_ctz(ux); int best = -1;
            for (unsigned m = ux; m; m &= m - 1) { int v = __builtin_ctz(m); int cnt = __builtin_popcount(Pm & comp_ok[v]); if (cnt > best) { best = cnt; piv = v; } }
            for (unsigned m = Pm & ~comp_ok[piv]; m; m &= m - 1) { int v = __builtin_ctz(m);
                bk(R | (1u << v), Pm & comp_ok[v], Xm & comp_ok[v]); Pm &= ~(1u << v); Xm |= 1u << v; } };
        bk(0, (z == 32 ? ~0u : ((1u << z) - 1)), 0);
        for (unsigned R : res) {
            Opt o; o.t = __builtin_popcount(R); o.w = 0; o.beta = 0; o.lo = 0;
            for (unsigned m = R; m; m &= m - 1) { int v = mem[__builtin_ctz(m)]; o.w += sdeg[v]; o.verts.push_back(v); }
            for (int pi = 0; pi < P; pi++) for (int v : o.verts) if (pend[pi]->test(v)) { o.beta |= 1u << pi; break; }
            opts[ci].push_back(o);
        }
    }
    // suffix DP: F[i][mu][t] = min weight of choices for comps i..q-1 with total size t whose beta-union covers mu
    const ll INF = (ll)4e18; int M = 1 << P;
    vector<vector<vector<ll>>> F(q + 1, vector<vector<ll>>(M, vector<ll>(T + 1, INF)));
    F[q][0][0] = 0;
    for (int i = q - 1; i >= 0; i--) for (int mu = 0; mu < M; mu++) for (auto& o : opts[i]) {
        int mu2 = mu & ~o.beta; auto& src = F[i + 1][mu2]; auto& dst = F[i][mu];
        for (ll t = 0; t + o.t <= T; t++) if (src[t] < INF && src[t] + o.w < dst[t + o.t]) dst[t + o.t] = src[t] + o.w; }
    ll c0 = 1 + cIn, S0 = G.deg[U] + sumIn, freeCnt = T;
    auto feasible = [&](int i, int mu, ll tp, ll wp) {   // exists completion of comps i.. ?
        auto& row = F[i][mu];
        for (ll t = 0; t <= T; t++) if (row[t] < INF) { ll k = c0 + tp + t;
            if (tp + t >= freeCnt - b && S0 + wp + row[t] < k * (k - 1 + L)) return true; }
        return false; };
    vector<int> pick(q, -1);
    function<void(int, int, ll, ll)> dfs = [&](int i, int mu, ll tp, ll wp) {
        ppNodes++; nNodes++;
        if (i == q) { nLeaves++; emitSet(In, opts, pick); return; }
        for (int oi = 0; oi < (int)opts[i].size(); oi++) { auto& o = opts[i][oi];
            if (!feasible(i + 1, mu & ~o.beta, tp + o.t, wp + o.w)) continue;
            pick[i] = oi; dfs(i + 1, mu & ~o.beta, tp + o.t, wp + o.w); }
    };
    if (feasible(0, M - 1, 0, 0)) dfs(0, M - 1, 0, 0); else prR4++;
    return true;
}

static void emitSet(const BS& In, const vector<vector<Opt>>& opts, const vector<int>& pick) {
    BS K = In; for (size_t i = 0; i < pick.size(); i++) for (int v : opts[i][pick[i]].verts) K.set(v);
    emit(K);
}
// ---------------- Round 3: SP-tree profile enumeration (SPX) + adaptive rule (ADA) ----------------
static bool extSPX = false, extADA = false;
static ll spxEntries = 0, spxNodes = 0, spxReject = 0, spxDeclined = 0, spxEval = 0;
static const int SPX_KAP = 4, SPX_BLOCK = 64; static const ll SPX_MAXOPT = 200000;
struct SNode { int type; vector<int> ch; vector<int> verts; vector<Opt> opts; vector<ll> pr; vector<vector<ll>> suf; };
static vector<SNode> SN; static int SK, ST; static ll SINF = (ll)4e18;
static int spBuild(const vector<int>& C) {   // returns node index; type 0 leaf/block, 1 series, 2 parallel
    int id = (int)SN.size(); SN.push_back(SNode()); int z = (int)C.size();
    if (z > 1) {
        for (int pass = 0; pass < 2; pass++) {   // pass 0: components of I[C] (series); 1: of H[C] (parallel)
            vector<int> lab(z, -1); int nc = 0;
            for (int i = 0; i < z; i++) if (lab[i] < 0) { vector<int> st{i}; lab[i] = nc;
                while (!st.empty()) { int a = st.back(); st.pop_back();
                    for (int j = 0; j < z; j++) if (lab[j] < 0) { bool e = inc[C[a]].test(C[j]); if (pass == 0 ? e : !e) { lab[j] = nc; st.push_back(j); } } }
                nc++; }
            if (nc >= 2) { vector<vector<int>> parts(nc); for (int i = 0; i < z; i++) parts[lab[i]].push_back(C[i]);
                SN[id].type = pass == 0 ? 1 : 2;
                for (auto& p : parts) { int c = spBuild(p); SN[id].ch.push_back(c); }
                return id; }
        }
    }
    SN[id].type = 0; SN[id].verts = C; return id;
}
static inline ll& PR(vector<ll>& t, int mu, int tt) { return t[(size_t)mu * (ST + 1) + tt]; }
static vector<ll> spConv(const vector<ll>& A, const vector<ll>& B) {
    vector<ll> Cc((size_t)(1 << SK) * (ST + 1), SINF);
    for (int mu = 0; mu < (1 << SK); mu++) for (int sub = mu;; sub = (sub - 1) & mu) {
        int rest = mu ^ sub; const ll* a = &A[(size_t)sub * (ST + 1)]; const ll* bb = &B[(size_t)rest * (ST + 1)]; ll* c = &Cc[(size_t)mu * (ST + 1)];
        for (int t1 = 0; t1 <= ST; t1++) if (a[t1] < SINF) for (int t2 = 0; t1 + t2 <= ST; t2++) if (bb[t2] < SINF && a[t1] + bb[t2] < c[t1 + t2]) c[t1 + t2] = a[t1] + bb[t2];
        if (sub == 0) break; }
    return Cc;
}
static bool spxPhase(const BS& In, const BS& D, const BS& Fr, ll b, ll sumIn, int cIn) {
    int T = Fr.count();
    double A = min(pow(2.0, (double)b), pow(1.4656, (double)T));
    if (extADA && A <= (double)T) return false;       // ABIC subtree provably tiny: never worth evaluating
    vector<const BS*> pend;
    for (auto& ix : incX) if (!andAny(ix, In)) pend.push_back(&ix);
    for (int y = 0; y < s; y++) if (D.test(y) && !andAny(inc[y], In)) pend.push_back(&inc[y]);
    if ((int)pend.size() > SPX_KAP) { spxDeclined++; return false; }
    SK = (int)pend.size(); ST = T;
    vector<int> F; for (int x = 0; x < s; x++) if (Fr.test(x)) F.push_back(x);
    SN.clear(); int root = spBuild(F); spxEval++;
    // cost of SPX (Thm S5 non-output part) vs ABIC bound (Thm 4)
    double Bc = (double)T * T * T / 64.0; ll nopt = 0;
    for (auto& nd : SN) if (nd.type == 0) { int z = (int)nd.verts.size(); if (z > SPX_BLOCK) { spxDeclined++; return false; } Bc += pow(3.0, z / 3.0) * z; }
    Bc += (double)SN.size() * pow(3.0, SK) * T * T;
    if (extADA && !(Bc < A * T * T * T / 64.0)) { spxDeclined++; return false; }
    // options of leaves/blocks
    for (auto& nd : SN) if (nd.type == 0) {
        int z = (int)nd.verts.size(); vector<u64> ok(z, 0);
        for (int i = 0; i < z; i++) for (int j = 0; j < z; j++) if (i != j && !inc[nd.verts[i]].test(nd.verts[j])) ok[i] |= 1ULL << j;
        vector<u64> res;
        function<void(u64, u64, u64)> bk = [&](u64 R, u64 Pm, u64 Xm) {
            if ((ll)res.size() > SPX_MAXOPT) return;
            if (!Pm && !Xm) { res.push_back(R); return; }
            u64 ux = Pm | Xm; int piv = __builtin_ctzll(ux), best = -1;
            for (u64 m = ux; m; m &= m - 1) { int v = __builtin_ctzll(m); int cnt = __builtin_popcountll(Pm & ok[v]); if (cnt > best) { best = cnt; piv = v; } }
            for (u64 m = Pm & ~ok[piv]; m; m &= m - 1) { int v = __builtin_ctzll(m); bk(R | (1ULL << v), Pm & ok[v], Xm & ok[v]); Pm &= ~(1ULL << v); Xm |= 1ULL << v; } };
        bk(0, z == 64 ? ~0ULL : ((1ULL << z) - 1), 0);
        if ((ll)res.size() > SPX_MAXOPT) { spxDeclined++; return false; }
        nopt += (ll)res.size();
        for (u64 R : res) { Opt o; o.t = __builtin_popcountll(R); o.w = 0; o.beta = 0; o.lo = 0;
            for (u64 m = R; m; m &= m - 1) { int v = nd.verts[__builtin_ctzll(m)]; o.w += sdeg[v]; o.verts.push_back(v); }
            for (int pi = 0; pi < SK; pi++) for (int v : o.verts) if (pend[pi]->test(v)) { o.beta |= 1u << pi; break; }
            nd.opts.push_back(o); }
    }
    spxEntries++;
    size_t TS = (size_t)(1 << SK) * (ST + 1);
    // profiles bottom-up (children have larger indices than parents)
    for (int id = (int)SN.size() - 1; id >= 0; id--) { auto& nd = SN[id]; nd.pr.assign(TS, SINF);
        if (nd.type == 0) { for (auto& o : nd.opts) for (int mu = 0; mu < (1 << SK); mu++) if ((mu & ~o.beta) == 0) { ll& r = PR(nd.pr, mu, (int)o.t); if (o.w < r) r = o.w; } }
        else if (nd.type == 2) { for (int c : nd.ch) for (size_t i = 0; i < TS; i++) nd.pr[i] = min(nd.pr[i], SN[c].pr[i]); }
        else { int q = (int)nd.ch.size(); nd.suf.assign(q + 1, vector<ll>());
            vector<ll> idt(TS, SINF); idt[0] = 0; nd.suf[q] = idt;
            for (int i = q - 1; i >= 0; i--) nd.suf[i] = spConv(SN[nd.ch[i]].pr, nd.suf[i + 1]);
            nd.pr = nd.suf[0]; } }
    ll c0 = 1 + cIn, S0 = G.deg[U] + sumIn; int FULL = (1 << SK) - 1;
    auto completable = [&](const vector<ll>& Out, ll to, ll wo, unsigned beta) {
        int need = FULL & ~beta; const ll* row = &Out[(size_t)need * (ST + 1)];
        for (int t = 0; t + to <= ST; t++) if (row[t] < SINF) { ll k = c0 + to + t;
            if (to + t >= (ll)T - b && S0 + wo + row[t] < k * (k - 1 + L)) return true; }
        return false; };
    // Static right-suffix profiles (Lemma S7): RS(v) = convolution of the right siblings of all series
    // ancestors of v; TH(v) = Pr_v (*) RS(v). Then every feasibility test is a shift + O(T) scan.
    vector<vector<ll>> RS(SN.size()), TH(SN.size());
    { vector<ll> Id(TS, SINF); Id[0] = 0; RS[root] = Id;
      for (int id = 0; id < (int)SN.size(); id++) { auto& nd = SN[id];   // parents precede children
          if (nd.type == 2) for (int c : nd.ch) { RS[c] = RS[id]; TH[c] = spConv(SN[c].pr, RS[id]); }
          else if (nd.type == 1) { int q = (int)nd.ch.size(); for (int i = 0; i < q; i++) RS[nd.ch[i]] = spConv(RS[id], nd.suf[i + 1]); } } }
    auto feas = [&](const vector<ll>& R, ll tp, ll wp, unsigned bp) {
        int need = FULL & ~bp; const ll* row = &R[(size_t)need * (ST + 1)];
        for (int t = 0; t + tp <= ST; t++) if (row[t] < SINF) { ll k = c0 + tp + t;
            if (tp + t >= (ll)T - b && S0 + wp + row[t] < k * (k - 1 + L)) return true; }
        return false; };
    vector<const Opt*> chosen; vector<int> stk{root};
    function<void(ll, ll, unsigned)> run = [&](ll tp, ll wp, unsigned bp) {
        spxNodes++; nNodes++;
        if (stk.empty()) { BS K = In; for (auto* o : chosen) for (int v : o->verts) K.set(v); nLeaves++; emit(K); return; }
        int v = stk.back(); stk.pop_back(); auto& nd = SN[v];
        if (nd.type == 1) { for (int i = (int)nd.ch.size() - 1; i >= 0; i--) stk.push_back(nd.ch[i]); run(tp, wp, bp); for (size_t i = 0; i < nd.ch.size(); i++) stk.pop_back(); }
        else if (nd.type == 2) {
            for (int c : nd.ch) {
                if (!feas(TH[c], tp, wp, bp)) { spxReject++; continue; }
                stk.push_back(c); run(tp, wp, bp); stk.pop_back(); } }
        else { for (auto& o : nd.opts) { if (!feas(RS[v], tp + o.t, wp + o.w, bp | o.beta)) { spxReject++; continue; }
                chosen.push_back(&o); run(tp + o.t, wp + o.w, bp | o.beta); chosen.pop_back(); } }
        stk.push_back(v);
    };
    run(0, 0, 0);
    return true;
}

static void search(BS In, BS D, BS Fr, ll b, ll sumIn, int cIn) {
    nNodes++;
    // reductions R1, R3 to a fixed point
    bool changed = true;
    while (changed) {
        changed = false;
        for (int x = 0; x < s; x++) if (Fr.test(x) && andAny(inc[x], In)) {       // R1
            Fr.reset(x); D.set(x); b--; changed = true;
        }
        if (b < 0) { prR2++; return; }                                            // R2
        for (int x = 0; x < s; x++) if (Fr.test(x) && !andAny3(inc[x], In, Fr)) { // R3
            Fr.reset(x); In.set(x); sumIn += sdeg[x]; cIn++; changed = true;
        }
        if (extW && !changed) {   // Lemma E4: unit covering clauses force a keep
            auto unitForce = [&](const BS& need) -> int {   // -2: violated, -1: nothing, else forced index
                if (andAny(need, In)) return -1;
                int cnt = 0, who = -1;
                for (int i = 0; i < BS::W && cnt < 2; i++) { u64 m = need.w[i] & Fr.w[i]; while (m && cnt < 2) { who = i * 64 + __builtin_ctzll(m); cnt++; m &= m - 1; } }
                if (cnt == 0) return -2; return cnt == 1 ? who : -1; };
            int f2 = -1;
            for (auto& ix : incX) { int r2 = unitForce(ix); if (r2 == -2) { prR6++; return; } if (r2 >= 0) { f2 = r2; break; } }
            if (f2 < 0) for (int y = 0; y < s && f2 < 0; y++) if (D.test(y)) { int r2 = unitForce(inc[y]); if (r2 == -2) { prR5++; return; } if (r2 >= 0) f2 = r2; }
            if (f2 >= 0) { Fr.reset(f2); In.set(f2); sumIn += sdeg[f2]; cIn++; changed = true; wForced++; }
        }
    }
    for (int y = 0; y < s; y++) if (D.test(y) && !andAny3(inc[y], In, Fr)) { prR5++; return; }  // R5
    for (auto& ix : incX) if (!andAny3(ix, In, Fr)) { prR6++; return; }                       // R6
    // R4: degree-sum bound (Lemma 8). Free vertices in index order are sorted by degree.
    int f = Fr.count();
    ll c = 1 + cIn, SF = G.deg[U] + sumIn;
    {
        ll tlo = max(0LL, (ll)f - b), pre = 0; int t = 0; bool ok = false;
        if (tlo == 0) { ll k = c; if (SF - k * (k - 1) < L * k) ok = true; }
        for (int x = 0; x < s && !ok; x++) if (Fr.test(x)) {
            t++; pre += sdeg[x];
            if (t < tlo) continue;
            ll k = c + t; ll lb = max(pre, (ll)t * (k - 1));
            if (SF + lb - k * (k - 1) < L * k) ok = true;
        }
        if (extCB && ok) {   // Lemma E3: kept set takes <= 1 vertex per I-clique of a greedy partition
            vector<int> rep; vector<BS> cls;    // classes built in ascending-degree order
            for (int x = 0; x < s; x++) if (Fr.test(x)) {
                bool put = false;
                for (size_t j = 0; j < cls.size(); j++) {   // x must be incompatible with all members
                    bool allInc = true; for (int i = 0; i < BS::W; i++) if ((cls[j].w[i] & ~inc[x].w[i]) != 0) { allInc = false; break; }
                    if (allInc) { cls[j].set(x); put = true; break; }
                }
                if (!put) { BS nb; nb.set(x); cls.push_back(nb); rep.push_back(x); }
            }
            int p = (int)rep.size(); ll tlo2 = max(0LL, (ll)f - b); bool ok2 = false; ll pre2 = 0;
            if (tlo2 == 0) { ll k = c; if (SF - k * (k - 1) < L * k) ok2 = true; }
            for (int t2 = 1; t2 <= p && !ok2; t2++) { pre2 += sdeg[rep[t2 - 1]]; if (t2 < tlo2) continue;
                ll k = c + t2; ll lb = max(pre2, (ll)t2 * (k - 1)); if (SF + lb - k * (k - 1) < L * k) ok2 = true; }
            if (!ok2) { prR4++; return; }
        }
        if (optDelia) {   // D'Elia Eq.(4), size bound: prune iff Sum_C - c(c-1) - c*t >= l*(c+t) at t=|Free|
            ll t2 = f; ok = !(SF - c * (c - 1) - c * t2 >= L * (c + t2));
            if (!ok) { prR4++; return; }
        } else if (!ok && optR4) { prR4++; return; }
    }
    if (f == 0) {                                                                 // leaf
        nLeaves++; nMaximalLeaves++;
        ll k = c; if (SF - k * (k - 1) < L * k) emit(In);
        return;
    }
    if ((extSPX || extADA) && spxPhase(In, D, Fr, b, sumIn, cIn)) return;
    if (extPP && productPhase(In, D, Fr, b, sumIn, cIn)) return;
    int bx = -1, bd = -1;
    for (int x = 0; x < s; x++) if (Fr.test(x)) { int dd = andCount(inc[x], Fr); if (dd > bd) { bd = dd; bx = x; } }
    // branch A: bx -> D
    { BS D2 = D, F2 = Fr; F2.reset(bx); D2.set(bx); search(In, D2, F2, b - 1, sumIn, cIn); }
    // branch B: bx -> In, its free incompatible vertices -> D
    { BS I2 = In, D2 = D, F2 = Fr; F2.reset(bx); I2.set(bx);
      for (int i = 0; i < BS::W; i++) { u64 m = inc[bx].w[i] & F2.w[i]; D2.w[i] |= m; F2.w[i] &= ~m; }
      search(I2, D2, F2, b - bd, sumIn + sdeg[bx], cIn + 1); }
}

static ll maxS = 0;
static double tSetup = 0, tSearch = 0;   // measurement only
static long long lazySkipped = 0;
static void runSub(int u, const vector<int>& Sin, const vector<pair<int,int>>& low, ll r, int forced) {
        auto tp0 = chrono::steady_clock::now();
        U = u; Sv.clear(); fac.clear(); sdeg.clear();
        Sv = Sin;
        sort(Sv.begin(), Sv.end(), [](int a, int b) { return rnk[a] < rnk[b]; });
        s = (int)Sv.size(); maxS = max(maxS, (ll)s);
        BS::W = max(1, (s + 63) / 64);
        if (getenv("LAZY")) {   // construction-free root test: Lemma 8 needs only the sorted degrees of S
            ll tlo = max(0LL, (ll)s - r), pre = 0, SF = G.deg[u]; bool ok = (tlo == 0 && SF < L);
            for (int t = 1; t <= s && !ok; t++) { pre += G.deg[Sv[t-1]]; if (t < tlo) continue; ll k = 1 + t; if (SF + max(pre, (ll)t * (k - 1)) - k * (k - 1) < L * k) ok = true; }
            if (!ok) { lazySkipped++; prR4++; tSetup += chrono::duration<double>(chrono::steady_clock::now() - tp0).count(); return; }
        }
        ++stamp;
        for (int i = 0; i < s; i++) { loc[Sv[i]] = i; stampv[Sv[i]] = stamp; fac.push_back(signOf(u, Sv[i])); sdeg.push_back(G.deg[Sv[i]]); }
        // incompatibility inside S
        inc.assign(s, BS());
        for (int i = 0; i < s; i++) {
            for (int j = 0; j < s; j++) if (j != i) inc[i].set(j);
            int w = Sv[i];
            if ((ll)G.adj[w].size() <= 4LL * s) {
                for (auto& e : G.adj[w]) if (stampv[e.first] == stamp) { int j = loc[e.first]; if (e.second == fac[i] * fac[j]) inc[i].reset(j); }
            } else {
                for (int j = 0; j < s; j++) if (j != i) { int sg = signOf(w, Sv[j]); if (sg != 0 && sg == fac[i] * fac[j]) inc[i].reset(j); }
            }
        }
        // lower neighbours: S-vertices incompatible with x
        incX.clear(); bool dead = false;
        for (auto& e : low) {
            int x = e.first, fx = e.second; BS b0;
            for (int j = 0; j < s; j++) b0.set(j);
            if ((ll)G.adj[x].size() <= 4LL * s) {
                for (auto& f : G.adj[x]) if (stampv[f.first] == stamp) { int j = loc[f.first]; if (f.second == fx * fac[j]) b0.reset(j); }
            } else {
                for (int j = 0; j < s; j++) { int sg = signOf(x, Sv[j]); if (sg != 0 && sg == fx * fac[j]) b0.reset(j); }
            }
            if (!b0.any()) { dead = true; break; }   // x compatible with all of S: no maximal clique here
            incX.push_back(b0);
        }
        if (dead) { prR6++; tSetup += chrono::duration<double>(chrono::steady_clock::now() - tp0).count(); return; }
        BS In, D, Fr; for (int i = 0; i < s; i++) Fr.set(i);
        ll sumIn = 0; int cIn = 0;
        if (forced >= 0) { int j = loc[forced]; Fr.reset(j); In.set(j); sumIn = sdeg[j]; cIn = 1; }
        auto tp1 = chrono::steady_clock::now(); tSetup += chrono::duration<double>(tp1 - tp0).count();
        search(In, D, Fr, r, sumIn, cIn);
        tSearch += chrono::duration<double>(chrono::steady_clock::now() - tp1).count();
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: abic <edgefile> <l>\n"); return 1; }
    auto t0 = chrono::steady_clock::now();
    if (!loadSigned(argv[1], G)) return 1;
    L = atoll(argv[2]);
    optR4 = !getenv("NOR4"); optBudget = !getenv("NOBUDGET"); optCore = !getenv("NOCORE"); optDelia = getenv("DELIA") != nullptr;
    extW = getenv("EXT_W") != nullptr; extCB = getenv("EXT_CB") != nullptr; extPP = getenv("EXT_PP") != nullptr; extDA = getenv("EXT_DA") != nullptr; extSPX = getenv("EXT_SPX") != nullptr; extPPG = getenv("EXT_PPG") != nullptr; extADA = getenv("EXT_ADA") != nullptr;
    if (getenv("LIST")) listF = fopen(getenv("LIST"), "w");
    int n = G.n;
    // pi order and core numbers
    vector<int> ord(n); for (int i = 0; i < n; i++) ord[i] = i;
    sort(ord.begin(), ord.end(), [](int a, int b) { return G.deg[a] != G.deg[b] ? G.deg[a] < G.deg[b] : a < b; });
    rnk.assign(n, 0); for (int i = 0; i < n; i++) rnk[ord[i]] = i;
    vector<int> core(n, 0); int dgn = 0; vector<int> posRho(n, 0);
    {
        ll md = 0; for (int i = 0; i < n; i++) md = max(md, G.deg[i]);
        vector<int> d(n); vector<vector<int>> bucket(md + 1);
        for (int i = 0; i < n; i++) { d[i] = (int)G.deg[i]; bucket[d[i]].push_back(i); }
        vector<char> gone(n, 0); int cur = 0, cnt = 0;
        while (cnt < n) {
            while (bucket[cur].empty()) cur++;
            int v = bucket[cur].back(); bucket[cur].pop_back();
            if (gone[v] || d[v] != cur) continue;
            gone[v] = 1; posRho[v] = cnt; cnt++; dgn = max(dgn, cur); core[v] = dgn;
            for (auto& e : G.adj[v]) { int w = e.first; if (!gone[w] && d[w] > cur) { d[w]--; bucket[d[w]].push_back(w); } }
        }
    }
    loc.assign(n, -1); stampv.assign(n, 0);
    double tload = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    auto t1 = chrono::steady_clock::now();
    if (extDA) {   // Theorem E7: double anchoring (v = rho-min, u = pi-min of the output)
        vector<ll> nlowA(n, 0);
        for (int u = 0; u < n; u++) for (auto& e : G.adj[u]) if (rnk[e.first] < rnk[u]) nlowA[u]++;
        vector<int> markU(n, 0); int stU = 0;
        for (int v = 0; v < n; v++) {
            vector<int> cand{v};
            for (auto& e : G.adj[v]) if (posRho[e.first] > posRho[v]) cand.push_back(e.first);
            for (int u : cand) {
                nAnchors++;
                if (L - 1 - nlowA[u] < 0) continue;
                if (G.deg[u] > core[u] + L - 1) continue;
                if (u != v && rnk[v] < rnk[u]) continue;
                ++stU; for (auto& e : G.adj[u]) markU[e.first] = stU;
                vector<int> Sin;
                for (int w : cand) if (w != u && markU[w] == stU && rnk[w] > rnk[u]) Sin.push_back(w);
                ll r = L - 1 - (G.deg[u] - (ll)Sin.size());
                if (r < 0) continue;
                nFeasible++;
                // extenders: neighbours of u outside S, adjacent to v (if v != u)
                vector<int> inS(0); ++stU; for (int w : Sin) markU[w] = stU;
                vector<pair<int,int>> low;
                for (auto& e : G.adj[u]) { int x = e.first; if (markU[x] == stU || x == v) continue;
                    if (u != v && signOf(x, v) == 0) continue; low.push_back(e); }
                sort(Sin.begin(), Sin.end(), [](int x, int y) { return rnk[x] < rnk[y]; });
                runSub(u, Sin, low, r, u != v ? v : -1);
            }
        }
    } else
    for (int u = 0; u < n; u++) {
        nAnchors++;
        ll nlow = 0;
        for (auto& e : G.adj[u]) if (rnk[e.first] < rnk[u]) nlow++;
        ll r = L - 1 - nlow;
        if (!optBudget) r = (ll)1 << 40;
        if (r < 0) continue;
        if (optBudget && optCore && G.deg[u] > core[u] + L - 1) continue;
        nFeasible++;
        vector<int> Sin; vector<pair<int,int>> low;
        for (auto& e : G.adj[u]) { if (rnk[e.first] > rnk[u]) Sin.push_back(e.first); else low.push_back(e); }
        sort(Sin.begin(), Sin.end(), [](int x, int y) { return rnk[x] < rnk[y]; });
        runSub(u, Sin, low, r, -1);
    }
    double trun = chrono::duration<double>(chrono::steady_clock::now() - t1).count();
    if (listF) fclose(listF);
    printf("graph=%s n=%d m=%lld mneg=%lld conflicts=%lld mode=abic l=%lld degeneracy=%d load=%.2fs time=%.3fs "
           "anchors_feasible=%lld/%lld max_s=%lld nodes=%lld leaves=%lld prune_R2=%lld prune_R4=%lld prune_R5=%lld prune_R6=%lld\n",
           argv[1], n, G.m, G.mneg, G.conflicts, L, dgn, tload, trun, nFeasible, nAnchors, maxS, nNodes, nLeaves, prR2, prR4, prR5, prR6);
    printf("ext W=%d CB=%d PP=%d DA=%d pp_entries=%lld pp_nodes=%lld pp_skipped=%lld w_forced=%lld\n", extW, extCB, extPP, extDA, ppEntries, ppNodes, ppSkipped, wForced);
    { long hwm = peak_mem_kb(); printf("vmhwm_kb=%ld setup_s=%.3f search_s=%.3f ", hwm, tSetup, tSearch);
      printf("ppg_declined=%lld ", ppgDeclined), printf("spx entries=%lld nodes=%lld rejected=%lld declined=%lld evaluated=%lld outhash=%016llx:%016llx\n", spxEntries, spxNodes, spxReject, spxDeclined, spxEval, hsum, hxor); }
    printf("lazy_skipped=%lld\n", lazySkipped);
    printf("l=%lld isolated=%lld\n", L, nOut);
    return 0;
}
