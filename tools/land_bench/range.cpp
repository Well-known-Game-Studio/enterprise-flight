// A bench for the ranges' relief, outside the engine: reads a square of land dumped by the lab (base: the structure
// without small valleys; cur: the land as the game draws it; held: where water stands or a floodplain lies; mask: how
// much of a range), works out the land the water would leave there, and compares the two by landform and by eye.
//   clang++ -O2 -std=c++17 range.cpp -o range.exe ; range.exe in.bin outprefix [key=value ...]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <queue>
#include <string>
#include <vector>
#include <chrono>
using std::vector; using std::string;

static std::map<string, double> Opt;
static double O(const char* K, double D) { auto It = Opt.find(K); return It == Opt.end() ? D : It->second; }

static uint32_t Hash(int32_t I, int32_t J, uint32_t Salt)
{
	uint32_t H = (uint32_t)I * 0x8DA6B343u ^ (uint32_t)J * 0xD8163841u ^ Salt * 0xCB1AB31Fu;
	H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
	return H;
}

// ---- pictures ----
static void Png(const char* File, const vector<uint8_t>& Rgb, int W, int H)
{
	static uint32_t T[256]; static bool B = false;
	if (!B) { for (uint32_t n = 0; n < 256; ++n) { uint32_t c = n; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; T[n] = c; } B = true; }
	FILE* F = fopen(File, "wb"); if (!F) return;
	auto Be = [](uint8_t* P, uint32_t V) { P[0] = V >> 24; P[1] = V >> 16; P[2] = V >> 8; P[3] = V; };
	auto Chunk = [&](const char* Ty, const vector<uint8_t>& D) { uint8_t L[4]; Be(L, (uint32_t)D.size()); fwrite(L, 1, 4, F); uint32_t C = 0xFFFFFFFFu; auto Up = [&](const uint8_t* P, size_t N) { for (size_t i = 0; i < N; ++i) C = T[(C ^ P[i]) & 255] ^ (C >> 8); }; Up((const uint8_t*)Ty, 4); if (D.size()) Up(D.data(), D.size()); fwrite(Ty, 1, 4, F); if (D.size()) fwrite(D.data(), 1, D.size(), F); Be(L, C ^ 0xFFFFFFFFu); fwrite(L, 1, 4, F); };
	const uint8_t Sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 }; fwrite(Sig, 1, 8, F);
	vector<uint8_t> Hd(13, 0); Be(&Hd[0], W); Be(&Hd[4], H); Hd[8] = 8; Hd[9] = 2; Chunk("IHDR", Hd);
	vector<uint8_t> Raw; Raw.reserve((size_t)H * (W * 3 + 1));
	for (int y = 0; y < H; ++y) { Raw.push_back(0); Raw.insert(Raw.end(), Rgb.begin() + (size_t)y * W * 3, Rgb.begin() + (size_t)(y + 1) * W * 3); }
	vector<uint8_t> Z; Z.push_back(0x78); Z.push_back(1);
	size_t P = 0; while (P < Raw.size()) { size_t N = std::min<size_t>(65535, Raw.size() - P); Z.push_back(P + N == Raw.size()); Z.push_back(N & 255); Z.push_back(N >> 8); Z.push_back(~N & 255); Z.push_back((~N >> 8) & 255); Z.insert(Z.end(), Raw.begin() + P, Raw.begin() + P + N); P += N; }
	uint32_t A = 1, Bb = 0; for (uint8_t V : Raw) { A = (A + V) % 65521; Bb = (Bb + A) % 65521; }
	uint8_t Ad[4]; Be(Ad, (Bb << 16) | A); Z.insert(Z.end(), Ad, Ad + 4); Chunk("IDAT", Z); Chunk("IEND", {}); fclose(F);
}

