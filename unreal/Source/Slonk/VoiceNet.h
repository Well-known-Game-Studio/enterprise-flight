// Slonk - the net behind the ear: NVIDIA's small Conformer for English (stt_en_conformer_ctc_small, CC BY 4.0; see
// docs/voice-design.md), which ships with the game and runs on the processor, through the engine's own runner. Nothing that is
// said leaves the computer.
#pragma once

#include "CoreMinimal.h"
#include "VoiceEar.h"

class UNNEModelData;
namespace UE::NNE { class IModelCPU; class IModelInstanceCPU; }

namespace SlonkEar
{
	class SLONK_API FNet
	{
	public:
		~FNet();
		/** Begun on the game's thread, and ready some tenths of a second later; none if the files or the runner are not there. */
		static TSharedPtr<FNet> Load();
		bool IsReady() const { return bReady; }
		/** It could not be made ready, and will not be. */
		bool HasFailed() const { return bFailed; }
		/** No more of it: what is being done with it is waited for, and what there is of it goes, for when the game ends the runner is gone
		 *  before the last of the threads that may have it is. */
		void Finish();
		/** How far it has come, for whoever has waited in vain. */
		const TCHAR* Stage() const;
		/** Waits for it; for tests. */
		bool Wait(double Seconds = 20.0) const;
		const FPieces& Pieces() const { return Its; }
		/** What a sound may be, step after step: the logarithm of how likely each of the pieces is. On any thread, one at a time. */
		bool Likely(TConstArrayView<float> Sound, TArray<float>& Out);

	private:
		FPieces Its;
		TSharedPtr<UE::NNE::IModelCPU> Model;
		TSharedPtr<UE::NNE::IModelInstanceCPU> Running;
		TArray<int32> InputOrder;
		FCriticalSection One;
		std::atomic<bool> bReady = false, bFailed = false, bOver = false;
		std::atomic<int32> At = 0;
	};
}
