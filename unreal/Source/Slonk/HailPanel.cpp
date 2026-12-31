#include "HailPanel.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "ContactWatch.h"
#include "FleetCompany.h"
#include "LcarsPanels.h"
#include "LcarsWidgets.h"
#include "MissionPanel.h"
#include "ShipConduct.h"
#include "SlonkUIRoot.h"
#include "SnareComponent.h"
#include "SpaceVessel.h"
#include "Standing.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "VesselDesign.h"

using namespace SlonkMind;

static FString Capital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }

void UHailPanel::BuildContent()
{
	auto Ship = [this]() -> const AProceduralStarship* { return With.IsValid() ? Cast<AProceduralStarship>(With->GetOwner()) : nullptr; };
	AddSidebarButton(TEXT("Next Ship"), Lcars::Sky, [this]() { Next(); });
	AddSidebarButton(TEXT("Lock Weapons"), Lcars::Salmon, [this, Ship]()
	{
		AStarshipPawn* S = GetShip(); const AProceduralStarship* V = Ship(); if (!S || !S->Weapons || !V) { return; }
		if (S->Weapons->LockedTarget == V) { S->Weapons->ClearTarget(); Say(TEXT("Weapons released.")); } else { S->Weapons->SetLockedTarget(const_cast<AProceduralStarship*>(V)); Say(TEXT("Weapons locked. She will know it."), false); }
	});
	AddSidebarButton(TEXT("Tactical"), Lcars::Red, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UTacticalPanel>(); } });
	AddSidebarButton(TEXT("Main Menu"), Lcars::Lavender, [this]() { if (USlonkUIRoot* UI = GetUIRoot()) { Close(); UI->PushMenu<UMainMenuPanel>(); } });

	auto Asked = [this, Ship](TFunction<FString(const AProceduralStarship&, const UShipConductComponent&)> F) { return [this, Ship, F]() { const AProceduralStarship* V = Ship(); return V ? F(*V, *With) : FString(TEXT("-")); }; };
	AddFigure(TEXT("Range"), Asked([this](const AProceduralStarship& V, const UShipConductComponent&) { return SlonkWatch::SayRange(UContactWatchComponent::RangeCm(GetShip(), &V)); }));
	AddFigure(TEXT("Shields"), Asked([](const AProceduralStarship& V, const UShipConductComponent&) { return V.bShieldsUp ? FString::Printf(TEXT("%.0f%%"), 100.f * V.Shields / FMath::Max(V.MaxShields, 1.f)) : FString(TEXT("down")); }));
	AddFigure(TEXT("Hull"), Asked([](const AProceduralStarship& V, const UShipConductComponent&) { return FString::Printf(TEXT("%.0f%%"), 100.f * V.Health / FMath::Max(V.MaxHealth, 1.f)); }));
	AddFigure(TEXT("Looks at us"), Asked([](const AProceduralStarship&, const UShipConductComponent& C) { return FString(SlonkPowers::RegardWord(C.RegardForUs())); }));

	{
		FLiveText L; L.Fn = [this]() { return With.IsValid() ? UContactWatchComponent::Label(this, With->GetOwner()).ToUpper() : FString(TEXT("NOBODY WITHIN HAIL")); }; L.Last = L.Fn();
		L.Text = Lcars::MakeText(WidgetTree, L.Last, 26.f, Lcars::Orange, false, true); Put(Content, L.Text); Live.Add(MoveTemp(L));
		FLiveText D; D.Fn = [this]() { const AStarshipPawn* Us = GetShip(); const UFleetCompanyComponent::FMember* Mate = nullptr; const UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(Us); if (With.IsValid() && Company) { Mate = Company->Find(With->GetOwner()); } return Mate ? Capital(Company->StateText(*Mate)) + TEXT(".") : With.IsValid() && USnareComponent::Of(Us) && USnareComponent::Of(Us)->IsCalling(With->GetOwner()) ? USnareComponent::Of(Us)->Text() : With.IsValid() ? With->StateText() : FString(bHad ? TEXT("She is out of hail. Next Ship looks for another.") : TEXT("A ship within three thousand kilometres can hear us.")); }; D.Last = D.Fn();
		D.Text = Lcars::MakeText(WidgetTree, D.Last, 15.f, Lcars::Ink, false, false); Put(Content, D.Text, 0.f, 10.f); Live.Add(MoveTemp(D));
	}
	Words = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass()); Put(Content, Words, 0.f, 12.f);
	AddHeading(Content, TEXT("What we may say"));
	List = MakeList();
	List->Empty = TEXT("There is nothing to be said to her just now.");
	List->Num = [this]() { return Replies.Num(); };
	List->Row = [this](int32 i)
	{
		FLcarsRow R; if (!Replies.IsValidIndex(i)) { return R; }
		const FLine& Line = Replies[i]; R.Cap = FString::FromInt(i + 1);
		if (Line.Kind >= EKind::Dark)
		{
			R.Title = Line.Kind == EKind::Dark ? TEXT("Whoever is out there, show yourself") : Line.Kind == EKind::Prove ? TEXT("Ask her what only her captain would know") : TEXT("We know what this is: come out");
			R.Name = R.Title; R.Sub = Line.Sub; R.Due = Line.Due; R.bDull = Line.bDull; R.Color = Line.Kind == EKind::Dark ? Lcars::Gold : Line.Kind == EKind::Prove ? Lcars::Lilac : Lcars::Red;
			return R;
		}
		if (Line.Kind != EKind::Hail)
		{
			static const FLinearColor Orders[] = { Lcars::Sky, Lcars::Red, Lcars::Gold, Lcars::Lilac, Lcars::Tan };
			R.Title = Line.Kind == EKind::Order ? SlonkAid::OrderText(Line.Order) : Line.Kind == EKind::Ask ? FString(bNeed ? TEXT("We need your help") : TEXT("Join us for a while")) : FString(bNeed ? TEXT("Any Starfleet ship: we need help") : TEXT("Any Starfleet ship: who can join us?"));
			R.Name = R.Title; R.Sub = Line.Sub; R.Due = Line.Due; R.bDull = Line.bDull; R.Color = Line.Kind == EKind::Order ? Orders[(int32)Line.Order] : bNeed ? Lcars::Red : Lcars::Periwinkle;
			return R;
		}
		if (!With.IsValid()) { return R; }
		static const FLinearColor Colors[] = { Lcars::Sky, Lcars::Lilac, Lcars::Red, Lcars::Gold, Lcars::Tan };
		const EHail H = Replies[i].Hail; const EMood M = With->GetMind().GetMood();
		R.Title = HailText(H, M); R.Name = R.Title; R.Color = Colors[(int32)H];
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

TArray<FString> UHailPanel::RowNames() const
{
	TArray<FString> Out; for (int32 i = 0; List && i < Replies.Num(); ++i) { Out.Add(List->Row(i).Name); }
	return Out;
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
	// (Whatever the keys are on is followed. When there is no more sense in it, nothing else is put under the captain's hand.)
	const int32 HeldRow = HeldRowIn(List); const bool bFollow = Replies.IsValidIndex(HeldRow); const FLine On = bFollow ? Replies[HeldRow] : FLine();
	Replies.Reset();
	// (The Enterprise's company, from a craft of hers as well.)
	const AStarshipPawn* S = GetShip(); const UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(S); const AStarshipPawn* Ours = Company ? Cast<AStarshipPawn>(Company->GetOwner()) : nullptr;
	// (Gone to warp, or out of sight or of reach, she is off the channel; and nobody else is put on it under the captain's hand.)
	bHad = bHad || With.IsValid();
	if (With.IsValid() && (!S || !UShipConductComponent::InHail(*S).Contains(With.Get()))) { With = nullptr; }
	if (S && With.IsValid())
	{
		// (One that has just said no is still listed, dull, or the list would jump about under the hand.)
		const float Skill = UShipConductComponent::SkillOf(*S); const EMood M = With->GetMind().GetMood();
		const AProceduralStarship* V = CastChecked<AProceduralStarship>(With->GetOwner());
		// (Whoever is calling for help is past being wished a good day.)
		const USnareComponent* Calls = USnareComponent::Of(S); const bool bCalls = Calls && Calls->IsCalling(V);
		const UFleetCompanyComponent::FMember* Mate = Company ? Company->Find(V) : nullptr;
		if (Mate)
		{
			// (What she is at already is told, and need not be asked again.)
			for (int32 o = 0; o < (int32)SlonkAid::EOrder::Count; ++o)
			{
				const SlonkAid::EOrder O = (SlonkAid::EOrder)o; if (!Mate->bHere && O != SlonkAid::EOrder::Go) { continue; }
				FLine L; L.Kind = EKind::Order; L.Order = O; L.Sub = SlonkAid::OrderMeans(O); L.bDull = O == With->GetOrder();
				if (L.bDull) { L.Due = TEXT("NOW"); }
				if (O == SlonkAid::EOrder::Attack && !(Ours->Weapons && Ours->Weapons->LockedTarget)) { L.bDull = true; L.Sub = TEXT("We have nothing locked"); }
				Replies.Add(L);
			}
		}
		else
		{
			for (int32 h = 0; h < (int32)EHail::Count; ++h) { const EHail H = (EHail)h; if (FMind::HasSense(H, M) && !(H == EHail::Greet && bCalls)) { FLine L; L.Hail = H; L.Odds = With->OddsOf(H, Skill); Replies.Add(L); } }
			if (Company && !With->IsAboutUs() && SlonkDesign::IsFleetClass(V->GetBuiltClass()) && !V->bStays) { FLine L; L.Kind = EKind::Ask; L.Sub = TEXT("She leaves what she is at, if she can, and keeps company with us"); Replies.Add(L); }
		}
	}
	// A ship that calls for help may be what she says; and there may be somebody about who says nothing.
	if (const USnareComponent* Snares = USnareComponent::Of(S))
	{
		const bool bDeaf = Snares->Get().DeafLeft() > 0.f;
		if (With.IsValid() && Snares->IsCalling(With->GetOwner()))
		{
			const SlonkSnare::FSnare& Of = Snares->Get(); const bool bHeard = Of.HasAnswered(), bNew = Of.CanAccuse();
			FLine P; P.Kind = EKind::Prove; P.Sub = bHeard ? TEXT("We have heard enough to know") : TEXT("Somebody of ours listens to how she answers"); P.bDull = bDeaf || bHeard; Replies.Add(P);
			FLine A; A.Kind = EKind::Accuse; A.Sub = bNew ? TEXT("If it is a trap they may show themselves; if it is not, it was a poor thing to say") : TEXT("She has been told so, and we have nothing new to put to her");
			A.Odds = Of.CallOdds(UShipConductComponent::SkillOf(*S)); A.Due = FString(UMissionPanel::OddsWord(A.Odds)); A.bDull = bDeaf || !bNew; Replies.Add(A);
		}
		if (Snares->HasSuspicion()) { FLine D; D.Kind = EKind::Dark; D.Sub = Snares->Text(); D.Odds = Snares->Get().CallOdds(UShipConductComponent::SkillOf(*S)); D.Due = FString(UMissionPanel::OddsWord(D.Odds)); D.bDull = bDeaf; Replies.Add(D); }
	}
	// Whoever we are talking to, there may be somebody else to be called.
	if (Company)
	{
		CallTimer -= 0.25f;
		if (CallTimer <= 0.f)
		{
			CallTimer = 1.f; bNeed = Company->InNeed();
			const TArray<UFleetCompanyComponent::FOffer> All = Company->Offers(bNeed); const bool bAny = All.Num() > 0 && All[0].Reply.Answer == SlonkAid::EAnswer::Coming && All[0].Ship.IsValid();
			CallSub = Company->GetMembers().Num() >= SlonkAid::Most ? FString(TEXT("As many are with us as can be spared")) : bAny ? FString::Printf(TEXT("The %s could be here in about %.0f seconds"), *All[0].Ship->GetDisplayName().RightChop(4), FMath::Max(5.0, FMath::GridSnap(All[0].Seconds, 5.0)))
				: All.Num() > 0 && All[0].Reply.Answer == SlonkAid::EAnswer::Wrong ? FString(TEXT("It is one of their own that we are fighting")) : All.Num() > 0 ? FString(TEXT("They all have their hands full, by the look of it")) : FString(TEXT("There is no other Starfleet ship at this star"));
		}
		FLine L; L.Kind = EKind::Call; L.Sub = CallSub; L.bDull = !CallSub.StartsWith(TEXT("The ")); Replies.Add(L);
	}
	if (bFollow) { const int32 To = Replies.IndexOfByPredicate([&](const FLine& L) { return L.Kind == On.Kind && L.Hail == On.Hail && L.Order == On.Order; }); if (To == INDEX_NONE) { LetGo(); } else if (To != HeldRow) { HoldRow(List, To); } }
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
	AStarshipPawn* S = GetShip(); if (!S || !Replies.IsValidIndex(Index)) { return; }
	const FLine Line = Replies[Index]; CallTimer = 0.f;
	UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(S);
	if (Line.Kind == EKind::Call) { if (Company) { const bool bComes = Company->Call(); Say(bComes ? TEXT("Somebody is coming.") : TEXT("Nobody is coming."), bComes); } Gather(); return; }
	if (Line.Kind >= EKind::Dark)
	{
		USnareComponent* Snares = USnareComponent::Of(S); if (!Snares) { return; }
		const SlonkSnare::FSnare& Of = Snares->Get();
		if (Line.bDull) { Say(Line.Kind == EKind::Prove && Of.HasAnswered() ? TEXT("We have heard enough to know.") : Line.Kind == EKind::Accuse && !Of.CanAccuse() ? TEXT("She has been told so. We need something new to put to her.") : TEXT("Nobody is listening. Give them a moment."), false); return; }
		const bool bSo = Line.Kind == EKind::Dark ? Snares->CallOut() : Line.Kind == EKind::Prove ? Snares->Prove() : Snares->Accuse();
		Say(Line.Kind == EKind::Prove ? (bSo ? TEXT("That tells us something.") : TEXT("That tells us nothing.")) : bSo ? TEXT("There they are.") : Line.Kind == EKind::Accuse ? TEXT("She says that there is nobody.") : TEXT("Nobody answers to it."), bSo);
		Gather(); return;
	}
	if (!With.IsValid()) { return; }
	if (Line.Kind != EKind::Hail)
	{
		AProceduralStarship* V = Cast<AProceduralStarship>(With->GetOwner()); if (!V || !Company) { return; }
		if (Line.Kind == EKind::Order && Line.Order == With->GetOrder() && Line.Order != SlonkAid::EOrder::Attack) { Say(TEXT("That's what she is doing.")); return; }
		const bool bDone = Line.Kind == EKind::Ask ? Company->Ask(*V) : Company->Give(*V, Line.Order);
		Say(bDone ? TEXT("She will.") : TEXT("She won't."), bDone);
		Gather(); return;
	}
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
