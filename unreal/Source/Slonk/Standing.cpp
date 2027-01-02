#include "Standing.h"
#include "CrewRoster.h"
#include "Engine/GameInstance.h"
#include "Fleet.h"
#include "Kismet/GameplayStatics.h"
#include "Missions.h"
#include "VesselDesign.h"

const TCHAR* UStandingSubsystem::SlotName = TEXT("Standing");

namespace SlonkPowers
{

EPower Of(EStarshipClass Class)
{
	return SlonkDesign::IsKlingon(Class) ? EPower::Klingon : SlonkDesign::IsRomulan(Class) ? EPower::Romulan : SlonkDesign::IsOrion(Class) ? EPower::Orion
		: SlonkDesign::IsAndorian(Class) ? EPower::Andorian : SlonkDesign::IsVulcan(Class) ? EPower::Vulcan : SlonkDesign::IsTellarite(Class) ? EPower::Tellarite
		: SlonkDesign::IsFleetClass(Class) || Class == EStarshipClass::Freighter ? EPower::Starfleet : EPower::None;
}

FName KeyOf(EPower Power)
{
	switch (Power)
	{
	case EPower::Klingon: return TEXT("Klingon");
	case EPower::Romulan: return TEXT("Romulan");
	case EPower::Orion: return TEXT("Orion");
	case EPower::Andorian: return TEXT("Andorian");
	case EPower::Vulcan: return TEXT("Vulcan");
	case EPower::Tellarite: return TEXT("Tellarite");
	case EPower::Starfleet: return TEXT("Federation");
	default: return NAME_None;
	}
}

EPower Called(FName Name) { for (int32 p = 1; p < (int32)EPower::Count; ++p) { if (KeyOf((EPower)p) == Name) { return (EPower)p; } } return EPower::None; }

FName KeyOfPeople(int32 Seed) { return Seed != 0 ? FName(*FString::Printf(TEXT("People %d"), Seed)) : NAME_None; }

FName KeyOf(const ASpaceVessel& Ship)
{
	const AProceduralStarship* Craft = Cast<AProceduralStarship>(&Ship);
	// (A station is Starfleet's, but for one a people of a world has built for itself.)
	if (!Craft) { return Ship.IsA<ASpaceStation>() ? Ship.CivilizationSeed != 0 ? KeyOfPeople(Ship.CivilizationSeed) : FName(TEXT("Federation")) : NAME_None; }
	const FName Key = KeyOf(Of(Craft->GetBuiltClass()));
	return Key.IsNone() ? KeyOfPeople(Ship.CivilizationSeed) : Key;
}

bool AreTogether(const ASpaceVessel& A, const ASpaceVessel& B)
{
	// (The worlds of the Federation stand by one another.)
	auto Side = [](const ASpaceVessel& V) { const FName K = KeyOf(V); return K == TEXT("Andorian") || K == TEXT("Vulcan") || K == TEXT("Tellarite") ? FName(TEXT("Federation")) : K; };
	const FName K = Side(A);
	return !K.IsNone() && K == Side(B);
}

float FirstRegard(FName Power)
{
	return Power == TEXT("Federation") ? 0.7f : Power == TEXT("Vulcan") ? 0.55f : Power == TEXT("Andorian") ? 0.4f : Power == TEXT("Tellarite") ? 0.3f
		: Power == TEXT("Klingon") ? -0.3f : Power == TEXT("Romulan") ? -0.35f : Power == TEXT("Orion") ? -0.15f : 0.f;
}

EPower Holder(const FVector& Ly)
{
	// The two empires lie to two sides of home, and what is above and below the way between them is nobody's.
	static const FVector Klingon = FVector(0.35, 0.93, 0.1).GetSafeNormal(), Romulan = FVector(-0.8, -0.55, 0.15).GetSafeNormal();
	const double Out = Ly.Size();
	if (Out < 9.0) { return EPower::None; }
	const FVector To = Ly / Out;
	return FVector::DotProduct(To, Klingon) > 0.6 ? EPower::Klingon : FVector::DotProduct(To, Romulan) > 0.6 ? EPower::Romulan : EPower::None;
}

const TCHAR* RegardWord(float R) { return R < -0.6f ? TEXT("hatred") : R < -0.3f ? TEXT("hostile") : R < -0.1f ? TEXT("cold") : R < 0.15f ? TEXT("wary") : R < 0.45f ? TEXT("civil") : R < 0.7f ? TEXT("friendly") : TEXT("a friend"); }

FString PowerName(EPower Power)
{
	switch (Power)
	{
	case EPower::Starfleet: return TEXT("the Federation");
	case EPower::Klingon: return TEXT("the Klingon Empire");
	case EPower::Romulan: return TEXT("the Romulan Star Empire");
	case EPower::Orion: return TEXT("the Orion houses");
	case EPower::Andorian: return TEXT("Andoria");
	case EPower::Vulcan: return TEXT("Vulcan");
	case EPower::Tellarite: return TEXT("Tellar");
	default: return TEXT("nobody");
	}
}

static TConstArrayView<const TCHAR*> NamesOf(EPower P)
{
	static const TCHAR* Klingons[] = { TEXT("Qor'vath"), TEXT("Mek'tal"), TEXT("Jaghar"), TEXT("Hov'ruk"), TEXT("Batlek"), TEXT("Ghoqan"), TEXT("Tor'chal"), TEXT("Vaq'mor"), TEXT("Kesh'dar"), TEXT("Ro'qul"), TEXT("Dargath"), TEXT("Hegh'mar"), TEXT("Lok'tan"), TEXT("Nuq'bel"), TEXT("Pagh'tor"), TEXT("Sutvagh"), TEXT("Wo'rik"), TEXT("Yintal"), TEXT("Chal'dun"), TEXT("Mur'ghos") };
	static const TCHAR* Romulans[] = { TEXT("Valdrex"), TEXT("Senhar"), TEXT("Talmirok"), TEXT("Aevenus"), TEXT("Dhiemm"), TEXT("Rhiessan"), TEXT("Khellirn"), TEXT("Orendis"), TEXT("Varikhan"), TEXT("Mnhallis"), TEXT("Terrhan"), TEXT("Ilyarak"), TEXT("Sevaneth"), TEXT("Tharrok"), TEXT("Lhoranth"), TEXT("Nevairis") };
	static const TCHAR* Orions[] = { TEXT("Fair Share"), TEXT("Second Helping"), TEXT("Nobody's Fault"), TEXT("Open Hand"), TEXT("Eleven Cousins"), TEXT("Finder's Fee"), TEXT("Soft Landing"), TEXT("Honest Mistake"), TEXT("Half Up Front"), TEXT("Emerald Knife"), TEXT("Last Week's Luck"), TEXT("No Refunds"), TEXT("Widow's Portion"), TEXT("Short Memory"), TEXT("Your Better Half"), TEXT("Loose Change") };
	static const TCHAR* Andorians[] = { TEXT("Kharvesh"), TEXT("Shralen"), TEXT("Icebreak"), TEXT("Thol'zen"), TEXT("Vethran"), TEXT("Zharath"), TEXT("White Ravine"), TEXT("Thelev's Oath"), TEXT("Ushaan"), TEXT("Chirrash"), TEXT("Deep Frost"), TEXT("Ishrael") };
	static const TCHAR* Vulcans[] = { TEXT("Suvak"), TEXT("T'Lenn"), TEXT("Sorath"), TEXT("Navar"), TEXT("T'Mirak"), TEXT("Solketh"), TEXT("Vorin"), TEXT("T'Sura"), TEXT("Kolvar"), TEXT("Senvik"), TEXT("Tavel"), TEXT("Syrran's Rest") };
	static const TCHAR* Tellarites[] = { TEXT("Point of Order"), TEXT("Rebuttal"), TEXT("Gorvash"), TEXT("As I Was Saying"), TEXT("Brakh"), TEXT("Flat Contradiction"), TEXT("Your Mother's Opinion"), TEXT("Mud and Glory"), TEXT("Harrumph"), TEXT("Grolk's Reply"), TEXT("On the Contrary"), TEXT("Louder") };
	static const TCHAR* Traders[] = { TEXT("Annabel Lee"), TEXT("Long Haul"), TEXT("Grain Mary"), TEXT("Bright Morning"), TEXT("Patient Ox"), TEXT("Halfway Home"), TEXT("Cape Clear"), TEXT("Plain Sailing"), TEXT("Two Sisters"), TEXT("Good Intent"), TEXT("Slow and Steady"), TEXT("Penelope"), TEXT("Ballast Point"), TEXT("Windfall") };
	switch (P)
	{
	case EPower::Klingon: return Klingons;
	case EPower::Romulan: return Romulans;
	case EPower::Orion: return Orions;
	case EPower::Andorian: return Andorians;
	case EPower::Vulcan: return Vulcans;
	case EPower::Tellarite: return Tellarites;
	case EPower::Starfleet: return Traders;
	default: return {};
	}
}

FString ShipName(EStarshipClass Class, int32 Seed)
{
	const EPower P = Of(Class); const TConstArrayView<const TCHAR*> Names = P == EPower::Starfleet && Class != EStarshipClass::Freighter ? TConstArrayView<const TCHAR*>() : NamesOf(P);
	return Names.Num() > 0 ? FString(Names[(uint32)FCrc::MemCrc32(&Seed, sizeof(Seed)) % Names.Num()]) : FString();
}

bool IsSameName(const FString& A, const FString& B)
{
	auto Bare = [](const FString& S) { FString Out; for (const TCHAR C : S) { if (FChar::IsAlnum(C)) { Out += FChar::ToLower(C); } } return Out; };
	return Bare(A) == Bare(B);
}

bool IsShipName(const FString& Name)
{
	for (int32 p = 0; p < (int32)EPower::Count; ++p) { for (const TCHAR* N : NamesOf((EPower)p)) { if (IsSameName(Name, N)) { return true; } } }
	return false;
}

FWorth WorthOf(EShipDeed Deed, EPower Power)
{
	const bool bProud = Power == EPower::Klingon || Power == EPower::Andorian;
	switch (Deed)
	{
	case EShipDeed::FiredOn: return { bProud ? -0.08f : -0.12f, -0.6f, TEXT("we fired on her") };
	case EShipDeed::Destroyed: return { -0.3f, -1.f, TEXT("we destroyed her") };
	case EShipDeed::Murdered: return { -0.55f, -1.f, TEXT("we destroyed her after she had struck") };
	// (A Klingon let live is not sure that it was a kindness.)
	case EShipDeed::Spared: return { Power == EPower::Klingon ? 0.04f : 0.12f, Power == EPower::Klingon ? 0.25f : 0.75f, TEXT("she struck to us, and we let her go") };
	case EShipDeed::Talked: return { 0.06f, 0.35f, TEXT("we talked, and nobody was killed") };
	case EShipDeed::Withdrew: return { 0.03f, 0.1f, TEXT("she asked us to go, and we went") };
	case EShipDeed::DroveUs: return { 0.f, 0.f, TEXT("she drove us off") };
	// (And one beaten fairly thinks the better of whoever did it.)
	case EShipDeed::DroveThem: return { bProud ? 0.03f : -0.03f, bProud ? 0.1f : -0.1f, TEXT("we fought, and she broke it off") };
	case EShipDeed::BeatUs: return { 0.f, 0.15f, TEXT("she had us at her mercy, and left us our lives") };
	case EShipDeed::Doubted: return { 0.f, -0.35f, TEXT("she called for help, and we did not believe her") };
	// (To look through her is the one insult that her people share with her: they have all something aboard that is nobody's business.)
	case EShipDeed::Scanned: return { Power == EPower::Romulan || Power == EPower::Klingon ? -0.03f : -0.01f, -0.15f, TEXT("she told us not to scan her, and we did") };
	case EShipDeed::Helped: return { 0.2f, 0.9f, TEXT("we came when she called") };
	default: return {};
	}
}

}

