// Slonk - the ear: what makes words of a sound. A net (Content/Slonk/Voice) says for every 40 ms how likely each of its pieces
// of words is; the ear knows everything that may be said on the bridge just now, as ways through a graph, and finds the way
// that fits best. So it never hears anything that would be no order, and it knows how much better the sound would fit with any
// words at all: that is how far it is from sure. Nothing here knows of the game. Design in docs/voice-design.md.
#pragma once

#include "CoreMinimal.h"

namespace SlonkEar
{
	/** What the net takes: one channel, so many samples a second; and how long one step of what it answers is. */
	inline constexpr int32 Rate = 16000;
	inline constexpr int32 NumBands = 80;
	inline constexpr float StepSeconds = 0.04f;

	/** The pieces that the net puts words together from ("▁" stands before the first of a word). The last is for nothing said. */
	struct SLONK_API FPieces
	{
		TArray<FString> Its;
		TMap<FString, int32> Of;
		int32 Blank() const { return Its.Num() - 1; }
		/** From the net's own list: a piece and its number to a line. */
		bool Read(const FString& Text);
		/** The likeliest ways to put a word together; none when it cannot be. */
		TArray<TArray<int32>> Spell(const FString& Word, int32 Ways = 3) const;
	};

	/** The sound as the net wants it: how loud it is in each of the bands, a hundred times a second, evened out over all of it.
	 *  One band after another. Returns how many frames there are. */
	SLONK_API int32 Bands(TConstArrayView<float> Sound, TArray<float>& Out);

	/** Everything that may be said, as ways through a graph from its first state to its last. */
	class SLONK_API FSayings
	{
	public:
		explicit FSayings(const FPieces& InPieces);

		enum : int32 { First = 0, Last = 1 };
		int32 State() { bOpens.Add(false); return NumStates++; }
		/** One word or several, from here to there. (Heard: what it is written as when it is heard, if not as it is said.) */
		void Say(int32 From, int32 To, const FString& Words, const FString& Heard = FString());
		/** From here to there without a word; what it costs is taken from how well it fits. */
		void Pass(int32 From, int32 To, float Cost = 0.f);
		/** What is said from here begins something new: there is a stop before it. */
		void Opens(int32 At) { bOpens[At] = true; }
		/** Nothing more is added. */
		void Finish();

		int32 States() const { return NumStates; }
		int32 Arcs() const { return Piece.Num(); }
		/** Words that could not be put together from the net's pieces, and cannot be said. */
		TArray<FString> Lost;

	private:
		friend struct FSearch;
		struct FArc { int32 From, To, Piece, Word; float Cost; bool bBegins; };
		void One(int32 From, int32 To, const FString& Word, int32 Heard);
		const FPieces& Pieces;
		int32 NumStates = 2;
		TArray<bool> bOpens;
		TArray<FArc> Raw;
		TMap<uint64, int32> Inside;
		TSet<FIntVector4> Had;
		TMap<FString, TArray<TArray<int32>>> Spelt;
		TMap<FString, int32> WordOf;
		TArray<FString> Words;
		/** Finished: the states in an order in which nothing passes back, but where it is meant to; the arcs of each, those with a
		 *  piece before those without. */
		TArray<int32> Begin, Silent, To, Piece, Word, Of;
		TArray<float> Cost;
		TArray<bool> bBegins, bOpenAt;
		int32 Start = 0, End = 0;
	};

	/** What was made of a sound. */
	struct SLONK_API FHeard
	{
		struct FWord { FString Its; int32 From = 0, Upto = 0; bool bOpens = false; };
		TArray<FWord> Words;
		/** How well it fits, and how well the likeliest pieces do, whatever they say: always less, and the nearer the surer. */
		float Fits = 0.f, Free = 0.f;
		int32 Steps = 0;
		float Off() const { return Free - Fits; }
		/** In words, with a stop where one order ends and the next begins: a full one where there was a pause. */
		FString Text() const;
	};

	/** The way through that fits best with what the net made of a sound (the logarithms of how likely each piece is, step after
	 *  step). Beam: what is so much worse than the best is given up. */
	SLONK_API FHeard Listen(const FSayings& Sayings, TConstArrayView<float> Likely, int32 NumPieces, float Beam = 18.f);
}
