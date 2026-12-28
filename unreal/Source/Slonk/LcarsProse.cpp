// Slonk - what is written, made ready to be set.

#include "LcarsProse.h"

namespace SlonkProse
{
	TArray<FBlock> Blocks(const FString& Text)
	{
		TArray<FBlock> Out;
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines, true);
		for (const FString& L : Lines)
		{
			FBlock B;
			B.bPoint = L.StartsWith(TEXT("- "));
			B.Text = (B.bPoint ? L.Mid(2) : L).TrimStartAndEnd();
			if (!B.Text.IsEmpty()) { Out.Add(MoveTemp(B)); }
		}
		return Out;
	}

	/** A stardate at the head of a line: figures, a point, a figure. How many characters of it, or 0. */
	static int32 DateLen(const FString& L)
	{
		int32 i = 0; while (i < L.Len() && FChar::IsDigit(L[i])) { ++i; }
		if (i == 0 || i >= L.Len() || L[i] != TEXT('.')) { return 0; }
		int32 j = i + 1; while (j < L.Len() && FChar::IsDigit(L[j])) { ++j; }
		return j > i + 1 && (j == L.Len() || FChar::IsWhitespace(L[j])) ? j : 0;
	}

	TArray<FEntry> Entries(const TArray<FString>& Log)
	{
		TArray<FEntry> Out;
		for (const FString& Raw : Log)
		{
			const FString L = Raw.TrimStartAndEnd();
			if (L.IsEmpty()) { continue; }
			if (Raw.StartsWith(TEXT("  ")) && Out.Num() > 0)
			{
				FEntry& E = Out.Last();
				E.Body += (E.Body.IsEmpty() ? TEXT("") : TEXT("\n")) + L;
				continue;
			}
			FEntry E;
			const int32 D = DateLen(L);
			E.When = L.Left(D);
			FString Rest = L.Mid(D).TrimStart();
			auto Ends = [&Rest](const TCHAR* Tail) { if (!Rest.EndsWith(Tail)) { return false; } Rest = Rest.LeftChop(FCString::Strlen(Tail)).TrimEnd(); return true; };
			if (Ends(TEXT("- carried."))) { E.Tag = TEXT("Carried"); E.Mark = EMark::Good; }
			else if (Ends(TEXT("- failed."))) { E.Tag = TEXT("Failed"); E.Mark = EMark::Bad; }
			if (E.Mark != EMark::None)
			{
				// ("The lock: Try the stone": the stage is where the act was; what was done is what heads it.)
				int32 Colon = INDEX_NONE;
				if (Rest.FindChar(TEXT(':'), Colon) && Colon + 2 < Rest.Len()) { Rest = Rest.Mid(Colon + 1).TrimStart(); }
				E.Head = Rest;
			}
			else
			{
				// How it closed ("Completed: carried through."), or a line of its own.
				static const TCHAR* const Closings[] = { TEXT("Completed"), TEXT("Failed"), TEXT("Abandoned"), TEXT("Expired") };
				for (int32 i = 0; i < UE_ARRAY_COUNT(Closings); ++i)
				{
					const FString Open = FString(Closings[i]) + TEXT(": ");
					if (!Rest.StartsWith(Open)) { continue; }
					E.Head = Closings[i]; E.Mark = i == 0 ? EMark::Good : EMark::Bad;
					E.Body = Rest.Mid(Open.Len()); if (E.Body.Len() > 0) { E.Body[0] = FChar::ToUpper(E.Body[0]); }
				}
				if (E.Head.IsEmpty()) { E.Body = Rest; E.Mark = EMark::Done; }
			}
			Out.Add(MoveTemp(E));
		}
		return Out;
	}

	FString Safe(const FString& Text)
	{
		FString T = Text;
		T.ReplaceInline(TEXT("&"), TEXT("&amp;")); T.ReplaceInline(TEXT("<"), TEXT("&lt;")); T.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		return T;
	}

	/** The star that closes the one at At: with something between them that neither begins nor ends in a space (so that
	 *  "4 * 5 * 6" is left as it is), and on the one line. INDEX_NONE when it is only a star. */
	static int32 ClosingStar(const FString& T, int32 At)
	{
		if (At + 2 >= T.Len() || FChar::IsWhitespace(T[At + 1]) || T[At + 1] == TEXT('*')) { return INDEX_NONE; }
		for (int32 i = At + 2; i < T.Len() && T[i] != TEXT('\n'); ++i) { if (T[i] == TEXT('*')) { return FChar::IsWhitespace(T[i - 1]) ? INDEX_NONE : i; } }
		return INDEX_NONE;
	}

	FString Plain(const FString& Text)
	{
		FString Out; Out.Reserve(Text.Len());
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			if (Text[i] == TEXT('*'))
			{
				const int32 End = ClosingStar(Text, i);
				if (End != INDEX_NONE) { Out += Text.Mid(i + 1, End - i - 1); i = End; continue; }
			}
			Out.AppendChar(Text[i]);
		}
		return Out;
	}

	FString Marked(const FString& Text, const TArray<FString>& InNames)
	{
		TArray<FString> Names;
		for (const FString& N : InNames) { if (N.Len() > 2) { Names.AddUnique(N); } }
		Names.Sort([](const FString& A, const FString& B) { return A.Len() > B.Len(); });
		auto Wordy = [](TCHAR C) { return FChar::IsAlnum(C); };
		FString Out, Run;
		auto Flush = [&]() { Out += Safe(Run); Run.Reset(); };
		for (int32 i = 0; i < Text.Len();)
		{
			if (Text[i] == TEXT('*'))
			{
				const int32 End = ClosingStar(Text, i);
				if (End != INDEX_NONE) { Flush(); Out += TEXT("<b>") + Safe(Text.Mid(i + 1, End - i - 1)) + TEXT("</>"); i = End + 1; continue; }
			}
			if (i == 0 || !Wordy(Text[i - 1]))
			{
				const FString* Hit = nullptr;
				for (const FString& N : Names)
				{
					if (i + N.Len() <= Text.Len() && (i + N.Len() == Text.Len() || !Wordy(Text[i + N.Len()])) && FCString::Strncmp(*Text + i, *N, N.Len()) == 0) { Hit = &N; break; }
				}
				if (Hit) { Flush(); Out += TEXT("<n>") + Safe(*Hit) + TEXT("</>"); i += Hit->Len(); continue; }
			}
			Run.AppendChar(Text[i++]);
		}
		Flush();
		return Out;
	}
}
