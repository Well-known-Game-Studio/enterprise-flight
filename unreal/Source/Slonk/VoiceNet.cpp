// Slonk - the net behind the ear: see VoiceNet.h.

#include "VoiceNet.h"
#include "Async/Async.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NNE.h"
#include "NNEModelData.h"
#include "NNERuntimeCPU.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace SlonkEar
{
	using namespace UE::NNE;

	FNet::~FNet() {}

	TSharedPtr<FNet> FNet::Load()
	{
		check(IsInGameThread());
		const FString Where = FPaths::ProjectContentDir() / TEXT("Slonk/Voice/orders"); FString List;
		TWeakInterfacePtr<INNERuntimeCPU> Runner = GetRuntime<INNERuntimeCPU>(TEXT("NNERuntimeORTCpu"));
		TSharedPtr<FNet> Net = MakeShared<FNet>();
		if (!Runner.IsValid() || !FFileHelper::LoadFileToString(List, *(Where + TEXT(".txt"))) || !Net->Its.Read(List)) { UE_LOG(LogTemp, Warning, TEXT("No voice orders: %s"), Runner.IsValid() ? TEXT("the net's list of pieces is not there.") : TEXT("nothing to run a net with.")); return nullptr; }
		// The file is read aside; what is made of it begins on this thread and is finished aside, for that takes the longest.
		Async(EAsyncExecution::ThreadPool, [Net, Runner, Where]
		{
			Net->At = 1; TSharedRef<TArray64<uint8>> Bytes = MakeShared<TArray64<uint8>>(); const bool bThere = FFileHelper::LoadFileToArray(*Bytes, *(Where + TEXT(".onnx"))); Net->At = 2;
			AsyncTask(ENamedThreads::GameThread, [Net, Runner, Bytes, bThere]
			{
				if (Net->bOver) { return; } Net->At = 3;
				if (bThere && Runner.IsValid())
				{
					TStrongObjectPtr<UNNEModelData> Data(NewObject<UNNEModelData>(GetTransientPackage())); Data->Init(TEXT("onnx"), *Bytes);
					if (Runner->CanCreateModelCPU(Data.Get()) == INNERuntimeCPU::ECanCreateModelCPUStatus::Ok) { Net->Model = Runner->CreateModelCPU(Data.Get()); }
				}
				if (!Net->Model) { UE_LOG(LogTemp, Warning, TEXT("No voice orders: the net %s."), bThere ? TEXT("does not run here") : TEXT("is not there")); Net->bFailed = true; return; }
				Net->At = 4;
				Async(EAsyncExecution::ThreadPool, [Net]
				{
					FScopeLock Lock(&Net->One); if (Net->bOver) { return; } Net->At = 5;
					Net->Running = Net->Model->CreateModelInstanceCPU();
					if (Net->Running)
					{
						// (Two things go in: the bands, and how many frames of them there are. In whichever order.)
						for (const FTensorDesc& D : Net->Running->GetInputTensorDescs()) { Net->InputOrder.Add(D.GetShape().Rank() == 3 ? 0 : 1); }
					}
					if (Net->InputOrder.Num() == 2 && Net->Running->GetOutputTensorDescs().Num() == 1) { Net->bReady = true; } else { Net->bFailed = true; }
				});
			});
		});
		return Net;
	}

	void FNet::Finish() { bOver = true; FScopeLock Lock(&One); bReady = false; Running.Reset(); Model.Reset(); }

	const TCHAR* FNet::Stage() const
	{
		static const TCHAR* const Names[] = { TEXT("waiting for a thread to read the file"), TEXT("reading the file"), TEXT("waiting for the game's thread"), TEXT("making the net of it"), TEXT("waiting for a thread to get it running"), TEXT("getting it running") };
		return bReady ? TEXT("ready") : bFailed ? TEXT("failed") : Names[FMath::Clamp(At.load(), 0, (int32)UE_ARRAY_COUNT(Names) - 1)];
	}

	bool FNet::Wait(double Seconds) const
	{
		const double Till = FPlatformTime::Seconds() + Seconds;
		while (!bReady && !bFailed && FPlatformTime::Seconds() < Till) { if (IsInGameThread()) { FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread); } FPlatformProcess::Sleep(0.005f); }
		return bReady;
	}

	bool FNet::Likely(TConstArrayView<float> Sound, TArray<float>& Out)
	{
		Out.Reset(); if (!bReady) { return false; }
		TArray<float> In; const int32 Frames = Bands(Sound, In); int64 Long = Frames; FScopeLock Lock(&One); if (!bReady) { return false; }
		TArray<FTensorShape, TInlineAllocator<2>> Shapes; TArray<FTensorBindingCPU, TInlineAllocator<2>> Gives;
		for (int32 i : InputOrder)
		{
			if (i == 0) { const uint32 Dims[] = { 1u, (uint32)NumBands, (uint32)Frames }; Shapes.Add(FTensorShape::Make(Dims)); Gives.Add({ In.GetData(), (uint64)In.Num() * sizeof(float) }); }
			else { const uint32 Dims[] = { 1u }; Shapes.Add(FTensorShape::Make(Dims)); Gives.Add({ &Long, sizeof(Long) }); }
		}
		if (Running->SetInputTensorShapes(Shapes) != IModelInstanceCPU::ESetInputTensorShapesStatus::Ok) { return false; }
		// (How many steps it makes of it is known when it is done, and is about a quarter as many as there are frames.)
		Out.SetNumZeroed((Frames / 4 + 4) * Its.Its.Num()); const FTensorBindingCPU Takes[] = { { Out.GetData(), (uint64)Out.Num() * sizeof(float) } };
		if (Running->RunSync(Gives, Takes) != IModelInstanceCPU::ERunSyncStatus::Ok) { Out.Reset(); return false; }
		const TConstArrayView<FTensorShape> Is = Running->GetOutputTensorShapes(); const int32 V = Its.Its.Num();
		if (Is.Num() != 1 || Is[0].Rank() != 3 || (int32)Is[0].GetData()[2] != V || (int64)Is[0].Volume() > Out.Num()) { Out.Reset(); return false; }
		Out.SetNum((int32)Is[0].Volume()); return true;
	}
}
