// Slonk - when somebody speaks, and what is to be done with what was heard: the sound of a microphone brought to the rate that the
// net takes, cut into what was said at one go, and how sure one must be of it to do it. Nothing here knows of the game or opens a
// microphone. Design in docs/voice-design.md.
#pragma once

#include "CoreMinimal.h"

namespace SlonkEar
{
	/** Sound of any rate and number of channels made one channel at Rate, as it comes in. */
	class SLONK_API FToRate
	{
	public:
		void Start(int32 InRate, int32 InChannels);
		bool IsStarted() const { return From > 0; }
		void Add(TConstArrayView<float> Interleaved, TArray<float>& Out);

	private:
		int32 From = 0, Channels = 0, Half = 0;
		/** Where the next sample is taken, in samples of what is in Had. */
		double At = 0.0;
		TArray<float> Had, Hill;
	};

	/** What a microphone gives, cut into what was said at one go. */
	class SLONK_API FTurns
	{
	public:
		/** Closed: nobody listens. Held: all of it is meant for the bridge, till it is let go. Once: the next thing that is said. Open:
		 *  whatever is said. */
		enum class EMode : uint8 { Closed, Held, Once, Open };
		void Set(EMode To);
		EMode Mode() const { return Now; }
		/** (At Rate, one channel.) */
		void Add(TConstArrayView<float> Sound);
		/** Something that was said, from a little before it to a little after; bCalled: it was meant for the bridge. Ago: how long
		 *  before it was over somebody began to speak, or took the key. */
		bool Take(TArray<float>& Out, bool& bCalled, float* Ago = nullptr);
		/** Whether the microphone is still needed (for a moment longer than somebody holds the key: the end of a word is quiet). */
		bool Wants() const { return Now != EMode::Closed || Tail > 0; }
		bool IsSpeaking() const { return bSpeaks; }
		/** Whether what comes now is meant for the bridge: a key is held or was touched, or the end of the word after it is still to come. */
		bool IsCalled() const { return Now == EMode::Held || Now == EMode::Once || Tail > 0; }
		/** Listening to whatever is said, and somebody else is loud in the room, the crew out of the loudspeakers: what was half said till now is
		 *  dropped, and nothing counts till it has been quiet for a moment, or, if the captain was heard to speak meanwhile, for as long as ends an
		 *  order. The rest of one that was begun before may be another order. */
		void Deafen();
		/** What comes now is no microphone's, or is known to be a beginning. */
		void Hear() { Deaf = 0; bHalf = false; }
		bool IsDeaf() const { return Deaf > 0; }
		/** How loud it is, from 0 to 1 over what a voice does. */
		float Level() const { return Loud; }

	private:
		void Frame(TConstArrayView<float> One);
		void Give(int32 Still);
		void Forget();
		struct FSaid { TArray<float> Sound; bool bCalled = false; float Ago = 0.f; };
		TArray<FSaid> Done;
		TArray<float> Part, Kept;
		EMode Now = EMode::Closed;
		bool bSpeaks = false;
		/** In frames: what is still to come after the key, how long nothing was said, how long it has been listening, and when in
		 *  that somebody began. */
		int32 Tail = 0, Quiet = 0, Since = 0, Begun = 0;
		/** In frames: for how long it has to be quiet yet before anything counts, and how long somebody has gone on since the crew stopped. */
		int32 Deaf = 0, Stray = 0;
		/** The captain had begun something. */
		bool bHalf = false;
		uint32 Recent = 0;
		float Loud = 0.f;
		/** The quietest of the last seconds, a second to each. */
		float Least[4] = { 0.f, 0.f, 0.f, 0.f };
		float Floor() const;
	};

	enum class EMade : uint8 { Nothing, Give, Ask, Again };
	/** What to do with what was heard. Off: how far from sure (FHeard::Off). bWords: there were any; bRead: they are an order; bGrave: one
	 *  that cannot be taken back; bCalled: it was meant for the bridge, and nobody else in the room. */
	SLONK_API EMade Weigh(float Off, bool bWords, bool bRead, bool bGrave, bool bCalled);
}
