// Slonk - the benchmark flights' recorder (SlonkPerf.h).

#include "SlonkPerf.h"

#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"

namespace
{
	struct FSlonkPerfClosed
	{
		FString Name;
		double Seconds = 0.0;
		int32 Frames = 0;
		TArray<TPair<FString, SlonkPerf::FSummary>> Keys;
	};

	struct FSlonkPerfState
	{
		bool bOpen = false;
		FString Name;
		double Start = 0.0;
		int32 Frames = 0;
		/** The open phase's values by key, and the keys in the order they first came (the report keeps it). */
		TMap<FString, TArray<double>> Values;
		TArray<FString> Order;
		TArray<FSlonkPerfClosed> Closed;
		FDelegateHandle EndFrame;
		double LastEndFrame = -1.0;
	};

	FSlonkPerfState& SlonkPerfState()
	{
		static FSlonkPerfState S;
		return S;
	}

	FString SlonkPerfJsonString(const FString& In)
	{
		FString Out;
		Out.Reserve(In.Len() + 2);
		for (const TCHAR C : In)
		{
			if (C == TEXT('"') || C == TEXT('\\')) { Out.AppendChar(TEXT('\\')); Out.AppendChar(C); }
			else if (C < 32) { Out += FString::Printf(TEXT("\\u%04x"), (int32)C); }
			else { Out.AppendChar(C); }
		}
		return TEXT("\"") + Out + TEXT("\"");
	}

	/** Each frame of an open phase: its wall time since the last, and the times stat unit shows (the GPU's lags a frame
	 *  or two, as there). The first frame of a phase only marks where the next one starts. */
	void SlonkPerfOnEndFrame()
	{
		FSlonkPerfState& S = SlonkPerfState();
		if (!S.bOpen) { return; }
		const double Now = FPlatformTime::Seconds();
		if (S.LastEndFrame > 0.0)
		{
			SlonkPerf::Sample(TEXT("Frame.ms"), (Now - S.LastEndFrame) * 1000.0);
			SlonkPerf::Sample(TEXT("Frame.Game.ms"), FPlatformTime::ToMilliseconds(GGameThreadTime));
			SlonkPerf::Sample(TEXT("Frame.Render.ms"), FPlatformTime::ToMilliseconds(GRenderThreadTime));
			SlonkPerf::Sample(TEXT("Frame.RHI.ms"), FPlatformTime::ToMilliseconds(GRHIThreadTime));
			SlonkPerf::Sample(TEXT("Frame.GPU.ms"), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
			SlonkPerf::Sample(TEXT("Process.UsedMB"), (double)FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0));
			++S.Frames;
		}
		S.LastEndFrame = Now;
	}
}

namespace SlonkPerf
{
	bool IsRecording()
	{
		return SlonkPerfState().bOpen;
	}

	void BeginPhase(const FString& Name)
	{
		FSlonkPerfState& S = SlonkPerfState();
		EndPhase();
		if (!S.EndFrame.IsValid()) { S.EndFrame = FCoreDelegates::OnEndFrame.AddStatic(&SlonkPerfOnEndFrame); }
		S.bOpen = true;
		S.Name = Name;
		S.Start = FPlatformTime::Seconds();
		S.Frames = 0;
		S.Values.Reset();
		S.Order.Reset();
		S.LastEndFrame = -1.0;
		CSV_TRACE_REGION_BEGIN(*S.Name);
		UE_LOG(LogTemp, Log, TEXT("Perf: phase %s begins"), *Name);
	}

