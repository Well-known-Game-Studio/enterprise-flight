// The land between the main valleys, worked out a valley's ground at a time (each from its own floor up to its divides,
// reading nothing of its neighbours'), then set side by side: so whatever window it is asked for in, it comes out the same.
//   clang++ ... shape.cpp -o shape.exe ; shape.exe in.bin outprefix [key=value ...]
#include "bench.h"

typedef std::pair<double, int32_t> Qe;
typedef std::priority_queue<Qe, vector<Qe>, std::greater<Qe>> MinHeap;
static const int DI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };

int main(int Argc, char** Argv)
{
	if (Argc < 3) { printf("shape in.bin outprefix [key=value ...]\n"); return 1; }
	for (int a = 3; a < Argc; ++a) { string W = Argv[a]; size_t E = W.find('='); if (E != string::npos) Opt[W.substr(0, E)] = atof(W.c_str() + E + 1); }
	FILE* F = fopen(Argv[1], "rb"); if (!F) { printf("no %s\n", Argv[1]); return 1; }
	int32_t Hdr[4]; double Cell = 0; fread(Hdr, 4, 4, F); fread(&Cell, 8, 1, F); const int S = Hdr[1]; const size_t NN = (size_t)S * S; const int NA = Hdr[2];
	vector<vector<float>> Ar(NA, vector<float>(NN)); for (auto& A : Ar) fread(A.data(), 4, NN, F); fclose(F);
	if (NA < 10) { printf("no main valleys in %s\n", Argv[1]); return 1; }
	const vector<float>&Base = Ar[0], &Held = Ar[2], &LineK = Ar[5], &LineV = Ar[6], &LineC = Ar[8];
	const string Out = Argv[2]; const int Ox = (int)O("ox", 0), Oy = (int)O("oy", 0);
	Land Now{ S, Cell, Ar[1], vector<uint8_t>(NN) }; for (size_t k = 0; k < NN; ++k) Now.Wet[k] = Base[k] <= 0 || Ar[4][k] > 0.5f;
	const double Graph = 0.8, Sc = O("sc", 0.7), M = O("m", 0.45), Creep = O("creep", 0.12), A0 = O("a0", 0.04), Km2 = Cell * Cell / 1e10;
	const int Its = (int)O("its", 16);
	auto T0 = std::chrono::steady_clock::now();

	// ---- the graph ----
	auto Node = [&](int I, int J, double& X, double& Y) { uint32_t H = Hash(I + Ox, J + Oy, 0x51A7u); X = I + Graph * ((H & 0xFFFF) / 65535.0 - 0.5); Y = J + Graph * ((H >> 16) / 65535.0 - 0.5); };
	vector<uint8_t> Links(NN, 0); vector<float> Dist(NN * 8, 1.f);
	{
		vector<float> X(NN), Y(NN); for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) { double x, y; Node(i, j, x, y); X[(size_t)j * S + i] = (float)(x - i); Y[(size_t)j * S + i] = (float)(y - j); }
		auto Dd = [&](int a, int b, int c, int d) { size_t p = (size_t)b * S + a, q = (size_t)d * S + c; return std::hypot(a + X[p] - c - X[q], b + Y[p] - d - Y[q]); };
		vector<uint8_t> Up(NN, 0); for (int j = 0; j + 1 < S; ++j) for (int i = 0; i + 1 < S; ++i) Up[(size_t)j * S + i] = Dd(i, j, i + 1, j + 1) <= Dd(i + 1, j, i, j + 1);
		for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) for (int n = 0; n < 8; ++n) { int a = i + DI[n], b = j + DJ[n]; if (a < 0 || b < 0 || a >= S || b >= S) continue; if (n >= 4) { bool Ris = (a - i) == (b - j); if ((bool)Up[(size_t)std::min(j, b) * S + std::min(i, a)] != Ris) continue; } size_t k = (size_t)j * S + i; Links[k] |= 1u << n; Dist[k * 8 + n] = (float)Dd(i, j, a, b); }
	}
	// ---- the floors: the main valleys', and the water's and its floodplains'; and whose each is ----
	const int Block = (int)O("block", 98);
	vector<double> H(NN); vector<int32_t> Own(NN, INT32_MIN); vector<uint8_t> Fix(NN, 0);
	for (size_t k = 0; k < NN; ++k)
	{
		H[k] = Base[k]; const bool Hd = Held[k] > 0.5f || Base[k] <= 0;
		if (Hd) { Fix[k] = 1; H[k] = std::max(Base[k], 0.f); } else if (LineK[k] > 0) { Fix[k] = 1; H[k] = LineV[k]; }
		if (LineK[k] > 0) Own[k] = (int32_t)LineC[k];
	}
	{
		// (A floodplain's is its river's, by the nearest of its course; other water's goes by the model's cells.)
		std::queue<int32_t> Q; for (size_t k = 0; k < NN; ++k) if (Fix[k] && Own[k] != INT32_MIN && LineK[k] > 1.5f) Q.push((int32_t)k);
		vector<uint8_t> Dp(NN, 0);
		while (!Q.empty()) { int32_t K = Q.front(); Q.pop(); if (Dp[K] > 60) continue; int I = K % S, J = K / S; for (int n = 0; n < 4; ++n) { int a = I + DI[n], b = J + DJ[n]; if (a < 0 || b < 0 || a >= S || b >= S) continue; size_t N = (size_t)b * S + a; if (Fix[N] && Own[N] == INT32_MIN && Base[N] > 0) { Own[N] = Own[K]; Dp[N] = Dp[K] + 1; Q.push((int32_t)N); } } }
		for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) { size_t k = (size_t)j * S + i; if (Fix[k] && Own[k] == INT32_MIN) Own[k] = -2 - (((j + Oy) / Block) * 4096 + (i + Ox) / Block); }
	}
	// ---- the level the land comes to: today's, smoothed, climbing gently from the water ----
	vector<double> Want(NN); for (size_t k = 0; k < NN; ++k) Want[k] = std::max(Base[k], 0.f); Blur(Want, S, O("sigw", 4000) * 100 / Cell);
	{
		const double Climb = O("climb", 0.15); vector<double> E(NN, 1e30), Near(NN); MinHeap Q;
		for (size_t k = 0; k < NN; ++k) { Near[k] = Base[k]; if (Fix[k] && (Held[k] > 0.5f || Base[k] <= 0)) { E[k] = H[k]; Q.push({ E[k], (int32_t)k }); } }
		while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > E[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { int a = I + DI[n], b = J + DJ[n]; if (a < 0 || b < 0 || a >= S || b >= S) continue; int32_t N = b * S + a; double V = E[K] + Climb * Cell * (n < 4 ? 1.0 : 1.41421356); if (V < E[N]) { E[N] = V; Q.push({ V, N }); } } }
		Blur(Near, S, 600 * 100 / Cell); for (size_t k = 0; k < NN; ++k) Want[k] = std::min(Want[k], std::max(E[k], Near[k]));
	}
	if (NA >= 11) { for (size_t k = 0; k < NN; ++k) Want[k] = Ar[10][k]; }
	if (O("save", 0) > 0) { vector<float> Wf(NN); for (size_t k = 0; k < NN; ++k) Wf[k] = (float)Want[k]; FILE* Fw = fopen((Out + "_want.f32").c_str(), "wb"); fwrite(Wf.data(), 4, NN, Fw); fclose(Fw); }
	// ---- whose ground is whose: the floor from which the land climbs to a place lowest, at the slope the land has about ----
	vector<double> Rel(NN), Edge(NN, 0.0);
	{
		// (How far the wanted level stands over the nearest floor's, smoothed: the land's relief about.)
		vector<double> D(NN, 1e30); vector<double> V(NN, 0); MinHeap Q; for (size_t k = 0; k < NN; ++k) if (Fix[k]) { D[k] = 0; V[k] = H[k]; Q.push({ 0, (int32_t)k }); }
		while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > D[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; double d = D[K] + Dist[(size_t)K * 8 + n]; if (d < D[N]) { D[N] = d; V[N] = V[K]; Q.push({ d, N }); } } }
		for (size_t k = 0; k < NN; ++k) Rel[k] = std::max(Want[k] - V[k], O("least", 15) * 100);
		Blur(Rel, S, O("sigr", 2000) * 100 / Cell);
		const double Span = O("span", 1500) * 100, Side = O("side", 300) * 100 / Cell;
		vector<double> E(NN, 1e30); for (size_t k = 0; k < NN; ++k) if (Fix[k]) { E[k] = H[k]; Q.push({ E[k], (int32_t)k }); }
		vector<float> Df(NN, 0.f);
		while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > E[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; if (Fix[N]) continue; const double Sl = std::clamp(Rel[N] / Span, 0.01, 0.8 * Sc); double e = E[K] + std::max(Sl * Cell * Dist[(size_t)K * 8 + n], Want[N] - Want[K]); if (e < E[N]) { E[N] = e; Own[N] = Own[K]; Q.push({ e, N }); } } }
		Edge = E; (void)Side; (void)Df;
	}
	// ---- each one's ground, alone ----
	std::map<int32_t, vector<int32_t>> Grounds; for (size_t k = 0; k < NN; ++k) if (!Fix[k] && Own[k] != INT32_MIN) Grounds[Own[k]].push_back((int32_t)k);
	vector<int32_t> Lc(NN, -1); vector<float> AreaOut(NN, 0.f); vector<double> KsOut(NN, 0.0); int Ng = 0; size_t Biggest = 0;
	vector<double> Lowest(NN, 1e30); vector<uint8_t> Sn2(NN, 0);
	const int Past = (int)O("past", 14); const double Pen = O("pen", 0.25);
	for (auto& Gd : Grounds)
	{
		// (Its own ground, and some way on past its divides into its neighbours', their floors aside: how far past, in cells.)
		const int32_t Id = Gd.first; vector<int32_t> L = Gd.second; const int nOwn = (int)L.size(); vector<float> Out0(L.size(), 0.f);
		{
			for (int32_t G : L) Sn2[G] = 1; size_t From = 0;
			for (int d = 1; d <= Past; ++d) { const size_t To = L.size(); for (size_t q = From; q < To; ++q) { const int32_t G = L[q]; const int I = G % S, J = G / S; for (int n = 0; n < 4; ++n) { int a = I + DI[n], b = J + DJ[n]; if (a < 0 || b < 0 || a >= S || b >= S) continue; const int32_t N = b * S + a; if (Sn2[N] || Fix[N]) continue; Sn2[N] = 1; L.push_back(N); Out0.push_back((float)d); } } From = To; }
			for (int32_t G : L) Sn2[G] = 0;
		}
		const int n0 = (int)L.size(); ++Ng; Biggest = std::max(Biggest, L.size());
		int I0 = S, J0 = S, I1 = 0, J1 = 0; for (int k = 0; k < n0; ++k) { Lc[L[k]] = k; I0 = std::min(I0, L[k] % S); I1 = std::max(I1, L[k] % S); J0 = std::min(J0, L[k] / S); J1 = std::max(J1, L[k] / S); }
		// (Its links: to its own ground, and to its own floor beside it.)
		vector<int32_t> Nb((size_t)n0 * 8, -1); vector<double> h(n0), Lv(n0), Fl(n0), Ar1(n0), Ks(n0), w(n0), T(n0), Exit(n0, 1e30), ExitD(n0, 1); vector<int32_t> Rec(n0), Stk; Stk.reserve(n0);
		for (int k = 0; k < n0; ++k)
		{
			const int32_t G = L[k]; const int I = G % S, J = G / S; uint32_t R = Hash(I + Ox, J + Oy, 77); h[k] = Want[G] + O("rough", 20) * 100 * (R & 0xFFFF) / 65535.0;
			for (int n = 0; n < 8; ++n) { if (!(Links[G] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; if (Fix[N]) { if (Own[N] == Id) { const double e = H[N]; if (e < Exit[k]) { Exit[k] = e; ExitD[k] = Dist[(size_t)G * 8 + n]; } } } else if (Lc[N] >= 0) Nb[(size_t)k * 8 + n] = Lc[N]; }
			Ks[k] = std::clamp(Rel[G] / (O("ksm", 6000) * 100), 1e-3, 2.0);
		}
		// (Its wanted height over its floor, eased over its own ground alone.)
		const int W = I1 - I0 + 3, Hh = J1 - J0 + 3; const double Sig = O("sig", 2500) * 100 / Cell;
		vector<uint8_t> Rim(n0, 0); size_t Nrim = 0; for (int k = 0; k < n0; ++k) { const int32_t G = L[k]; const int I = G % S, J = G / S; for (int n = 0; n < 8; ++n) { if (!(Links[G] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; if (!Fix[N] && Own[N] != Id) { Rim[k] = 1; } } Nrim += Rim[k]; } if (O("rim", 0) <= 0) Nrim = 0;
		const double Inner = O("inner", 0.02);
		vector<double> Bx, Bw; auto Ease = [&](vector<double>& V) { Bx.assign((size_t)W * Hh, 0); Bw.assign((size_t)W * Hh, 0); for (int k = 0; k < n0; ++k) { size_t q = (size_t)(L[k] / S - J0 + 1) * W + L[k] % S - I0 + 1; const double We = k < nOwn ? 1.0 : 0.0; Bx[q] = V[k] * We; Bw[q] = We; }
			const int R = std::max(1, (int)std::lround(Sig)); auto Pass = [&](vector<double>& A) { vector<double> B(A.size()); for (int p = 0; p < 2; ++p) { for (int j = 0; j < Hh; ++j) { double Su = 0; for (int i = 0; i < std::min(R, W); ++i) Su += A[(size_t)j * W + i]; for (int i = 0; i < W; ++i) { if (i + R < W) Su += A[(size_t)j * W + i + R]; if (i - R - 1 >= 0) Su -= A[(size_t)j * W + i - R - 1]; B[(size_t)j * W + i] = Su; } } for (int i = 0; i < W; ++i) { double Su = 0; for (int j = 0; j < std::min(R, Hh); ++j) Su += B[(size_t)j * W + i]; for (int j = 0; j < Hh; ++j) { if (j + R < Hh) Su += B[(size_t)(j + R) * W + i]; if (j - R - 1 >= 0) Su -= B[(size_t)(j - R - 1) * W + i]; A[(size_t)j * W + i] = Su; } } } };
			Pass(Bx); Pass(Bw); for (int k = 0; k < n0; ++k) { size_t q = (size_t)(L[k] / S - J0 + 1) * W + L[k] % S - I0 + 1; V[k] = Bw[q] > 0.5 ? Bx[q] / Bw[q] : -1; } };
		for (int It = 0; It < Its; ++It)
		{
			MinHeap Q; vector<uint8_t> Sn(n0, 0); Stk.clear();
			for (int k = 0; k < n0; ++k) { Rec[k] = -1; if (Exit[k] < 1e29) { Fl[k] = std::max(h[k], Exit[k] + 1e-3); Lv[k] = Exit[k]; Sn[k] = 1; Rec[k] = -2; Q.push({ Fl[k], k }); } }
			while (!Q.empty()) { int K = Q.top().second; Q.pop(); Stk.push_back(K); for (int n = 0; n < 8; ++n) { int N = Nb[(size_t)K * 8 + n]; if (N < 0 || Sn[N]) continue; Sn[N] = 1; Rec[N] = K; Fl[N] = std::max(h[N], Fl[K] + 1e-3); Q.push({ Fl[N], N }); } }
			for (int K : Stk) { const int32_t G = L[K]; double Best = Exit[K] < 1e29 ? (Fl[K] - Exit[K]) / ExitD[K] : 0; int Br = Exit[K] < 1e29 ? -2 : Rec[K]; double Bd = 0; for (int n = 0; n < 8; ++n) { int N = Nb[(size_t)K * 8 + n]; if (N < 0) continue; double D = (Fl[K] - Fl[N]) / Dist[(size_t)G * 8 + n]; if (D > Best) { Best = D; Br = N; } } Rec[K] = Br; (void)Bd; }
			std::fill(Ar1.begin(), Ar1.end(), 1.0); for (size_t s = Stk.size(); s-- > 0;) { int K = Stk[s]; if (Rec[K] >= 0) Ar1[Rec[K]] += Ar1[K]; }
			for (int K : Stk)
			{
				const int R = Rec[K]; double Far = ExitD[K], Hr = Exit[K]; if (R >= 0) { Hr = h[R]; Lv[K] = Lv[R]; const int32_t G = L[K]; for (int n = 0; n < 8; ++n) if (Nb[(size_t)K * 8 + n] == R) { Far = Dist[(size_t)G * 8 + n]; break; } } else Lv[K] = Exit[K];
				double G = Ks[K] * std::pow(Ar1[K] * Km2 + A0, -M); G = Sc * G / std::pow(std::pow(Sc, 4) + std::pow(G, 4), 0.25); h[K] = Hr + G * Far * Cell;
			}
			for (int c = 0; c < (int)O("creepn", 2); ++c) { T = h; for (int K = 0; K < n0; ++K) { double Su = 0; int Nn = 0; for (int n = 0; n < 4; ++n) { int N = Nb[(size_t)K * 8 + n]; if (N >= 0) { Su += T[N] - T[K]; ++Nn; } } h[K] = T[K] + Creep * Su; } }
			if (It < Its - 3)
			{
				vector<double> Got(n0); for (int K = 0; K < n0; ++K) { Got[K] = std::max(h[K] - Lv[K], 0.0); w[K] = std::max(Want[L[K]] - Lv[K], O("least", 15) * 100); } double Mg = 0, Mw = 0, Mc = 0; for (int K = 0; K < n0; ++K) if (K < nOwn) { Mg += Got[K]; Mw += w[K]; Mc += 1; } Mg /= Mc; Mw /= Mc; Ease(Got); Ease(w); for (int K = 0; K < n0; ++K) if (Got[K] < 0) { Got[K] = Mg; w[K] = Mw; } (void)Inner;
				for (int K = 0; K < n0; ++K) Ks[K] = std::clamp(Ks[K] * std::pow(std::clamp(w[K] / std::max(Got[K], 100.0), 0.2, 5.0), 0.7), 5e-4, 3.0);
			}
		}
		for (int K = 0; K < n0; ++K) { const double V = h[K] + Pen * Out0[K] * Cell; if (V < Lowest[L[K]]) { Lowest[L[K]] = V; KsOut[L[K]] = Ks[K]; AreaOut[L[K]] = (float)(Ar1[K] * Km2); } }
		for (int k = 0; k < n0; ++k) Lc[L[k]] = -1;
	}
	// ---- set side by side, and settled together: a few passes over the whole, the water free to cross from one ground to the
	// next, so a divide moves to where its two sides stand alike (few: over many, what differs at a window's edge would
	// spread through it); each valley's sides rising from its own floor, and no slope steeper than the land holds ----
	for (size_t k = 0; k < NN; ++k) if (!Fix[k] && Lowest[k] < 1e29) H[k] = Lowest[k];
	double Mis = 0; size_t Mn = 0; vector<double> Ms; for (int j = 1; j < S - 1; ++j) for (int i = 1; i < S - 1; ++i) { size_t k = (size_t)j * S + i; if (!Fix[k] && !Fix[k + 1] && Own[k] != Own[k + 1]) Ms.push_back(std::fabs(H[k] - H[k + 1]) / 100); } std::sort(Ms.begin(), Ms.end()); (void)Mis; (void)Mn;
	vector<double> Low(NN, -1e30);
	{
		const double SideCm = O("side", 300) * 100, RiseS = 0.06, FallS = 0.7 * Sc; struct Sd { double V; int32_t K; double D; bool operator<(const Sd& B) const { return V < B.V; } }; std::priority_queue<Sd> Q;
		for (size_t k = 0; k < NN; ++k) if (Fix[k] && LineK[k] > 0 && Held[k] <= 0.5f && Base[k] > 0) { Low[k] = H[k]; Q.push({ Low[k], (int32_t)k, 0 }); }
		while (!Q.empty()) { Sd T = Q.top(); Q.pop(); if (T.V < Low[T.K] || T.D > 3e5) continue; int I = T.K % S, J = T.K / S; for (int n = 0; n < 8; ++n) { if (!(Links[T.K] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; if (Fix[N]) continue; double L = Dist[(size_t)T.K * 8 + n] * Cell, D = T.D + L, V = T.V + (D <= SideCm ? RiseS : -FallS) * L; if (V > Low[N]) { Low[N] = V; Q.push({ V, N, D }); } } }
	}
	const int Joint = (int)O("joint", 0);
	for (int It = 0; It <= Joint; ++It)
	{
		if (It > 0)
		{
			vector<int32_t> Rec(NN, -1), Stk; Stk.reserve(NN); vector<double> Fl(NN); vector<uint8_t> Sn(NN, 0); MinHeap Q; for (size_t k = 0; k < NN; ++k) if (Fix[k]) { Fl[k] = H[k]; Sn[k] = 1; Q.push({ H[k], (int32_t)k }); }
			while (!Q.empty()) { int32_t K = Q.top().second; Q.pop(); Stk.push_back(K); int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; if (Sn[N]) continue; Sn[N] = 1; Rec[N] = K; Fl[N] = std::max(H[N], Fl[K] + 1e-3); Q.push({ Fl[N], N }); } }
			for (int32_t K : Stk) { if (Fix[K]) continue; int I = K % S, J = K / S; double Best = 0; int32_t Br = Rec[K]; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; double D = (Fl[K] - Fl[N]) / Dist[(size_t)K * 8 + n]; if (D > Best) { Best = D; Br = N; } } Rec[K] = Br; }
			vector<double> Ar1(NN, 1.0); for (size_t s = Stk.size(); s-- > 0;) { int32_t K = Stk[s]; if (Rec[K] >= 0) Ar1[Rec[K]] += Ar1[K]; }
			for (int32_t K : Stk) { const int32_t R = Rec[K]; if (R < 0 || Fix[K]) continue; double Far = 1; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) if ((Links[K] & (1u << n)) && (J + DJ[n]) * S + I + DI[n] == R) { Far = Dist[(size_t)K * 8 + n]; break; } double G = KsOut[K] * std::pow(Ar1[K] * Km2 + A0, -M); G = Sc * G / std::pow(std::pow(Sc, 4) + std::pow(G, 4), 0.25); H[K] = std::max(H[R] + G * Far * Cell, Low[K]); }
		}
		if (It == 0) for (size_t k = 0; k < NN; ++k) if (!Fix[k]) H[k] = std::max(H[k], Low[k]);
		const double Cap = O("cap", 1.0); MinHeap Q; for (size_t k = 0; k < NN; ++k) Q.push({ H[k], (int32_t)k });
		while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > H[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t N = (J + DJ[n]) * S + I + DI[n]; if (Fix[N]) continue; double Mx = H[K] + Cap * Sc * Dist[(size_t)K * 8 + n] * Cell; if (H[N] > Mx) { H[N] = Mx; Q.push({ Mx, N }); } } }
		for (int c = 0; c < (int)O("last", 2); ++c) { vector<double> T = H; for (int j = 1; j < S - 1; ++j) for (int i = 1; i < S - 1; ++i) { size_t k = (size_t)j * S + i; if (!Fix[k]) H[k] = T[k] + Creep * (T[k - 1] + T[k + 1] + T[k - S] + T[k + S] - 4 * T[k]); } }
	}
	const double Sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
	Land W{ S, Cell, vector<float>(NN), vector<uint8_t>(NN) }; for (size_t k = 0; k < NN; ++k) { W.H[k] = (float)H[k]; W.Wet[k] = Base[k] <= 0 || (Fix[k] && Ar[4][k] > 0.5f); }
	{ double Mb = 0, Ma = 0; size_t Nm = 0; for (size_t k = 0; k < NN; ++k) if (!Fix[k]) { Mb += Base[k]; Ma += H[k]; ++Nm; } printf("land on the mean: today %.0f m, shaped %.0f m; ", Mb / Nm / 100, Ma / Nm / 100); }
	printf("%s: %d grounds, the largest %zu places; two sides of a divide apart by %.0f m at the middle place, %.0f m at the 90th; %.2f s\n", Argv[1], Ng, Biggest, Ms.empty() ? 0 : Ms[Ms.size() / 2], Ms.empty() ? 0 : Ms[(size_t)(Ms.size() * 0.9)], Sec);
	if (O("quiet", 0) <= 0)
	{
		{ vector<uint8_t> Px(NN * 3); for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) { size_t k = (size_t)j * S + i; uint32_t h = Hash(Own[k], 5, 9); uint8_t* P = &Px[((size_t)(S - 1 - j) * S + i) * 3]; for (int c = 0; c < 3; ++c) P[c] = Fix[k] ? (Own[k] < 0 ? 90 : 0) : 100 + ((h >> (8 * c)) & 127); } Png((Out + "_own.png").c_str(), Px, S, S); }
		Report(W, "shaped"); Map(Now, Out + "_now_map.png"); Map(W, Out + "_water_map.png");
		const double Vx = O("vx", 0.5) * S, Vy = O("vy", 0.12) * S, Vu = O("vu", 1500), Va = O("va", 90), Vp = O("vp", -14); View(Now, Out + "_now_view.png", Vx, Vy, Vu, Va, Vp); View(W, Out + "_water_view.png", Vx, Vy, Vu, Va, Vp);
	}
	FILE* Fo = fopen((Out + "_water.f32").c_str(), "wb"); fwrite(W.H.data(), 4, NN, Fo); fclose(Fo);
	return 0;
}