// ---------------------------------------------------------------------------------------------------------------------

void UStandingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UCrewRosterSubsystem>();
	Load();
}

TWeakObjectPtr<UStandingSubsystem> UStandingSubsystem::StandIn;

UStandingSubsystem* UStandingSubsystem::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UStandingSubsystem>() : StandIn.Get();
}

double UStandingSubsystem::Stardate() const
{
	if (bNoDisk) { return TestStardate; }
	const UCrewRosterSubsystem* R = GetGameInstance() ? GetGameInstance()->GetSubsystem<UCrewRosterSubsystem>() : nullptr;
	return R ? R->GetStardate() : 8305.0;
}

void UStandingSubsystem::Load()
{
	Powers.Reset(); Ships.Reset();
	if (UGameplayStatics::DoesSaveGameExist(SlotName, 0))
	{
		if (const USlonkStandingSaveGame* S = Cast<USlonkStandingSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, 0))) { Powers = S->Powers; Ships = S->Ships; }
	}
	UE_LOG(LogTemp, Log, TEXT("Standing: %d peoples have an opinion of us, %d ships remember us"), Powers.Num(), Ships.Num());
	++Revision;
}

void UStandingSubsystem::Save()
{
	++Revision;
	if (bNoDisk) { return; }
	USlonkStandingSaveGame* S = Cast<USlonkStandingSaveGame>(UGameplayStatics::CreateSaveGameObject(USlonkStandingSaveGame::StaticClass()));
	if (!S) { return; }
	S->Powers = Powers; S->Ships = Ships;
	UGameplayStatics::SaveGameToSlot(S, SlotName, 0);
}

