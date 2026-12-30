#include "HailPanel.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "ContactWatch.h"
#include "LcarsPanels.h"
#include "LcarsWidgets.h"
#include "MissionPanel.h"
#include "ShipConduct.h"
#include "SlonkUIRoot.h"
#include "SpaceVessel.h"
#include "Standing.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"

using namespace SlonkMind;

static FString Capital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }

void UHailPanel::BuildContent()
{
	auto Ship = [this]() -> const AProceduralStarship* { return With.IsValid() ? Cast<AProceduralStarship>(With->GetOwner()) : nullptr; };
	AddSidebarButton(TEXT("Next Ship"), Lcars::Sky, [this]() { Next(); });
	AddSidebarButton(TEXT("Lock Weapons"), Lcars::Salmon, [this, Ship]()
	{
		AStarshipPawn* S = GetShip(); const AProceduralStarship* V = Ship(); if (!S || !S->Weapons || !V) { return; }
		if (S->Weapons->LockedTarget == V) { S->Weapons->ClearTarget(); Say(TEXT("Weapons released.")); } else { S->Weapons->LockedTarget = const_cast<AProceduralStarship*>(V); Say(TEXT("Weapons locked. She will know it."), false); }
	});
	AddSidebarButton(TEXT("Tactical"), Lcars::Red, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UTacticalPanel>(); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	auto Asked = [this, Ship](TFunction<FString(const AProceduralStarship&, const UShipConductComponent&)> F) { return [this, Ship, F]() { const AProceduralStarship* V = Ship(); return V ? F(*V, *With) : FString(TEXT("-")); }; };
	AddFigure(TEXT("Range"), Asked([this](const AProceduralStarship& V, const UShipConductComponent&) { return SlonkWatch::SayRange(UContactWatchComponent::RangeCm(GetShip(), &V)); }));
	AddFigure(TEXT("Shields"), Asked([](const AProceduralStarship& V, const UShipConductComponent&) { return V.bShieldsUp ? FString::Printf(TEXT("%.0f%%"), 100.f * V.Shields / FMath::Max(V.MaxShields, 1.f)) : FString(TEXT("down")); }));
	AddFigure(TEXT("Hull"), Asked([](const AProceduralStarship& V, const UShipConductComponent&) { return FString::Printf(TEXT("%.0f%%"), 100.f * V.Health / FMath::Max(V.MaxHealth, 1.f)); }));
	AddFigure(TEXT("Looks at us"), Asked([](const AProceduralStarship&, const UShipConductComponent& C) { return FString(SlonkPowers::RegardWord(C.Self().Regard)); }));

	{
		FLiveText L; L.Fn = [this]() { return With.IsValid() ? UContactWatchComponent::Label(this, With->GetOwner()).ToUpper() : FString(TEXT("NOBODY WITHIN HAIL")); }; L.Last = L.Fn();
		L.Text = Lcars::MakeText(WidgetTree, L.Last, 26.f, Lcars::Orange, false, true); Put(Content, L.Text); Live.Add(MoveTemp(L));
		FLiveText D; D.Fn = [this]() { return With.IsValid() ? With->StateText() : FString(bHad ? TEXT("She is out of hail. Next Ship looks for another.") : TEXT("A ship within three thousand kilometres can hear us.")); }; D.Last = D.Fn();
		D.Text = Lcars::MakeText(WidgetTree, D.Last, 15.f, Lcars::Ink, false, false); Put(Content, D.Text, 0.f, 10.f); Live.Add(MoveTemp(D));
	}
	Words = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass()); Put(Content, Words, 0.f, 12.f);
	AddHeading(Content, TEXT("What we may say"));
	List = MakeList();
	List->Empty = TEXT("There is nothing to be said to her just now.");
	List->Num = [this]() { return Replies.Num(); };
	List->Row = [this](int32 i)
	{
		FLcarsRow R; if (!Replies.IsValidIndex(i) || !With.IsValid()) { return R; }
		static const FLinearColor Colors[] = { Lcars::Sky, Lcars::Lilac, Lcars::Red, Lcars::Gold, Lcars::Tan };
		const EHail H = Replies[i].Hail; const EMood M = With->GetMind().GetMood();
		R.Cap = FString::FromInt(i + 1); R.Title = HailText(H, M); R.Name = R.Title; R.Color = Colors[(int32)H];
		R.Sub = H == EHail::Greet ? TEXT("Says who we are, and asks who she is") : H == EHail::Peace ? TEXT("If she takes it, that is the end of it")
			: H == EHail::StandDown ? TEXT("Better odds the worse she is hurt, and the more there are of us") : H == EHail::Withdraw ? TEXT("She holds her fire while we go, and only while we go") : TEXT("She stops; and takes what she likes");
		R.Due = H == EHail::Greet || H == EHail::Strike ? FString() : FString(UMissionPanel::OddsWord(Replies[i].Odds)); R.bDull = !With->CouldHail(H);
		return R;
	};
	List->OnClick = [this](int32 i) { Press(i); };
	Put(Content, List, 0.f, 0.f, true);
	Gather();
}