struct Land { int S = 0; double Cell = 0; vector<float> H; vector<uint8_t> Wet; };
static double Hat(const Land& L, double X, double Y)
{
	X = std::clamp(X, 0.0, L.S - 1.001); Y = std::clamp(Y, 0.0, L.S - 1.001);
	int I = (int)X, J = (int)Y; double U = X - I, V = Y - J; const float* A = &L.H[(size_t)J * L.S + I];
	return (A[0] * (1 - U) + A[1] * U) * (1 - V) + (A[L.S] * (1 - U) + A[L.S + 1] * U) * V;
}
static uint8_t Srgb(double V) { return (uint8_t)std::lround(255.0 * std::pow(std::clamp(V, 0.0, 1.0), 1 / 2.2)); }
static void Colour(const Land& L, int I, int J, double Nz, double C[3])
{
	const size_t K = (size_t)J * L.S + I;
	if (L.Wet[K]) { C[0] = 0.03; C[1] = 0.10; C[2] = 0.17; return; }
	const double Rock = std::clamp((0.93 - Nz) / 0.12, 0.0, 1.0);
	C[0] = 0.20 + 0.13 * Rock; C[1] = 0.25 + 0.05 * Rock; C[2] = 0.12 + 0.15 * Rock;
	const double Snow = std::clamp((L.H[K] / 100.0 - O("snow", 3200)) / 300.0, 0.0, 1.0) * std::clamp((Nz - 0.75) / 0.1, 0.0, 1.0);
	for (int c = 0; c < 3; ++c) C[c] += (0.85 - C[c]) * Snow;
}
static void Map(const Land& L, const string& File)
{
	const int S = L.S; vector<uint8_t> Px((size_t)S * S * 3);
	for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i)
	{
		auto T = [&](int a, int b) { return (double)L.H[(size_t)std::clamp(b, 0, S - 1) * S + std::clamp(a, 0, S - 1)]; };
		double Dx = (T(i + 1, j) - T(i - 1, j)) / (2 * L.Cell), Dy = (T(i, j + 1) - T(i, j - 1)) / (2 * L.Cell), N = 1 / std::sqrt(1 + Dx * Dx + Dy * Dy);
		double Sh = std::max(0.0, (Dx * 0.5 - Dy * 0.5 + 0.707) * N), C[3]; Colour(L, i, j, N, C);
		uint8_t* P = &Px[((size_t)(S - 1 - j) * S + i) * 3];
		for (int c = 0; c < 3; ++c) P[c] = Srgb(C[c] * (0.25 + 1.25 * Sh));
	}
	Png(File.c_str(), Px, S, S);
}
static void View(const Land& L, const string& File, double Px0, double Py0, double UpM, double AzDeg, double PitchDeg)
{
	const int W = 1280, Hh = 720; vector<uint8_t> Px((size_t)W * Hh * 3);
	const double Az = AzDeg * M_PI / 180, Pt = PitchDeg * M_PI / 180, F = 1.0 / std::tan(30 * M_PI / 180);
	const double Fw[3] = { std::cos(Az) * std::cos(Pt), std::sin(Az) * std::cos(Pt), std::sin(Pt) }, Rt[3] = { std::sin(Az), -std::cos(Az), 0 };
	const double U3[3] = { Rt[1] * Fw[2] - Rt[2] * Fw[1], Rt[2] * Fw[0] - Rt[0] * Fw[2], Rt[0] * Fw[1] - Rt[1] * Fw[0] };
	const double Ez = Hat(L, Px0, Py0) + UpM * 100; const double Sun[3] = { -0.62, 0.42, 0.66 };
	for (int y = 0; y < Hh; ++y) for (int x = 0; x < W; ++x)
	{
		double a = (x + 0.5 - W / 2) / (W / 2), b = (Hh / 2 - y - 0.5) / (W / 2), D[3], N = 0;
		for (int c = 0; c < 3; ++c) { D[c] = Fw[c] * F + Rt[c] * a + U3[c] * b; N += D[c] * D[c]; }
		N = std::sqrt(N); for (double& v : D) v /= N;
		double C[3] = { 0.55, 0.68, 0.85 }; double t = 200 * 100.0; bool Hit = false; double Px1 = 0, Py1 = 0, Pz = 0, Last = 0;
		while (t < 1.2e7)
		{
			Px1 = Px0 + D[0] * t / L.Cell; Py1 = Py0 + D[1] * t / L.Cell; Pz = Ez + D[2] * t;
			if (Px1 < 1 || Py1 < 1 || Px1 > L.S - 2 || Py1 > L.S - 2) break;
			double G = Pz - Hat(L, Px1, Py1); if (G < 0) { double Lo = Last, Hi = t; for (int q = 0; q < 12; ++q) { double m = 0.5 * (Lo + Hi); if (Ez + D[2] * m < Hat(L, Px0 + D[0] * m / L.Cell, Py0 + D[1] * m / L.Cell)) Hi = m; else Lo = m; } t = Hi; Hit = true; break; }
			Last = t; t += std::max(0.35 * G, 0.0015 * t + 500);
		}
		if (Hit)
		{
			Px1 = Px0 + D[0] * t / L.Cell; Py1 = Py0 + D[1] * t / L.Cell; Pz = Hat(L, Px1, Py1);
			double e = 0.7, Dx = (Hat(L, Px1 + e, Py1) - Hat(L, Px1 - e, Py1)) / (2 * e * L.Cell), Dy = (Hat(L, Px1, Py1 + e) - Hat(L, Px1, Py1 - e)) / (2 * e * L.Cell), Nz = 1 / std::sqrt(1 + Dx * Dx + Dy * Dy);
			double Sh = std::max(0.0, (-Dx * Sun[0] - Dy * Sun[1] + Sun[2]) * Nz);
			for (double s = 300 * 100.0; Sh > 0 && s < 2.5e6; s *= 1.12) { double Xs = Px1 + Sun[0] * s / L.Cell, Ys = Py1 + Sun[1] * s / L.Cell; if (Xs < 1 || Ys < 1 || Xs > L.S - 2 || Ys > L.S - 2) break; if (Pz + Sun[2] * s < Hat(L, Xs, Ys)) Sh *= 0.0; }
			Colour(L, (int)Px1, (int)Py1, Nz, C); double Fog = 1 - std::exp(-t / 6.0e6);
			for (int c = 0; c < 3; ++c) { C[c] *= (c == 2 ? 0.34 : 0.27) * (0.6 + 0.4 * Nz) + 1.35 * Sh; C[c] += ((c == 0 ? 0.55 : c == 1 ? 0.68 : 0.85) - C[c]) * Fog; }
		}
		uint8_t* P = &Px[((size_t)y * W + x) * 3]; for (int c = 0; c < 3; ++c) P[c] = Srgb(C[c]);
	}
	Png(File.c_str(), Px, W, Hh);
}

