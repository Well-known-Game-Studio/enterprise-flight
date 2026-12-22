// Shared by the benches: options, pictures, landforms.
// A bench for the ranges' relief, outside the engine: reads a square of land dumped by the lab (base: the structure
// without small valleys; cur: the land as the game draws it; held: where water stands or a floodplain lies; mask: how
// much of a range), works out the land the water would leave there, and compares the two by landform and by eye.
//   (range.cpp) clang++ -O2 -std=c++17 range.cpp -o range.exe ; range.exe in.bin outprefix [key=value ...]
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

#pragma once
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