void UHailPanel::Pick()
{
	const AStarshipPawn* S = GetShip(); const TArray<UShipConductComponent*> All = S ? UShipConductComponent::InHail(*S) : TArray<UShipConductComponent*>();
	With = All.Num() > 0 ? All[0] : nullptr;
}

void UHailPanel::NativeOnActivated()
{
	// (The panel is kept and shown again, and whoever was on it the last time may be long gone.)
	bHad = false; Timer = 0.f; Pick(); Gather();
	Super::NativeOnActivated();
}

bool UHailPanel::ShowsWords() const { return Words && Words->GetChildrenCount() > 0; }

void UHailPanel::Next()
{
	const AStarshipPawn* S = GetShip(); if (!S) { return; }
	const TArray<UShipConductComponent*> All = UShipConductComponent::InHail(*S);
	With = All.Num() > 0 ? All[(All.IndexOfByKey(With.Get()) + 1) % All.Num()] : nullptr;
	bHad = With.IsValid(); Gather();
}

bool UHailPanel::OnKey(const FKey& Key, bool bShift)
{
	if (Key == EKeys::Tab) { Next(); return true; }
	if (Key == EKeys::BackSpace) { Close(); return true; }
	return false;
}

void UHailPanel::Gather()
{
	Replies.Reset();
	const AStarshipPawn* S = GetShip();
	// (Gone to warp, or out of sight or of reach, she is off the channel; and nobody else is put on it under the captain's hand.)
	bHad = bHad || With.IsValid();
	if (With.IsValid() && (!S || !UShipConductComponent::InHail(*S).Contains(With.Get()))) { With = nullptr; }
	if (S && With.IsValid())
	{
		// (One that has just said no is still listed, dull, or the list would jump about under the hand.)
		const float Skill = UShipConductComponent::SkillOf(*S); const EMood M = With->GetMind().GetMood();
		for (int32 h = 0; h < (int32)EHail::Count; ++h) { const EHail H = (EHail)h; if (FMind::HasSense(H, M)) { Replies.Add({ H, With->OddsOf(H, Skill) }); } }
	}
	if (List) { List->Renew(); }
	const FString Said = With.IsValid() ? With->GetLastWords() : FString();
	if (Words && Said != Shown)
	{
		Shown = Said; Words->ClearChildren();
		if (!Said.IsEmpty()) { Words->AddChildToVerticalBox(Lcars::Prose(WidgetTree, TEXT("\u201c") + Said + TEXT("\u201d"), Lcars::LeadType)); }
	}
}

void UHailPanel::Press(int32 Index)
{
	AStarshipPawn* S = GetShip(); if (!S || !Replies.IsValidIndex(Index) || !With.IsValid()) { return; }
	if (!With->CouldHail(Replies[Index].Hail)) { Say(With->GetMind().DeafLeft() > 0.f ? TEXT("She isn't listening. Give her a moment.") : TEXT("There's no answer."), false); return; }
	const bool bTaken = UShipConductComponent::HailFrom(*S, *With, Replies[Index].Hail);
	Say(bTaken ? TEXT("She has heard us.") : TEXT("She won't have it."), bTaken);
	Gather();
}

void UHailPanel::Refresh()
{
	Timer -= GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (Timer > 0.f || IsPressing()) { return; }
	Timer = 0.25f;
	// (With nobody on the channel, whoever comes within hail is.)
	if (!With.IsValid() && !bHad) { Pick(); }
	Gather();
}