	void EndPhase()
	{
		FSlonkPerfState& S = SlonkPerfState();
		if (!S.bOpen) { return; }
		CSV_TRACE_REGION_END(*S.Name);
		S.bOpen = false;
		FSlonkPerfClosed C;
		C.Name = S.Name;
		C.Seconds = FPlatformTime::Seconds() - S.Start;
		C.Frames = S.Frames;
		UE_LOG(LogTemp, Log, TEXT("Perf %s: %.1f s, %d frames"), *C.Name, C.Seconds, C.Frames);
		for (const FString& Key : S.Order)
		{
			const FSummary Sm = Summarize(S.Values.FindRef(Key));
			C.Keys.Add({ Key, Sm });
			UE_LOG(LogTemp, Log, TEXT("Perf %s %s: n %d, median %.3f, p95 %.3f, max %.3f, sum %.1f"), *C.Name, *Key, Sm.Count, Sm.Median, Sm.P95, Sm.Max, Sm.Sum);
		}
		S.Closed.Add(MoveTemp(C));
		S.Values.Reset();
		S.Order.Reset();
	}

	void Sample(const FString& Key, double Value)
	{
		FSlonkPerfState& S = SlonkPerfState();
		if (!S.bOpen || !IsInGameThread()) { return; }
		TArray<double>* V = S.Values.Find(Key);
		if (!V)
		{
			V = &S.Values.Add(Key);
			S.Order.Add(Key);
		}
		V->Add(Value);
	}

	FSummary Summarize(TArray<double> Values)
	{
		FSummary Out;
		Out.Count = Values.Num();
		if (Out.Count == 0) { return Out; }
		Values.Sort();
		for (const double V : Values) { Out.Sum += V; }
		auto Rank = [&Values](double Q) { return Values[FMath::Clamp(FMath::CeilToInt32(Q * Values.Num()) - 1, 0, Values.Num() - 1)]; };
		Out.Median = Rank(0.5);
		Out.P95 = Rank(0.95);
		Out.Max = Values.Last();
		return Out;
	}

	bool WriteReport(const FString& Path)
	{
		const FSlonkPerfState& S = SlonkPerfState();
		FString J = TEXT("{\n  \"commandline\": ") + SlonkPerfJsonString(FCommandLine::Get()) + TEXT(",\n  \"phases\": [");
		for (int32 p = 0; p < S.Closed.Num(); ++p)
		{
			const FSlonkPerfClosed& C = S.Closed[p];
			J += FString::Printf(TEXT("%s\n    { \"name\": %s, \"seconds\": %.3f, \"frames\": %d, \"keys\": {"), p > 0 ? TEXT(",") : TEXT(""), *SlonkPerfJsonString(C.Name), C.Seconds, C.Frames);
			for (int32 k = 0; k < C.Keys.Num(); ++k)
			{
				const FSummary& Sm = C.Keys[k].Value;
				J += FString::Printf(TEXT("%s\n      %s: { \"count\": %d, \"sum\": %.4f, \"median\": %.4f, \"p95\": %.4f, \"max\": %.4f }"), k > 0 ? TEXT(",") : TEXT(""),
					*SlonkPerfJsonString(C.Keys[k].Key), Sm.Count, Sm.Sum, Sm.Median, Sm.P95, Sm.Max);
			}
			J += TEXT("\n    } }");
		}
		J += TEXT("\n  ]\n}\n");
		const bool bOk = FFileHelper::SaveStringToFile(J, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogTemp, Log, TEXT("Perf: %d phases %s %s"), S.Closed.Num(), bOk ? TEXT("written to") : TEXT("NOT written to"), *FPaths::ConvertRelativePathToFull(Path));
		return bOk;
	}

	void Reset()
	{
		FSlonkPerfState& S = SlonkPerfState();
		if (S.bOpen) { CSV_TRACE_REGION_END(*S.Name); }
		S.bOpen = false;
		S.Values.Reset();
		S.Order.Reset();
		S.Closed.Reset();
	}

	bool Find(const FString& Phase, const FString& Key, FSummary& Out)
	{
		const FSlonkPerfState& S = SlonkPerfState();
		for (int32 p = S.Closed.Num() - 1; p >= 0; --p)
		{
			if (S.Closed[p].Name != Phase) { continue; }
			for (const TPair<FString, FSummary>& K : S.Closed[p].Keys)
			{
				if (K.Key == Key) { Out = K.Value; return true; }
			}
			return false;
		}
		return false;
	}
}
