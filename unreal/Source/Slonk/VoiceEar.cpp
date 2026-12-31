// Slonk - the ear: see VoiceEar.h.

#include "VoiceEar.h"
#include "Algo/Reverse.h"

namespace SlonkEar
{
	// ---------------------------------------------------------------------------------------------------------------------
	// Words and their pieces
	// ---------------------------------------------------------------------------------------------------------------------

	/** What stands before the first piece of a word. */
	static constexpr TCHAR Mark = TCHAR(0x2581);

	bool FPieces::Read(const FString& Text)
	{
		Its.Reset(); Of.Reset();
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines)
		{
			int32 At; if (!L.FindLastChar(TEXT(' '), At)) { return false; }
			// (They stand in their order, and one that is missing would put all behind it wrong.)
			const FString Number = L.Mid(At + 1); if (!Number.IsNumeric() || FCString::Atoi(*Number) != Its.Num()) { Its.Reset(); return false; }
			Its.Add(L.Left(At)); if (!Its.Last().StartsWith(TEXT("<"))) { Of.Add(Its.Last(), Its.Num() - 1); }
		}
		return Its.Num() > 2 && Its.Last() == TEXT("<blk>");
	}

	TArray<TArray<int32>> FPieces::Spell(const FString& Word, int32 Ways) const
	{
		struct FWay { float Cost = 0.f; TArray<int32> By; };
		// (One that begins with a plus hangs on to the word before it.)
		const FString W = Word.StartsWith(TEXT("+")) ? Word.Mid(1).ToLower() : FString::Chr(Mark) + Word.ToLower();
		// The best few ways to put its beginning together, for each length of it. The pieces stand in the order of how common they are.
		TArray<TArray<FWay>> Best; Best.SetNum(W.Len() + 1); Best[0].AddDefaulted();
		for (int32 To = 1; To <= W.Len(); ++To)
		{
			for (int32 From = FMath::Max(0, To - 12); From < To; ++From)
			{
				if (Best[From].Num() == 0) { continue; }
				const int32* K = Of.Find(W.Mid(From, To - From)); if (!K) { continue; }
				for (const FWay& B : Best[From]) { FWay N = B; N.Cost += FMath::Loge(*K + 2.f) + 2.f; N.By.Add(*K); Best[To].Add(MoveTemp(N)); }
			}
			Best[To].Sort([](const FWay& A, const FWay& B) { return A.Cost < B.Cost; }); if (Best[To].Num() > Ways) { Best[To].SetNum(Ways); }
		}
		TArray<TArray<int32>> Out; for (const FWay& B : Best.Last()) { if (B.Cost < Best.Last()[0].Cost + 6.f) { Out.Add(B.By); } }
		return Out;
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// The sound
	// ---------------------------------------------------------------------------------------------------------------------

	static constexpr int32 Wide = 512, Step = 160, Window = 400;

	/** How strong each pitch is in a stretch of sound (Wide samples in, half as many and one out). */
	static void Strength(const float* In, float* Out)
	{
		static const struct FTurns { float C[Wide / 2], S[Wide / 2]; int32 Back[Wide]; FTurns() { for (int32 i = 0; i < Wide / 2; ++i) { C[i] = (float)FMath::Cos(-2.0 * UE_DOUBLE_PI * i / Wide); S[i] = (float)FMath::Sin(-2.0 * UE_DOUBLE_PI * i / Wide); } for (int32 i = 0; i < Wide; ++i) { int32 R = 0; for (int32 b = 1, k = i; b < Wide; b <<= 1, k >>= 1) { R = (R << 1) | (k & 1); } Back[i] = R; } } } T;
		float Re[Wide], Im[Wide]; for (int32 i = 0; i < Wide; ++i) { Re[i] = In[T.Back[i]]; Im[i] = 0.f; }
		for (int32 Half = 1; Half < Wide; Half <<= 1)
		{
			for (int32 At = 0; At < Wide; At += Half * 2)
			{
				for (int32 k = 0, t = 0; k < Half; ++k, t += Wide / 2 / Half)
				{
					const int32 a = At + k, b = a + Half; const float X = Re[b] * T.C[t] - Im[b] * T.S[t], Y = Re[b] * T.S[t] + Im[b] * T.C[t];
					Re[b] = Re[a] - X; Im[b] = Im[a] - Y; Re[a] += X; Im[a] += Y;
				}
			}
		}
		for (int32 i = 0; i <= Wide / 2; ++i) { Out[i] = Re[i] * Re[i] + Im[i] * Im[i]; }
	}

	/** The bands, narrow where the pitch is low and wide where it is high, each a hill over the pitches that it takes in. */
	struct FBand { int32 From = 0; TArray<float> By; };
	static const TArray<FBand>& Hills()
	{
		static const TArray<FBand> All = []
		{
			// (Slaney's scale: even to 1000 Hz, and by proportion above it.)
			auto Mel = [](double F) { return F >= 1000.0 ? 15.0 + FMath::Loge(F / 1000.0) / (FMath::Loge(6.4) / 27.0) : F * 3.0 / 200.0; };
			auto Hz = [](double M) { return M >= 15.0 ? 1000.0 * FMath::Exp((FMath::Loge(6.4) / 27.0) * (M - 15.0)) : M * 200.0 / 3.0; };
			TArray<double> P; const double Top = Mel(Rate / 2.0); for (int32 i = 0; i < NumBands + 2; ++i) { P.Add(Hz(Top * i / (NumBands + 1))); }
			TArray<FBand> Out;
			for (int32 b = 0; b < NumBands; ++b)
			{
				FBand& B = Out.AddDefaulted_GetRef(); bool bAny = false;
				for (int32 k = 0; k <= Wide / 2; ++k)
				{
					const double F = (double)k * Rate / Wide, H = FMath::Min((F - P[b]) / (P[b + 1] - P[b]), (P[b + 2] - F) / (P[b + 2] - P[b + 1])) * 2.0 / (P[b + 2] - P[b]);
					if (H <= 0.0) { if (bAny) { break; } continue; }
					if (!bAny) { bAny = true; B.From = k; } B.By.Add((float)H);
				}
			}
			return Out;
		}();
		return All;
	}

	int32 Bands(TConstArrayView<float> Sound, TArray<float>& Out)
	{
		const int32 n = Sound.Num(), Frames = n / Step + 1; Out.SetNumUninitialized(NumBands * Frames);
		// The high pitches brought up; nothing before it and nothing after it.
		TArray<float> X; X.SetNumZeroed(n + Wide); for (int32 i = 0; i < n; ++i) { X[Wide / 2 + i] = Sound[i] - (i > 0 ? 0.97f * Sound[i - 1] : 0.f); }
		static const struct FHann { float By[Wide]; FHann() { for (int32 i = 0; i < Wide; ++i) { const int32 k = i - (Wide - Window) / 2; By[i] = k >= 0 && k < Window ? (float)(0.5 - 0.5 * FMath::Cos(2.0 * UE_DOUBLE_PI * k / (Window - 1))) : 0.f; } } } Hann;
		const TArray<FBand>& H = Hills(); float In[Wide], P[Wide / 2 + 1];
		for (int32 f = 0; f < Frames; ++f)
		{
			for (int32 i = 0; i < Wide; ++i) { In[i] = X[f * Step + i] * Hann.By[i]; }
			Strength(In, P);
			for (int32 b = 0; b < NumBands; ++b) { float Sum = 0.f; for (int32 k = 0; k < H[b].By.Num(); ++k) { Sum += P[H[b].From + k] * H[b].By[k]; } Out[b * Frames + f] = FMath::Loge(Sum + 5.9604645e-8f); }
		}
		// Each band about its own middle: a dull microphone and a loud room are the same to the net.
		for (int32 b = 0; b < NumBands; ++b)
		{
			TArrayView<float> R(Out.GetData() + b * Frames, Frames); double Mean = 0.0, Var = 0.0;
			for (float V : R) { Mean += V; } Mean /= Frames; for (float V : R) { Var += FMath::Square(V - Mean); }
			const double By = 1.0 / (FMath::Sqrt(Var / FMath::Max(1, Frames - 1)) + 1e-5); for (float& V : R) { V = (float)((V - Mean) * By); }
		}
		return Frames;
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// What may be said
	// ---------------------------------------------------------------------------------------------------------------------

	FSayings::FSayings(const FPieces& InPieces) : Pieces(InPieces) { bOpens.Init(false, 2); }

	void FSayings::One(int32 From, int32 InTo, const FString& W, int32 Heard)
	{
		TArray<TArray<int32>>* Ways = Spelt.Find(W); if (!Ways) { Ways = &Spelt.Add(W, Pieces.Spell(W)); if (Ways->Num() == 0) { Lost.Add(W); } }
		for (const TArray<int32>& By : *Ways)
		{
			// (What two words from the same place begin with is there once.)
			int32 At = From; for (int32 i = 0; i < By.Num() - 1; ++i) { int32& Next = Inside.FindOrAdd((uint64)At << 32 | (uint32)By[i], INDEX_NONE); if (Next < 0) { Next = State(); Raw.Add({ At, Next, By[i], INDEX_NONE, 0.f, i == 0 }); } At = Next; }
			bool bHad = false; Had.Add(FIntVector4(At, InTo, By.Last(), Heard), &bHad);
			if (!bHad) { Raw.Add({ At, InTo, By.Last(), Heard, 0.f, By.Num() == 1 }); }
		}
	}

	void FSayings::Say(int32 From, int32 InTo, const FString& InWords, const FString& Heard)
	{
		// The net was not taught our words, and hears some of them as others that sound the same.
		static const TMultiMap<FString, FString> Alike = { { TEXT("phasers"), TEXT("fasers") }, { TEXT("phaser"), TEXT("faser") }, { TEXT("ahead"), TEXT("a head") }, { TEXT("nacelle"), TEXT("in a cell") }, { TEXT("nacelle"), TEXT("+ness cell") },
			{ TEXT("nacelles"), TEXT("in a cells") }, { TEXT("nacelles"), TEXT("+ness cells") }, { TEXT("klingon"), TEXT("clingen") }, { TEXT("klingons"), TEXT("clingens") }, { TEXT("klingon's"), TEXT("clingen's") } };
		TArray<FString> All; InWords.ParseIntoArrayWS(All); if (All.Num() == 0) { Pass(From, InTo); return; }
		int32 At = From;
		for (int32 i = 0; i < All.Num(); ++i)
		{
			const int32 Next = i == All.Num() - 1 ? InTo : State();
			// (Heard as something else, it is all of it noted with the last word.)
			const FString As = Heard.IsEmpty() ? All[i] : i == All.Num() - 1 ? Heard : FString();
			int32 Note = INDEX_NONE; if (!As.IsEmpty()) { if (const int32* Is = WordOf.Find(As)) { Note = *Is; } else { Note = WordOf.Add(As, Words.Add(As)); } }
			One(At, Next, All[i], Note);
			TArray<FString> Likes; Alike.MultiFind(All[i], Likes, true);
			for (const FString& Like : Likes) { TArray<FString> Its; Like.ParseIntoArrayWS(Its); for (int32 k = 0, By = At; k < Its.Num(); ++k) { const bool bLast = k == Its.Num() - 1; const int32 On = bLast ? Next : State(); One(By, On, Its[k], bLast ? Note : INDEX_NONE); By = On; } }
			At = Next;
		}
	}

	void FSayings::Pass(int32 From, int32 InTo, float InCost) { if (From != InTo) { Raw.Add({ From, InTo, INDEX_NONE, INDEX_NONE, InCost, false }); } }

	void FSayings::Finish()
	{
		// The states so that whatever is passed on goes up, but for what is meant to go round.
		TArray<TArray<int32, TInlineAllocator<2>>> Next; Next.SetNum(NumStates); for (const FArc& A : Raw) { if (A.Piece < 0) { Next[A.From].Add(A.To); } }
		TArray<int32> Order; Order.Reserve(NumStates); TArray<uint8> Seen; Seen.SetNumZeroed(NumStates); TArray<FIntPoint> Stack;
		for (int32 s = 0; s < NumStates; ++s)
		{
			if (Seen[s]) { continue; } Seen[s] = 1; Stack.Add(FIntPoint(s, 0));
			while (Stack.Num() > 0)
			{
				FIntPoint& T = Stack.Last(); if (T.Y < Next[T.X].Num()) { const int32 d = Next[T.X][T.Y++]; if (!Seen[d]) { Seen[d] = 1; Stack.Add(FIntPoint(d, 0)); } }
				else { Order.Add(T.X); Stack.Pop(); }
			}
		}
		TArray<int32> Now; Now.SetNumUninitialized(NumStates); for (int32 i = 0; i < NumStates; ++i) { Now[Order[i]] = NumStates - 1 - i; }
		for (FArc& A : Raw) { A.From = Now[A.From]; A.To = Now[A.To]; }
		Raw.Sort([](const FArc& A, const FArc& B) { return A.From != B.From ? A.From < B.From : (A.Piece < 0) != (B.Piece < 0) ? A.Piece >= 0 : A.Piece != B.Piece ? A.Piece < B.Piece : A.To < B.To; });
		const int32 n = Raw.Num(); Begin.SetNumZeroed(NumStates + 1); Silent.SetNumZeroed(NumStates); To.SetNum(n); Piece.SetNum(n); Word.SetNum(n); Of.SetNum(n); Cost.SetNum(n); bBegins.SetNum(n);
		for (int32 a = 0; a < n; ++a) { const FArc& A = Raw[a]; ++Begin[A.From + 1]; if (A.Piece >= 0) { ++Silent[A.From]; } To[a] = A.To; Piece[a] = A.Piece; Word[a] = A.Word; Of[a] = A.From; Cost[a] = A.Cost; bBegins[a] = A.bBegins; }
		for (int32 s = 0; s < NumStates; ++s) { Begin[s + 1] += Begin[s]; Silent[s] += Begin[s]; }
		bOpenAt.SetNumZeroed(NumStates); for (int32 s = 0; s < NumStates; ++s) { bOpenAt[Now[s]] = bOpens[s]; }
		Start = Now[First]; End = Now[Last]; Raw.Empty(); Inside.Empty(); Had.Empty();
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// Listening
	// ---------------------------------------------------------------------------------------------------------------------

	struct FSearch
	{
		static constexpr float No = -1e30f;
		/** What was said on the way so far, from the last back to the first. */
		struct FNote { int32 Before, Word, At; bool bBegins, bOpens; };
		/** The best that has just come out of a piece here, and the best that came out of another: the same piece again needs a
		 *  silence between, any other does not. */
		struct FOut
		{
			float A = No, B = No; int32 PieceA = -2, PieceB = -2, NoteA = -1, NoteB = -1;
			bool Put(float S, int32 P, int32 N)
			{
				if (P == PieceA) { if (S <= A) { return false; } A = S; NoteA = N; return true; }
				if (S > A) { B = A; PieceB = PieceA; NoteB = NoteA; A = S; PieceA = P; NoteA = N; return true; }
				if (S > B) { B = S; PieceB = P; NoteB = N; return true; }
				return false;
			}
		};

		const FSayings& G;
		TArray<FNote> Notes;
		/** How well it fits to be in the middle of a piece, by the arc; to be silent at a state; and what comes to a state now. */
		TArray<float> In, Rest, Still; TArray<int32> InNote, RestNote, StillNote;
		TArray<FOut> Out;
		TArray<int32> LiveArcs, LiveStates, Came; TArray<int32> Stamp; TArray<uint8> bCame; TBitArray<> Due;

		explicit FSearch(const FSayings& InG) : G(InG)
		{
			const int32 NA = G.Arcs(), NS = G.States();
			In.Init(No, NA); InNote.Init(-1, NA); Stamp.Init(-1, NA); Rest.Init(No, NS); RestNote.Init(-1, NS); Still.Init(No, NS); StillNote.Init(-1, NS); Out.SetNum(NS); bCame.SetNumZeroed(NS); Due.Init(false, NS);
		}

		/** Everything that is somewhere goes on to wherever it can without a word. */
		void Spread(float Cut)
		{
			for (int32 s : Came) { Still[s] = No; Out[s] = FOut(); bCame[s] = 0; } Came.Reset();
			int32 At = G.States(); auto Come = [&](int32 s) { Due[s] = true; At = FMath::Min(At, s); if (!bCame[s]) { bCame[s] = 1; Came.Add(s); } };
			for (int32 s : LiveStates) { if (Rest[s] > Cut) { Still[s] = Rest[s]; StillNote[s] = RestNote[s]; Come(s); } }
			for (int32 a : LiveArcs) { if (In[a] > Cut) { if (Out[G.To[a]].Put(In[a], G.Piece[a], InNote[a])) { Come(G.To[a]); } } }
			while ((At = Due.FindFrom(true, At)) != INDEX_NONE)
			{
				const int32 s = At; Due[s] = false; ++At;
				// (Where something new begins is noted on the way, for the word that comes next may be some way on.)
				int32 StillN = StillNote[s], NA = Out[s].NoteA, NB = Out[s].NoteB; if (G.bOpenAt[s]) { auto Opened = [this](int32& N) { N = Notes.Add({ N, -1, 0, false, true }); }; if (Still[s] > Cut) { Opened(StillN); } if (Out[s].A > Cut) { Opened(NA); } if (Out[s].B > Cut) { Opened(NB); } }
				for (int32 a = G.Silent[s]; a < G.Begin[s + 1]; ++a)
				{
					const int32 d = G.To[a]; const float C = G.Cost[a]; bool bBetter = false; const FOut X = Out[s];
					if (Still[s] - C > Still[d] && Still[s] - C > Cut) { Still[d] = Still[s] - C; StillNote[d] = StillN; bBetter = true; }
					if (X.A - C > Cut) { bBetter |= Out[d].Put(X.A - C, X.PieceA, NA); } if (X.B - C > Cut) { bBetter |= Out[d].Put(X.B - C, X.PieceB, NB); }
					if (bBetter) { Come(d); }
				}
				if (At >= G.States()) { break; }
			}
		}

		FHeard Go(TConstArrayView<float> Likely, int32 V, float Beam)
		{
			const int32 T = Likely.Num() / V, Blank = V - 1; FHeard H; H.Steps = T; H.Fits = No;
			Rest[G.Start] = 0.f; LiveStates.Add(G.Start); Spread(-Beam); float Best = 0.f; TArray<int32> Arcs, States;
			for (int32 t = 0; t < T; ++t)
			{
				const float* L = Likely.GetData() + (int64)t * V; const float Cut = Best - Beam; float Now = No; Arcs.Reset(); States.Reset();
				{ float Top = L[0]; for (int32 k = 1; k < V; ++k) { Top = FMath::Max(Top, L[k]); } H.Free += Top; }
				for (int32 s : LiveStates) { Rest[s] = No; }
				for (int32 a : LiveArcs) { if (In[a] > Cut) { Stamp[a] = t; Arcs.Add(a); } else { In[a] = No; } }
				for (int32 s : Came)
				{
					const FOut& X = Out[s]; const float Top = FMath::Max(Still[s], X.A); if (Top <= Cut) { continue; }
					for (int32 a = G.Begin[s]; a < G.Silent[s]; ++a)
					{
						const int32 P = G.Piece[a]; float From = Still[s]; int32 N = StillNote[s];
						const bool bAgain = P == X.PieceA; const float O = bAgain ? X.B : X.A; if (O > From) { From = O; N = bAgain ? X.NoteB : X.NoteA; }
						if (From <= Cut || (Stamp[a] == t && In[a] >= From)) { continue; }
						if (Stamp[a] != t) { Stamp[a] = t; Arcs.Add(a); }
						In[a] = From; InNote[a] = G.Word[a] >= 0 || G.bBegins[a] ? Notes.Add({ N, G.Word[a], t, G.bBegins[a], G.bBegins[a] && G.bOpenAt[s] }) : N;
					}
					Rest[s] = Top + L[Blank]; RestNote[s] = Still[s] >= X.A ? StillNote[s] : X.NoteA; States.Add(s); Now = FMath::Max(Now, Rest[s]);
				}
				for (int32 a : Arcs) { In[a] += L[G.Piece[a]]; Now = FMath::Max(Now, In[a]); }
				Swap(LiveArcs, Arcs); Swap(LiveStates, States); Best = Now; Spread(Best - Beam);
			}
			const FOut& X = Out[G.End]; const bool bOut = X.A > Still[G.End]; H.Fits = bOut ? X.A : Still[G.End]; if (H.Fits <= No * 0.5f) { return H; }
			// Back along it. A word is noted where it ends, and before that where it began.
			for (int32 n = bOut ? X.NoteA : StillNote[G.End]; n >= 0; n = Notes[n].Before)
			{
				const FNote& N = Notes[n];
				if (N.Word >= 0) { FHeard::FWord& W = H.Words.AddDefaulted_GetRef(); W.Its = G.Words[N.Word]; W.Upto = W.From = N.At; }
				if (N.bBegins && H.Words.Num() > 0) { H.Words.Last().From = N.At; H.Words.Last().bOpens |= N.bOpens; }
				else if (N.Word < 0 && N.bOpens && H.Words.Num() > 0) { H.Words.Last().bOpens = true; }
			}
			Algo::Reverse(H.Words); return H;
		}
	};

	FHeard Listen(const FSayings& Sayings, TConstArrayView<float> Likely, int32 NumPieces, float Beam) { return FSearch(Sayings).Go(Likely, NumPieces, Beam); }

	FString FHeard::Text() const
	{
		FString S;
		// (What is no order is written as nothing.)
		if (Words.Num() > 0 && Words[0].Its == TEXT("~")) { return S; }
		for (int32 i = 0; i < Words.Num(); ++i)
		{
			// (What was heard was the beginning of the last piece of a word, and its end is still to come: a short word needs half a second.)
			if (i > 0) { S += S.RemoveFromEnd(TEXT("~")) || !Words[i].bOpens ? TEXT(" ") : (Words[i].From - Words[i - 1].Upto) * StepSeconds >= 0.8f ? TEXT(". ") : TEXT(", "); }
			// ("Could you" goes on, whatever begins behind it.)
			S += Words[i].Its;
		}
		return S;
	}
}
