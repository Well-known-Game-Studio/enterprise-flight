// Slonk - what is written, made ready to be set: a board's text taken apart into paragraphs and points, a log's lines
// into entries, and the names and the marked words in them picked out. No widgets in it (LcarsWidgets.h sets it).

#pragma once

#include "CoreMinimal.h"

namespace SlonkProse
{
	/** A paragraph of a board, or one of the points under it (a line that begins "- "). */
	struct FBlock
	{
		bool bPoint = false;
		FString Text;
		bool operator==(const FBlock& O) const { return bPoint == O.bPoint && Text == O.Text; }
	};
	SLONK_API TArray<FBlock> Blocks(const FString& Text);

	/** How a thing in a log came out, for the colour of its mark. */
	enum class EMark : uint8 { None = 0, Good, Bad, Done };
	/** An entry of a log: when, what was done, how it came out in a word, and what came of it. */
	struct FEntry
	{
		FString When, Head, Tag, Body;
		EMark Mark = EMark::None;
	};
	/** A mission's log: a line an act ("8327.7  The lock: Try the stone - carried."), and under it, indented, what came
	 *  of it; and lines that are neither, which are entries of their own. In the order they are written. */
	SLONK_API TArray<FEntry> Entries(const TArray<FString>& Log);

	/** The text as a rich text block wants it: its own angle brackets and ampersands made safe, *words between stars*
	 *  in the b style, and each of the names in the n style wherever it stands as a word of its own (the longest that
	 *  fits, so that a ship's name is not cut at another's). */
	SLONK_API FString Marked(const FString& Text, const TArray<FString>& Names = {});
	/** The text with nothing marked in it: what a console or a test reads. */
	SLONK_API FString Plain(const FString& Text);
	/** Text made safe, and nothing more. */
	SLONK_API FString Safe(const FString& Text);
}