void UStandingSubsystem::Reset() { Powers.Reset(); Ships.Reset(); Save(); }

float UStandingSubsystem::With(FName Key) const
{
	const float First = SlonkPowers::FirstRegard(Key);
	const FPowerRegard* P = Powers.Find(Key);
	if (!P) { return First; }
	return FMath::Clamp(First + (P->Regard - First) * (float)FMath::Pow(0.5, FMath::Abs(Stardate() - P->Stardate) / SlonkPowers::HalfBack), -1.f, 1.f);
}

FPowerRegard& UStandingSubsystem::Power(FName Key)
{
	// (Brought up to today first, so that what is added is added to what they think now.)
	const float Now = With(Key);
	FPowerRegard& P = Powers.FindOrAdd(Key);
	P.Regard = Now; P.Stardate = Stardate();
	return P;
}

void UStandingSubsystem::Nudge(FName Key, float By)
{
	if (Key.IsNone() || By == 0.f) { return; }
	FPowerRegard& P = Power(Key); P.Regard = FMath::Clamp(P.Regard + By, -1.f, 1.f); Save();
}

const FShipMemory* UStandingSubsystem::Remembers(const FString& Name) const { return Name.IsEmpty() ? nullptr : Ships.FindByPredicate([&](const FShipMemory& M) { return M.Name == Name; }); }