// ---- landforms: geomorphons (Jasiewicz and Stepinski 2013), over a lookup of LookM with flatness of FlatDeg ----
static const char* Names[10] = { "flat", "peak", "ridge", "shoulder", "spur", "slope", "hollow", "footslope", "valley", "pit" };
static void Geomorphons(const Land& L0, double PixM, double LookM, double FlatDeg, double Out[10], double& Ptrm)
{
	// (Averaged to PixM first: the study's pictures were some 200 m a pixel.)
	const int B = std::max(1, (int)std::lround(PixM * 100 / L0.Cell)), S = L0.S / B; vector<float> H((size_t)S * S); vector<uint8_t> Wt((size_t)S * S);
	for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) { double Su = 0; int Wn = 0; for (int b = 0; b < B; ++b) for (int a = 0; a < B; ++a) { size_t K = (size_t)(j * B + b) * L0.S + i * B + a; Su += L0.H[K]; Wn += L0.Wet[K]; } H[(size_t)j * S + i] = (float)(Su / (B * B)); Wt[(size_t)j * S + i] = Wn * 2 > B * B; }
	const double Cell = L0.Cell * B; const int R = std::max(1, (int)std::lround(LookM * 100 / Cell)); const double Flat = FlatDeg * M_PI / 180;
	static const int Di[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, Dj[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
	// (Rows: how many of the eight lie lower; columns: how many higher. The paper's table.)
	static const int Tb[9][9] = { {0,0,0,7,7,8,8,8,9},{0,0,7,7,7,8,8,8,-1},{0,3,5,5,6,6,8,-1,-1},{3,3,5,5,5,6,-1,-1,-1},{3,3,4,5,5,-1,-1,-1,-1},{2,2,4,4,-1,-1,-1,-1,-1},{2,2,2,-1,-1,-1,-1,-1,-1},{2,2,-1,-1,-1,-1,-1,-1,-1},{1,-1,-1,-1,-1,-1,-1,-1,-1} };
	double N[10] = { 0 }, Tot = 0;
	for (int j = R; j < S - R; ++j) for (int i = R; i < S - R; ++i)
	{
		if (Wt[(size_t)j * S + i]) continue;
		int Hi = 0, Lo = 0; const double H0 = H[(size_t)j * S + i];
		for (int d = 0; d < 8; ++d)
		{
			double Up = -1e9, Dn = 1e9; const double Len = Di[d] && Dj[d] ? 1.41421356 : 1.0;
			for (int r = 1; r * Len <= R + 0.01; ++r) { double A = std::atan2(H[(size_t)(j + Dj[d] * r) * S + i + Di[d] * r] - H0, r * Len * Cell); Up = std::max(Up, A); Dn = std::min(Dn, A); }
			// (Zenith and nadir angles: the greater of the two leans decides; within the flatness, level.)
			const double Z = Up, Nd = -Dn; if (std::fabs(Z - Nd) < 1e-12) continue;
			if (Z > Nd && std::fabs(Z) > Flat) ++Hi; else if (Nd > Z && std::fabs(Nd) > Flat) ++Lo; else if (Z > Flat && Z >= Nd) ++Hi; else if (Nd > Flat) ++Lo;
		}
		const int G = Tb[Lo][Hi]; if (G >= 0) { N[G] += 1; Tot += 1; }
	}
	for (int g = 0; g < 10; ++g) Out[g] = Tot > 0 ? N[g] / Tot : 0;
	(void)Ptrm;
}
static void Report(const Land& L, const char* Name)
{
	double G[10], P = 0; Geomorphons(L, 200, 1600, 1.0, G, P);
	printf("%-9s", Name); for (int g = 0; g < 10; ++g) printf(" %s %.1f%%", Names[g], 100 * G[g]); printf("\n");
	// Slopes over 200 m, over land.
	const int B = std::max(1, (int)std::lround(2.0e4 / L.Cell)); vector<double> Sl;
	for (int j = B; j < L.S - B; j += 2) for (int i = B; i < L.S - B; i += 2) { size_t K = (size_t)j * L.S + i; if (L.Wet[K]) continue; double Dx = (L.H[K + B] - L.H[K - B]) / (2.0 * B * L.Cell), Dy = (L.H[K + (size_t)B * L.S] - L.H[K - (size_t)B * L.S]) / (2.0 * B * L.Cell); Sl.push_back(std::atan(std::hypot(Dx, Dy)) * 180 / M_PI); }
	std::sort(Sl.begin(), Sl.end()); auto Q = [&](double q) { return Sl.empty() ? 0.0 : Sl[(size_t)(q * (Sl.size() - 1))]; };
	// The relief within 1, 3 and 10 km squares (their middle one).
	auto Relief = [&](double Km) { int W = std::max(2, (int)(Km * 1.0e5 / L.Cell)); vector<double> R; for (int j = 0; j + W <= L.S; j += W) for (int i = 0; i + W <= L.S; i += W) { float Lo = 1e30f, Hi = -1e30f; for (int b = 0; b < W; b += 2) for (int a = 0; a < W; a += 2) { float v = L.H[(size_t)(j + b) * L.S + i + a]; Lo = std::min(Lo, v); Hi = std::max(Hi, v); } R.push_back((Hi - Lo) / 100); } std::sort(R.begin(), R.end()); return R[R.size() / 2]; };
	printf("          slope over 400 m: 10%% %.1f  50%% %.1f  90%% %.1f  99%% %.1f deg; relief (middle square) 1 km %.0f m, 3 km %.0f m, 10 km %.0f m\n", Q(.1), Q(.5), Q(.9), Q(.99), Relief(1), Relief(3), Relief(10));
}

// ---- the water's land ----
static void Blur(vector<double>& A, int S, double SigCells)
{
	// (Three box passes each way: near enough a bell.)
	int R = std::max(1, (int)std::lround(SigCells * std::sqrt(3.0 * 12.0 / 12.0) / std::sqrt(3.0))); vector<double> T(A.size());
	for (int p = 0; p < 3; ++p)
	{
		for (int j = 0; j < S; ++j) { double Su = 0; for (int i = -R; i <= R; ++i) Su += A[(size_t)j * S + std::clamp(i, 0, S - 1)]; for (int i = 0; i < S; ++i) { T[(size_t)j * S + i] = Su / (2 * R + 1); Su += A[(size_t)j * S + std::min(i + R + 1, S - 1)] - A[(size_t)j * S + std::max(i - R, 0)]; } }
		for (int i = 0; i < S; ++i) { double Su = 0; for (int j = -R; j <= R; ++j) Su += T[(size_t)std::clamp(j, 0, S - 1) * S + i]; for (int j = 0; j < S; ++j) { A[(size_t)j * S + i] = Su / (2 * R + 1); Su += T[(size_t)std::min(j + R + 1, S - 1) * S + i] - T[(size_t)std::max(j - R, 0) * S + i]; } }
	}
}

int main(int Argc, char** Argv)
{
	if (Argc < 3) { printf("range in.bin outprefix [key=value ...]\n"); return 1; }
	for (int a = 3; a < Argc; ++a) { string W = Argv[a]; size_t E = W.find('='); if (E != string::npos) Opt[W.substr(0, E)] = atof(W.c_str() + E + 1); }
	FILE* F = fopen(Argv[1], "rb"); if (!F) { printf("no %s\n", Argv[1]); return 1; }
	int32_t Hdr[4]; double Cell0 = 0; fread(Hdr, 4, 4, F); fread(&Cell0, 8, 1, F); const int S = Hdr[1]; const size_t NN = (size_t)S * S; const int NA = Hdr[2];
	vector<vector<float>> Ar(NA, vector<float>(NN)); for (auto& A : Ar) fread(A.data(), 4, NN, F); fclose(F);
	vector<float>& Base = Ar[0]; const vector<float>&Cur = Ar[1], &HeldF = Ar[2], &Mask = Ar[3];
	const string Out = Argv[2]; Land A{ S, Cell0, Cur, vector<uint8_t>(NN) }; for (size_t k = 0; k < NN; ++k) A.Wet[k] = Ar[4][k] > 0.5f;
	printf("%s: %d x %d cells of %.0f m\n", Argv[1], S, S, Cell0 / 100);
	auto T0 = std::chrono::steady_clock::now();

	const double Cell = Cell0, Graph = O("graph", 0.8), Sc = O("sc", 0.7), M = O("m", 0.45), Creep = O("creep", 0.08); const int Its = (int)O("its", 24), CreepN = (int)O("creepn", 1);
	const double TargetSig = O("sig", 4000) * 100 / Cell;
	const int Ox = (int)O("ox", 0), Oy = (int)O("oy", 0);
	static const int DI[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DJ[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	auto Node = [&](int I, int J, double& X, double& Y) { uint32_t H = Hash(I + Ox, J + Oy, 0x51A7u); X = I + Graph * ((H & 0xFFFF) / 65535.0 - 0.5); Y = J + Graph * ((H >> 16) / 65535.0 - 0.5); };
	auto DiagUp = [&](int I, int J) { double x[4], y[4]; Node(I, J, x[0], y[0]); Node(I + 1, J + 1, x[1], y[1]); Node(I + 1, J, x[2], y[2]); Node(I, J + 1, x[3], y[3]); return std::hypot(x[0] - x[1], y[0] - y[1]) <= std::hypot(x[2] - x[3], y[2] - y[3]); };
	vector<uint8_t> Up(NN), Links(NN, 0); vector<float> Dist(NN * 8, 1.f);
	for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) Up[(size_t)j * S + i] = DiagUp(i, j);
	for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i)
	{
		double X, Y; Node(i, j, X, Y);
		for (int n = 0; n < 8; ++n) { int a = i + DI[n], b = j + DJ[n]; if (a < 0 || b < 0 || a >= S || b >= S) continue; if (n >= 4) { bool Ris = (a - i) == (b - j); if ((bool)Up[(size_t)std::min(j, b) * S + std::min(i, a)] != Ris) continue; } double Xn, Yn; Node(a, b, Xn, Yn); Links[(size_t)j * S + i] |= 1u << n; Dist[((size_t)j * S + i) * 8 + n] = (float)std::hypot(X - Xn, Y - Yn); }
	}
	// (The main valleys, where the square was dumped with them: held at their floors' levels, and the edge let go.)
	const vector<float> Land0 = Base;
	const bool Skel = NA >= 8 && O("skel", 1) > 0;
	vector<uint8_t> Fix(NN); for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) { size_t k = (size_t)j * S + i; Fix[k] = HeldF[k] > 0.5f || (!Skel && (i == 0 || j == 0 || i == S - 1 || j == S - 1)); if (Skel && !Fix[k] && Ar[5][k] > 0) { Fix[k] = 1; Base[k] = Ar[6][k]; } }
	// The level each place drains to (its nearest held one's, spread), and how far over it the land stands on the whole.
	vector<double> H(NN), Lev(NN), Want(NN), Ks(NN), Tmp; vector<int32_t> Rec(NN), Stack; vector<double> Fill(NN), Area(NN); vector<uint8_t> Seen(NN);
	double Rough = O("rough", 20) * 100;
	for (size_t k = 0; k < NN; ++k) { uint32_t R = Hash((int)(k % S) + Ox, (int)(k / S) + Oy, 77); H[k] = Base[k] + (Fix[k] ? 0 : Rough * (R & 0xFFFF) / 65535.0); }
	typedef std::pair<double, int32_t> Qe;
	vector<int32_t>* OwnP = nullptr; vector<int32_t>* OwnDownP = nullptr;
	// (Whether water may pass from one place to another: within one valley's ground, on to the valley it drains to, or by water.)
	auto May = [&](int32_t A, int32_t B) { if (!OwnP) return true; const int32_t a = (*OwnP)[A], b = (*OwnP)[B]; return a == b || (*OwnDownP)[A] == b || (*OwnDownP)[B] == a; };
	auto Flood = [&](vector<double>& Hh, bool Lvl)
	{
		std::priority_queue<Qe, vector<Qe>, std::greater<Qe>> Q; std::fill(Seen.begin(), Seen.end(), 0); Stack.clear();
		for (size_t k = 0; k < NN; ++k) { Rec[k] = -1; if (Fix[k]) { Fill[k] = Hh[k]; Seen[k] = 1; if (Lvl) Lev[k] = Hh[k]; Q.push({ Hh[k], (int32_t)k }); } }
		while (!Q.empty())
		{
			int32_t K = Q.top().second; Q.pop(); Stack.push_back(K); int I = K % S, J = K / S;
			for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t Nk = (J + DJ[n]) * S + I + DI[n]; if (Seen[Nk] || !May(Nk, K)) continue; Seen[Nk] = 1; Rec[Nk] = K; if (Lvl) Lev[Nk] = Lev[K]; Fill[Nk] = std::max(Hh[Nk], Fill[K] + 1e-3); Q.push({ Fill[Nk], Nk }); }
		}
		for (size_t k = 0; k < NN; ++k)
		{
			if (Fix[k]) continue; int I = (int)k % S, J = (int)k / S; double Best = 0; int32_t Br = -1;
			for (int n = 0; n < 8; ++n) { if (!(Links[k] & (1u << n))) continue; int32_t Nk = (J + DJ[n]) * S + I + DI[n]; double D = (Fill[k] - Fill[Nk]) / Dist[k * 8 + n]; if (D > Best && May((int32_t)k, Nk)) { Best = D; Br = Nk; } }
			if (Br >= 0) Rec[k] = Br;
		}
		std::fill(Area.begin(), Area.end(), 1.0); for (size_t s = Stack.size(); s-- > 0;) { int32_t k = Stack[s]; if (Rec[k] >= 0) Area[Rec[k]] += Area[k]; }
	};
	Flood(H, true); Blur(Lev, S, O("sigl", O("sig", 4000) * 0.5) * 100 / Cell);
	vector<int32_t> Own(NN, -2), OwnDown(NN, -2); const bool Owned = NA >= 10 && O("own", 1) > 0;
	if (Owned)
	{
		const double Sl = O("ownslope", 0.35); vector<double> E(NN, 1e30); std::priority_queue<Qe, vector<Qe>, std::greater<Qe>> Q;
		for (size_t k = 0; k < NN; ++k) if (Fix[k]) { E[k] = H[k]; Own[k] = Ar[5][k] > 0 ? (int32_t)Ar[8][k] : -1; OwnDown[k] = Ar[5][k] > 0 ? (int32_t)Ar[9][k] : -1; Q.push({ E[k], (int32_t)k }); }
		while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > E[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t Nk = (J + DJ[n]) * S + I + DI[n]; if (Fix[Nk]) continue; double V = E[K] + Sl * Cell * Dist[(size_t)K * 8 + n]; if (V < E[Nk]) { E[Nk] = V; Own[Nk] = Own[K]; OwnDown[Nk] = OwnDown[K]; Q.push({ V, Nk }); } } }
	}
	const double Lift = O("lift", 1.0), Least = O("least", 15) * 100;
	// (The level the land comes to: today's, smoothed.)
	vector<double> WLand(NN); for (size_t k = 0; k < NN; ++k) WLand[k] = Land0[k]; Blur(WLand, S, O("sigw", O("sig", 4000)) * 100 / Cell);
	// (Never by the water more than a gentle climb from it, but where today's land climbs faster of itself: the land about it,
	// smoothed in, stood round every shore as a wall.)
	{
		const double Climb = O("climb", 0.15); vector<double> E(NN, 1e30), Near(NN); std::priority_queue<Qe, vector<Qe>, std::greater<Qe>> Q;
		for (size_t k = 0; k < NN; ++k) { Near[k] = Land0[k]; if (HeldF[k] > 0.5f) { E[k] = std::max((double)Land0[k], 0.0); Q.push({ E[k], (int32_t)k }); } }
		while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > E[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { int a = I + DI[n], b = J + DJ[n]; if (a < 0 || b < 0 || a >= S || b >= S) continue; int32_t Nk = b * S + a; double V = E[K] + Climb * Cell * (n < 4 ? 1.0 : 1.41421356); if (V < E[Nk]) { E[Nk] = V; Q.push({ V, Nk }); } } }
		Blur(Near, S, 600 * 100 / Cell); if (Climb > 0) for (size_t k = 0; k < NN; ++k) WLand[k] = std::min(WLand[k], std::max(E[k], Near[k]));
	}
	// (A valley's sides rise from its floor for a few hundred metres, whatever drains the land past them; then the land may
	// fall away to a lower one's. Without them a high valley stood on a dam across ground a low one had taken.)
	vector<double> Side(NN, -1e30);
	if (Skel && O("side", 300) > 0)
	{
		const double SideCm = O("side", 300) * 100, RiseS = O("siderise", 0.06), FallS = 0.7 * Sc; struct Sd { double V; int32_t K; double D; bool operator<(const Sd& B) const { return V < B.V; } }; std::priority_queue<Sd> Q; vector<double> Dd(NN, 1e30);
		for (size_t k = 0; k < NN; ++k) if (Fix[k] && Ar[5][k] > 0 && HeldF[k] <= 0.5f) { Side[k] = Base[k]; Dd[k] = 0; Q.push({ Side[k], (int32_t)k, 0 }); }
		while (!Q.empty()) { Sd T = Q.top(); Q.pop(); if (T.V < Side[T.K]) continue; int I = T.K % S, J = T.K / S; for (int n = 0; n < 8; ++n) { if (!(Links[T.K] & (1u << n))) continue; int32_t Nk = (J + DJ[n]) * S + I + DI[n]; if (Fix[Nk]) continue; double L = Dist[(size_t)T.K * 8 + n] * Cell, D = T.D + L, V = T.V + (D <= SideCm ? RiseS : -FallS) * L; if (V > Side[Nk]) { Side[Nk] = V; Dd[Nk] = D; Q.push({ V, Nk, D }); } } }
	}
	for (size_t k = 0; k < NN; ++k) Want[k] = std::max(WLand[k] - Lev[k], Least) * Lift;
	Blur(Want, S, TargetSig);
	if (Owned) { OwnP = &Own; OwnDownP = &OwnDown; }
	const double CellKm2 = Cell * Cell / 1e10, A0 = O("a0", 0.04), Cap = O("cap", 1.15);
	// (The steepness of the water's own fall, Ks, m of fall a metre at a square kilometre: first from the height wanted.)
	for (size_t k = 0; k < NN; ++k) Ks[k] = std::clamp(Want[k] / O("ksm", 6000) / 100.0, 1.0e-3, 2.0);
	for (int It = 0; It < Its; ++It)
	{
		Flood(H, false);
		for (int32_t k : Stack)
		{
			int32_t R = Rec[k]; if (R < 0 || Fix[k]) continue; double Far = 1; int I = k % S, J = k / S; for (int n = 0; n < 8; ++n) if ((Links[k] & (1u << n)) && (J + DJ[n]) * S + I + DI[n] == R) { Far = Dist[(size_t)k * 8 + n]; break; }
			double G = Ks[k] * std::pow(Area[k] * CellKm2 + A0, -M); G = Sc * G / std::pow(std::pow(Sc, 4) + std::pow(G, 4), 0.25);	// (easing to the steepest the hillsides hold)
			H[k] = std::max(H[R] + G * Far * Cell, Side[k]);
		}
		if (Cap > 0)
		{
			// (Lowest first: each no higher than any neighbour by more than the slopes hold, so a divide lies where its two sides meet.)
			std::priority_queue<Qe, vector<Qe>, std::greater<Qe>> Q; for (size_t k = 0; k < NN; ++k) Q.push({ H[k], (int32_t)k });
			while (!Q.empty()) { Qe T = Q.top(); Q.pop(); int32_t K = T.second; if (T.first > H[K]) continue; int I = K % S, J = K / S; for (int n = 0; n < 8; ++n) { if (!(Links[K] & (1u << n))) continue; int32_t Nk = (J + DJ[n]) * S + I + DI[n]; if (Fix[Nk]) continue; double Mx = H[K] + Cap * Sc * Dist[(size_t)K * 8 + n] * Cell; if (H[Nk] > Mx) { H[Nk] = Mx; Q.push({ Mx, Nk }); } } }
		}
		for (int c = 0; c < CreepN; ++c) { Tmp = H; for (int j = 1; j < S - 1; ++j) for (int i = 1; i < S - 1; ++i) { size_t k = (size_t)j * S + i; if (!Fix[k]) H[k] = Tmp[k] + Creep * (Tmp[k - 1] + Tmp[k + 1] + Tmp[k - S] + Tmp[k + S] - 4 * Tmp[k]); } }
		if (O("fb", 1) > 0 && It < Its - 4)
		{
			// (Against the outlet each place drains to now, not the one it had at first: ground a low valley takes from a high
			// one is to stand as high over it as it did, or it sinks to a plate under the high one's floor.)
			for (int32_t k : Stack) Lev[k] = Fix[k] || Rec[k] < 0 ? H[k] : Lev[Rec[k]];
			vector<double> Got(NN), Wn(NN); for (size_t k = 0; k < NN; ++k) { Got[k] = std::max(H[k] - Lev[k], 0.0); Wn[k] = std::max(WLand[k] - Lev[k], Least); }
			Blur(Got, S, TargetSig); Blur(Wn, S, TargetSig);
			for (size_t k = 0; k < NN; ++k) Ks[k] = std::clamp(Ks[k] * std::pow(std::clamp(Wn[k] / std::max(Got[k], 100.0), 0.2, 5.0), 0.7), 5.0e-4, 3.0);
		}
	}
	// How the water finds its way over a land: the ways out worked out on it as it stands, filled to its lips. Of the streams
	// draining 1 km2 and more: how much of their length runs through hollows (3 m and more under the lip it must climb to),
	// how much land lies in such hollows, and how their fall goes with the area they drain (its power: a river's own is
	// about -0.35 to -0.6; a land no water made has none).
	auto Drains = [&](const vector<float>& Lh, const char* Name)
	{
		vector<uint8_t> Keep = Fix; OwnP = nullptr; for (int j = 0; j < S; ++j) for (int i = 0; i < S; ++i) { size_t k = (size_t)j * S + i; Fix[k] = HeldF[k] > 0.5f || i == 0 || j == 0 || i == S - 1 || j == S - 1; }
		vector<double> Hh(NN); for (size_t k = 0; k < NN; ++k) Hh[k] = Lh[k]; Flood(Hh, false);
		size_t Str = 0, StrIn = 0, LandN = 0, In = 0; std::map<int, vector<double>> Bins;
		for (size_t k = 0; k < NN; ++k)
		{
			if (Fix[k]) continue; ++LandN; const bool Hol = Fill[k] - Hh[k] > 300; In += Hol; const double Km2 = Area[k] * Cell * Cell / 1e10; if (Km2 < 1) continue; ++Str; StrIn += Hol;
			int32_t q = (int32_t)k; double Len = 0; int n = 0; while (Rec[q] >= 0 && n < 10) { Len += std::hypot((q % S) - (Rec[q] % S), (q / S) - (Rec[q] / S)) * Cell; q = Rec[q]; ++n; }
			if (Len > 0) Bins[(int)std::floor(2 * std::log2(Km2))].push_back(std::max(Hh[k] - Hh[q], 0.0) / Len);
		}
		double Sx = 0, Sy = 0, Sxx = 0, Sxy = 0, W = 0; for (auto& B : Bins) { if (B.second.size() < 60) continue; double M2 = 0; for (double v : B.second) M2 += v; M2 /= B.second.size(); if (M2 <= 0) continue; double X = (B.first + 0.5) * 0.5 * std::log(2.0), Y = std::log(M2); Sx += X; Sy += Y; Sxx += X * X; Sxy += X * Y; W += 1; }
		printf("%-9s streams through hollows %.1f%% of their length; land in hollows %.1f%%; their fall goes as area to the %.2f (%d sizes)\n", Name, 100.0 * StrIn / std::max<size_t>(Str, 1), 100.0 * In / std::max<size_t>(LandN, 1), W > 2 ? (W * Sxy - Sx * Sy) / (W * Sxx - Sx * Sx) : 0.0, (int)W);
		Fix = Keep;
	};
	const double Sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
	Land W{ S, Cell0, vector<float>(NN), A.Wet }; for (size_t k = 0; k < NN; ++k) W.H[k] = (float)H[k];
	Land Bs{ S, Cell0, Base, A.Wet };
	Report(Bs, "base"); Report(A, "game now"); Report(W, "water's"); printf("          worked in %.2f s\n", Sec);
	Drains(Cur, "game now"); Drains(W.H, "water's");
	Map(A, Out + "_now_map.png"); Map(W, Out + "_water_map.png");
	const double Vx = O("vx", 0.5) * S, Vy = O("vy", 0.12) * S, Vu = O("vu", 1500), Va = O("va", 90), Vp = O("vp", -14);
	View(A, Out + "_now_view.png", Vx, Vy, Vu, Va, Vp); View(W, Out + "_water_view.png", Vx, Vy, Vu, Va, Vp);
	FILE* Fo = fopen((Out + "_water.f32").c_str(), "wb"); fwrite(W.H.data(), 4, NN, Fo); fclose(Fo);
	return 0;
}
