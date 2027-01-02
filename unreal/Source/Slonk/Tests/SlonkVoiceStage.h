// Slonk - what tests of the captain's words have in common: the net's list of pieces, and what it would make of words said very clearly.
#pragma once

#include "CoreMinimal.h"
#include "../Orders.h"
#include "../VoiceEar.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace SlonkVoiceHelpers
{
	inline bool Pieces(SlonkEar::FPieces& Out) { FString S; return FFileHelper::LoadFileToString(S, *(FPaths::ProjectContentDir() / TEXT("Slonk/Voice/orders.txt"))) && Out.Read(S); }
	/** What the net would make of words that are said very clearly: a step for each piece, and a silence after it. (A "," in them is a
	 *  short pause and a "." a long one.) */
	inline TArray<float> Clear(const SlonkEar::FPieces& P, const FString& Said)
	{
		TArray<float> Out; const int32 V = P.Its.Num(); auto Step = [&](int32 k) { const int32 At = Out.AddUninitialized(V); for (int32 i = 0; i < V; ++i) { Out[At + i] = i == k ? -0.05f : -9.f; } };
		TArray<FString> All; Said.ToLower().ParseIntoArrayWS(All); for (int32 i = 0; i < 3; ++i) { Step(P.Blank()); }
		for (FString W : All)
		{
			const int32 Pause = W.RemoveFromEnd(TEXT(".")) || W.RemoveFromEnd(TEXT("!")) ? 25 : W.RemoveFromEnd(TEXT(",")) ? 8 : 1;
			const TArray<TArray<int32>> Ways = P.Spell(W); if (Ways.Num() > 0) { for (int32 k : Ways[0]) { Step(k); Step(P.Blank()); } } for (int32 i = 0; i < Pause; ++i) { Step(P.Blank()); }
		}
		return Out;
	}
	inline FString Ids(const TArray<SlonkOrders::FOrder>& All) { FString S; for (const SlonkOrders::FOrder& O : All) { S += FString::Printf(TEXT("%s%s"), S.IsEmpty() ? TEXT("") : TEXT(" "), *O.Id.ToString()); if (O.A != 0.0 || O.B != 0.0) { S += FString::Printf(TEXT(":%.4g"), O.A); if (O.B != 0.0) { S += FString::Printf(TEXT("/%.4g"), O.B); } } if (O.Of.IsValid()) { S += TEXT("@") + O.Of->GetName(); } } return S; }
}