float UStandingSubsystem::WithShip(const ASpaceVessel& Ship) const
{
	const FShipMemory* M = Remembers(Ship.GetDisplayName());
	return FMath::Clamp(With(SlonkPowers::KeyOf(Ship)) + (M ? M->Regard : 0.f), -1.f, 1.f);
}

void UStandingSubsystem::Note(EShipDeed Deed, const ASpaceVessel& Ship, const FString& Where)
{
	const FName Key = SlonkPowers::KeyOf(Ship);
	const FString Name = Ship.GetDisplayName();
	FShipMemory* M = Ships.FindByPredicate([&](const FShipMemory& S) { return S.Name == Name; });
	const AProceduralStarship* Craft = Cast<AProceduralStarship>(&Ship);
	const EStarshipClass Class = Craft ? Craft->GetBuiltClass() : EStarshipClass::Auto;
	SlonkPowers::FWorth W = SlonkPowers::WorthOf(Deed, SlonkPowers::Of(Class));
	if (!M) { M = &Ships.AddDefaulted_GetRef(); M->Name = Name; M->Power = Key; M->Class = (uint8)Class; M->Seed = Ship.Seed; }
	// The same courtesy twice in a day is no better than once, whatever came between; and mercy is worth less from whoever made it needful.
	if (W.Ship > 0.f)
	{
		if (FMath::Abs(Stardate() - M->KindDay) >= 1.0) { M->KindDay = Stardate(); M->Kinds = 0; }
		const int32 Bit = 1 << (int32)Deed;
		if (M->Kinds & Bit) { W.People = W.Ship = 0.f; }
		M->Kinds |= Bit;
	}
	if (Deed == EShipDeed::Spared && Ship.bWeBegan) { W.People *= 0.4f; W.Ship *= 0.4f; }
	if (!Key.IsNone() && W.People != 0.f)
	{
		// (Destroyed in a fight of her own making, she is less of a grief to them.)
		const float Share = Deed == EShipDeed::Destroyed && !Ship.bWeBegan ? 0.3f : 1.f;
		FPowerRegard& P = Power(Key); P.Regard = FMath::Clamp(P.Regard + W.People * Share, -1.f, 1.f);
	}
	M->Regard = FMath::Clamp(M->Regard + W.Ship, -1.f, 1.f);
	M->Stardate = Stardate(); M->System = Where; M->Last = W.Told; M->LastDeed = (uint8)Deed; M->bSpokenOf = false; ++M->Times;
	M->bLost = M->bLost || Deed == EShipDeed::Destroyed || Deed == EShipDeed::Murdered;
	// The hundred of most account are kept: the lost first forgotten, then the longest ago.
	if (Ships.Num() > 100) { Ships.Sort([](const FShipMemory& A, const FShipMemory& B) { return A.bLost != B.bLost ? !A.bLost : A.Stardate > B.Stardate; }); Ships.SetNum(100); }
	UE_LOG(LogTemp, Log, TEXT("Standing: %s, %s: %s; her people %.2f, she %.2f"), *Name, *Key.ToString(), W.Told, With(Key), WithShip(Ship));
	Save();
	// What is done to the Federation's own is Starfleet's business as well.
	const bool bOurs = Key == TEXT("Federation"), bAlly = Key == TEXT("Andorian") || Key == TEXT("Vulcan") || Key == TEXT("Tellarite");
	const int32 Cost = Deed == EShipDeed::FiredOn ? 10 : Deed == EShipDeed::Destroyed && Ship.bWeBegan ? 45 : Deed == EShipDeed::Murdered ? 80 : 0;
	if (const UGameInstance* GI = Cost > 0 && (bOurs || bAlly) ? GetGameInstance() : nullptr)
	{
		const TCHAR* Did = Deed == EShipDeed::FiredOn ? TEXT("We fired on the") : TEXT("We destroyed the");
		if (UMissionSubsystem* Orders = GI->GetSubsystem<UMissionSubsystem>()) { Orders->AddStanding(bOurs ? -Cost : -Cost / 2, FString::Printf(TEXT("%s %s"), Did, *Name)); }
		if (UFleetSubsystem* Fleet = GI->GetSubsystem<UFleetSubsystem>()) { Fleet->NoteFiredOn(Name); }
	}
}

void UStandingSubsystem::SpokenOf(const FString& Name)
{
	for (FShipMemory& M : Ships) { if (M.Name == Name && !M.bSpokenOf) { M.bSpokenOf = true; Save(); return; } }
}
