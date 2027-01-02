// Slonk - orders: the captain's words, made out. A sentence is an order only when it fits a phrase that we know from its first
// word to its last. A word that is left over ("don't fire", "her shields are down", "fire on the" somebody we have never heard of)
// and there is no order in it, so that nothing is ever done for the sake of one word in the middle of something else.
#include "Orders.h"
#include "DockPilot.h"
#include "BorgCube.h"
#include "ContactWatch.h"
#include "ReadingsComponent.h"
#include "CornerDisplay.h"
#include "CrewRoster.h"
#include "FleetAid.h"
#include "FleetCompany.h"
#include "SectorNames.h"
#include "ScienceScannerComponent.h"
#include "ShipConduct.h"
#include "ShipMind.h"
#include "SpaceTraffic.h"
#include "SpaceVessel.h"
#include "Standing.h"
#include "StarshipHUD.h"
#include "StarshipMovementComponent.h"
#include "StarshipPawn.h"
#include "StarshipWeaponsComponent.h"
#include "WarpDriveComponent.h"
#include "VoiceEar.h"
#include "CrewSpeech.h"
#include "MissionPanel.h"
#include "Engine/GameInstance.h"

namespace SlonkOrders
{
	// ---------------------------------------------------------------------------------------------------------------------
	// Numbers
	// ---------------------------------------------------------------------------------------------------------------------

	static int32 Digit(const FString& W)
	{
		static const TCHAR* const Names[] = { TEXT("zero"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine") };
		for (int32 i = 0; i < 10; ++i) { if (W == Names[i]) { return i; } }
		if (W == TEXT("oh")) { return 0; }
		if (W == TEXT("niner")) { return 9; }
		return W.Len() == 1 && FChar::IsDigit(W[0]) ? W[0] - TEXT('0') : -1;
	}
	static int32 Teen(const FString& W)
	{
		static const TCHAR* const Names[] = { TEXT("ten"), TEXT("eleven"), TEXT("twelve"), TEXT("thirteen"), TEXT("fourteen"), TEXT("fifteen"), TEXT("sixteen"), TEXT("seventeen"), TEXT("eighteen"), TEXT("nineteen") };
		for (int32 i = 0; i < 10; ++i) { if (W == Names[i]) { return 10 + i; } }
		return -1;
	}
	static int32 Tens(const FString& W)
	{
		static const TCHAR* const Names[] = { TEXT("twenty"), TEXT("thirty"), TEXT("forty"), TEXT("fifty"), TEXT("sixty"), TEXT("seventy"), TEXT("eighty"), TEXT("ninety") };
		for (int32 i = 0; i < 8; ++i) { if (W == Names[i]) { return 20 + 10 * i; } }
		return -1;
	}

	bool ReadNumber(const TArray<FString>& W, int32& At, double& Out)
	{
		auto Is = [&](int32 i, const TCHAR* What) { return W.IsValidIndex(i) && W[i] == What; };
		int32 i = At; double N = 0.0;
		if (!W.IsValidIndex(i)) { return false; }
		auto Under = [&](double& Sum)
		{
			if (!W.IsValidIndex(i)) { return false; }
			if (const int32 T = Tens(W[i]); T >= 0) { Sum += T; ++i; if (W.IsValidIndex(i) && Digit(W[i]) > 0) { Sum += Digit(W[i]); ++i; } return true; }
			if (const int32 T = Teen(W[i]); T >= 0) { Sum += T; ++i; return true; }
			if (const int32 D = Digit(W[i]); D >= 0) { Sum += D; ++i; return true; }
			return false;
		};
		if (W[i].Len() > 1 && W[i].IsNumeric()) { N = FCString::Atod(*W[i]); ++i; }
		else if (Digit(W[i]) >= 0 && W.IsValidIndex(i + 1) && Digit(W[i + 1]) >= 0)
		{
			// Read out a figure at a time: "two one three".
			for (; W.IsValidIndex(i) && Digit(W[i]) >= 0; ++i) { N = N * 10.0 + Digit(W[i]); }
		}
		// As a heading is said: "two seventy", "three fifteen".
		else if (Digit(W[i]) > 0 && W.IsValidIndex(i + 1) && (Tens(W[i + 1]) >= 0 || Teen(W[i + 1]) >= 0)) { N = Digit(W[i]) * 100.0; ++i; Under(N); }
		else
		{
			bool bAny = Under(N);
			if (Is(i, TEXT("hundred"))) { N = (bAny ? N : 1.0) * 100.0; bAny = true; ++i; const int32 Back = i; if (Is(i, TEXT("and"))) { ++i; } if (!Under(N)) { i = Back; } }
			if (!bAny) { return false; }
		}
		if (Is(i, TEXT("point")) && W.IsValidIndex(i + 1) && Digit(W[i + 1]) >= 0) { ++i; for (double Place = 0.1; W.IsValidIndex(i) && Digit(W[i]) >= 0; ++i, Place *= 0.1) { N += Digit(W[i]) * Place; } }
		At = i; Out = N; return true;
	}

	namespace Heard
	{
		using SlonkMind::EHail;
		using SlonkAid::EOrder;

		static bool Among(const FString& X, const TCHAR* Of)
		{
			// (Asked some hundred thousand times of a long sentence: nothing is copied for it.)
			const int32 Len = X.Len();
			for (const TCHAR* At = Of; ; ++At)
			{
				const TCHAR* To = At; while (*To && *To != TEXT('|')) { ++To; }
				if (To - At == Len && FMemory::Memcmp(At, *X, Len * sizeof(TCHAR)) == 0) { return true; }
				if (!*To) { return false; }
				At = To;
			}
		}

		// -----------------------------------------------------------------------------------------------------------------
		// Phrases. A word, or one of several (raise|hoist); "_" stands between the words of one ("shut_down"); what is in
		// brackets may be left out; what is in angles is filled in; ";" stands between one phrase and the next. What is only
		// manners (Filler) is passed over wherever it stands, and is not to be written here.
		// -----------------------------------------------------------------------------------------------------------------
		static const TCHAR* const Filler = TEXT("please|the|a|an|our|us|now|just|ok|okay|and|then");

		struct FNode { TArray<TArray<FString>> Any; FString Slot; TArray<FNode> Maybe; };
		using FPhrase = TArray<FNode>;

		static int32 Compile(const FString& P, int32 At, FPhrase& Out)
		{
			while (At < P.Len())
			{
				if (P[At] == TEXT(' ')) { ++At; continue; }
				if (P[At] == TEXT(']')) { return At + 1; }
				FNode N;
				if (P[At] == TEXT('[')) { At = Compile(P, At + 1, N.Maybe); Out.Add(MoveTemp(N)); continue; }
				int32 To = At; while (To < P.Len() && P[To] != TEXT(' ') && P[To] != TEXT('[') && P[To] != TEXT(']')) { ++To; }
				const FString T = P.Mid(At, To - At); At = To;
				if (T[0] == TEXT('<')) { N.Slot = T.Mid(1, T.Len() - 2); }
				else { TArray<FString> All; T.ParseIntoArray(All, TEXT("|")); for (const FString& A : All) { TArray<FString> Its; A.ParseIntoArray(Its, TEXT("_")); for (const FString& X : Its) { checkf(!Among(X, Filler), TEXT("\"%s\" is passed over, and can be in no phrase"), *X); } N.Any.Add(MoveTemp(Its)); } }
				Out.Add(MoveTemp(N));
			}
			return At;
		}
		static TArray<FPhrase> Phrases(const TCHAR* Text) { TArray<FString> All; FString(Text).ParseIntoArray(All, TEXT(";")); TArray<FPhrase> Out; for (const FString& P : All) { Compile(P, 0, Out.AddDefaulted_GetRef()); } return Out; }

		/** An order, and all the ways that there are of giving it. */
		struct FRule
		{
			FName Id; TArray<FPhrase> Ways; double A = 0.0; bool bHer = false, bAlone = false; uint32 When = When::Always;
			FRule(const TCHAR* InId, const TCHAR* Text, double InA = 0.0) : Id(InId), Ways(Phrases(Text)), A(InA) {}
			/** Of whomever we are about, when nobody is named. */
			FRule&& Her() { bHer = true; return MoveTemp(*this); }
			/** Only when this can be ordered at all. */
			FRule& If(uint32 Is) { When = Is; return *this; }
			/** And only when nothing else is said but to whom, or for the sake of it: "yes, raise the shields" is no answer to anything. */
			void Alone() { bAlone = true; }
			bool Fits(uint32 Is) const { return (When & Is) == When; }
		};

		/** Where one stands in a list: the last of it first. */
		static const TCHAR* const Ordinals[] = { TEXT("last"), TEXT("first|1st"), TEXT("second|2nd"), TEXT("third|3rd"), TEXT("fourth|4th"), TEXT("fifth|5th"), TEXT("sixth|6th"), TEXT("seventh|7th"), TEXT("eighth|8th"), TEXT("ninth|9th"), TEXT("tenth|10th"), TEXT("eleventh|11th"), TEXT("twelfth|12th") };
		/** The pages of the mission board, in the order of their tabs. */
		static const TCHAR* const MissionPages[] = { TEXT("mission list|open missions"), TEXT("messages|inbox|starfleet messages"), TEXT("mission log|old missions|past missions|closed missions"), TEXT("fleet|fleet list|starfleet ships"), TEXT("peoples|other peoples|standings") };
		/** The words on a button as they are compared: small letters, no stops, and nothing of what is only manners. */
		static FString Plain(const FString& Of) { FString S; for (const TCHAR C : Of) { if (FChar::IsAlnum(C)) { S += FChar::ToLower(C); } else if (C == TEXT(' ') || C == TEXT('-')) { S += TEXT(' '); } } TArray<FString> All; S.ParseIntoArrayWS(All); All.RemoveAll([](const FString& X) { return Among(X, Filler); }); return FString::Join(All, TEXT(" ")); }

		static const TArray<FRule>& Rules()
		{
			static const TArray<FRule> All = []
			{
				TArray<FRule> R;
				auto Add = [&R](const TCHAR* Id, const TCHAR* Text, double A = 0.0) -> FRule& { return R.Emplace_GetRef(Id, Text, A); };
				// A question on the display waits, and is answered before anything else is made of a "yes" or a "do it".
				Add(TEXT("popup.answer"), TEXT("<answer> [it|that|this|her|him|them|her_captain|mission|that_mission]")).If(When::Asks);
				Add(TEXT("popup.answer"), TEXT("yes|aye|affirmative|confirmed|yes_do|yes_do_it|do_it|go_ahead|make_it_so|proceed|very_well")).If(When::Asks).Alone();
				Add(TEXT("popup.answer"), TEXT("no|negative|never_mind|not|not_yet|belay_that|cancel|cancel_that|dont|do_not|dont_do_it|do_not_do_it|no_dont"), -1.0).If(When::Asks);
				// The reading of it, which goes on or is left.
				Add(TEXT("read.stop"), TEXT("enough [of that]; thats|that_is enough|all [for]; that will do; stop|quit|finish reading|talking; silence|quiet|be_quiet|hush; skip it|this|that|rest; no need to read it|that|on")).If(When::Reads);
				Add(TEXT("read.on"), TEXT("go_on|continue|carry_on|read_on|keep_reading; continue|resume|go_on_with reading; where were we; whats next")).If(When::Left);
				// What is open on the mission board: its options by their numbers, who goes, and the word to carry it out.
				Add(TEXT("mission.do"), TEXT("yes|aye|affirmative|yes_do|yes_do_it|yes_carry_it_out|very_well")).If(When::Put | When::Chosen).Alone();
				Add(TEXT("mission.accept"), TEXT("yes|aye|affirmative|yes_we_do|yes_we_accept|we_do|very_well")).If(When::Put).Alone();
				Add(TEXT("mission.no"), TEXT("no|negative|not_yet|never_mind|not_that|not_that_one|no_not_that|no_we_dont")).If(When::Put);
				Add(TEXT("mission.do"), TEXT("do it|that; make it so; execute; proceed; go ahead [with it|that]; get on with it; see to it; get it done; lets do it|that")).If(When::Chosen | When::Fresh);
				Add(TEXT("mission.accept"), TEXT("do it; make it so; proceed; go ahead; by all means")).If(When::Put);
				Add(TEXT("mission.do"), TEXT("carry|carry_out it|that|this|them [out]; carry_out option|choice|plan|order|orders")).If(When::Board);
				Add(TEXT("mission.hear"), TEXT("let|have court|them|judges|her hear it|that|this|deed; put it|that|this|deed to|before court|them|judges; put it|that|this|deed forward; [only] hear it|that|this|deed; have it|that|this|deed heard; it|that is to_be heard; only heard; heard only; submit|present|offer it|that|this|deed [to|before] [court|them]")).If(When::Court);
				Add(TEXT("mission.rest"), TEXT("[we|i] rest [case|defence|defense] [on it|that|this|deed|that_deed]; let judgment|judgement rest on it|that|this|deed; judge [her] on|by it|that|this|deed")).If(When::Court);
				Add(TEXT("mission.who"), TEXT("who is|are going|named; who goes|would_go|will_go|should_go|can_go|could_go [with_them|on_it]; whos going; who do we have|send; who can|could|should|will|would we|i|you send; who do you suggest|recommend")).If(When::Chosen);
				Add(TEXT("mission.others"), TEXT("who else [is_there|can_go|could_go|do_we_have]; who else can|could|should we|i send; show|give|tell|read [me] others|rest_of_them|more_names|next_six; others; anyone|anybody|someone|somebody else")).If(When::Chosen);
				Add(TEXT("mission.send"), TEXT("send|take|assign|add|include|choose|pick|bring|name <crewman> [as_well|too|along|with_them]; put|have <crewman> on it|that|this|team|party|list; have|let <crewman> go|do_it|lead [it]; <crewman> goes|will_go|is_to_go|should_go [too|as_well]; send|tell|ask|order <crewman> to do_it|go|lead [it]")).If(When::Chosen);
				Add(TEXT("mission.keep"), TEXT("keep|leave <crewman> here|back|aboard|behind|home|out [of it|that]; hold back <crewman>; take|leave|strike <crewman> off [it|that|this|team|party|list]; drop|remove <crewman> [from|off] [it|that|this|team|party|list]; <crewman> stays|is_to_stay|will_stay [here|aboard|behind|back]; not <crewman>; without <crewman>")).If(When::Chosen);
				Add(TEXT("mission.dept"), TEXT("leave it|that|this|choice to department|them|you|head; let department|them|head choose|decide|pick; send|take|pick|choose|use whoever|whomever is best|you_like|they_like; send|take|pick|choose|use best people|team|officer; whoever is best; your|their choice; you choose|decide|pick")).If(When::Chosen);
				Add(TEXT("mission.choose"), TEXT("option|choice|number <nth>; choose|pick|select|take|try|do option|choice|number <nth>; choose|pick|select|try <nth>; go|lets_go with|for [option|number] <nth>; lets try [option|number] <nth>; [choose|pick|select|take|try|do] <ord> option|choice")).If(When::Board);
				Add(TEXT("mission.choose"), TEXT("[choose|pick|select|take|try|do] <ord> one; go|lets_go with|for <ord> one; choose|pick|select|try <ord>")).If(When::Lines);
				Add(TEXT("mission.options"), TEXT("what_are|whats|what_is|read|list|give|tell|hear|show|repeat [me] [my] options|choices [again]; options|choices; what can|could|should we do [here|about_it|about_this|about_that]; what is there to do [here]; what else can|could we do")).If(When::Board);
				Add(TEXT("mission.accept"), TEXT("accept [it|that|this|that_one|this_one]; [we] accept [it|that|this|that_one|this_one]; well|we_will take [it|that|this|that_one|this_one]; take it on")).If(When::Board);
				Add(TEXT("mission.drop"), TEXT("abandon|drop|give_up|give_up_on|abort it|that|this|that_one|this_one")).If(When::Board);
				// A panel with a list and a page, whichever it is.
				Add(TEXT("page.step"), TEXT("[go|move|skip|on] [on] [to] next [one|mission|message|entry|item]; go forward one"), 1.0).If(When::Page);
				Add(TEXT("page.step"), TEXT("[go|move|back] [back] [to] previous|prior [one|mission|message|entry|item]; [go] back one; one before"), -1.0).If(When::Page);
				Add(TEXT("page.open"), TEXT("open|show|read|select|choose [me] mission|message|entry|item|number|line <nth>; mission|message|entry|item|number|line <nth>; open|show|read|select|choose [me] <ord> [one|mission|message|entry|item]; <ord> one|mission|message|entry|item")).If(When::Page);
				Add(TEXT("page.list"), TEXT("[go] back [to [whole|full] list|board]; [show] [me] whole|full list|board; show [me] list|all_of_them|everything; go back")).If(When::Page);
				Add(TEXT("page.scroll"), TEXT("scroll [down|on]; page|further|farther|lower down; go|move [further|farther] down; next page; further|farther on"), 0.8).If(When::Page);
				Add(TEXT("page.scroll"), TEXT("scroll|page|further|farther|higher up; go|move [further|farther] up; previous page"), -0.8).If(When::Page);
				Add(TEXT("page.scroll"), TEXT("[scroll|go|back] [back] to top|beginning|start"), -100.0).If(When::Page);
				Add(TEXT("page.scroll"), TEXT("[scroll|go] to bottom|end"), 100.0).If(When::Page);
				Add(TEXT("page.read"), TEXT("read|repeat it|this|that|page|everything|all_of_it|rest [to me] [aloud|out|out_loud|again]; read [it] to me; read aloud|out_loud; say|read it|that again; what does it|that|this say")).If(When::Page);
				// The missions, whatever is up. ("Set a course for the mission" is no place of that name.)
				Add(TEXT("mission.brief"), TEXT("what_are|what_is|whats [my] orders|mission|objective|assignment|instructions; [give me] mission status|summary; status of mission; remind me of|what [my] orders|mission|objective|assignment [are|is]; how_long|how_much_time do we have [left]; what does starfleet want [from|of|done|to_do]; what are we doing here; what are we here for|to_do; where do we stand with mission"));
				Add(TEXT("mission.read"), TEXT("read [me] [out] [my] mission|orders|briefing|assignment [to me] [aloud|out|out_loud|again]; brief me [on mission|assignment|it]; mission|orders briefing; tell me about mission|assignment"));
				Add(TEXT("mission.messages"), TEXT("read|hear|check|get|play [me] [my] [new|latest|last] message|messages|mail [from starfleet] [to me] [aloud|out|out_loud|again]; [are_there|is_there|have_we|do_we_have] any [new] message|messages|mail|word|orders [from starfleet]; what is|does message|messages [say]"));
				Add(TEXT("mission.go"), TEXT("take|bring|fly [her|ship] to mission|objective|assignment|this_mission|that_mission|this_assignment|that_assignment [[at] warp [factor] <n>]; go|head|fly|proceed|get to mission|objective|assignment|this_mission|that_mission|this_assignment|that_assignment [[at] warp [factor] <n>]; make|set_out|head for mission|objective|assignment|this_mission|that_mission|this_assignment|that_assignment [[at] warp [factor] <n>]; go|take [her|ship] where we_are|were needed [[at] warp [factor] <n>]"));
				Add(TEXT("mission.course"), TEXT("[set|lay|plot|lay_in|plot_in] [in] [new] course for|to mission|objective|assignment|this_mission|that_mission|this_assignment|that_assignment; set|lay|plot [in] mission|assignment course"));
				Add(TEXT("mission.page"), TEXT("open|show|display [me] <page>; bring|call|put|pull up <page>"));
				Add(TEXT("mission.accept"), TEXT("accept|take|take_on|undertake mission|objective|assignment|this_mission|that_mission|this_assignment|that_assignment|new_mission|offer|new_orders; accept orders; we_accept|well_take|we_will_take mission|assignment|offer"));
				Add(TEXT("mission.drop"), TEXT("abandon|drop|abort|scrub|give_up|give_up_on|cancel|withdraw_from mission|assignment|this_mission|that_mission; call off mission|assignment"));

				Add(TEXT("helm.belay"), TEXT("disengage|cancel|stop autopilot; autopilot off; stop|quit following|chasing|circling|shadowing|tailing [her|them|him|it]; stop|quit following|chasing|circling|shadowing|tailing <thing>; stop following ground|surface|terrain|canyon; break off pursuit|chase"));
				// (The 1 says to the reader that what was said just before is not to be done, whatever it was; it goes no further.)
				Add(TEXT("helm.belay"), TEXT("belay [that|it|my_last|last] [order]; as you were; cancel that|it|my_last|last [order]"), 1.0);

				// The alert, the shields and the power.
				Add(TEXT("alert.green"), TEXT("[go|set|come|return|back] [to] condition green; [go|set|come|return|back] [to] green alert; stand down [from] [red|yellow] [alert|battle_stations]; cancel [red|yellow] alert; secure from red_alert|yellow_alert|battle_stations|general_quarters"));
				Add(TEXT("alert.red"), TEXT("[go|come|sound] [to] red alert; [go|man|all_hands] [to] battle stations; [go|set] [to] condition red; general quarters"));
				Add(TEXT("alert.yellow"), TEXT("[go|come|sound|back|down] [to] yellow alert; [go|set|back] [to] condition yellow"));
				Add(TEXT("shields.even"), TEXT("even|balance|equalize|equalise [out|up] shields; even shields out|up"));
				Add(TEXT("shields.reinforce"), TEXT("reinforce|strengthen|double [up] <side> shield|shields; reinforce|strengthen shield|shields <side>; [more|full|all|extra] power to <side> shield|shields"));
				Add(TEXT("shields.up"), TEXT("raise|activate|hoist [all] shields; shields up|on; [bring|put|get] shields [back] up|on; bring|put|get up shields"));
				Add(TEXT("shields.down"), TEXT("lower|drop|deactivate [all] shields; shields down|off; bring|put|take shields down; bring|put|take down shields"));
				Add(TEXT("power.even"), TEXT("balance|even|equalize|equalise [out|up] [all] power; [put|set|return|back] power [back] to normal; normal power"));
				Add(TEXT("crew.debrief"), TEXT("[open|show] engineering debrief; show engineering concerns"));
				Add(TEXT("crew.listen"), TEXT("hear them out; listen to their concerns"));
				Add(TEXT("crew.history"), TEXT("open|show [me] command history; show officer trust"));
				Add(TEXT("crew.reactions"), TEXT("show|open [me] crew reactions; show crew opinions"));
				Add(TEXT("crew.opinion"), TEXT("crew reaction report; report [on] crew reactions; how did crew react"));
				Add(TEXT("power.jumper"), TEXT("[fit|install|connect] emergency bypass to|for <sys>; bypass [both] <sys> conduits"));
				Add(TEXT("power.unhook"), TEXT("remove|disconnect|secure [emergency] bypass"));
				Add(TEXT("power.coolant"), TEXT("coolant report|status; report [on] coolant [reserves]; cooling system report|status; check coolant reserves"));
				Add(TEXT("power.flush"), TEXT("flush coolant; flush cooling system"));
				Add(TEXT("power.advice"), TEXT("engineering advice; [engineering] what do you recommend; engineering recommendation"));
				Add(TEXT("power.push"), TEXT("[engage|start] overdrive [on|for] <sys>; push <sys> past|beyond [safe] limits; put <sys> in|into overdrive"));
				Add(TEXT("power.safe"), TEXT("end|stop|disengage|cancel overdrive; restore [safe] limits; return to safe limits"));
				Add(TEXT("power.grid"), TEXT("reactor report|status; report on reactor; overdrive report|status; grid status"));
				Add(TEXT("power.port"), TEXT("switch|route|reroute [power to] <sys> to|through|via port [conduit|feed|line]; use port conduit|feed|line for <sys>"));
				Add(TEXT("power.starboard"), TEXT("switch|route|reroute [power to] <sys> to|through|via starboard [conduit|feed|line]; use starboard conduit|feed|line for <sys>"));
				Add(TEXT("power.bypass"), TEXT("bypass [damaged|broken] conduits|feeds|lines; reroute [power] around [damaged|broken] conduits|feeds|lines; bypass damage"));
				Add(TEXT("power.faults"), TEXT("conduit report|status; report [on] conduit damage; report [on] damaged conduits; engineering casualty report"));
				Add(TEXT("power.route"), TEXT("[divert|transfer|route|reroute|shift|send|put|give] [more|all|full|maximum|extra|all_available|available|main] power from <from> to|into <sys>; reroute|transfer|divert power to <sys> from <from>"));
				Add(TEXT("power.reserve"), TEXT("[divert|transfer|route|reroute|send|put|give|engage] emergency|auxiliary|reserve power to|into <sys>; put <sys> on emergency|auxiliary|reserve power"));
				Add(TEXT("power.secure"), TEXT("secure|disengage|disconnect|cancel emergency|auxiliary|reserve power; emergency|auxiliary|reserve power off"));
				Add(TEXT("power.report"), TEXT("power report; power status; report power [distribution]; report [on] emergency power; battery status"));
				Add(TEXT("power.to"), TEXT("[divert|transfer|route|reroute|shift|send|put|give] [more|all|full|maximum|extra|all_available|available|main] power to|into <sys>; increase|boost|raise power to|in <sys>; boost <sys>; divert everything to <sys>"));
				Add(TEXT("repair.auto"), TEXT("automatic repairs; release repair teams; repair as you see fit; repair what|whatever you can|like|see_fit; repair everything"));
				Add(TEXT("repair.second"), TEXT("[send|assign|dispatch] [repair|damage_control] team two|2 to <sys> [conduit|conduits|feed|feeds]; [send|assign|dispatch] second repair team to <sys>"));
				Add(TEXT("repair.report"), TEXT("repair report; repair status; report [on] repairs; damage control report"));
				Add(TEXT("repair.first"), TEXT("[send|assign|dispatch] [repair|damage_control] team one|1 to <sys> [conduit|conduits|feed|feeds]; [send|assign|dispatch] repair team to <sys>; repair|fix|mend|see_to <sys> [conduit|conduits|feed|feeds] [first]; repair|fix|mend first <sys>; repairs to <sys> [first]; get <sys> [back] working|online|running|up [first|again]"));
				Add(TEXT("report"), TEXT("[damage|status|full|engineering] report; report [in|damage|status]"));
				Add(TEXT("resupply"), TEXT("resupply; [begin|start] resupply; take on stores|supplies|provisions; take stores|supplies on"));

				// Weapons. (To hold fire is the one thing that is understood whatever is said after it.)
				Add(TEXT("weapons.cease"), TEXT("cease|stop|hold|check [your|all] [phaser|torpedo] fire|firing|shooting [phasers|torpedoes] [at|on <whom>]; ceasefire; dont|do_not|never [open] fire|shoot [phasers|torpedoes] [yet|again|anymore] [at|on <whom>]; hold phasers|torpedoes|weapons; stop|cease phasers|torpedoes; hold their fire; not to [open] fire|shoot [phasers|torpedoes] [at|on <whom>]"));
				// (Till something has come about; the 1 says so to the reader, and goes no further.)
				Add(TEXT("weapons.cease"), TEXT("cease|stop|hold [your|all] fire|firing [at|on <whom>] until|till|unless|if|when|while|for <all>; dont|do_not|never fire|shoot [at|on <whom>] until|till|unless|if|when|while <all>"), 1.0);
				// (At a part of her. What is done to "engines", with nobody's name to them, may be meant for our own: so "her" has to be said.)
				Add(TEXT("weapons.torpedo"), TEXT("fire|launch|loose [one|1|another|more] [photon] torpedo|torpedoes|photons at|on|into [<hers>] <part>; put [one|1|another] [photon] torpedo|torpedoes in|into|through <hers> <part>; [open] fire at|on [<hers>] <part> with torpedoes|photons"));
				Add(TEXT("weapons.phasers"), TEXT("fire [main|all] [phasers|phaser|weapons] at|on [<hers>] <part>; [open] fire at|on [<hers>] <part> [with phasers]; shoot at [<hers>] <part>; concentrate|focus [your|all] [phaser] fire on [<hers>] <part>; knock|take|shoot out <hers> <part>; knock|take|shoot <hers> <part> out; disable|cripple|destroy <hers> <part>"));
				Add(TEXT("weapons.torpedo"), TEXT("fire|launch|loose [one|1|another|more] [photon] torpedo|torpedoes|photons [at|on <foe>]; [photon] torpedo|torpedoes away; torpedoes fire; [open] fire at|on <foe> with torpedoes|photons; fire torpedoes when ready"));
				Add(TEXT("weapons.phasers"), TEXT("fire [main|all] [phasers|phaser|weapons] [at|on <foe>] [when|whenever [you|youre|your] [are] ready]; phasers fire; open fire [at|on <foe>] [with phasers]; fire at|on <foe> with phasers; return fire; fire at will; shoot [at] <foe>"));
				Add(TEXT("tractor.off"), TEXT("release|disengage|drop|cut|stop|shut_off|shut_down|deactivate tractor [beam]; tractor beam off"));
				Add(TEXT("tractor.on"), TEXT("[lock|put|engage|activate|use|get] tractor [beam] [on|onto|to <thing>]; tractor <thing>; hold|catch <thing> with|in tractor [beam]")).Her();
				Add(TEXT("target.clear"), TEXT("release|clear|drop|cancel|break|undo [weapons|weapon|phaser|target|targeting] lock|target; unlock [weapons|phasers|target]; release weapons"));
				Add(TEXT("target.sector"), TEXT("target sector <n>; aim at sector <n>; target center|centre mass; aim at center|centre mass"));
				Add(TEXT("target.part"), TEXT("target|aim_for|aim_at [<whose>] <part> [of <thing>]; lock|get|aim|train [target] [weapons|phasers|torpedoes] [lock] on|onto|at|on_to|in_on [<whose>] <part> [of <thing>]")).Her();
				Add(TEXT("target.next"), TEXT("next target; target next [ship|one|contact|enemy]; switch|change target|targets"));
				Add(TEXT("target.nearest"), TEXT("nearest target; target|lock [weapons|phasers|on|onto|on_to|weapons_on|phasers_on] nearest|closest [target|ship|contact|one]"));
				Add(TEXT("target.this"), TEXT("target <thing>; lock|get|aim|train [target] [weapons|phasers|torpedoes] [lock] on|onto|at|on_to|in_on <thing>"));
				// (On whomever we have, and only if that is nobody on the nearest: the 1 says so.)
				Add(TEXT("target.nearest"), TEXT("lock [weapons|phasers|torpedoes|target] [on]"), 1.0);

				// Other ships, and the sensors.
				Add(TEXT("help.call"), TEXT("call|send|signal|ask|radio for help|assistance|support|backup|reinforcements; send [out] distress call|signal; distress call; request help|assistance|support|backup|reinforcements; mayday; call|signal starfleet [for help|assistance]"));
				Add(TEXT("dark.callout"), TEXT("[whoever] [you|youre|is|are|you_are] [out there] show yourself|yourselves"));
				Add(TEXT("dark.accuse"), TEXT("we know what this is [come out]")).Her();
				Add(TEXT("hail.close"), TEXT("close|end|cut channel|transmission|hailing_frequencies; channel closed; sign off"));
				Add(TEXT("hail.open"), TEXT("hail [<thing>]; open hailing frequencies [to|with <thing>]; hailing frequencies [open]; open channel [to|with <thing>]; get|raise <thing> on channel")).Her();
				Add(TEXT("probe.send"), TEXT("send|launch|fire|deploy [out|another|one] probe [out]; send|launch|fire|deploy [out|another|one] probe to|at|toward|towards|round|around <thing>"));
				// What is on no chart. ("It" is what was spoken of last, or what that can be done with.)
				Add(TEXT("scan.search"), TEXT("search [whole|entire|this] system|sector [for anything|probes|wrecks|readings|anomalies]; [run|do|make|begin|start] long_range scan [of [whole|entire|this] system|sector]; scan [whole|entire|this] system [for anything|probes|wrecks|readings|anomalies]; scan|search|look for anything|anomalies|wrecks|probes|readings; scan|search|look for anything [thats] not on [any] chart|charts; see what [else] is out there"));
				Add(TEXT("reading.take"), TEXT("beam|bring|take|get|haul <find> aboard|on_board; beam up <find>; beam <find> up; bring|take|get aboard|on_board <find>"));
				Add(TEXT("reading.read"), TEXT("read|download|copy|recover [its|her|probes] memory|data|records|recordings [of|from|off|on <find>]; read|download|copy|recover <find> memory|data|records|recordings; read <find>"));
				Add(TEXT("reading.tell"), TEXT("tell|inform|notify starfleet|them|her_people|her_owners [about|of <find>]; tell|inform|notify starfleet|her_people|her_owners where she|it is|lies; report <find> [to starfleet|her_people|her_owners]"));
				Add(TEXT("reading.name"), TEXT("name|call <find> after you|yourself|whoever_found_it|finder; name <find>; give <find> name; you may|can name <find>"));
				Add(TEXT("reading.leave"), TEXT("leave <find> be|alone|where_it_is|there; let <find> be|alone; ignore|forget <find>; take|strike <find> off board|list|chart"));
				Add(TEXT("scan.sweep"), TEXT("[sensor|long_range|full] sweep; sweep with sensors; [run|do|make|begin|start] [sensor|full] sweep; sweep [area|space|sensors]"));
				// (There is but one scan to stop: of whom it is, if she is not named, is nothing to ask about.)
				Add(TEXT("scan.stop"), TEXT("stop|quit|cancel|end|abort|belay [quiet|passive] scan|scanning|scans|survey [[of|on] [that|this] her|them|him|it|target|ship|vessel|contact]; break|call off [quiet|passive] scan|scans|survey [[of|on] [that|this] her|them|him|it|target|ship|vessel|contact]; stop|quit|cancel|end|abort|belay [quiet|passive] scan|scanning|scans|survey [of|on] that|this; break|call off [quiet|passive] scan|scans|survey [of|on] that|this; stop|quit|cancel|end|abort|belay [quiet|passive] scan|scanning|scans|survey [of|on] <thing>; break|call off [quiet|passive] scan|scans|survey [of|on] <thing>"));
				Add(TEXT("scan.this"), TEXT("scan|survey ground|surface [below|here]"));
				Add(TEXT("scan.quiet"), TEXT("scan [<thing>] quietly|passively|discreetly|secretly; quietly|discreetly|passively scan [<thing>]; [run|do|make|begin|start|try] quiet|passive|discreet scan [of|on <thing>]; passive sensors [only] [on <thing>]; [have|take|get] quiet|discreet look at <thing>; scan [<thing>] without being noticed|seen|detected; scan [<thing>] without [her|them|him|it|their] noticing|knowing")).Her();
				Add(TEXT("scan.match"), TEXT("match|tune|set phasers|weapons to [<whose>] shield|shields [frequency|frequencies]; match|tune|set phasers|weapons to frequency|frequencies of [<whose>] shield|shields; find|get [me] [<whose>] shield frequency|frequencies; find|get [me] frequency|frequencies of [<whose>] shield|shields")).Her();
				Add(TEXT("scan.this"), TEXT("scan [<thing>]; [run|do|make|begin|start] [full] scan [of|on <thing>]; begin|start scanning [<thing>]; survey [<thing>]")).Her();

				// The clock, the displays and the boards. ("Show me tactical" is the corner, "open the tactical board" the board.)
				Add(TEXT("clock.faster"), TEXT("time faster; [make] time go|run|pass faster; speed up time|clock; speed time|clock up; faster time"));
				Add(TEXT("clock.slower"), TEXT("time slower; [make] time go|run|pass slower; slow [down] time|clock; slow time|clock down; slower time"));
				Add(TEXT("clock.one"), TEXT("time as it is; [set|put|return|back] [time|clock] [back] to normal time; time|clock [back] to normal|one|1; normal time"));
				Add(TEXT("board.close"), TEXT("close|dismiss [it|that|this|panel|board|display|menu|screen]; put it|that|this away; close <board> [board|panel|display|list|screen]"));
				Add(TEXT("board"), TEXT("open <board> [board|panel|display|list|screen|station]"));
				Add(TEXT("show"), TEXT("show|open|display [me] <tab> [tab|display|screen|status]; bring|call|put|pull up <tab> [tab|display|screen|status]; bring|call|put|pull <tab> [tab|display] up"));
				Add(TEXT("panel.mine"), TEXT("[put|show|display|bring|call|pull|give|throw|switch|move|send|transfer|open] [me] [up] <panel> [tab|display|panel|status|readout] [up] on|to my display|screen|panel|console; put|switch|change|set|turn my display|screen|panel|console [over] to|on <panel> [tab|display|panel|status|readout]; my display|screen|panel|console on|to <panel> [tab|display|panel|status|readout]"));
				// (By the half alone: "on the port side" is said of ships, and of where we were hit.)
				Add(TEXT("panel.viewer"), TEXT("[put|show|display|bring|call|pull|give|throw|switch|move|send|transfer] [me] [up] <panel> [tab|display|panel|status|readout] [up] on|to [<half>] [hand] [side|half] [of] viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen [to|on] [<half>] [hand] [side|half]; switch|change|set|turn viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen [over] to <panel> [tab|display|panel|status|readout]; put|show|display|bring|throw|switch|move|send [up] <panel> [tab|display|panel|status|readout] [up] on|to|in <half> half; viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen on|to <panel> [tab|display|panel|status|readout]"));
				Add(TEXT("panel.viewer"), TEXT("put|get|bring|show [me] her|them|him [up] on|to [<half>] [hand] [side|half] [of] viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen"), (double)EBridgePanel::Comms);
				// (What the captain has before them.)
				Add(TEXT("panel.viewer"), TEXT("put|get|bring|show|throw|send|move|transfer it|that|this [up] on|to [<half>] [hand] [side|half] [of] viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen [to|on] [<half>] [hand] [side|half]"), -1.0);
				Add(TEXT("panel.off"), TEXT("take|remove|get|clear [down] <panel> [tab|display|panel|status|readout] [down] off|from|off_of [<half>] [hand] [side|half] [of] viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen|screen"));
				Add(TEXT("panel.screen"), TEXT("[put|show|display|bring|call|pull|give|throw|switch] [me] [up] <panel> [tab|display|panel|status|readout] [up] on screen; on screen <panel>"));
				// (Whoever is on the channel.)
				Add(TEXT("panel.screen"), TEXT("[put|get|bring] [her|them|him|it|that] [up] on screen"), (double)EBridgePanel::Comms);
				Add(TEXT("viewer.clear"), TEXT("clear|blank|empty|close [<half>] [hand] [side|half] [of] viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen [to|on] [<half>] [hand] [side|half]; clear|blank screen; viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen off; turn|switch off viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen; turn|switch viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen off; take|get|clear|remove that|it|this|everything off|from viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen|screen; [put] forward view [back] on viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen|screen; put view ahead|forward [back] on viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen|screen"));
				Add(TEXT("look.mine"), TEXT("let me see|have|read my display|screen|panel|console; show me my display|screen|panel|console; look|lean at|to|into my display|screen|panel|console"));		// (Not "lean in": the ear finds it in "Klingon".)
				Add(TEXT("look.viewer"), TEXT("let me see|have|read viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen; show me viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen; look|lean at|to|into viewer|main_viewer|viewscreen|view_screen|main_screen|main_view_screen|main_viewscreen|forward_viewer|big_screen"));
				Add(TEXT("look.back"), TEXT("sit|lean back"));
				Add(TEXT("board"), TEXT("show|display [me] <board> [board|panel|display|list|screen|station]; bring|call|put|pull up <board> [board|panel|display|list|screen|station]"));
				Add(TEXT("view.next"), TEXT("next|another|other|change|switch view|views|camera"));
				Add(TEXT("view.reset"), TEXT("view ahead|forward; reset view|camera; look ahead"));
				Add(TEXT("shuttle"), TEXT("shuttle; launch|take|board|prepare|fly shuttle|shuttlecraft [out]"));

				// Orbits, and her way.
				Add(TEXT("orbit.leave"), TEXT("break|leave|exit orbit; take|bring|get [her|ship] out of orbit"));
				Add(TEXT("orbit.hold"), TEXT("[enter|assume|establish|hold|keep|maintain|make] [standard|parking] orbit [round|around|of|above|over|at|about <thing>]; go|put|take|bring|swing [her|ship] into|in|in_to [standard|parking] orbit [round|around|of|above|over|at|about <thing>]; orbit <thing>"));
				Add(TEXT("orbit.hold"), TEXT("keep|hold|maintain station [on|with|by|near|off|beside <thing>]; station keeping [on|with|by|near <thing>]")).Her();
				Add(TEXT("helm.stop"), TEXT("all|full|dead|complete stop; stop [her|ship|here|engines|all_engines|impulse|impulse_engines]; [come|bring|slow] [her|ship] to [full|all|dead|complete] stop; cut|kill|shut_down impulse|throttle|engines|all_engines|impulse_engines"));
				// A dock, and what the helm has asked about it.
				Add(TEXT("dock.insist"), TEXT("[you] heard order|orders|me; thats|that_is order; [yes] do it [anyway]"));
				Add(TEXT("dock.relent"), TEXT("thrusters [only]; on|use thrusters [only]; very well thrusters; [slow|dead_slow] ahead [slow|dead_slow] on|with|by thrusters; ahead thrusters; thrusters ahead"));
				Add(TEXT("dock.clear"), TEXT("clear|release|retract|drop|slip|cast_off|let_go [all] mooring|moorings|mooring_lines|docking_clamps; cast off"));
				Add(TEXT("dock.junior"), TEXT("let|have junior [helm] officer|helmsman take [her|ship] out [of dock|spacedock|space_dock]; let|have ensign take [her|ship] out [of dock|spacedock|space_dock]; give junior [helm] officer|helmsman helm|conn"));
				Add(TEXT("helm.impulse"), TEXT("take|bring [her|ship] out [of dock|spacedock|space_dock] on|at|with|under <share> impulse|speed|power [power|speed]; out on|at <share> impulse [power]"));
				Add(TEXT("helm.impulse"), TEXT("take|bring [her|ship] out [of dock|spacedock|space_dock] on|at|with|under impulse [power|engines|speed]"), 0.25);
				Add(TEXT("dock.out"), TEXT("take|bring|move [her|ship] out [of|from dock|spacedock|space_dock|station|harbor|harbour|here|berth] [on|with|under|by thrusters]; leave|depart|exit|clear [from] dock|spacedock|space_dock|station|harbor|harbour|berth; depart; undock [ship]; request departure clearance; request clearance|permission to depart|leave"));
				Add(TEXT("dock.in"), TEXT("dock [ship] [at|with|in <thing>]; take|bring|put|fly [her|ship] in [on|with|by thrusters] [dock]; take|bring|put|fly [her|ship] into|in_to|inside dock|spacedock|space_dock|harbor|harbour|berth; go|head into|in_to|inside dock|spacedock|space_dock|harbor|harbour; into|in_to dock|spacedock|space_dock; enter dock|spacedock|space_dock|harbor|harbour; take [her|ship] in to|into|in_to <thing> dock; request docking clearance; request permission to dock|enter"));
				Add(TEXT("helm.warpoff"), TEXT("drop|come|take|bring|get [her|ship] out of warp; drop|slow|go|come|return [her|ship] [down|out|back] to impulse [power|speed|drive|engines]; leave|exit|disengage|cut|kill|stop|end|shut_down warp [drive|engines|engine|speed]"));
				Add(TEXT("helm.warp"), TEXT("[go|take|come|bring|jump|ahead|proceed|increase|set|reduce|slow|drop|accelerate|make|speed] [her|ship] [speed] [up|down|ahead] [to|at] warp [factor|speed] <n>"));
				Add(TEXT("helm.warp"), TEXT("maximum|top warp; maximum|top warp speed"), -1.0);
				Add(TEXT("helm.warpon"), TEXT("[go|take|come|bring|jump] [her|ship] to|into|in_to warp [speed]; engage|activate warp [drive|engines|engine|speed]; warp speed"));
				Add(TEXT("helm.reverse"), TEXT("[<share>] reverse|astern [engines|thrust|impulse|power]; reverse|astern <share> [impulse|power|speed]; [go|engines|engage] [in|full] reverse|astern; go|move|take|bring [her|ship] backward|backwards|astern; back [her|ship] off|away|up"));
				Add(TEXT("helm.impulse"), TEXT("[go|take|come|bring|proceed|set|engage|make|slow|increase|reduce] [her|ship|speed] [to|at] [ahead] <share> impulse|speed|throttle [power|speed|engines] [ahead]; [all] ahead [at] <share> [power|speed]; <share> [power|speed] ahead; throttle|impulse [power] [to|at] <share>"));
				Add(TEXT("helm.impulse"), TEXT("ahead; engage|start impulse [engines|power|drive]; impulse [power|engines]"), 0.25);
				Add(TEXT("helm.faster"), TEXT("[go] [little|bit|touch] faster|quicker; speed [her|ship] up; more speed; increase|gain|pick_up speed; accelerate"));
				Add(TEXT("helm.slower"), TEXT("[go] [little|bit|touch] slower; slow [her|ship] [down] [little|bit]; less speed; reduce|decrease|cut speed; decelerate"));
				Add(TEXT("helm.liftoff"), TEXT("take|lift [her|ship] off; take|lift off [from here]"));

				// Her head.
				Add(TEXT("helm.about"), TEXT("come|bring|turn|swing|go [her|ship|it] [hard] about|around|round; reverse course; hard about"));
				Add(TEXT("helm.more"), TEXT("little|bit|touch more|further; more; further; keep going|turning|coming"));
				Add(TEXT("helm.less"), TEXT("little|bit|touch less|back; less; too far; [come|bring] [her|ship] back little|bit|touch"));
				Add(TEXT("helm.steady"), TEXT("steady; steady as she goes; steady|hold|keep [her] [on] [this|that|present|current|your|her] course|heading [steady]; maintain [this|that|present|current|your|her] course|heading; hold|keep her|it there|steady; straighten [her] out"));
				Add(TEXT("helm.nose"), TEXT("put|point|keep|set|get|turn|bring|aim nose|bow [round|around] on|at|to|onto|toward|towards <thing>; point|aim [her|ship] at|toward|towards|to <thing>; turn [her|ship] [round|around] to|toward|towards|to_face <thing>; [come|turn] [about|round|around] [to] face <thing>"));
				// In a fight.
				// ("Evasive, course 270" is two orders, and no pattern of that number.)
				Add(TEXT("helm.evade"), TEXT("[begin|start|take|go|execute|initiate|commence|keep_up] evasive [maneuvers|manoeuvres|maneuver|manoeuvre|maneuvering|manoeuvring|action|course]; [begin|start|take|go|execute|initiate|commence|keep_up] evasive [maneuvers|manoeuvres|maneuver|manoeuvre|maneuvering|manoeuvring|action] pattern [alpha|beta|gamma|delta|epsilon|theta|omega|sierra] [<n>]; [begin|start|take|go|execute|initiate|commence|keep_up] evasive [maneuvers|manoeuvres|maneuver|manoeuvre|maneuvering|manoeuvring|action] alpha|beta|gamma|delta|epsilon|theta|omega|sierra [<n>]; evade [her|them|him|it|fire|that] [fire]; start|begin|keep evading; dodge [her|them|him|it|that] [fire]; throw|spoil|put off her|their|his|its aim; throw|put her|them|him off their|her|his aim"));
				Add(TEXT("helm.settle"), TEXT("stop|quit|cease|end|break_off|secure_from|leave_off evasive|evading|dodging [maneuvers|manoeuvres|maneuver|manoeuvre|maneuvering|manoeuvring|action|pattern]; no more evading|dodging; no more evasive [maneuvers|manoeuvres|action]"));
				Add(TEXT("helm.screen"), TEXT("put|get|keep|place|bring <thing> [in] between [ship] [<others>]; get|go|hide|duck|slip [in] behind <thing>; take|bring|put|get|hide [her|ship] [in] behind <thing>; take|find cover behind|by <thing>; use <thing> as|for cover|shield"));
				Add(TEXT("helm.screen"), TEXT("take cover; find|get [some] cover; get|take|bring [her|ship] behind|into|in_to|under [some] cover; put something|anything between [ship] [<others>]; get|hide behind something|anything; hide [from <others>]; get out of her|their|his|its sight|sights; get out of sight"));
				Add(TEXT("helm.strong"), TEXT("keep|put|turn|show|present|bring|hold|give best|strong|strongest shield|shields|side [to|toward|towards|on|at|facing] [her|them|him|it|enemy]; strongest shield|shields|side to|toward|towards|on her|them|him|it|enemy; show|give|present|turn her|them|him|it|enemy best|strong|strongest shield|shields|side; keep weak|weakest shield|shields|side away [from her|them|him|it|enemy]")).Her();
				Add(TEXT("helm.strong"), TEXT("keep|put|turn|show|present|bring|hold|give best|strong|strongest shield|shields|side to|toward|towards|on|at|facing <thing>; strongest shield|shields|side to|toward|towards|on <thing>; show|give|present|turn <thing> best|strong|strongest shield|shields|side; keep weak|weakest shield|shields|side away from <thing>"));
				Add(TEXT("helm.away"), TEXT("[lets] get [her|ship] out of here|range [[at] warp [factor] <n>]; take [her|ship] out of range [[at] warp [factor] <n>]; [lets] get [her|ship] away|clear [from|of here|her|them|him|it|enemy] [[at] warp [factor] <n>]; break off [attack|engagement|action|contact|fight]; [lets] retreat|withdraw|fall_back [[at] warp [factor] <n>]; run for it; [lets] run; make run for it; escape; flee; lose|outrun her|them|him; shake her|them|him off; disengage from her|them|him|enemy"));
				// A place by another ship, and a height over the ground.
				Add(TEXT("helm.height"), TEXT("[take|bring|get|put] [her|ship] down|up to <range> [over|above|off] [ground|surface] [follow|following|hug|hugging ground|surface|terrain]; come|go|climb|descend|drop|rise [down|up] to <range> [over|above|off] [ground|surface] [follow|following|hug|hugging ground|surface|terrain]; hold|keep|maintain [her|ship] [at] [altitude|height] [of|at] <range> over|above|off ground|surface; hold|keep|maintain altitude|height [of|at] <range>"));
				Add(TEXT("helm.height"), TEXT("follow|hug ground|surface|terrain [at <range>]; terrain following [at <range>]; fly [low] at <range>"));
				// (Not the one that was ordered, but the one that she has.)
				Add(TEXT("helm.height"), TEXT("level [her] off [at <range>]; hold|keep|maintain [this|your|present|current] altitude|height; stay at this height|altitude"), -1.0);
				Add(TEXT("helm.canyon"), TEXT("follow canyon|gorge|ravine [at <range>]; take|fly [her|ship] along|down|through canyon|gorge|ravine [at <range>]"));
				Add(TEXT("helm.match"), TEXT("match [her|their|his|its] course [speed] [with|of <thing>]; match [her|their|his|its] speed [course|heading] [with|of <thing>]; match [<whose>] course|speed [speed|course]; [fly] in formation with <thing>; form up on|with <thing>")).Her();
				Add(TEXT("helm.match"), TEXT("stay|keep|hold|lie|come|go|pull [up] alongside|abreast|beside [of] [<thing>]; take [her|ship] alongside [<thing>]"), 1.0).Her();
				Add(TEXT("helm.follow"), TEXT("follow [behind] <thing> [at|from <range>] [[ahead|at] full|flank|best|top|maximum [speed|impulse|ahead]]; shadow|pursue|chase <thing> [at|from <range>] [[ahead|at] full|flank|best|top|maximum [speed|impulse|ahead]]; stay|keep|stick close to <thing>; stay|keep|stick [right|close|up] behind|with|on <thing> [at|from <range>]; stay|keep|get|sit|stick [right|close] on <whose> tail|heels [at|from <range>]; fall|get|drop [in] behind <thing> [at|from <range>]; go after <thing> [[ahead|at] full|flank|best|top|maximum [speed|impulse|ahead]]; dont|do_not lose <thing>"));
				Add(TEXT("helm.circle"), TEXT("circle [round|around] <thing> [at <range>]; go|fly [round|around] in circles round|around <thing> [at <range>]; keep circling <thing>"));
				Add(TEXT("helm.keep"), TEXT("keep|hold|put <thing> [to|on|off|at] <place> [of ship] [at <range>]"));
				Add(TEXT("helm.range"), TEXT("close|open|increase|reduce|widen|cut|shorten [range|distance] to <range> [from|of|with <thing>]; hold|keep|stay [range|distance] at <range>; stay|keep|hold|back <range> off|away|back [from <thing>]; stay|keep|hold <range> from <thing>; back [her|ship] off [to|at] <range> [from <thing>]; stand|draw|pull off [to|at] <range> [from <thing>]")).Her();

				Add(TEXT("helm.to"), TEXT("[come|turn|go|bring|swing|veer|steer] [her|ship] [about|round|around|left|right|port|starboard|to_port|to_starboard] to|onto [new] [heading|course|bearing] [of] <heading>"));
				Add(TEXT("helm.to"), TEXT("[come|turn|go|bring|swing|steer|set|lay|lay_in|plot|change|alter|make|adopt|new] [her|ship] [about] [to] [new] heading|course|bearing [to|for|of|at] <heading>; steer <heading>; <mark>"));

				// Where to. ("Warp six" with it is how fast.)
				Add(TEXT("course.clear"), TEXT("clear|cancel|scrub|forget [that] course"));
				Add(TEXT("course.lay"), TEXT("[set|lay|plot|make|chart|put|change|alter] [in] [new] course [in] for|to|toward|towards <thing> [[at|ahead] warp [factor] <n>]"));
				Add(TEXT("course.go"), TEXT("take [her|ship] [in|over|back|right|straight|on] to <thing> [[at] warp [factor] <n>]; go|fly|head|proceed|travel|warp|move|set_out|make [in|over|back|right|straight|on] to|for|toward|towards <thing> [[at] warp [factor] <n>]; bring [her|ship] [in|over|back|alongside] [to] <thing>; rendezvous with <thing>; autopilot to <thing>"));
				Add(TEXT("course.engage"), TEXT("engage [autopilot|course]; make it so; punch it; hit it; go; execute; lets go; proceed; lets see what shes got; engage [at] warp [factor] <n>"));
				return R;
			}();
			return All;
		}

		// What is said to somebody else.
		struct FWordsTo { int32 What; TArray<FPhrase> Ways; };
		static const TArray<FWordsTo>& ToStrangers()
		{
			static const TArray<FWordsTo> All = {
				{ (int32)EHail::Strike, Phrases(TEXT("we surrender|yield|strike|give_up|give_in [to her|them|you]")) },
				{ (int32)EHail::Withdraw, Phrases(TEXT("we are|will|shall|have_to|must leaving|going|withdrawing|leave|go|withdraw [in peace]; were|well|weve_to leaving|going|withdrawing|leave|go|withdraw; let go|pass; [to] hold [your|her|their] fire we shall|will go|leave")) },
				{ (int32)EHail::StandDown, Phrases(TEXT("stand down [or <all>]; surrender [or <all>]; stand down surrender; give up|in; yield; strike [her|their|your] [colours|colors|flag]; stand|move aside [or <all>]; heave to; drop|lower [her|their|your|its] shields [or <all>]; get out of way")) },
				{ (int32)EHail::Peace, Phrases(TEXT("cease|hold|stop [her|their|your] fire|firing|shooting [let talk]; not to fire|shoot|attack; we mean [you|her|them] no harm; we come|came in peace; we want|wish [to] talk|peace; lets talk; talk [to|with]; we are friends|friendly; were friends|friendly")) },
				{ (int32)EHail::Greet, Phrases(TEXT("good day|morning|evening; hello; greetings; best wishes; welcome; regards")) } };
			return All;
		}
		static const TArray<FWordsTo>& ToFriends()
		{
			static const TArray<FWordsTo> All = {
				{ (int32)EOrder::Cover, Phrases(TEXT("cover|protect|guard [me]; give cover")) },
				{ (int32)EOrder::Attack, Phrases(TEXT("attack [my|that|this|her|them|it] [target|ship]; open fire; fire; fire on|at my_target|target|her|them|it; engage [my|that] [target|enemy]")) },
				{ (int32)EOrder::Go, Phrases(TEXT("go back [to your|her|their work|station|patrol|post] [thank you]; go home; return to your|her|their work|station|patrol|post; dismissed; stand down; carry on; go")) },
				{ (int32)EOrder::WithUs, Phrases(TEXT("stay|keep|come [with|by|close|near|along] [me]; form up; follow [me]; escort; join")) },
				{ (int32)EOrder::Hold, Phrases(TEXT("hold|wait|stay [where] [here|there|position|you_are|she_is|they_are]; hold [her|their|your] fire|position; cease|stop fire|firing; not to fire|shoot|attack; wait for; break off")) } };
			return All;
		}
		static const TArray<FPhrase>& ToTraps(bool bAccuse)
		{
			static const TArray<FPhrase> Accuse = Phrases(TEXT("we know what this|it is [come out]; we know who she|they is|are; [we know] its|it_is trap; [to] come out")), Prove = Phrases(TEXT("[what] only [her|their] captain|she|they [would|could] know|knows; prove it|herself|themselves; prove who she|they is|are"));
			return bAccuse ? Accuse : Prove;
		}

		static const TCHAR* const Departments = TEXT("helm|conn|navigation|engineering|engine room|tactical|weapons|science|sickbay|security|operations|ops|crew|all hands|bridge|bridge crew|shuttle bay|transporter room|number one|computer");
		static const TCHAR* const Peoples = TEXT("klingon|klingons|romulan|romulans|orion|orions|vulcan|vulcans|andorian|andorians|tellarite|tellarites|gorn|tholian|tholians|ferengi|cardassian|cardassians|borg|pirates|raiders|aliens|strangers|intruders|hostiles|pirate|raider|alien|stranger|intruder|hostile|unknown ship|unknown vessel|captain|her captain|their captain|its captain|other captain|commander|sir|her commander|their commander|other ship|that ship|this ship|enemy|enemy ship|her crew|their crew");
		/** What is said before an order for the sake of saying something. */
		/** What sort of ship she is, as anybody would say who looked at her. (A Klingon's are cruisers, whatever they call themselves.) */
		static const TCHAR* const Sorts = TEXT("freighter|merchant|trader|cruiser|battlecruiser|escort|raider|interceptor|scout|tug|launch|warbird|bird of prey");
		/** Said of many it may be a cry, and no call: "Klingons, red alert!" */
		static const TCHAR* const Hordes = TEXT("klingons|romulans|orions|vulcans|andorians|tellarites|gorn|tholians|ferengi|cardassians|borg|pirates|raiders|aliens|strangers|intruders|hostiles");
		static const TCHAR* const Interjections = TEXT("right|alright|all|well|very|good|fine|excellent|yes|aye|thanks|so|splendid|perfect|understood|agreed|quickly|immediately|hurry|carefully");
		/** Two words said for the sake of it; and what is only cried out, with a stop after it. */
		static const TCHAR* const Praise = TEXT("thank you|good work|nice work|good job|nice job|well done|at once|right away|right now|good shooting|nice shooting|nice going|good show|brace yourselves");
		static const TCHAR* const Outcries = TEXT("contact|contacts|incoming|ready|brace");
		/** With one of these somebody stops something. */
		static const TCHAR* const Halts = TEXT("stop|cease|hold|check|halt");
		/** Of our side to anybody who gives orders on a bridge, whoever has the watch. */
		static const TCHAR* const Famous = TEXT("kirk|spock|mccoy|bones|scott|scotty|sulu|uhura|chekov|saavik|chapel|riker|data|worf|troi|crusher|geordi|laforge|yar|wesley|obrien|kira|odo|dax|bashir|tuvok|chakotay|torres|archer|tpol|tucker|reed|mayweather|everyone|everybody|sir|team|folks|gentlemen|people");
		static const TCHAR* const Titles = TEXT("mister|mr|miss|ms|mrs|lieutenant|lt|commander|ensign|doctor|dr|chief|yeoman|crewman");
		/** With one of these before the comma it is no name that is called: "if attacked, fire", "no, wait". */
		static const TCHAR* const NoName = TEXT("no|not|dont|never|nobody|none|negative|if|when|whenever|unless|until|till|once|after|before|soon|later|tomorrow|maybe|perhaps|almost|nearly|would|could|should|shall|will|did|does|do|is|are|was|were|have|has|had|be|been|what|why|who|how|where|which|whether|wait|stop|hold|belay|cancel|abort|cease|me|course|heading|position|distance|shields|careful|suppose|imagine|because|but|or|except|without|instead|i|he|she|it|they|we|you|her|them|him");
		/** Every word that something is ordered with: whoever says one of them by itself wants something done, and calls nobody. */
		static const TSet<FString>& Working()
		{
			static const TSet<FString> All = []
			{
				TSet<FString> Out; TFunction<void(const FPhrase&)> Take = [&](const FPhrase& P) { for (const FNode& N : P) { for (const TArray<FString>& One : N.Any) { Out.Append(One); } Take(N.Maybe); } };
				for (const FRule& R : Rules()) { for (const FPhrase& P : R.Ways) { Take(P); } }
				for (const auto* To : { &ToStrangers(), &ToFriends() }) { for (const FWordsTo& T : *To) { for (const FPhrase& P : T.Ways) { Take(P); } } }
				// (And what nobody aboard knows how to do yet, or is only part of the ship.)
				TArray<FString> More; FString(TEXT("ram|evacuate|abandon|eject|jettison|beam|energize|energise|intercept|pursue|chase|sensors|sensor|engines|nacelles|deflectors|deflector|launchers|tubes|scanners")).ParseIntoArray(More, TEXT("|")); Out.Append(More);
				// ("Officer, raise the shields" is said to somebody, for all that there is an officer in "show officer trust"; and so it is with a captain, for all that one of hers is asked of "her captain".)
				Out.Remove(TEXT("officer")); Out.Remove(TEXT("captain")); return Out;
			}();
			return All;
		}

		// What some of the slots are filled in with.
		static const struct { const TCHAR* Words; double Is; } Shares[] = { { TEXT("one quarter"), 0.25 }, { TEXT("1 quarter"), 0.25 }, { TEXT("quarter"), 0.25 }, { TEXT("one half"), 0.5 }, { TEXT("half"), 0.5 }, { TEXT("three quarters"), 0.75 }, { TEXT("three quarter"), 0.75 }, { TEXT("3 quarters"), 0.75 }, { TEXT("3 quarter"), 0.75 },
			{ TEXT("two thirds"), 2.0 / 3.0 }, { TEXT("2 thirds"), 2.0 / 3.0 }, { TEXT("one third"), 1.0 / 3.0 }, { TEXT("full"), 1.0 }, { TEXT("flank"), 1.0 }, { TEXT("maximum"), 1.0 }, { TEXT("top"), 1.0 }, { TEXT("dead slow"), 0.1 }, { TEXT("slow"), 0.1 } };
		static const TCHAR* const Sides[] = { TEXT("forward|fore|front|bow"), TEXT("aft|rear|stern"), TEXT("port|left"), TEXT("starboard|right") };
		/** Where one is to be kept, by our own bow (degrees, and to starboard). "Off our port bow": what is only manners is left out. */
		static const struct { const TCHAR* Words; double Is; } Places[] = { { TEXT("starboard|right|starboard side|right side|starboard beam"), 90.0 }, { TEXT("port|left|port side|left side|port beam"), -90.0 }, { TEXT("starboard bow"), 45.0 }, { TEXT("port bow"), -45.0 },
			{ TEXT("starboard quarter"), 135.0 }, { TEXT("port quarter"), -135.0 }, { TEXT("ahead|dead ahead|ahead of|in front|in front of"), 0.0 }, { TEXT("astern|dead astern|astern of|behind|aft"), 180.0 } };
		static const TCHAR* const Kilometres = TEXT("kilometers|kilometer|kilometres|kilometre|km|klicks|klick"), * const Metres = TEXT("meters|meter|metres|metre|m");
		static const TCHAR* const Systems[(int32)EShipSystem::Count] = { TEXT("shields|shield|shield generators|deflectors"), TEXT("phasers|phaser|phaser banks|weapons"), TEXT("torpedoes|torpedo launchers|torpedo launcher|torpedo tubes|tubes|launchers|torpedo"), TEXT("warp drive|warp|warp engines|warp core"), TEXT("impulse engines|impulse|impulse drive|engines|impulse power"), TEXT("sensors|sensor|sensor array|scanners|communications|comms"), TEXT("life support") };

		// -----------------------------------------------------------------------------------------------------------------
		// The reader
		// -----------------------------------------------------------------------------------------------------------------

		/** Whose ship she is ("klingon"), once she has been made out. */
		static FString PeopleOf(const AStarshipPawn& Us, const AActor* A)
		{
			const ASpaceVessel* V = Cast<ASpaceVessel>(A); if (!V || V->bReading || UContactWatchComponent::KnownOf(&Us, V) < EContactKnown::Kind) { return FString(); }
			FString Its = SlonkWatch::KindOf(*V).ToLower(), Rest; Its.Split(TEXT(" "), &Its, &Rest); return Among(Its, TEXT("klingon|romulan|orion|vulcan|andorian|tellarite|gorn|tholian|ferengi|cardassian|borg")) ? Its : FString();
		}
		/** She is one of this people or of this sort ("freighter"), by what has been made out of her and what she calls herself: 2, or 1 if
		 *  that is only what somebody might call her, or 0. */
		static int32 IsOf(const AStarshipPawn& Us, const AActor* A, const FString& What)
		{
			if (PeopleOf(Us, A) == What) { return 2; } const AProceduralStarship* V = Cast<AProceduralStarship>(A); if (!V || V->bReading || !Among(What, Sorts) || UContactWatchComponent::KnownOf(&Us, V) < EContactKnown::Kind) { return 0; }
			if ((TEXT(" ") + (SlonkWatch::KindOf(*V) + TEXT(" ") + UContactWatchComponent::Label(&Us, V)).ToLower().Replace(TEXT("-"), TEXT(" ")) + TEXT(" ")).Contains(TEXT(" ") + What + TEXT(" "))) { return 2; }
			switch (V->GetBuiltClass())
			{
			case EStarshipClass::D7: case EStarshipClass::Ktinga: case EStarshipClass::KtingaFlagship: return Among(What, TEXT("cruiser|battlecruiser")) ? 1 : 0;
			case EStarshipClass::RomulanStormwing: case EStarshipClass::Dderidex: return What == TEXT("warbird") ? 1 : 0;
			case EStarshipClass::Freighter: case EStarshipClass::OrionMerchant: case EStarshipClass::TellariteFreighter: return Among(What, TEXT("freighter|merchant|trader")) ? 1 : 0;
			default: return 0;
			}
		}

		struct FReader
		{
			AStarshipPawn& Us;
			AStarshipHUD* Hud = nullptr;
			/** What was on no chart, as the Enterprise has it: a shuttle has none of her own. */
			const UReadingsComponent* Finds = nullptr;
			TArray<FString> W, AsSaid;
			/** After which words there is a stop: a comma, "and", "then". Of those which can be heard, or seen (a comma, the end of a sentence);
			 *  which are the end of a sentence; and of what question. */
			TBitArray<> Stop, Breath, Ends, Asks;
			bool bQuestion = false;
			/** Who the clause before was about: "scan her and then hail her". */
			AActor* Lately = nullptr;
			/** Whoever that was, it was taken back: then nobody can say who "she" is. */
			bool bLost = false;
			/** "Her" might have been either of two. */
			mutable bool bWhich = false;
			/** Fire is held, and the rest of it was not made out. */
			bool bRest = false;
			/** Something in it may be meant for somebody else: then nothing is made of it that lays us open. */
			bool bGuarded = false;
			/** Somebody was cried out about in it: the guard is not let down for that. */
			bool bCried = false;
			/** It was asked, and nobody is fired on for a question. */
			bool bByAsking = false;
			/** Somebody was cried out about: the alarm is raised for it, and nothing else is done. */
			bool bAlarm = false;
			/** Who has been called so far that we do not know: by the word. */
			TArray<int32> Strange;
			/** All of it was taken back in the same breath. */
			bool bBelayed = false;
			/** Who is only cried out about, and not spoken to ("Klingons! Red alert!"): from which word to which. */
			TArray<FIntPoint> Cries;
			const TArray<FOrder>* Sofar = nullptr;
			/** Somebody or something that was named, and is not to be found. */
			FString Unknown;
			/** What is being tried is for the helm; it is to follow somebody; and what we do not know in it is not taken for a name ("stay on course"); and something is to be let be. */
			bool bHelm = false, bFollows = false, bQuiet = false, bHides = false, bShips = false, bTunes = false, bLets = false;
			/** What can be ordered now and not always, once that has been asked. */
			bool bKnowsWhen = false; uint32 IsNow = 0;
			/** Who can go on what is chosen on the board, and who would; and whether it is somebody to be kept here who is spoken of. */
			bool bKnowsParty = false, bStays = false; TArray<int32> MayGo, Going;
			struct FCalled { FString Its; AActor* A; double Off; };
			TArray<FCalled> Names; bool bNamed = false;

			struct FFound { AActor* Of = nullptr; bool bOf = false; double A = 0.0, B = 0.0; bool bA = false; };

			FReader(AStarshipPawn& InUs, const FString& Said) : Us(InUs), Hud(InUs.PlayerHUD()), Finds(UReadingsComponent::Of(&InUs))
			{
				FString At, Raw;
				auto Done = [&] { while (At.EndsWith(TEXT("."))) { At.LeftChopInline(1); Raw.LeftChopInline(1); } if (!At.IsNumeric()) { At.ReplaceInline(TEXT("."), TEXT("")); } if (!At.IsEmpty()) { W.Add(At); AsSaid.Add(Raw); for (TBitArray<>* B : { &Stop, &Breath, &Ends, &Asks }) { B->Add(false); } } At.Reset(); Raw.Reset(); };
				// ("10km", "500m": the number is a word, and so is what it is of.)
				auto Word = [&] { int32 n = 0; while (n < At.Len() && (FChar::IsDigit(At[n]) || At[n] == TEXT('.'))) { ++n; } if (const FString Unit = At.Mid(n); n > 0 && n == Raw.Len() - Unit.Len() && (Among(Unit, Kilometres) || Among(Unit, Metres))) { const FString Its = Raw.Mid(n); At.LeftInline(n); Raw.LeftInline(n); Done(); At = Unit; Raw = Its; } Done(); };
				auto Halt = [&](bool bEnds, bool bAsks) { Word(); if (const int32 n = W.Num() - 1; n >= 0) { Stop[n] = true; Breath[n] = true; if (bEnds) { Ends[n] = true; } if (bAsks) { Asks[n] = true; } } };
				for (int32 i = 0; i < Said.Len(); ++i)
				{
					const TCHAR C = Said[i], Next = i + 1 < Said.Len() ? Said[i + 1] : TEXT(' ');
					if (FChar::IsAlnum(C)) { At += FChar::ToLower(C); Raw += C; }
					else if (C == TEXT('\'') || C == TCHAR(0x2019)) { Raw += C; }   // ("we're" is a word)
					else if (C == TEXT('.') && FChar::IsDigit(Next)) { At += C; Raw += C; }
					else if (C == TEXT(',') && !At.IsEmpty() && FChar::IsDigit(At[At.Len() - 1]) && Said.Mid(i + 1, 3).IsNumeric() && Said.Mid(i + 1, 3).Len() == 3 && !FChar::IsDigit(i + 4 < Said.Len() ? Said[i + 4] : TEXT(' '))) {}   // (1,500)
					else if (C == TEXT('.') && !At.IsEmpty() && At.Len() <= 3 && FChar::IsAlpha(Next)) { Raw += C; }   // (U.S.S.)
					else if (C == TEXT('%')) { Done(); At = Raw = TEXT("percent"); Done(); }
					else if (C == TEXT('-') && At.IsEmpty() && FChar::IsDigit(Next)) { At = Raw = TEXT("minus"); Done(); }
					else if (C == TEXT('.') && (Among(At, TEXT("mr|mrs|ms|dr|lt")) || (Raw.Contains(TEXT(".")) && !At.IsNumeric()))) { Done(); }   // (the last of U.S.S. ends nothing)
					else if (C == TEXT('?')) { Halt(true, true); bQuestion = true; }
					else if (FChar::IsPunct(C) && C != TEXT('-') && C != TEXT('"') && C != TEXT('(') && C != TEXT(')')) { Halt(C != TEXT(',') && C != TEXT(':'), false); }
					else { Word(); }
				}
				Word();
				for (int32 i = 1; i < W.Num(); ++i) { if (Among(W[i], TEXT("and|then"))) { Stop[i - 1] = true; } }
				// ("Fire at once": what is said behind it is no part of it.)
				for (int32 i = 1; i < W.Num(); ++i) { if (Among(W[i], TEXT("immediately|quickly")) || (i + 1 < W.Num() && Among(W[i] + TEXT(" ") + W[i + 1], TEXT("at once|right away|right now")))) { Stop[i - 1] = true; } }
				// ("Hold! Fire!" is somebody short of breath, and no order to shoot, whoever is called in between: "Stop, Lieutenant! Fire!"
				// But "All stop! Fire!" is two orders, and so is "Helm, stop. Tactical, fire!")
				for (int32 k = 1; k < W.Num(); ++k)
				{
					if (!Among(W[k], TEXT("fire|firing|shooting")) || !Breath[k - 1]) { continue; }
					int32 j = k - 1; while (j > 0 && !Among(W[j], Halts) && Idle(j)) { --j; }
					if (!Among(W[j], Halts) || (j > 0 && Among(W[j - 1], TEXT("all|full|dead|complete|emergency|a|the")))) { continue; }
					int32 m = k; while (m > j + 1 && !Ends[m - 1]) { --m; } if (m < k && Ends[m - 1] && IsOneOfUs(m)) { continue; }
					for (; j < k - 1; ++j) { W[j] = TEXT("now"); }
					W[k - 1] = TEXT("cease"); for (TBitArray<>* B : { &Stop, &Breath, &Ends, &Asks }) { (*B)[k - 1] = false; }
				}
			}

			/** Nothing is ordered with it, and nothing is left out if it is passed over: a name, or manners. */
			bool Idle(int32 k) const { return IsOneOfUs(k) || Among(W[k], Filler) || Among(W[k], Interjections) || Among(W[k], Titles) || Among(W[k], TEXT("i|said|say|already|no|wait|but|hands|captain|at|once|this|instant|damn|dammit")) || (k > 0 && (Among(W[k - 1], Titles) || (W[k] == TEXT("one") && W[k - 1] == TEXT("number")))); }
			/** Somebody aboard is called there, by name, by title or by post. */
			bool IsOneOfUs(int32 k) const { return IsCalled(W[k]) || Among(W[k], Titles) || (W[k] == TEXT("number") && k + 1 < W.Num() && W[k + 1] == TEXT("one")); }
			int32 Skip(int32 i, int32 End) const { while (i < End && Among(W[i], Filler)) { ++i; } return i; }
			/** Where what is only manners before this word begins. */
			int32 Back(int32 i) const { while (i > 0 && Among(W[i - 1], Filler)) { --i; } return i; }
			/** These words, or what is before them, have this one with them ("our", "the"). */
			bool Has(const TCHAR* X, int32 i, int32 End) const { for (int32 k = Back(i); k < End; ++k) { if (W[k] == X) { return true; } } return false; }
			/** There is a comma or an "and" in these words, or straight before them: they are not said in one with what they follow. */
			bool Parted(int32 i, int32 End) const { for (int32 k = FMath::Max(Back(i) - 1, 0); k < End - 1; ++k) { if (Stop[k]) { return true; } } return false; }
			/** The words from here to there with what is only manners left out. */
			FString Text(int32 i, int32 End) const { FString S; for (; i < End; ++i) { if (!Among(W[i], Filler)) { S += (S.IsEmpty() ? TEXT("") : TEXT(" ")) + W[i]; } } return S; }

			// ---- Who and what

			/** A name as it is compared: small letters, no "the", no letters before a ship's, "three" for a 3. */
			static FString Key(const TArray<FString>& In)
			{
				int32 i = 0; while (i < In.Num() - 1 && Among(In[i], Filler)) { ++i; }
				FString S; for (; i < In.Num();)
				{
					if (Among(In[i], TEXT("the|uss|ss"))) { ++i; continue; }
					double N; int32 To = i; S += TEXT(" "); if (ReadNumber(In, To, N)) { S += FString::Printf(TEXT("%.10g"), N); i = To; } else { S += In[i++]; }
				}
				return S;
			}
			/** With the captain out of the chair our own ship is one of the things about: nobody on her bridge means her by any of this. */
			bool IsThere(const FNavObject& O) const { return O.Actor && O.Actor != &Us; }
			void Gather()
			{
				if (bNamed || !Hud) { return; }
				bNamed = true; const FVector Here = Us.GetActorLocation();
				for (const FNavObject& O : Hud->GetNavObjects(true)) { if (IsThere(O)) { const FString Its = Key(FReader(Us, O.Label).W); if (Its.Len() > 1) { Names.Add({ Its, O.Actor, FVector::DistSquared(O.Location, Here) }); } } }
			}
			AActor* Nearest(TFunctionRef<bool(ENavObjectKind)> Is) const
			{
				AActor* A = nullptr; double D = TNumericLimits<double>::Max(); const FVector Here = Us.GetActorLocation();
				if (Hud) { for (const FNavObject& O : Hud->GetNavObjects()) { const double Off = FVector::DistSquared(O.Location, Here); if (IsThere(O) && Is(O.Kind) && Off < D) { D = Off; A = O.Actor; } } }
				return A;
			}
			/** "Her": whoever was spoken of just before, the one we are locked on, the one we speak to, the one we steer for; or the only
			 *  ship that is anywhere near. With bShip a ship it must be, and not the world that the course is for. With bThing it was "it" that was
			 *  said, or nothing: that may be something which is on no chart, and "her" is not. */
			AActor* Her(bool bShip = false, bool bReach = false, bool bThing = false) const
			{
				auto Fits = [this, bShip](const AActor* A) { return A && A != &Us && (!bShip || A->IsA<ASpaceVessel>()); };   // (whoever is outside has the course laid for the ship)
				// (And for the sensors, whatever we are locked on; and of those who are about, one that they can make something of: our own ship, from the shuttle, only if there is nobody else.)
				auto InReach = [this](AActor* A) { EScanKind Kind; double Off, Far; return Us.Scanner && !A->IsA<AStarshipPawn>() && UScienceScannerComponent::ClassifyTarget(A, Kind) && Us.Scanner->InRange(A, Kind, Off, Far); };
				if (bLost) { bWhich = true; return nullptr; }
				if (Fits(Lately) || UReadingsComponent::IsUnknown(&Us, Lately)) { return Lately; }   // (of what nobody has made out nobody can say that it is no ship)
				// (For the helm it is by whom we keep our place. But to follow her, when we follow somebody, is said of another that we are locked on;
				// and what we are hiding behind is nobody.)
				if (AActor* By = bHelm && Us.GetPlace().Kind != AStarshipPawn::EHelmPlace::None && Us.GetPlace().Kind != AStarshipPawn::EHelmPlace::Screen ? Us.GetNoseOn() : nullptr; By && !(bFollows && Us.GetPlace().Kind == AStarshipPawn::EHelmPlace::Behind && Us.Weapons && Us.Weapons->LockedTarget && Us.Weapons->LockedTarget != By)) { return By; }
				if (Us.Weapons && (Fits(Us.Weapons->LockedTarget) || (bReach && Us.Weapons->LockedTarget))) { return Us.Weapons->LockedTarget; }
				if (!Hud) { return nullptr; }
				// (What was found a moment ago is what everybody is thinking of.)
				if (AActor* New = bThing && Finds ? Finds->OnMind() : nullptr) { return New; }
				if (Fits(Hud->OnChannel.Get())) { return Hud->OnChannel.Get(); }
				AActor* const Goal = Hud->NavTarget.Get(); const bool bFind = Finds && Finds->Find(Goal); if (bFind ? bThing : Fits(Goal)) { return Goal; }
				// (Those on the far side of the system are not whom anybody means. Of two that are about as near, one has to be asked which.)
				AActor* Near = nullptr; double First = TNumericLimits<double>::Max(), Second = First; const FVector Here = Us.GetActorLocation();
				for (const FNavObject& O : Hud->GetNavObjects())
				{
					if (!IsThere(O) || (O.Kind != ENavObjectKind::Ship && O.Kind != ENavObjectKind::Stranger && O.Kind != ENavObjectKind::Hostile) || (bReach && !InReach(O.Actor))) { continue; }
					const double Off = FVector::Dist(O.Location, Here); if (Off < First) { Second = First; First = Off; Near = O.Actor; } else { Second = FMath::Min(Second, Off); }
				}
				if (Near && Second < First * 5.0) { bWhich = true; return nullptr; }
				// (A wreck is "her" as well, if there is no other.)
				if (!Near && !bReach && Finds) { for (AActor* A : { Goal, Finds->OnMind() }) { const UReadingsComponent::FHeld* H = Finds->Find(A); if (H && H->State >= SlonkReadings::EState::MadeOut && H->T.Kind == SlonkReadings::EKind::Wreck) { return A; } } }
				return Near;
			}
			/** The same for the sensors: who is within their reach, or failing that whoever there is. */
			AActor* HerToScan(bool bShip, bool bThing = false) const { AActor* A = Her(bShip, true, bThing); return A || bWhich ? A : Her(bShip, false, bThing); }
			static bool IsPronoun(const FString& S) { return Among(S, TEXT("her|them|him|it|that|this|target|that target|this target|ship|that ship|this ship|vessel|that vessel|contact|that contact|this contact")); }
			/** What these words, all of them, are the name of. */
			AActor* Named(const FString& S) const
			{
				AActor* Best = nullptr; double Off = TNumericLimits<double>::Max();
				for (const FCalled& N : Names) { if (N.Its == S && N.Off < Off) { Best = N.A; Off = N.Off; } }
				return Best;
			}
			AActor* Thing(int32 i, int32 End, bool bWhose = false)
			{
				Gather();
				TArray<FString> Its(W.GetData() + i, End - i); const FString S = Key(Its);
				if (S.IsEmpty()) { return nullptr; }
				if (AActor* A = Named(S)) { return A; }
				// "The planet Vulcan", "the Sol system".
				for (const TCHAR* Kind : { TEXT(" planet "), TEXT(" world "), TEXT(" moon "), TEXT(" star "), TEXT(" station "), TEXT(" ship "), TEXT(" vessel "), TEXT(" freighter ") }) { if (S.StartsWith(Kind)) { if (AActor* A = Named(TEXT(" ") + S.Mid(FCString::Strlen(Kind)))) { return A; } } }
				for (const TCHAR* Kind : { TEXT(" system"), TEXT(" station"), TEXT(" nebula") }) { if (S.EndsWith(Kind)) { if (AActor* A = Named(S.LeftChop(FCString::Strlen(Kind)))) { return A; } } }
				// By what it is, the nearest there is.
				FString Is = S.Mid(1); const bool bNearest = Is.RemoveFromStart(TEXT("nearest ")) || Is.RemoveFromStart(TEXT("closest "));
				// ("That moon" is the nearest, if there is no other way to tell.)
				if (Among(Is, TEXT("that moon|this moon|that planet|this planet|that world|this world|that station|this station|that starbase|this starbase|that outpost|this outpost|that star|this star|that sun|this sun"))) { Is.RightChopInline(5); }
				if (Among(Is, TEXT("station|starbase|spacedock|outpost|dock"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Station; }); }
				if (Is == TEXT("moon")) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Moon; }); }
				if (Among(Is, TEXT("planet|world"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Planet; }); }
				if (Among(Is, TEXT("star|sun"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Star; }); }
				if (Is == TEXT("nebula")) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Nebula; }); }
				if (Among(Is, TEXT("enemy|enemy ship|enemy vessel|hostile|attacker|attacking ship"))) { AActor* Foe = nullptr; if (Us.Watch) { Us.Watch->Threat(&Foe); } return Foe ? Foe : Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Hostile; }); }
				if (bNearest && Among(Is, TEXT("ship|vessel|contact"))) { return Nearest([](ENavObjectKind K) { return K == ENavObjectKind::Ship || K == ENavObjectKind::Stranger || K == ENavObjectKind::Hostile; }); }
				// ("Our ship" is no other.)
				// (Out of sight behind a world, "keep it between us" is that world.)
				if (bHides && Is == TEXT("it") && !Lately && Us.GetPlace().Kind == AStarshipPawn::EHelmPlace::Screen) { return Us.GetNoseOn(); }
				// (What was on no chart, by what it is.)
				if (Finds && Finds->HasAny()) { FString Found = Is; for (const TCHAR* One : { TEXT("that "), TEXT("this "), TEXT("new "), TEXT("lost ") }) { Found.RemoveFromStart(One); } if (AActor* A = Finds->ByWord(Found)) { return A; } }
				if (IsPronoun(Is))
				{
					if (Among(Is, TEXT("ship|vessel")) && Has(TEXT("our"), i, End)) { return nullptr; }
					// (For the sensors a world is "it", and "her" is a ship, if there is one.)
					if (bShips && !Among(Is, TEXT("it|that|this"))) { if (AActor* A = Her(true, true); A || bWhich) { return A; } }
					return Her(false, false, Among(Is, TEXT("it|that|this")));
				}
				// "The Klingon": the one that we are about, if she is one, or the nearest that is known to be. ("Vulcan" by itself is a world.)
				bool bShip = false; for (const TCHAR* Kind : { TEXT(" ship"), TEXT(" vessel") }) { bShip |= Is.RemoveFromEnd(Kind); } for (const TCHAR* One : { TEXT("that "), TEXT("this ") }) { bShip |= Is.RemoveFromStart(One); } if (!(Among(Is, Peoples) || Among(Is, Sorts)) || !(bWhose || bShip || Has(TEXT("the"), i, End))) { return nullptr; }
				return OfKind(Is);
			}
			/** The one of a people or a sort that is meant: whom we are about, if she is one; or of those there are the one that is at us; or the
			 *  one that is called so by everybody; or the nearest. */
			AActor* OfKind(const FString& Is) const
			{
				for (AActor* A : { Lately, Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr }) { if (A && IsOf(Us, A, Is)) { return A; } }
				AActor* Best = nullptr; int32 Most = 0; double Least = TNumericLimits<double>::Max(); if (!Hud) { return nullptr; }
				for (const FNavObject& O : Hud->GetNavObjects())
				{
					const int32 Fits = IsThere(O) ? IsOf(Us, O.Actor, Is) : 0; if (Fits == 0) { continue; }
					const ASpaceVessel* V = Cast<ASpaceVessel>(O.Actor); const int32 Rank = Fits + (V && UShipConductComponent::IsAtUs(*V) ? 2 : 0); const double Off = FVector::DistSquared(O.Location, Us.GetActorLocation());
					if (Rank > Most || (Rank == Most && Off < Least)) { Best = O.Actor; Most = Rank; Least = Off; }
				}
				return Best;
			}
			/** "The enemy's": of the one we are locked on, if she may be one; whoever is said to be the enemy when that is another, and no
			 *  harm is known of her. (A ship that says who she is is no enemy for being locked on.) */
			AActor* Enemys(AActor* Foe) const
			{
				ASpaceVessel* On = Us.Weapons ? Cast<ASpaceVessel>(Us.Weapons->LockedTarget.Get()) : nullptr; if (!On || On->Declares()) { return Foe; } if (!Foe) { return On; }
				const SlonkWatch::FHeld* H = Us.Watch ? Us.Watch->Find(On) : nullptr; return H && (H->IsFoe() || H->Level() != SlonkWatch::ELevel::None) ? On : Foe;
			}
			/** It is taken for a name that we do not know: a word or a few, and none of them one that a sentence is made with. */
			void NotFound(int32 i, int32 End)
			{
				// (Behind "the Potemkin", or close to her, is a place by somebody, though "stay behind cover" is none.)
				const int32 The = Back(i); const bool bPlace = The > 0 && The < i && (W[The - 1] == TEXT("behind") || (The > 1 && W[The - 1] == TEXT("to") && W[The - 2] == TEXT("close")));
				if (End - i > 4 || (bQuiet && !bPlace)) { return; }
				FString S; for (int32 k = i; k < End; ++k) { if (Among(W[k], NoName) || Among(W[k], TEXT("to|at|on|of|for|with|and|then|as"))) { return; } S += (S.IsEmpty() ? TEXT("") : TEXT(" ")) + AsSaid[k]; }
				if (!S.IsEmpty() && (Unknown.IsEmpty() || S.Len() < Unknown.Len())) { Unknown = S; }
			}

			// ---- One phrase

			bool Share(int32& i, int32 End, double& Out) const
			{
				for (const auto& S : Shares) { const int32 n = FString(S.Words).Contains(TEXT(" ")) ? 2 : 1; if (i + n <= End && Text(i, i + n) == S.Words) { i += n; Out = S.Is; return true; } }
				int32 To = i; double N; if (ReadNumber(W, To, N) && To < End && (W[To] == TEXT("percent") || (W[To] == TEXT("per") && To + 1 < End && W[To + 1] == TEXT("cent")))) { i = To + (W[To] == TEXT("per") ? 2 : 1); Out = FMath::Clamp(N / 100.0, 0.0, 1.0); return true; }
				return false;
			}

			/** "Ten kilometers", "500 meters", "two thousand meters", "half a kilometer": in metres. */
			bool Range(int32& i, int32 End, double& Out) const
			{
				int32 To = i; double N = 1.0; const bool bHalf = W[i] == TEXT("half"); bool bAny = bHalf;
				if (bHalf) { N = 0.5; ++To; } else if (W[i] == TEXT("point") && i + 1 < End && Digit(W[i + 1]) >= 0) { bAny = true; N = 0.0; double Place = 0.1; for (++To; To < End && Digit(W[To]) >= 0; ++To, Place *= 0.1) { N += Digit(W[To]) * Place; } }
				else if (ReadNumber(W, To, N)) { bAny = true; if (const int32 At = Skip(To, End); At > To + 1 && At < End && W[At] == TEXT("half")) { N += 0.5; To = At + 1; } } else { N = 1.0; To = i; }
				if (!bHalf && To < End && W[To] == TEXT("thousand")) { bAny = true; ++To; N *= 1000.0; double More; int32 At = Skip(To, End); if (At < End && ReadNumber(W, At, More) && More < 1000.0) { N += More; To = At; } }
				To = Skip(To, End); if (To >= End) { return false; }
				if (W[To] == TEXT("m") && !W[To - 1].IsNumeric()) { return false; }
				const bool bKilo = Among(W[To], Kilometres); if (!bKilo && !Among(W[To], Metres)) { return false; }
				// ("Close to a kilometer", but not "hold kilometers".)
				if (!bAny && !(i > 0 && Among(W[i - 1], TEXT("a|one")))) { return false; }
				i = To + 1; Out = N * (bKilo ? 1000.0 : 1.0); return Out > 0.0;
			}

			using FThen = TFunctionRef<bool(int32, const FFound&)>;

			bool Fill(const FString& Slot, int32 i, int32 End, const FFound& F, FThen Then)
			{
				FFound G = F;
				// Whatever is said, to the end of the sentence and no further. ("Hold your fire for now": what is manners elsewhere counts here.)
				if (Slot == TEXT("all")) { if (i >= End) { return false; } int32 To = i + 1; while (To < W.Num() && !Ends[To - 1]) { ++To; } return To <= End && Then(To, G); }
				i = Skip(i, End); if (i >= End) { return false; }
				if (Slot == TEXT("thing") || Slot == TEXT("foe"))
				{
					for (int32 To = End; To > i; --To)
					{
						// (To fire on "her" is to fire on the one we are locked on, or have just spoken of, and on nobody else.)
						const bool bFoe = Slot == TEXT("foe") && IsPronoun(Text(i, To)); if (bFoe && Among(Text(i, To), TEXT("ship|vessel")) && Has(TEXT("our"), i, To)) { continue; }
						if (bFoe && bLost) { bWhich = true; continue; }
						G.Of = bFoe ? Lately ? Lately : Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr : Thing(i, To); G.bOf = true;
						if ((G.Of || bFoe) && Then(To, G)) { return true; }
						if (!G.Of && !bFoe && To == End) { NotFound(i, To); }
					}
					return false;
				}
				// Something that was on no chart: by what it is listed as, by what it is, or "it". (Of which, if nobody says, is for those who do it to know.)
				if (Slot == TEXT("find"))
				{
					if (!Finds) { return false; }
					for (int32 To = End; To > i; --To)
					{
						FString Is = Text(i, To); AActor* A = nullptr; const bool bHers = Among(Is, TEXT("her|them")), bIt = bHers || Among(Is, TEXT("it|that|this|that thing|this thing"));
						if (bIt)
						{
							// (What was spoken of before it, if that was one of them, or else nobody has said which. "Her" is a ship, if no wreck has been
							// named. Nor is it one of them with our weapons on somebody else. And to have done with a thing it has to be plain what is meant.)
							AActor* const On = Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr; const bool bElse = bHers || (On && !Finds->Find(On));
							A = Lately ? (Finds->Find(Lately) ? Lately : nullptr) : bElse ? nullptr : Finds->OnMind();
							for (AActor* Its : { Us.Scanner && Us.Scanner->IsBusy() ? Us.Scanner->GetTarget() : nullptr, On, Hud ? Hud->NavTarget.Get() : nullptr }) { if (!A && !Lately && !bElse && Finds->Find(Its)) { A = Its; } }
							if (!A && (Lately || bHers || bLets)) { continue; }
						}
						else { Gather(); for (const TCHAR* One : { TEXT("that "), TEXT("this "), TEXT("lost "), TEXT("their ") }) { Is.RemoveFromStart(One); } A = Finds->ByWord(Is); if (!A) { const FString Its = Key(TArray<FString>(W.GetData() + i, To - i)); A = Named(Its); if (!A) { A = Finds->ByWord(Its.Mid(1)); } } if (!Finds->Find(A)) { continue; } }
						G.Of = A; G.bOf = A != nullptr; if (Then(To, G)) { return true; }
					}
					return false;
				}
				// Whose it is: hers, or somebody's by name, with the "'s" or without. (To fire at a part of "her" is as it is to fire on her. "Our
				// ship's" is not hers, and "the ship's weapons" or "this ship's" may be ours as well: nobody fires on that.)
				if (Slot == TEXT("whose") || Slot == TEXT("hers"))
				{
					const bool bFoe = Slot == TEXT("hers");
					for (int32 To = End - 1; To > i; --To)
					{
						const FString Was = W[To - 1]; const bool bHas = Was.Len() > 1 && Was.EndsWith(TEXT("s")); G.bOf = true;
						for (const bool bCut : { false, true })
						{
							if (bCut && !bHas) { continue; } if (bCut) { W[To - 1] = Was.LeftChop(1); }
							const FString Its = Text(i, To); const bool bHers = IsPronoun(Its) || Among(Its, TEXT("their|his|its|hers"));
							if (Parted(i, To) || (bFoe && Its == TEXT("this ship")) || (Among(Its, TEXT("ship|vessel")) && (bFoe || Has(TEXT("our"), i, To)))) { W[To - 1] = Was; continue; }
							G.Of = !bHers ? Among(Its, TEXT("enemy|enemy ship|enemy vessel")) ? Enemys(Thing(i, To, true)) : Thing(i, To, true) : bFoe ? Lately ? Lately : Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr : bTunes ? HerToScan(true) : Her(true); W[To - 1] = Was;
							if (bHers && bLost) { bWhich = true; continue; }
							if ((G.Of || (bHers && bFoe)) && Then(To, G)) { return true; }
						}
					}
					return false;
				}
				// Which part of her, and where on her it is: "port nacelle", "engines". It is said in one with whose it is: "Fire on her, and lower
				// the shields" is of no lower shields of hers. And torpedoes by themselves are those that come at us.
				if (Slot == TEXT("part"))
				{
					using namespace SlonkSectors; G.bA = true;
					auto Kinds = [&](int32 At, EWhere Where) { At = Skip(At, End); for (int32 To = FMath::Min(End, At + 3); To > At; --To) { const FString S = Text(At, To); if (Parted(i, To) || Has(TEXT("our"), i, To) || (S == TEXT("torpedoes") && (F.bOf ? Back(i) > 0 && W[Back(i) - 1] == TEXT("enemy") : To >= End || W[To] != TEXT("of")))) { continue; } for (int32 k = 0; k < (int32)EPart::Count; ++k) { if (Among(S, PartWords((EPart)k))) { G.A = k + 1; G.B = (int32)Where; if (Then(To, G)) { return true; } } } } return false; };
					for (int32 To = FMath::Min(End, i + 2); To > i; --To) { for (int32 k = 1; k < (int32)EWhere::Count; ++k) { if (Among(Text(i, To), WhereWords((EWhere)k)) && Kinds(To, (EWhere)k)) { return true; } } }
					return Kinds(i, EWhere::Anywhere);
				}
				// Whom, and it does not matter who that is; or several of those we know.
				if (Slot == TEXT("whom"))
				{
					for (int32 To = End; To > i; --To) { if (AActor* A = Thing(i, To)) { G.Of = A; G.bOf = true; if (Then(To, G)) { return true; } } }
					TArray<int32, TInlineAllocator<4>> Upto; for (int32 At = i; At < End; At = Upto.Last()) { int32 To = At + 1; while (To < End && !Stop[To - 1] && !Among(W[To], TEXT("until|till|unless|if|when|while"))) { ++To; } if (At > i && !Thing(At, To)) { break; } Upto.Add(To); }
					while (Upto.Num() > 0) { if (Then(Upto.Pop(), F)) { return true; } }
					return false;
				}
				// From whom: the ones that are at us, whoever is said to be.
				if (Slot == TEXT("others"))
				{
					for (int32 To = End; To > i; --To) { const FString S = Text(i, To); if ((IsPronoun(S) || Among(S, TEXT("enemy|enemies|enemy ships|attackers|those ships|both of them|all of them")) || Among(S, Peoples) || Thing(i, To)) && Then(To, F)) { return true; } }
					return false;
				}
				if (Slot == TEXT("n")) { int32 To = i; G.bA = true; return ReadNumber(W, To, G.A) && To <= End && Then(To, G); }
				if (Slot == TEXT("share")) { int32 To = i; G.bA = true; return Share(To, End, G.A) && Then(To, G); }
				// (How far off is the second thing that is said, after where.)
				if (Slot == TEXT("range")) { int32 To = i; double M; if (!Range(To, End, M)) { return false; } (G.bA ? G.B : G.A) = M; G.bA = true; return Then(To, G); }
				if (Slot == TEXT("place"))
				{
					for (int32 To = FMath::Min(End, i + 3); To > i; --To) { const FString S = Text(i, To); for (const auto& P : Places) { if (Among(S, P.Words)) { G.A = P.Is; G.bA = true; if (Then(To, G)) { return true; } } } }
					return false;
				}
				if (Slot == TEXT("heading") || Slot == TEXT("mark"))
				{
					int32 To = i; G.bA = true; if (!ReadNumber(W, To, G.A) || To > End) { return false; }
					if (To < End && Among(W[To], TEXT("degrees|degree"))) { ++To; }
					if (To < End && W[To] == TEXT("mark"))
					{
						++To; const bool bUnder = To < End && Among(W[To], TEXT("minus|negative")); if (bUnder) { ++To; }
						if (!ReadNumber(W, To, G.B) || To > End) { return false; }
						if (bUnder && G.B > 0.0) { G.B = 360.0 - G.B; }
						if (To < End && Among(W[To], TEXT("degrees|degree"))) { ++To; }
					}
					else if (Slot == TEXT("mark")) { return false; }
					return Then(To, G);
				}
				// Something out of a list: as many words of it as there are.
				auto Listed = [&](int32 Num, TFunctionRef<bool(int32, const FString&)> Is)
				{
					for (int32 To = FMath::Min(End, i + 3); To > i; --To)
					{
						const FString S = Text(i, To);
						for (int32 k = 0; k < Num; ++k)
						{
							if (!Is(k, S)) { continue; }
							// Keep both endpoints in either word order.
							if (Slot == TEXT("from")) { G.B = k; }
							// (The half of the main viewer, beside what is to be on it: counted from one, for 0 is either.)
							else if (Slot == TEXT("half")) { G.B = k + 1; }
							else { G.A = k; G.bA = true; }
							if (Then(To, G)) { return true; }
						}
					}
					return false;
				};
				if (Slot == TEXT("side")) { return Listed(4, [](int32 k, const FString& S) { return Among(S, Sides[k]); }); }
				// One of a number: the second word is where it stands ("the second one"), the last of them is -1.
				if (Slot == TEXT("nth")) { const int32 k = Digit(W[i]) >= 0 ? Digit(W[i]) : Teen(W[i]) >= 0 ? Teen(W[i]) : W[i].IsNumeric() ? FCString::Atoi(*W[i]) : -1; if (k < 1 || k > 99) { return false; } G.A = k; G.bA = true; return Then(i + 1, G); }
				if (Slot == TEXT("ord")) { for (int32 k = 0; k < UE_ARRAY_COUNT(Ordinals); ++k) { if (Among(W[i], Ordinals[k])) { G.A = k == 0 ? -1 : k; G.bA = true; return Then(i + 1, G); } } return false; }
				if (Slot == TEXT("page")) { return Listed(UE_ARRAY_COUNT(MissionPages), [](int32 k, const FString& S) { return Among(S, MissionPages[k]); }); }
				if (Slot == TEXT("answer"))
				{
					const ULcarsPopup* Ask = ULcarsPopup::Up(Us); if (!Ask) { return false; }
					for (int32 To = End; To > i; --To) { for (int32 k = 0; k < Ask->Buttons.Num(); ++k) { if (Text(i, To) == Plain(Ask->Buttons[k])) { G.A = k; G.bA = true; if (Then(To, G)) { return true; } } } } return false;
				}
				// One of the crew, for what is chosen on the board: those who can be sent before anybody else of the name.
				if (Slot == TEXT("crewman"))
				{
					const UCrewRosterSubsystem* R = ULcarsPanel::SystemFor<UCrewRosterSubsystem>(Us); if (!R) { return false; }
					int32 From = i; while (From < End && Among(W[From], Titles)) { ++From; } if (!bKnowsParty) { bKnowsParty = true; if (const UMissionPanel* Panel = UMissionPanel::Up(Us)) { MayGo = Panel->MayGo(); Going = Panel->Going(); } }
					// (Of two who have the name: who can go, of the rank that was said, and who is not going yet; or to be kept here who is.)
					auto Fits = [&](const FCrewMember& C) { bool bRank = From > i; for (int32 k = i; k < From; ++k) { const FString& X = W[k]; bRank &= Among(X, TEXT("mister|mr|miss|ms|mrs")) || (Among(X, TEXT("doctor|dr")) ? C.Department == ECrewDepartment::Medical : UCrewRosterSubsystem::RankName(C.Rank).ToLower().Contains(X == TEXT("lt") ? FString(TEXT("lieutenant")) : X)); } return (MayGo.Contains(C.Id) ? 4 : 0) + (bRank ? 2 : 0) + (Going.Contains(C.Id) == bStays ? 1 : 0); };
					auto Is = [this](const FCrewMember& C, int32 At, int32 To) { const FString S = Text(At, To); if (S.IsEmpty()) { return false; } const FString Last = C.LastName.ToLower(), One = C.FirstName.ToLower(); return SlonkPowers::IsSameName(C.LastName, S) || (!One.IsEmpty() && (SlonkPowers::IsSameName(C.FirstName, S) || S == One + TEXT(" ") + Last)); };
					for (int32 To = FMath::Min(End, From + 3); To > From; --To)
					{
						const FCrewMember* M = nullptr; int32 Best = -1; for (const FCrewMember& C : R->GetRoster()) { if (C.IsAboard() && Is(C, From, To)) { if (const int32 How = Fits(C); How > Best) { Best = How; M = &C; } } }
						if (M) { G.A = M->Id + 1.0; G.bA = true; if (Then(To, G)) { return true; } }
					}
					return false;
				}
				if (Slot == TEXT("tab")) { return Listed((int32)ECornerTab::Count, [](int32 k, const FString& S) { return Among(S, SlonkCorner::TabWords((ECornerTab)k)); }); }
				if (Slot == TEXT("panel")) { return Listed((int32)EBridgePanel::Count, [](int32 k, const FString& S) { return Among(S, SlonkPanels::Words((EBridgePanel)k)); }); }
				if (Slot == TEXT("half")) { return Listed(2, [](int32 k, const FString& S) { return Among(S, k == 0 ? TEXT("port|left") : TEXT("starboard|right")); }); }
				if (Slot == TEXT("board")) { return Listed(NumBoards(), [](int32 k, const FString& S) { return Among(S, BoardWords(k)); }); }
				if (Slot == TEXT("sys") || Slot == TEXT("from"))
				{
					return Listed((int32)EShipSystem::Count, [](int32 k, const FString& S) { return Among(S, Systems[k]); });
				}
				checkf(false, TEXT("No such thing to fill in: <%s>"), *Slot); return false;
			}

			bool Fit(const FPhrase& P, int32 n, int32 i, int32 End, const FFound& F, FThen Then)
			{
				if (n == P.Num()) { return Then(i, F); }
				const FNode& N = P[n];
				if (N.Maybe.Num() > 0) { return Fit(N.Maybe, 0, i, End, F, [&](int32 To, const FFound& G) { return Fit(P, n + 1, To, End, G, Then); }) || Fit(P, n + 1, i, End, F, Then); }
				if (!N.Slot.IsEmpty()) { return Fill(N.Slot, i, End, F, [&](int32 To, const FFound& G) { return Fit(P, n + 1, To, End, G, Then); }); }
				for (const TArray<FString>& One : N.Any)
				{
					int32 k = i; bool bFits = true;
					for (const FString& X : One) { k = Skip(k, End); if (k >= End || W[k] != X) { bFits = false; break; } ++k; }
					if (bFits && Fit(P, n + 1, k, End, F, Then)) { return true; }
				}
				return false;
			}
			/** From the first of these words to the last. */
			bool Whole(const TArray<FPhrase>& Ways, int32 i, int32 End, FFound& Out)
			{
				for (const FPhrase& P : Ways) { if (Fit(P, 0, i, End, FFound(), [&](int32 To, const FFound& G) { if (Skip(To, End) < End) { return false; } Out = G; return true; })) { return true; } }
				return false;
			}

			// ---- So many degrees

			bool Turn(int32 i, int32 End, FOrder& Out) const
			{
				auto Way = [&](int32 k, FVector2D& To) { if (k >= End) { return false; } const FString& X = W[k]; To = Among(X, TEXT("port|left")) ? FVector2D(0.0, -1.0) : Among(X, TEXT("starboard|right")) ? FVector2D(0.0, 1.0) : X == TEXT("up") ? FVector2D(1.0, 0.0) : X == TEXT("down") ? FVector2D(-1.0, 0.0) : FVector2D::ZeroVector; return !To.IsNearlyZero(); };
				auto Much = [&](int32& k, double& By)
				{
					k = Skip(k, End); if (k >= End) { return false; }
					if (W[k] == TEXT("hard")) { ++k; if (k < End && W[k] == TEXT("over")) { ++k; } By = 90.0; return true; }
					if (Among(W[k], TEXT("little|bit|touch|slightly"))) { ++k; By = 5.0; return true; }
					int32 To = k; if (!ReadNumber(W, To, By) || To > End) { return false; }
					k = To; if (k < End && Among(W[k], TEXT("degrees|degree"))) { ++k; } return true;
				};
				i = Skip(i, End); const int32 From = i;
				if (i < End && Among(W[i], TEXT("come|turn|go|bring|swing|veer|bank|steer|pitch|ease|nose|bow"))) { ++i; i = Skip(i, End); if (i < End && Among(W[i], TEXT("her|ship|nose|bow|round|around"))) { ++i; } }
				const bool bAsked = i > From; FVector2D Sum = FVector2D::ZeroVector; int32 Ways = 0; bool bMuch = false;
				for (i = Skip(i, End); i < End; i = Skip(i, End))
				{
					double By = 0.0; int32 k = i; FVector2D To; const bool bFirst = Much(k, By);
					if (bFirst) { k = Skip(k, End); if (k < End && Among(W[k], TEXT("more|further"))) { ++k; } }
					if (k < End && W[k] == TEXT("to")) { ++k; }
					k = Skip(k, End); if (!Way(k, To)) { return false; }
					// (The number after it: "port ten degrees". Not when there is a stop between: "port, ten degrees up".)
					const bool bOn = !Stop[k]; ++k; bool bAfter = false;
					if (!bFirst && bOn) { int32 m = k; if (m < End && W[m] == TEXT("by")) { ++m; } bAfter = Much(m, By); if (bAfter) { k = m; } }
					if (!bFirst && !bAfter) { By = 10.0; }
					bMuch |= bFirst || bAfter; Sum += To * By; ++Ways; i = k;
				}
				// ("Right" by itself is as good as "very well", and "up" and "down" are said of all sorts of things.)
				if (Ways == 0 || (!bAsked && !bMuch && Ways == 1 && !Among(Text(From, End), TEXT("port|starboard|to port|to starboard")))) { return false; }
				if (FMath::Abs(Sum.X) > 90.0 || FMath::Abs(Sum.Y) > 360.0 || Sum.IsNearlyZero()) { return false; }
				Out = FOrder(TEXT("helm.turn"), nullptr, Sum.X, Sum.Y); return true;
			}

			// ---- What somebody else is to be told

			static UShipConductComponent* Mind(const AActor* A) { const AProceduralStarship* S = Cast<AProceduralStarship>(A); return S ? S->Conduct.Get() : nullptr; }

			bool Message(UShipConductComponent& Her, int32 i, int32 End, FOrder& Out)
			{
				AActor* Ship = Her.GetOwner(); FFound F; const UFleetCompanyComponent* Company = UFleetCompanyComponent::Of(&Us);
				if (Company && Company->Find(Ship)) { for (const FWordsTo& T : ToFriends()) { if (Whole(T.Ways, i, End, F)) { Out = FOrder(TEXT("company.order"), Ship, T.What); return true; } } return false; }
				static const TArray<FPhrase> Join = Phrases(TEXT("join [forces] [with]; come with|along; fly with; follow; escort"));
				if (Whole(Join, i, End, F)) { Out = FOrder(TEXT("company.ask"), Ship); return true; }
				if (Whole(ToTraps(true), i, End, F)) { Out = FOrder(TEXT("dark.accuse"), Ship); return true; }
				if (Whole(ToTraps(false), i, End, F)) { Out = FOrder(TEXT("dark.prove"), Ship); return true; }
				for (const FWordsTo& T : ToStrangers()) { if (Whole(T.Ways, i, End, F)) { Out = FOrder(TEXT("hail.say"), Ship, T.What); return true; } }
				return false;
			}

			/** "Tell her to stand down": for her, and never an order to ourselves. bIsOne: it is of this kind, whatever was made of it. */
			bool Tell(int32 i, int32 End, FOrder& Out, bool& bIsOne)
			{
				bIsOne = false; UShipConductComponent* Line = SlonkCorner::Channel(Us);
				// (As it stands on the display, to whoever is on the channel.)
				if (Line) { for (int32 h = 0; h < (int32)EHail::Count; ++h) { const FReader As(Us, SlonkMind::HailText((EHail)h, Line->GetMind().GetMood())); if (Text(i, End) == As.Text(0, As.W.Num())) { Out = FOrder(TEXT("hail.say"), Line->GetOwner(), h); return true; } } }
				i = Skip(i, End);
				if (i >= End || !Among(W[i], TEXT("tell|ask|order|signal|inform|warn|advise|notify|instruct|have|get|let|give|wish|bid|send|demand")) || (i + 1 < End && Among(W[i + 1], TEXT("for|starfleet")))) { return false; }
				const bool bTells = Among(W[i], TEXT("tell|ask|order|signal|inform|warn|advise|notify|instruct"));
				for (int32 k = End - 1; k > i + 1; --k)
				{
					// Whom, and then what.
					FString Who = Text(i + 1, k); int32 At = k; if (W[At] == TEXT("to") || W[At] == TEXT("that")) { ++At; } if (At >= End || Who.IsEmpty()) { continue; }
					// ("Warn everyone, fire!": there it burns.)
					auto Aboard = [&] { return One(At, End, Out) && !(W[i] == TEXT("warn") && Fires(Out)); };
					if (Among(Who, Departments)) { if (Aboard()) { return true; } continue; }
					for (const TCHAR* Of : { TEXT("crew of "), TEXT("captain of ") }) { Who.RemoveFromStart(Of); }
					UShipConductComponent* C = nullptr;
					if (IsPronoun(Who) || Among(Who, Peoples)) { C = Lately ? Mind(Lately) : nullptr; if (!C) { C = Line; } if (!C && IsPronoun(Who)) { C = Mind(Her(true)); } }
					else
					{
						const FReader As(Us, Who); Gather(); C = Mind(Named(Key(As.W)));
						FString Sort = Who; for (const TCHAR* One : { TEXT("the "), TEXT("that "), TEXT("this ") }) { if (Sort.RemoveFromStart(One)) { break; } } if (!C && Among(Sort, Sorts)) { C = Mind(OfKind(Sort)); }
					}
					if (C && Message(*C, At, End, Out)) { return true; }
					// ("Tell everyone to cease fire", "tell Mr. Sulu to come about". But "the Ulysses" is a ship, whoever has that name aboard.)
					if (int32 k0 = Skip(i + 1, k); !C && k0 < k && !(W[k0 - 1] == TEXT("the") && !Among(W[k0], Departments) && !Among(W[k0], Titles) && !Among(W[k0], TEXT("team|people|gentlemen|folks")))) { if (k0 < k - 1 && Among(W[k0], Titles)) { ++k0; } if (k0 == k - 1 && IsCalled(W[k0]) && Aboard()) { return true; } }
				}
				// (An order that is only called one: "order all stop".)
				if (W[i] == TEXT("order") && One(i + 1, End, Out)) { return true; }
				bIsOne = bTells; return false;
			}

			// ---- One order

			/** "Belay that", and what was said before it is as good as not said. */
			static bool TakesBack(const FOrder& O) { return O.Is(TEXT("helm.belay")) && O.A != 0.0; }
			/** "Lock phasers": it is not said on whom. */
			static bool IsBareLock(const FOrder& O) { return O.Is(TEXT("target.nearest")) && O.A > 0.0; }
			/** The last of a kind that has been read out of these words so far. */
			const FOrder* Before(const TCHAR* Id) const { if (Sofar) { for (int32 i = Sofar->Num() - 1; i >= 0 && !TakesBack((*Sofar)[i]); --i) { if ((*Sofar)[i].Is(Id)) { return &(*Sofar)[i]; } } } return nullptr; }

			/** What the weapons are on when these orders have been carried out, and at which part of it. */
			struct FAim { AActor* On = nullptr; double A = 0.0, B = 0.0; bool bSaid = false; };
			FAim Aimed(const TArray<FOrder>& All) const
			{
				FAim Aim; Aim.On = Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr;
				for (const FOrder& O : All)
				{
					const bool bNext = O.Is(TEXT("target.next")), bPart = O.Is(TEXT("target.part")), bShot = O.Is(TEXT("weapons.phasers")) || O.Is(TEXT("weapons.torpedo"));
					if (TakesBack(O)) { Aim = FAim(); Aim.On = Us.Weapons ? Us.Weapons->LockedTarget.Get() : nullptr; }
					else if (O.Is(TEXT("target.this")) || bPart) { Aim = { O.Of.Get(), bPart ? O.A : 0.0, bPart ? O.B : 0.0, true }; }
					// (To fire on somebody is to lock on to her; and what was aimed at stays so, unless that is somebody else.)
					else if (bShot && (O.Of.IsValid() || O.A > 0.0)) { AActor* On = O.Of.IsValid() ? O.Of.Get() : Aim.On; const bool bKeeps = On == Aim.On && O.A <= 0.0; Aim = { On, bKeeps ? Aim.A : O.A, bKeeps ? Aim.B : O.B, true }; }
					// (A ship that has come to fly with us since is nobody to lock on to.)
					else if (IsBareLock(O) && Aim.On && !UFleetCompanyComponent::SideOf(&Us).Contains(Aim.On)) {}
					else if (Us.Weapons && (bNext || O.Is(TEXT("target.nearest")))) { Aim = { O.Of.IsValid() ? O.Of.Get() : bNext ? Us.Weapons->NextAfter(Aim.On) : Us.Weapons->Nearest(), 0.0, 0.0, true }; }
					else if (O.Is(TEXT("target.sector"))) { Aim.A = Aim.B = 0.0; }
					else if (O.Is(TEXT("target.clear"))) { Aim = FAim(); }
				}
				return Aim;
			}

			/** "Stay on target", "don't lose it", "put that right": said of all sorts of things, and seldom of a ship. */
			bool IsTalk(const FName& Id, int32 i, int32 End) const
			{
				while (End > i && Among(W[End - 1], Filler) && W[End - 1] != TEXT("us")) { --End; } if (i >= End) { return false; }
				// ("That contact" is somebody, and behind it is a place.)
				if (Id == TEXT("helm.follow") && (Has(TEXT("behind"), i, End) || (End - 2 >= i && W[End - 1] == TEXT("contact") && Among(W[End - 2], TEXT("that|this"))))) { return false; }
				if (Id == TEXT("helm.keep") && W[i] == TEXT("keep") && W[End - 1] == TEXT("us")) { return false; }
				if (Id == TEXT("helm.follow")) { return Among(W[i], TEXT("stay|keep|stick|dont|do")) && Among(W[End - 1], TEXT("it|that|this|target|contact|station")); }
				const int32 k = Skip(i + 1, End), Next = Skip(k + 1, End);
				return Id == TEXT("helm.keep") && Next < End && Among(W[k], TEXT("it|that|this")) && Among(W[Next], TEXT("right|left|behind|ahead|in|aft"));
			}

			/** "Let Ensign Sela take her out", "give Mr. Chekov the helm": by their name, whoever that is. (Of two who have it, the one that the helm
			 *  would give her to, and then another of the helm's.) */
			bool Lets(int32 i, int32 End, FOrder& Out)
			{
				i = Skip(i, End); if (!Us.DockPilot || !Us.DockPilot->IsInside() || i >= End || !Among(W[i], TEXT("let|have|give"))) { return false; }
				const bool bGive = W[i] == TEXT("give"); int32 k = i + 1; while (k < End && !Among(W[k], bGive ? TEXT("helm|conn") : TEXT("take"))) { ++k; } if (k >= End || k > i + 7) { return false; }
				int32 To = Skip(k + 1, End); if (!bGive) { if (To < End && Among(W[To], TEXT("her|ship"))) { To = Skip(To + 1, End); } if (To >= End || W[To] != TEXT("out")) { return false; } To = Skip(To + 1, End); if (To < End && W[To] == TEXT("of")) { To = Skip(To + 1, End); if (To >= End || !Among(W[To], TEXT("dock|spacedock|space_dock|here"))) { return false; } To = Skip(To + 1, End); } }
				if (To < End) { return false; }
				TArray<FString> Who; for (int32 a = i + 1; a < k; ++a) { if (!Among(W[a], Filler) && !(Who.Num() == 0 && (Among(W[a], Titles) || Among(W[a], TEXT("jg|cmdr|petty|officer|able|po"))))) { Who.Add(W[a]); } }
				const UCrewRosterSubsystem* R = Us.Systems ? Us.Systems->GetRoster() : nullptr; if (Who.Num() == 0 || !R) { return false; }
				const FCrewMember* const Young = Us.DockPilot->Junior(); const FCrewMember* const Now = Us.DockPilot->Helmsman(); const FCrewMember* M = nullptr; int32 Best = -1;
				for (const FCrewMember& Its : R->GetRoster())
				{
					if (!Its.IsAboard() || Who.ContainsByPredicate([&](const FString& X) { return !SlonkPowers::IsSameName(Its.LastName, X) && !SlonkPowers::IsSameName(Its.FirstName, X); })) { continue; }
					const int32 Is = (&Its == Young ? 4 : 0) + (Its.Department == ECrewDepartment::Helm ? 2 : 0) + (SlonkPowers::IsSameName(Its.LastName, Who.Last()) ? 1 : 0); if (Is > Best) { Best = Is; M = &Its; }
				}
				if (!M) { return false; }
				Out = M == Now ? FOrder(TEXT("dock.out")) : FOrder(TEXT("dock.junior"), nullptr, M->Id + 1.0); return true;
			}

			/** One of what was on no chart, by what it is listed as or what it is. */
			bool IsFind(int32 i, int32 End) { const int32 From = Skip(i, End); return From < End && Finds && Finds->Find(Thing(From, End)); }

			/** Nothing is said but these words, and to whom, or for the sake of it. */
			bool IsAlone(int32 i, int32 End) const
			{
				for (int32 k = 0; k < W.Num(); ++k)
				{
					if (k >= i && k < End) { continue; } if (k + 1 < W.Num() && (k + 1 < i || k >= End) && Among(W[k] + TEXT(" ") + W[k + 1], Praise)) { ++k; continue; }   // ("yes, thank you")
					if (!Idle(k) || Among(W[k], TEXT("no|wait|but"))) { return false; }
				}
				return true;
			}

			/** What can be ordered of what is up on the display (WhenIs), as it will be when all that has been read so far is done. */
			uint32 Stand()
			{
				if (!bKnowsWhen) { bKnowsWhen = true; IsNow = WhenIs(Us); } uint32 N = IsNow; if (!Sofar) { return N; }
				for (const FOrder& O : *Sofar)
				{
					// (What is chosen in this breath is chosen. And a question is answered before anything else, or that was no answer.)
					const FString Id = O.Id.ToString(); if (!O.Is(TEXT("popup.answer"))) { N &= ~(uint32)When::Asks; } if (O.Is(TEXT("mission.choose"))) { N |= When::Chosen | When::Fresh; }
					else if (O.Is(TEXT("mission.course")) || O.Is(TEXT("mission.go")) || !(Id.StartsWith(TEXT("mission.")) || Id.StartsWith(TEXT("page.")) || Id.StartsWith(TEXT("read.")))) { N &= ~(uint32)(When::Fresh | When::Put); }
				}
				return N;
			}

			/** "Let Hale do it", with something chosen on the board: that is who goes, and not an order to Hale. */
			bool Sends(int32 i, int32 End, FOrder& Out)
			{
				if (!(Stand() & When::Chosen)) { return false; }
				static const TArray<const FRule*> Its = [] { TArray<const FRule*> A; for (const FRule& R : Rules()) { if (R.Id == TEXT("mission.send") || R.Id == TEXT("mission.keep") || R.Id == TEXT("mission.dept")) { A.Add(&R); } } return A; }();
				for (const FRule* R : Its) { TGuardValue<bool> Stays(bStays, R->Id == TEXT("mission.keep")); FFound F; if (Whole(R->Ways, i, End, F)) { Out = FOrder(); Out.Id = R->Id; Out.A = F.bA ? F.A : R->A; return true; } }
				return false;
			}

			bool One(int32 i, int32 End, FOrder& Out)
			{
				// (No order goes on past the end of a sentence.)
				for (int32 k = i; k < End - 1; ++k) { if (Ends[k]) { return false; } }
				if (Lets(i, End, Out) || Sends(i, End, Out)) { return true; }
				// ("Tell her people about the wreck" is said to nobody on the channel, and nor is "tell me about the mission".)
				const int32 To = Skip(i, End); const bool bOfFind = Finds && Finds->HasAny() && To + 1 < End && Among(W[To], TEXT("tell|inform|notify")) && (W[To + 1] == TEXT("starfleet") || (To + 2 < End && W[To + 1] == TEXT("her") && Among(W[To + 2], TEXT("people|owners"))) || (To + 3 < End && W[To + 1] == TEXT("them") && Among(W[To + 2], TEXT("about|of")) && IsFind(To + 3, End)));
				// (Nor is what stands on a button of what is asked: "ask her".)
				const uint32 Ready = Stand(); bool bAnswers = false; if (Ready & When::Asks) { for (const FRule& R : Rules()) { if (R.Id == TEXT("popup.answer") && !bAnswers) { FFound F; bAnswers = Whole(R.Ways, i, End, F); } } }
				bool bTold = false; if (!bOfFind && !bAnswers && !(To + 1 < End && W[To] == TEXT("tell") && W[To + 1] == TEXT("me")) && Tell(i, End, Out, bTold)) { return true; } if (bTold) { return false; }
				const bool bAtWarp = Us.WarpDrive && Us.WarpDrive->IsWarpEngaged();
				TGuardValue<bool> Helms(bHelm, false), Follows(bFollows, false), Quiet(bQuiet, false), Hides(bHides, false), Ships(bShips, false), Tunes(bTunes, false), LetsBe(bLets, false); const int32 First = Skip(i, End);
				for (const FRule& R : Rules())
				{
					bLets = R.Id == TEXT("reading.leave"); bShips = R.Id == TEXT("scan.quiet") || R.Id == TEXT("scan.this"); bTunes = R.Id == TEXT("scan.match"); bHelm = R.Id.ToString().StartsWith(TEXT("helm.")); bFollows = R.Id == TEXT("helm.follow") || R.Id == TEXT("helm.nose") || R.Id == TEXT("helm.screen"); bHides = R.Id == TEXT("helm.screen") || R.Id == TEXT("helm.range") || (R.Id == TEXT("helm.follow") && Has(TEXT("behind"), i, End));
					bQuiet = bHelm && First < End && Among(W[First], TEXT("stay|keep|stick|hold|put|dont|do"));
					// (With nothing listed there is nothing that any of this could be said of.)
					if (R.Id.ToString().StartsWith(TEXT("reading.")) && !(Finds && Finds->HasAny())) { continue; }
					// (Nor is anything of a board ordered that is not up.)
					if (R.When != When::Always && !R.Fits(Ready)) { continue; }
					FFound F; if (!Whole(R.Ways, i, End, F)) { continue; }
					if (R.bAlone && !IsAlone(i, End)) { continue; }
					// ("Number two", with a list up, is of the list. And "number one" is somebody, if anything else is said.)
					if (R.Id == TEXT("mission.choose") && W[First] == TEXT("number") && !(Ready & When::Lines)) { continue; }
					if ((R.Id == TEXT("mission.choose") || R.Id == TEXT("page.open")) && Text(First, End) == TEXT("number one") && Text(0, W.Num()) != TEXT("number one")) { continue; }
					// ("Stop the fire on deck six" is for those with the water.)
					if (R.Id == TEXT("weapons.cease")) { bool bBurns = false; for (int32 k = i + 2; k < End; ++k) { bBurns |= W[k] == TEXT("fire") && Among(W[k - 1], TEXT("the|a|that|this")) && W[k - 2] == TEXT("stop"); } if (bBurns) { bBurns = false; for (int32 k = i; k < End; ++k) { bBurns |= Among(W[k], TEXT("deck|decks|section|engineering|sickbay|bay|corridor|galley|quarters|engine|room|hangar|aboard")); } } if (bBurns) { return false; } }
					if (bHelm && IsTalk(R.Id, First, End)) { continue; }
					// ("Security, fall back", "tell the crew to take cover": that is for them to do, and not for the ship.)
					// (Behind a world that is named there is no going but for a ship.)
					if ((R.Id == TEXT("helm.away") || (R.Id == TEXT("helm.screen") && !F.bOf)) && !OfUs(i, End) && ForOurs(First, End)) { continue; }
					// ("Our shield frequency" is no secret of hers.)
					if (R.Id == TEXT("scan.match")) { bool bOurs = false; for (int32 k = i + 1; k < End; ++k) { bOurs |= Among(W[k], TEXT("shield|shields")) && Among(W[k - 1], TEXT("our|my")); } if (bOurs) { continue; } }
					Out = FOrder(); Out.Id = R.Id; Out.Of = F.Of; Out.A = F.bA ? F.A : R.A; Out.B = F.B;
					// ("Hold at 500 metres", low over the ground, is how high; and "come to ten kilometres", out in space or high in orbit, and by somebody, is how near.)
					const bool bByHer = Us.GetPlace().Kind != AStarshipPawn::EHelmPlace::None; const double Up = Us.Movement ? Us.Movement->AltitudeAGLCm : -1.0;
					if (Out.Is(TEXT("helm.range")) && !F.bOf && (Us.KeepsHeight() || (!bByHer && Up >= 0.0 && Up < AStarshipPawn::MostHeightCm)) && First + 1 < End && Among(W[First], TEXT("hold|keep|stay")) && W[First + 1] == TEXT("at")) { Out.Id = TEXT("helm.height"); return true; }
					if (Out.Is(TEXT("helm.height")) && F.bA && bByHer && (Up < 0.0 || Up >= AStarshipPawn::MostHeightCm) && First + 1 < End && Among(W[First], TEXT("come|go")) && W[First + 1] == TEXT("to")) { Out.Id = TEXT("helm.range"); Out.Of = Us.GetNoseOn(); return true; }
					// (A no is the last answer of however many there are; and where there is but one it does nothing that is not done.)
					if (Out.Is(TEXT("popup.answer"))) { const ULcarsPopup* Ask = ULcarsPopup::Up(Us); const int32 N = Ask ? Ask->Buttons.Num() : 0; if (Out.A < 0.0) { Out.A = FMath::Max(N - 1, 0); } Out.B = N < 2 ? 1.0 : 0.0; if (N == 0) { return false; }
						// (A button that says no more than "very well" is not what was meant by "very well, raise the shields".)
						bool bIdle = true; for (int32 k = i; k < End; ++k) { bIdle &= Idle(k) && W[k] != TEXT("no"); } if (bIdle && !IsAlone(i, End)) { continue; }
						// (Said twice it is one answer, and two that differ are none: "no, keep it", "no, abandon it".)
						const FOrder* const Was = Before(TEXT("popup.answer")); return !Was || Was->A == Out.A;
					}
					// (Of the number that was said before it, and of no other.)
					if (Out.Is(TEXT("mission.do")) || Out.Is(TEXT("mission.hear")) || Out.Is(TEXT("mission.rest"))) { if (const FOrder* Of = Before(TEXT("mission.choose"))) { Out.A = Of->A; } }
					if (R.bHer && !F.bOf && bLost) { bWhich = true; return false; }
					if (R.bHer && !F.bOf) { const bool bScan = Out.Is(TEXT("scan.this")); Out.Of = bScan && Us.Movement && Us.Movement->bLanded ? nullptr : bScan || Out.Is(TEXT("scan.quiet")) ? HerToScan(!bScan, true) : Her(true); }
					// (Hiding behind a world, it is from that world that we keep a distance, if it is not said from whom. But nobody closes in to what he hides behind: that is to her.)
					if (Out.Is(TEXT("helm.range")) && !F.bOf && !IsNearer(First) && (!Lately || Lately == Us.GetNoseOn()) && Us.GetPlace().Kind == AStarshipPawn::EHelmPlace::Screen) { Out.Of = Us.GetNoseOn(); bWhich = false; }
					// (To whom we turn our shields is whoever is at us, if there is anybody: of several the one that we are locked on.)
					if (Out.Is(TEXT("helm.strong")) && !F.bOf) { const TArray<AActor*> All = Us.AllAtUs(); if (AActor* Foe = Us.WhoIsAtUs(); Foe && !All.Contains(Out.Of.Get())) { Out.Of = Us.Weapons && All.Contains(Us.Weapons->LockedTarget.Get()) ? Us.Weapons->LockedTarget.Get() : Foe; bWhich = false; } }
					if (bHelm && R.bHer && !F.bOf && !Out.Of.IsValid() && bWhich) { return false; }
					// (Behind a ship is a place in her wake; behind a world or a station is out of somebody's sight.)
					const bool bThing = Out.Of.IsValid() && !Out.Of->IsA<AProceduralStarship>() && !Out.Of->IsA<ABorgCube>();
					if (Out.Is(TEXT("helm.screen")) && F.bOf && !bThing) { if (!Has(TEXT("behind"), i, End) || Has(TEXT("cover"), i, End) || Has(TEXT("hide"), i, End)) { return false; } Out.Id = TEXT("helm.follow"); Out.A = Out.B = 0.0; return true; }
					if (Out.Is(TEXT("helm.follow")) && bThing && Has(TEXT("behind"), i, End) && Us.AllAtUs().Num() > 0) { Out.Id = TEXT("helm.screen"); Out.A = Out.B = 0.0; return true; }
					if (Out.Is(TEXT("helm.screen")) && !F.bOf) { Out.Of = Us.NearestCover(); return true; }
					// ("Take us out of here", with somebody at us, and no dock that we are in.)
					if (Out.Is(TEXT("dock.out")) && !(Us.Movement && Us.Movement->Harbour.IsValid()) && Has(TEXT("here"), i, End) && Us.AllAtUs().Num() > 0) { Out = FOrder(TEXT("helm.away")); return true; }
					// (What lies still is come alongside of by going there.)
					if (Out.Is(TEXT("helm.match")) && Out.A > 0.0 && Out.Of.IsValid() && !Out.Of->IsA<AProceduralStarship>()) { Out.Id = TEXT("course.go"); Out.A = 0.0; }
					// (What was locked on, or steered for, in the same breath is what is fired at, or gone to.)
					if (Out.Id.ToString().StartsWith(TEXT("weapons.")) && !Out.Is(TEXT("weapons.cease")) && Sofar)
					{
						const FAim Aim = Aimed(*Sofar); if (Aim.bSaid && !F.bOf) { Out.Of = Aim.On; }
						if (Aim.bSaid && !F.bA && Out.Of == Aim.On) { Out.A = Aim.A; Out.B = Aim.B; }
					}
					if (Out.Is(TEXT("course.engage")))
					{
						if (const FOrder* On = Before(TEXT("course.lay"))) { Out.Of = On->Of; if (Out.A < 1.0) { Out.A = On->A; } }
						else if (Out.A >= 1.0 && !(Hud && Hud->NavTarget.IsValid())) { Out.Id = TEXT("helm.warp"); }
					}
					// (At warp "ahead half" may be this or that. With "impulse" in it it is to leave warp.)
					// (A ship or a world has no dock to go into: that is a word misheard.)
					if (Out.Is(TEXT("dock.in")) && Out.Of.IsValid() && !Cast<ASpaceStation>(Out.Of.Get())) { return false; }
					// (A: a dock was spoken of. "Take us in" may be toward something else.)
					if (Out.Is(TEXT("dock.in")) && !Out.Of.IsValid()) { const FString Its = Text(i, End); Out.A = Its.Contains(TEXT("dock")) || Its.Contains(TEXT("harbo")) || Its.Contains(TEXT("berth")) ? 1.0 : 0.0; }
					// ("Do it" is an answer, and where nothing was asked it is talk.)
					if (Out.Is(TEXT("dock.insist")) && Text(i, End).Contains(TEXT("do it")) && !(Us.DockPilot && Us.DockPilot->IsAsked())) { return false; }
					// ("Slow ahead" and "ahead" are the careful ones, and in a dock that is on thrusters. For more than that it has to be said.)
					if (Out.Is(TEXT("helm.impulse")) && Us.DockPilot && Us.DockPilot->IsWithinDoors() && !Text(i, End).Contains(TEXT("impulse")) && Out.A > 0.0 && (Out.A < 0.15 || !F.bA)) { Out = FOrder(TEXT("dock.relent")); return true; }
					if (Out.Is(TEXT("helm.impulse")) && bAtWarp && !Text(i, End).Contains(TEXT("impulse"))) { return false; }
					if (Out.Is(TEXT("helm.warp")) && Out.A < 0.0) { Out.A = Us.WarpDrive ? FMath::Min(Us.WarpDrive->TranswarpStart, Us.WarpDrive->MaxWarpFactor) : 9.0; }
					return true;
				}
				return Turn(i, End, Out);
			}

			// ---- And all of them

			bool IsCalled(const FString& X) const
			{
				if (Among(X, Departments) || Among(X, Famous)) { return true; }
				if (Us.Systems) { for (const FOfficer& O : Us.Systems->GetOfficers()) { TArray<FString> Its; O.Name.ParseIntoArrayWS(Its); if (Its.ContainsByPredicate([&X](const FString& N) { return SlonkPowers::IsSameName(N, X); })) { return true; } } }
				const UCrewRosterSubsystem* Crew = ULcarsPanel::SystemFor<UCrewRosterSubsystem>(Us);
				return Crew && Crew->GetRoster().ContainsByPredicate([&X](const FCrewMember& M) { return SlonkPowers::IsSameName(M.LastName, X) || SlonkPowers::IsSameName(M.FirstName, X); });
			}
			/** How it stands before a word: in the middle of something; where one of ours may be called; or there, but after an "and". */
			enum class EOpen : uint8 { No, Yes, And };
			struct FOn { int32 To; EOpen How; bool bStrange = false; };
			/** Past somebody who is called, or something said for the sake of it: "Mr. Sorek, ...", "very well, ...". Where it may go on from. */
			TArray<FOn, TInlineAllocator<4>> Called(int32 i, EOpen How)
			{
				const int32 n = W.Num(); TArray<FOn, TInlineAllocator<4>> Out; if (i >= n) { return Out; }
				// (Nobody's name goes on past a stop: "raise the shields, Lieutenant. Fire!")
				const bool bPair = i + 1 < n && !Breath[i]; const FString Two = bPair ? W[i] + TEXT(" ") + W[i + 1] : FString(); if (i == 0 || Breath[i - 1]) { How = EOpen::Yes; }
				auto Past = [&](int32 To, EOpen Then, bool bStrange = false) { if (!Out.ContainsByPredicate([To](const FOn& O) { return O.To == To; })) { Out.Add({ To, Then, bStrange }); } };
				const bool bLine = SlonkCorner::Channel(Us) != nullptr;
				for (const FIntPoint& C : Cries) { if (C.X == i) { Past(C.Y, EOpen::Yes); } }
				if (Among(W[i], Filler) || Among(W[i], Interjections)) { Past(i + 1, How != EOpen::No && Among(W[i], TEXT("and|then")) ? EOpen::And : How); }
				if (bPair && Among(Two, Praise)) { Past(i + 2, How); }
				if (Breath[i] && Among(W[i], Outcries)) { Past(i + 1, How); }
				// (One of ours is called after a comma, or before what they are to do. "Lower the shields and weapons" is of the weapons; who
				// is given a title is somebody wherever they stand.)
				auto Ours = [&](int32 To, bool bStrange = false) { if (How == EOpen::Yes || (To < n && (!Stop[To - 1] || (How == EOpen::And && !Ends[To - 1])))) { Past(To, EOpen::No, bStrange); } };
				// ("Engineering, fire!" is of something that burns.)
				auto Burns = [&](int32 To, const FString& Where) { return To < n && W[To] == TEXT("fire") && (To == n - 1 || Ends[To]) && Among(Where, TEXT("engineering|engine room|science|sickbay|security|bridge|shuttle bay|transporter room")); };
				if (IsCalled(W[i])) { Ours(i + 1, Burns(i + 1, W[i]) || (bLine && W[i] == TEXT("sir"))); }
				if (bPair && Among(Two, Departments)) { Ours(i + 2, Burns(i + 2, Two)); }
				if (Among(W[i], Titles)) { if (bPair && !Among(W[i + 1], NoName)) { if (!Working().Contains(W[i + 1])) { Past(i + 2, EOpen::No, !IsCalled(W[i + 1])); } else { Ours(i + 2); } } Ours(i + 1, bLine && W[i] == TEXT("commander")); }
				// Somebody whom we do not know, set off by commas from what is ordered: "Worf, raise the shields". It is no name if anything is
				// ordered with it, nor if it is somebody else's.
				const bool bLast = i == n - 1 || Ends[i];
				if ((bLast ? How == EOpen::Yes && i > 0 && !Ends[i - 1] : How != EOpen::No && Breath[i]) && !Among(W[i], NoName) && !Working().Contains(W[i]) && (W[i] == TEXT("captain") || !IsOther(i, i + 1))) { Past(i + 1, EOpen::No, bLine || W[i] != TEXT("captain")); }
				return Out;
			}
			/** These words are what somebody or something else is called, and nobody of ours: here, or anywhere. */
			bool IsOther(int32 i, int32 End)
			{
				Gather(); const FString Who = Text(i, End); if (Named(Key(TArray<FString>(W.GetData() + i, End - i))) || Among(Who, Peoples)) { return true; }
				FString Raw; for (int32 k = i; k < End; ++k) { if (Raw.Len() > 0 || !Among(W[k], TEXT("the|uss|ss|and|then"))) { Raw += (Raw.IsEmpty() ? TEXT("") : TEXT(" ")) + AsSaid[k]; } }
				return !IsCalled(Who) && (ASpaceTraffic::IsShipName(Raw) || SlonkPowers::IsShipName(Raw));
			}

			// ---- What is said to somebody else's face

			/** All of this is for her. */
			bool Told(UShipConductComponent& Whom, int32 i, int32 End, TArray<FOrder>& Out)
			{
				i = Skip(i, End); if (i + 1 < End && W[i] == TEXT("you")) { i = Among(W[i + 1], TEXT("will|must|should|can")) ? i + 2 : i + 1; }
				if (i >= End) { return Out.Num() > 0; }
				for (int32 To = End; To > i; --To)
				{
					if (To < End && !Stop[To - 1]) { continue; }
					FOrder O; if (!Message(Whom, i, To, O)) { continue; }
					Out.Add(O); if (Told(Whom, To, End, Out)) { return true; } Out.Pop();
				}
				return false;
			}
			/** "Hood, stand down", "stand down, Klingon", "you stand down": bTheirs, and then no part of it is an order to ourselves. */
			bool Address(int32 From, TArray<FOrder>& Out, bool& bTheirs)
			{
				const int32 n = W.Num(); bTheirs = false; UShipConductComponent* const Line = SlonkCorner::Channel(Us); UShipConductComponent* C = nullptr;
				// What stands between one breath and the next, without what is only said for the sake of it.
				TArray<FIntPoint> Parts; for (int32 i = From, To; i < n; i = To) { bool bIdle = true; for (To = i; To < n; ) { bIdle &= Among(W[To], Filler) || Among(W[To], Interjections); if (Breath[To++]) { break; } } if (!bIdle) { Parts.Add(FIntPoint(i, To)); } }
				if (Parts.Num() == 0) { return false; }
				// (These are aboard as well: what she can make nothing of may be for ours.)
				auto Soft = [](const FString& Who) { return Among(Who, TEXT("captain|commander|sir")); };
				auto Theirs = [&](FIntPoint P)
				{
					// ("Well Klingon, ...": but "All ..." may be the beginning of a name.)
					if (!IsOther(P.X, P.Y)) { while (P.X < P.Y - 1 && Among(W[P.X], Interjections)) { ++P.X; } }
					const FString Who = Text(P.X, P.Y); if ((Soft(Who) && !Line) || !IsOther(P.X, P.Y)) { return false; }
					const AActor* A = Named(Key(TArray<FString>(W.GetData() + P.X, P.Y - P.X))); C = A ? Mind(A) : Among(Who, Peoples) ? Line : nullptr;
					if (!A && !Among(Who, Peoples)) { Unknown.Reset(); for (int32 k = P.X; k < P.Y; ++k) { if (!Among(W[k], Filler)) { Unknown += (Unknown.IsEmpty() ? TEXT("") : TEXT(" ")) + AsSaid[k]; } } }
					return true;
				};
				// (A people whose name is a whole sentence may only be cried out about.)
				auto Cried = [&](const FIntPoint& P) { return (P.X == From || Ends[P.X - 1]) && (P.Y == n || Ends[P.Y - 1]) && Among(Text(P.X, P.Y), Peoples) && !Text(P.X, P.Y).EndsWith(TEXT("captain")) && !Text(P.X, P.Y).EndsWith(TEXT("commander")); };
				const FIntPoint First = Parts[0], Last = Parts.Last(); int32 i = First.X, End = n; bool bAll = true, bSoft = false; Cries.Reset(); bAlarm = false;
				if (Parts.Num() > 1) { for (const FIntPoint& P : Parts) { if (Theirs(P)) { const FString Who = Text(P.X, P.Y); if (Cried(P)) { Cries.Add(P); } else if (Among(Who, Hordes) && (P == First || P == Last)) { Cries.Add(P); bAlarm = true; } else if (Soft(Who)) { bSoft = true; } else { bAll = false; } bTheirs = true; } } }
				// ("You heard the order" is for ours, and so it is with a name of theirs behind it, or "do it". With nobody on the channel there is nobody else to have heard it.)
				auto Heard = [&](int32 At)
				{
					if (At + 1 >= n || W[At + 1] != TEXT("heard")) { return false; } if (!Line) { return true; }
					for (int32 To = n; To > At; --To) { FOrder It; if (!One(At, To, It) || !It.Is(TEXT("dock.insist"))) { continue; } int32 k = To; while (k < n && Idle(k)) { ++k; } if (k == n || (One(k, n, It) && It.Is(TEXT("dock.insist")))) { return true; } }
					return false;
				};
				if (const int32 At = Skip(First.X, n - 1); !bTheirs && (W[At] != TEXT("you") || Heard(At))) { return false; }
				// Who is called first, or last. (Whoever is called in the middle of it: who can say what of it is for whom?)
				if (bTheirs) { C = nullptr; if (Theirs(First)) { i = First.Y; } else if (Theirs(Last)) { End = Last.X; } else { i = n; } } else { C = Line; }
				if (C && i < End && Told(*C, i, End, Out)) { bTheirs = true; return true; }
				Out.Reset(); if (bTheirs && bAll) { bTheirs = false; bCried = true; bGuarded |= bSoft; } else { bTheirs = true; Cries.Reset(); bAlarm = false; }
				return false;
			}
			/** To hold fire does not wait till the rest has been made out: it is heard after a stop, or after who was called, and whatever
			 *  is said behind it. */
			bool Cease(int32 From, TArray<FOrder>& Out, bool bTheirs)
			{
				Out.Reset(); const int32 n = W.Num();
				for (int32 i = From; i < n; ++i)
				{
					// ("The cease fire" is something else, and so is "no cease fire"; "I said" it is one thing, and "who said" it another. What
					// is said to somebody else is theirs.)
					auto Leads = [&](int32 k)
					{
						if (!Idle(k) || Among(W[k], TEXT("the|a|an|our"))) { return false; }
						if (W[k] == TEXT("no")) { return !Among(W[k + 1], TEXT("cease|ceasefire")) || (k > 0 && W[k - 1] == TEXT("no")); }
						if (!Among(W[k], TEXT("said|say"))) { return true; }
						while (--k >= 0 && Among(W[k], TEXT("just|already|have|only|now"))) {} return k >= 0 && W[k] == TEXT("i");
					};
					if (i > From && !Ends[i - 1] && (bTheirs || !(Stop[i - 1] || Leads(i - 1)))) { continue; }
					int32 End = i + 1; while (End < n && !Ends[End - 1]) { ++End; }
					if (Asks[End - 1]) { continue; }
					for (int32 To = FMath::Min(End, i + 16); To > i; --To)
					{
						if (To < End && !Stop[To - 1] && !Idle(To) && !Among(W[To], TEXT("until|till|unless|if|when|while|for|before|after|as"))) { continue; }
						FOrder O; if (!One(i, To, O) || !O.Is(TEXT("weapons.cease"))) { continue; }
						Out.Add(O); for (int32 k = From; k < n; ++k) { bRest |= (k < i || k >= To) && !Idle(k); } return true;
					}
				}
				return false;
			}
			/** What lays us open. */
			static bool Lowers(const FOrder& O) { return O.Is(TEXT("alert.green")) || O.Is(TEXT("shields.down")); }
			static bool Fires(const FOrder& O) { return O.Is(TEXT("weapons.phasers")) || O.Is(TEXT("weapons.torpedo")); }
			/** What takes us out of a fight, or out of sight: a thing that the other side is told to do as well. */
			static bool Leaves(const FOrder& O) { return O.Is(TEXT("helm.away")) || O.Is(TEXT("helm.screen")); }
			/** It is said of us: "get us out of here", "between our ship and her", "let's run". */
			bool OfUs(int32 i, int32 End) const { return Has(TEXT("us"), i, End) || Has(TEXT("our"), i, End) || Has(TEXT("lets"), i, End); }
			/** "Close to ...", "shorten the range to ...". */
			bool IsNearer(int32 First) const { return First < W.Num() && Among(W[First], TEXT("close|reduce|cut|shorten")); }
			/** Said to our own people, who are named before it or after it, in the same sentence: "security, fall back", "take cover, everyone". */
			bool ForOurs(int32 First, int32 End) const
			{
				static const TCHAR* const Ours = TEXT("security|crew|hands|everyone|everybody|team|teams|party|people|men");
				bool bNew = false; int32 k = First - 1; for (; k >= 0; --k) { bNew |= Ends[k]; if (!Among(W[k], Filler) && !Among(W[k], TEXT("to|that"))) { break; } }
				if (k >= 0 && Among(W[k], Ours))
				{
					// ("Security! Fall back!": a call that is a sentence of its own is still to whom it is said. But "battle stations, all hands!" is an order to them, and the next one is ours.)
					bool bCall = true; for (int32 j = k; bNew && j >= 0 && (j == k || !Ends[j]); --j) { bCall &= Among(W[j], Ours) || Among(W[j], Filler) || Among(W[j], TEXT("all|to|attention|bridge|captain")); }
					if (bCall) { return true; }
				}
				for (k = End - 1; k > First && Among(W[k], Filler); --k) {} if (k > First && Among(W[k], Ours)) { return true; }
				if (End >= W.Num() || Ends[End - 1]) { return false; }
				bool bTheirs = false; for (k = End; k < W.Num(); ++k) { if (Among(W[k], Ours)) { bTheirs = true; } else if (!Among(W[k], Filler) && W[k] != TEXT("all")) { return false; } if (Ends[k]) { break; } } return bTheirs;
			}
			/** Fire is held, and it was said how long. */
			static bool IsTill(const FOrder& O) { return O.Is(TEXT("weapons.cease")) && O.A != 0.0; }
			/** "... until she turns. Then ...": not now, but when that has come about. */
			bool IsThen(int32 i) const { return W[i] == TEXT("then") || (W[i] == TEXT("and") && i + 1 < W.Num() && W[i + 1] == TEXT("then")); }
			/** After a stop in it there is something that may be an order: "hold your fire for now, raise the shields". */
			bool Trails(int32 i, int32 End) const { for (bool bAfter = false; i < End; ++i) { if (bAfter && Working().Contains(W[i])) { return true; } bAfter |= Stop[i]; } return false; }
			/** Something said to somebody else. What is said after it may be for them as well: "tell the Hood to stand down and lower shields". */
			static bool Speaks(const FOrder& O) { return O.Is(TEXT("hail.say")) || O.Is(TEXT("company.order")) || O.Is(TEXT("company.ask")) || O.Is(TEXT("dark.accuse")) || O.Is(TEXT("dark.prove")); }
			bool ForThem(const FOrder& O, int32 i, int32 End, const TArray<FOrder>& Out) const
			{
				// ("Tell the Hood to break off and withdraw": she is to. But "tell the Hood to break off. Evasive!" is for our own helm.)
				if (Leaves(O) || O.Is(TEXT("helm.evade")))
				{
					// (In a sentence of its own it may still be for the other side to withdraw, but not for a friend. And after "hail them" only that is for them.)
					const bool bAway = O.Is(TEXT("helm.away")), bFoes = Out.ContainsByPredicate([](const FOrder& X) { return Speaks(X) && !X.Is(TEXT("company.order")) && !X.Is(TEXT("company.ask")); });
					if (Out.Num() == 0 || OfUs(i, End) || (Ends[i - 1] && !(bAway && bFoes))) { return false; }
					return Out.ContainsByPredicate(&Speaks) || (bAway && Out.Last().Is(TEXT("hail.open")) && !Ends[i - 1] && !Among(W[i], TEXT("and|then")));
				}
				if (Out.Num() == 0 || !(Lowers(O) || Fires(O)) || !(Out.Last().Is(TEXT("hail.open")) || Out.ContainsByPredicate(&Speaks))) { return false; }
				// (After "hail her" nothing is for her that speaks of an alert: that is how it is said aboard.)
				const TCHAR* const Clear = Out.ContainsByPredicate(&Speaks) ? TEXT("our") : TEXT("our|alert|stations|quarters|condition");
				for (int32 k = i; k < End; ++k) { if (!Fires(O) && Among(W[k], Clear)) { return false; } } return true;
			}
			/** All of it is understood. But no shot is fired and no guard let down when it may have been said to somebody else. */
			bool Stands(const TArray<FOrder>& Out)
			{
				auto Risky = [](const FOrder& O) { return Lowers(O) || Fires(O); };
				if (Out.Num() == 0 || (bCried && Out.ContainsByPredicate(&Lowers)) || (bGuarded && Out.ContainsByPredicate(Risky)) || (bByAsking && Out.ContainsByPredicate(&Fires))) { return false; }
				// (Nor do we run for it when it was the other side that was to: "will you withdraw?", "Captain, break off", "stand down and withdraw".)
				if (!OfUs(0, W.Num()) && Out.ContainsByPredicate(&Leaves))
				{
					const bool bAway = Out.ContainsByPredicate([](const FOrder& O) { return O.Is(TEXT("helm.away")); });
					if (bGuarded || (bAway && (Out.ContainsByPredicate(&Lowers) || (bByAsking && !Has(TEXT("her"), 0, W.Num()) && !Has(TEXT("them"), 0, W.Num())) || (Strange.Num() > 0 && SlonkCorner::Channel(Us))))) { return false; }
				}
				if (bAlarm && Out.ContainsByPredicate([](const FOrder& O) { return !O.Is(TEXT("alert.red")) && !O.Is(TEXT("alert.yellow")) && !O.Is(TEXT("shields.up")); })) { return false; }
				if (Strange.Num() > 0 && Out.ContainsByPredicate(Risky)) { if (const int32 k = Strange[0]; !Among(W[k], Peoples) && !Among(W[k], Departments) && !Among(W[k], TEXT("room|bay"))) { Unknown = AsSaid[k]; } return false; }
				return true;
			}
			bool Go(int32 i, TArray<FOrder>& Out, EOpen How = EOpen::No)
			{
				if (i >= W.Num()) { return Stands(Out); }
				AActor* const Was = Lately; const bool bWasLost = bLost;
				if (Out.Num() > 8) { return false; }
				// (Nobody who has just had fire held has shots fired in the same breath: "Hold your fire until they shoot. Then fire at will.")
				const bool bHeld = Out.ContainsByPredicate([](const FOrder& O) { return O.Is(TEXT("weapons.cease")); }), bTill = Out.ContainsByPredicate(&IsTill); if (bTill && IsThen(i)) { return false; }
				// "Fire phasers and torpedoes": both, and at the same.
				if (!bHeld && Out.Num() > 0 && Fires(Out.Last()) && !Ends[i - 1])
				{
					static const TArray<FPhrase> Torpedoes = Phrases(TEXT("[photon] torpedoes|torpedo|photons at|on [<hers>] <part>; [photon] torpedoes|torpedo|photons [at|on <foe>]")), Phasers = Phrases(TEXT("phasers at|on [<hers>] <part>; phasers [at|on <foe>]"));
					const bool bPhasers = Out.Last().Is(TEXT("weapons.phasers"));
					for (int32 End = W.Num(); End > i; --End)
					{
						FFound F; if ((End < W.Num() && !Stop[End - 1]) || !Whole(bPhasers ? Torpedoes : Phasers, i, End, F)) { continue; }
						// (With one of them for this ship and the other for that, by what was locked on before, it is asked again.)
						const FOrder First = Out.Last(); if (F.bOf && First.Of.IsValid() && First.Of.Get() != F.Of) { continue; }
						if (F.bOf) { Out.Last().Of = F.Of; } if (F.bA && First.A == 0.0) { Out.Last().A = F.A; Out.Last().B = F.B; }
						FOrder Too(bPhasers ? TEXT("weapons.torpedo") : TEXT("weapons.phasers"), F.bOf ? F.Of : First.Of.Get(), F.bA ? F.A : First.A, F.bA ? F.B : First.B); Out.Add(Too); if (Too.Of.IsValid()) { Lately = Too.Of.Get(); bLost = false; } if (Go(End, Out)) { return true; }
						Out.Pop(); Out.Last() = First; Lately = Was; bLost = bWasLost;
					}
				}
				for (int32 End = W.Num(); End > i; --End)
				{
					if (End < W.Num() && !Stop[End - 1]) { continue; }
					FOrder O; if (!One(i, End, O) || (bHeld && Fires(O)) || (bTill && Lowers(O)) || ForThem(O, i, End, Out)) { continue; }
					// ("Take cover, and hold at 500 kilometres": from what we are to hide behind.)
					if (O.Is(TEXT("helm.range")) && Out.Num() > 0 && Out.Last().Is(TEXT("helm.screen")) && !IsNearer(Skip(i, End)) && !Has(TEXT("from"), i, End) && !Has(TEXT("of"), i, End) && !Has(TEXT("with"), i, End)) { O.Of = Out.Last().Of; }
					Out.Add(O); if (O.Of.IsValid()) { Lately = O.Of.Get(); bLost = false; }
					// ("Next target. Fire on her": on that one.)
					else if (O.Is(TEXT("target.next")) || (O.Is(TEXT("target.nearest")) && !IsBareLock(O)))
					{
						Lately = Aimed(Out).On; bLost = Lately == nullptr;
						// With more to come it is that one, whatever becomes of the orders before it.
						if (End < W.Num()) { Out.Last().Of = Lately; }
					}
					else if (TakesBack(O) && Out.Num() > 1) { bLost |= Lately != nullptr; Lately = nullptr; }
					if (Go(End, Out)) { bRest |= IsTill(O) && Trails(i, End); return true; }
					Out.Pop(); Lately = Was; bLost = bWasLost;
				}
				for (const FOn& On : Called(i, How)) { if (On.bStrange) { Strange.Add(On.To - 1); } const bool bWent = Go(On.To, Out, On.How); if (On.bStrange) { Strange.Pop(); } if (bWent) { return true; } }
				return false;
			}
			bool Read(TArray<FOrder>& Out)
			{
				const bool bRead = ReadIt(Out); bool bAnswered = false; Out.RemoveAll([&bAnswered](const FOrder& O) { const bool bIs = O.Is(TEXT("popup.answer")), bTwice = bIs && bAnswered; bAnswered |= bIs; return bTwice; });
				// ("Raise the shields, that's an order": it is, and nothing more. It answers what the helm has asked only when it is said first, and then once; and the same
				// order given again is the answer by itself.)
				if (Out.Num() > 1)
				{
					auto Insists = [](const FOrder& O) { return O.Is(TEXT("dock.insist")); }; TArray<FOrder> Rest = Out; Rest.RemoveAll(Insists);
					if (Rest.Num() == 0 || (Insists(Out[0]) && Us.DockPilot && Us.DockPilot->IsAsked() && !Rest.ContainsByPredicate([](const FOrder& O) { return O.Is(TEXT("helm.impulse")); }))) { const FOrder First = Out[0]; Rest.Insert(First, 0); } Out = Rest;
				}
				for (FOrder& O : Out) { if (O.Is(TEXT("helm.belay"))) { O.B = O.A == 0.0 ? 1.0 : 0.0; } if (IsTill(O) || O.Is(TEXT("helm.belay"))) { O.A = 0.0; } }
				// (The beams stay on what is aimed at now, and a torpedo on what was aimed at when it left. At two parts of her, it goes first.)
				for (int32 i = 1; i < Out.Num(); ++i) { const FOrder &One = Out[i - 1], &Two = Out[i]; if (One.Is(TEXT("weapons.phasers")) && Two.Is(TEXT("weapons.torpedo")) && One.A > 0.0 && Two.A > 0.0 && (One.A != Two.A || One.B != Two.B) && One.Of == Two.Of) { Out.Swap(i - 1, i); } }
				return bRead;
			}
			bool ReadIt(TArray<FOrder>& Out)
			{
				Out.Reset(); if (W.Num() == 0) { return false; }
				// (A long string of stops could be taken apart in a great many ways.)
				int32 From = 0, Stops = 0; for (int32 i = 0; i < Stop.Num(); ++i) { Stops += Stop[i] ? 1 : 0; }
				const bool bShort = Stops <= 8 && W.Num() <= 40; bool bTheirs = false;
				// "Could you raise the shields?" is an order, and no other question is.
				if (W.Num() > 2 && Among(W[0], TEXT("can|could|would|will")) && W[1] == TEXT("you")) { From = 2; bQuestion = false; bByAsking = true; }
				if (W.Num() > 4 && W[0] == TEXT("i") && Among(W[1], TEXT("want|need")) && W[2] == TEXT("you") && W[3] == TEXT("to")) { From = 4; }
				// ("Will you stand down?" is asked of whoever is on the channel. With nobody there it is anybody's guess.)
				if (From > 0)
				{
					UShipConductComponent* const Line = SlonkCorner::Channel(Us); if (Line && bShort && Told(*Line, From, W.Num(), Out))
					{
						// ("I want you to hold your fire": whoever that was for, nobody shoots.)
						FOrder O; if (One(From, W.Num(), O) && O.Is(TEXT("weapons.cease"))) { Out.Add(O); } return true;
					}
					Out.Reset(); if (Text(From, W.Num()) == TEXT("stand down")) { return false; }
					bGuarded = Line != nullptr;
				}
				// "What are our orders?" is asked of the board, and "who goes?": the only questions that it answers.
				if (bQuestion && bShort && From == 0)
				{
					int32 i = 0; while (i < W.Num() - 1 && (IsOneOfUs(i) || Among(W[i], Filler) || Among(W[i], Interjections))) { ++i; } FOrder O;
					if (One(i, W.Num(), O)) { for (const TCHAR* X : { TEXT("mission.brief"), TEXT("mission.options"), TEXT("mission.who"), TEXT("mission.others"), TEXT("mission.messages") }) { if (O.Is(X)) { Out.Add(O); return true; } } }
				}
				if (!bQuestion && bShort)
				{
					if (Address(From, Out, bTheirs)) { return true; }
					if (!bTheirs) { Sofar = &Out; if (Go(From, Out)) { return !TakenBack(Out); } }
				}
				Sofar = nullptr; return Cease(From, Out, bTheirs);
			}
			/** "Fire! Belay that!": nothing that was said before it is done. True if nothing is left to do. */
			bool TakenBack(TArray<FOrder>& Out)
			{
				const int32 k = Out.FindLastByPredicate(&TakesBack); if (k < 1) { return false; }
				Out.RemoveAt(0, k + 1); bBelayed = Out.Num() == 0; if (bBelayed) { bRest = false; } return bBelayed;
			}
		};
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// For the ear: everything that may be said
	// ---------------------------------------------------------------------------------------------------------------------

	/** A name as it is said: "Contact 2" is "contact two", "D7" is "d seven", "HD 4628" is "h d four six two eight". */
	static FString Aloud(const FString& Name)
	{
		static const TCHAR* const Digits[] = { TEXT("zero"), TEXT("one"), TEXT("two"), TEXT("three"), TEXT("four"), TEXT("five"), TEXT("six"), TEXT("seven"), TEXT("eight"), TEXT("nine") };
		static const TCHAR* const Teens[] = { TEXT("ten"), TEXT("eleven"), TEXT("twelve"), TEXT("thirteen"), TEXT("fourteen"), TEXT("fifteen"), TEXT("sixteen"), TEXT("seventeen"), TEXT("eighteen"), TEXT("nineteen") };
		static const TCHAR* const Tens[] = { TEXT("twenty"), TEXT("thirty"), TEXT("forty"), TEXT("fifty"), TEXT("sixty"), TEXT("seventy"), TEXT("eighty"), TEXT("ninety") };
		FString S; auto Add = [&S](const FString& X) { S += (S.IsEmpty() ? TEXT("") : TEXT(" ")) + X; };
		for (int32 i = 0; i < Name.Len();)
		{
			int32 To = i;
			if (FChar::IsDigit(Name[i]))
			{
				while (To < Name.Len() && FChar::IsDigit(Name[To])) { ++To; } const int32 N = FCString::Atoi(*Name.Mid(i, To - i));
				if (To - i == 2 && N >= 10) { if (N < 20) { Add(Teens[N - 10]); } else { Add(Tens[N / 10 - 2]); if (N % 10) { Add(Digits[N % 10]); } } } else { for (int32 k = i; k < To; ++k) { Add(Digits[Name[k] - TEXT('0')]); } }
			}
			else if (FChar::IsAlpha(Name[i]))
			{
				while (To < Name.Len() && (FChar::IsAlpha(Name[To]) || Name[To] == TEXT('\'') || Name[To] == TCHAR(0x2019))) { ++To; }
				const FString X = Name.Mid(i, To - i).Replace(TEXT("\x2019"), TEXT("'"));
				// (Capitals, and few of them, are said one by one.)
				if (X.Len() > 1 && X.Len() <= 4 && X.Equals(X.ToUpper(), ESearchCase::CaseSensitive)) { for (TCHAR C : X) { if (FChar::IsAlpha(C)) { Add(FString::Chr(FChar::ToLower(C))); } } } else { Add(X.ToLower()); }
			}
			else { ++To; }
			i = To;
		}
		return S;
	}

	/** Puts together what may be said, from the same phrases that are read. */
	struct FSpeaker
	{
		using FPhrase = Heard::FPhrase; using FNode = Heard::FNode;
		SlonkEar::FSayings& S; const FAround& Around; TSet<int32> Mannered;

		static TArray<FString> Split(const TCHAR* Of) { TArray<FString> Out; FString(Of).ParseIntoArray(Out, TEXT("|")); return Out; }
		/** One or several words of ours, which leave out what stands above the line. */
		void Words(int32 F, int32 T, const FString& W)
		{
			static const TMap<FString, FString> Said = { { TEXT("dont"), TEXT("don't") }, { TEXT("lets"), TEXT("let's") }, { TEXT("shes"), TEXT("she's") }, { TEXT("were"), TEXT("we're") }, { TEXT("well"), TEXT("we'll") }, { TEXT("weve"), TEXT("we've") }, { TEXT("youre"), TEXT("you're") }, { TEXT("its"), TEXT("it's") }, { TEXT("1"), TEXT("one") }, { TEXT("2"), TEXT("two") }, { TEXT("3"), TEXT("three") } };
			TArray<FString> All; W.ParseIntoArrayWS(All); for (int32 i = 0, At = F; i < All.Num(); ++i) { const int32 Next = i == All.Num() - 1 ? T : S.State(); if (const FString* As = Said.Find(All[i])) { S.Say(At, Next, *As, All[i]); } else { S.Say(At, Next, All[i]); } At = Next; }
		}
		void Any(int32 F, int32 T, const TCHAR* Of) { for (const FString& W : Split(Of)) { Words(F, T, W); } }
		/** What is only manners may stand here, as often as anybody likes. */
		/** ("Then" comes before an order and not in the middle of one: "stop then" was a scan that was to be stopped.) */
		void Manners(int32 At, bool bWithin = false) { bool bHad = false; Mannered.Add(At, &bHad); if (!bHad) { const int32 M = S.State(); S.Pass(At, M, 1.5f); Any(M, At, bWithin ? TEXT("please|now|just|and") : TEXT("please|now|just|and|then")); } }

		void Digit(int32 F, int32 T) { Any(F, T, TEXT("zero|one|two|three|four|five|six|seven|eight|nine|niner|oh")); }
		void Over(int32 F, int32 T) { Any(F, T, TEXT("ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen")); const int32 M = S.State(); Any(F, M, TEXT("twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety")); S.Pass(M, T); Any(M, T, TEXT("one|two|three|four|five|six|seven|eight|nine")); }
		void Number(int32 F, int32 T)
		{
			// "Six", "six point five", "twenty five"; "two one three"; "two seventy"; "two hundred and ten".
			const int32 M = S.State(), P = S.State(), Q = S.State(), D = S.State(), E = S.State(), H = S.State();
			Digit(F, D); Over(F, M); S.Pass(D, M); S.Pass(M, T); S.Say(M, P, TEXT("point")); Digit(P, Q); S.Pass(Q, T); Digit(Q, T);
			Digit(D, E); S.Pass(E, T); Digit(E, T); Over(D, T);
			S.Say(D, H, TEXT("hundred")); S.Pass(H, T); S.Say(H, H, TEXT("and")); Digit(H, T); Over(H, T);
		}
		void Heading(int32 F, int32 T, bool bMark)
		{
			const int32 M = S.State(), D = S.State(), K = S.State(), N = S.State(); Number(F, M); S.Pass(M, D); S.Say(M, D, TEXT("degrees")); if (!bMark) { S.Pass(D, T); }
			S.Say(D, K, TEXT("mark")); S.Pass(K, N); S.Say(K, N, TEXT("minus")); Number(N, T);
		}
		static FString Untitled(const FString& N) { for (const TCHAR* Of : { TEXT("USS "), TEXT("SS "), TEXT("ISS "), TEXT("IKS ") }) { if (N.StartsWith(Of, ESearchCase::CaseSensitive)) { return N.Mid(FCString::Strlen(Of)); } } return N; }
		void Things(int32 F, int32 T)
		{
			for (const FString& N : Around.Things)
			{
				const FString As = Aloud(N); S.Say(F, T, As, N); if (As.Contains(TEXT("'"))) { S.Say(F, T, As.Replace(TEXT("'"), TEXT("")), N); }
				// ("USS Hood" is the Hood as well.)
				if (const FString Bare = Untitled(N); Bare != N) { S.Say(F, T, Aloud(Bare), N); }
			}
			// (Somebody by name before somebody by any other word, when it may have been either.)
			const int32 P = S.State(); S.Pass(F, P, 4.f); Any(P, T, TEXT("her|them|him|it|that|target|ship|that ship|this ship|that vessel|contact|enemy|enemy ship|hostile|station|starbase|spacedock|planet|moon|star|sun|nebula|nearest station|nearest starbase|nearest planet|nearest moon|nearest star|nearest ship|that moon|that planet|that station"));
			// (What sort of ship she is, is said with a word before it.)
			const int32 M = S.State(); Any(P, M, TEXT("the|that|this")); Any(M, T, Heard::Sorts);
		}
		void Slot(const FString& Of, int32 F, int32 T)
		{
			auto Is = [&Of](const TCHAR* X) { return Of == X; };
			if (Is(TEXT("thing")) || Is(TEXT("foe")) || Is(TEXT("whom"))) { Things(F, T); }
			else if (Is(TEXT("find"))) { Any(F, T, TEXT("it|that|probe|that probe|lost probe|wreck|that wreck|rock|that rock|reading|that reading")); for (const FString& N : Around.Things) { S.Say(F, T, Aloud(N), N); } }
			else if (Is(TEXT("n"))) { Number(F, T); }
			else if (Is(TEXT("others"))) { Any(F, T, TEXT("her|them|him|it|enemy|enemies|enemy ships|attackers|klingons|romulans|orions")); }
			// (By name only where she is aimed at. To fire at her engines she has been spoken of, or is locked on.)
			else if (Is(TEXT("whose")) || Is(TEXT("hers")))
			{
				Any(F, T, TEXT("her|their|his|its|that ship's|the enemy's|enemy")); if (Is(TEXT("whose"))) { for (const TCHAR* N : { TEXT("Klingon's"), TEXT("Romulan's"), TEXT("Orion's") }) { S.Say(F, T, FString(N).ToLower(), N); } }
				if (Is(TEXT("whose"))) { for (const FString& N : Around.Things) { S.Say(F, T, Aloud(N) + TEXT("'s"), N + TEXT("'s")); if (const FString Bare = Untitled(N); Bare != N) { S.Say(F, T, Aloud(Bare) + TEXT("'s"), N + TEXT("'s")); } } }
			}
			else if (Is(TEXT("part")))
			{
				const int32 M = S.State(); S.Pass(F, M); for (int32 k = 1; k < (int32)SlonkSectors::EWhere::Count; ++k) { Any(F, M, SlonkSectors::WhereWords((SlonkSectors::EWhere)k)); }
				for (int32 k = 0; k < (int32)SlonkSectors::EPart::Count; ++k) { Any(M, T, SlonkSectors::PartWords((SlonkSectors::EPart)k)); }
			}
			else if (Is(TEXT("heading")) || Is(TEXT("mark"))) { Heading(F, T, Is(TEXT("mark"))); }
			else if (Is(TEXT("share"))) { for (const auto& X : Heard::Shares) { Words(F, T, X.Words); } const int32 P = S.State(); Number(F, P); S.Say(P, T, TEXT("percent")); }
			else if (Is(TEXT("side"))) { for (const TCHAR* X : Heard::Sides) { Any(F, T, X); } }
			else if (Is(TEXT("place"))) { for (const auto& X : Heard::Places) { Any(F, T, X.Words); } }
			else if (Is(TEXT("range")))
			{
				// "Ten kilometers", "two thousand meters", "half a kilometer".
				const int32 N = S.State(), K = S.State(); Number(F, N); S.Say(N, K, TEXT("thousand")); S.Say(F, K, TEXT("thousand")); Any(N, T, TEXT("kilometers|kilometer|meters|klicks")); Any(K, T, TEXT("kilometers|meters")); Any(F, T, TEXT("half kilometer|kilometer"));
				const int32 M = S.State(), H = S.State(); Number(K, M); S.Say(M, T, TEXT("meters")); S.Say(N, H, TEXT("and a half")); S.Say(H, T, TEXT("kilometers"));
			}
			else if (Is(TEXT("sys")) || Is(TEXT("from"))) { for (const TCHAR* X : Heard::Systems) { Any(F, T, X); } }
			else if (Is(TEXT("tab"))) { for (int32 k = 0; k < (int32)ECornerTab::Count; ++k) { Any(F, T, SlonkCorner::TabWords((ECornerTab)k)); } }
			else if (Is(TEXT("panel"))) { for (int32 k = 0; k < (int32)EBridgePanel::Count; ++k) { Any(F, T, SlonkPanels::Words((EBridgePanel)k)); } }
			else if (Is(TEXT("half"))) { Any(F, T, TEXT("port|starboard|left|right")); }
			else if (Is(TEXT("nth"))) { Any(F, T, TEXT("one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve")); }
			else if (Is(TEXT("ord"))) { Any(F, T, TEXT("last|first|second|third|fourth|fifth|sixth|seventh|eighth|ninth|tenth|eleventh|twelfth")); }
			else if (Is(TEXT("page"))) { for (const TCHAR* X : Heard::MissionPages) { Any(F, T, X); } }
			else if (Is(TEXT("answer"))) { for (const FString& X : Around.Answers) { S.Say(F, T, X.ToLower()); } }
			else if (Is(TEXT("crewman")))
			{
				const int32 By = S.State(); S.Pass(F, By); Any(F, By, TEXT("mister|miss|lieutenant|commander|ensign|doctor|chief|crewman"));
				for (const FString& N : Around.Party.Num() > 0 ? Around.Party : Around.Crew) { const FString As = Aloud(N); S.Say(By, T, As, N); if (As.Contains(TEXT("'"))) { S.Say(By, T, As.Replace(TEXT("'"), TEXT("")), N); } }
			}
			else if (Is(TEXT("board"))) { for (int32 k = 0; k < NumBoards(); ++k) { Any(F, T, BoardWords(k)); } }
			// (Till when, or what else will happen. It may be anything, and these are what the ear knows of it.)
			else if (Is(TEXT("all"))) { Any(F, T, TEXT("i say so|i say otherwise|i give the word|i give the order|further orders|further notice|my mark|my order|my signal|my command|they fire|she fires|they fire first|she fires first|they shoot|we are clear|we know more|we will fire|we open fire|we will destroy you|be destroyed|else")); }
			else { checkf(false, TEXT("No such thing to say: <%s>"), *Of); }
		}
		void Phrase(const FPhrase& P, int32 F, int32 T, bool bWithin = false)
		{
			if (P.Num() == 0) { S.Pass(F, T); return; }
			for (int32 i = 0, At = F; i < P.Num(); ++i)
			{
				const FNode& N = P[i]; const int32 Next = i == P.Num() - 1 ? T : S.State(); Manners(At, bWithin || i > 0);
				if (N.Maybe.Num() > 0) { const int32 In = S.State(); S.Pass(At, In); Phrase(N.Maybe, In, Next, bWithin || i > 0); S.Pass(At, Next); }
				else
				{
					// ("The" is before something, or it was not "the".)
					const int32 It = S.State(); S.Pass(At, It); Any(At, It, TEXT("the|a|our|us"));
					if (!N.Slot.IsEmpty()) { Slot(N.Slot, It, Next); } else { for (const TArray<FString>& X : N.Any) { Words(It, Next, FString::Join(X, TEXT(" "))); } }
				}
				At = Next;
			}
		}
		void All(const TArray<FPhrase>& Ways, int32 F, int32 T) { for (const FPhrase& P : Ways) { Phrase(P, F, T); } }
		/** One of ours is called: by post, by name or by rank and name. */
		void Calls(int32 F, int32 T)
		{
			Any(F, T, Heard::Departments); Any(F, T, TEXT("sir|everyone|everybody|lieutenant|commander|ensign|doctor|chief|mister|captain"));
			const int32 By = S.State(); Any(F, By, TEXT("mister|miss|lieutenant|commander|ensign|doctor|chief|yeoman|crewman"));
			for (const FString& N : Around.Crew) { const FString As = Aloud(N); for (const int32 At : { F, By }) { S.Say(At, T, As, N); if (As.Contains(TEXT("'"))) { S.Say(At, T, As.Replace(TEXT("'"), TEXT("")), N); } } }
			Any(By, T, TEXT("kirk|spock|mccoy|scott|sulu|uhura|chekov|riker|data|worf|troi|crusher|laforge"));
		}
		void Turns(int32 F, int32 T)
		{
			// "Come to port", "twenty degrees to port", "port ten degrees", "hard to port", "a little up".
			const int32 V = S.State(), M = S.State(), D = S.State(), W = S.State(), N = S.State(), E = S.State(); const TCHAR* const Way = TEXT("port|to port|starboard|to starboard|left|to the left|right|to the right|up|down");
			Any(F, V, TEXT("come|turn|go|bring|swing|veer|bank|steer|pitch|ease")); Manners(V); Any(V, V, TEXT("her|the ship|round|around|the bow|the nose")); S.Pass(F, D); S.Pass(V, D);
			Number(D, M); S.Pass(M, W); S.Say(M, W, TEXT("degrees")); Any(D, W, TEXT("hard|hard over|little|bit|touch|a little|a bit|a touch")); Any(W, W, TEXT("more|further")); Any(W, T, Way);
			Any(D, N, Way); S.Pass(N, E); S.Say(N, E, TEXT("by")); const int32 Q = S.State(); Number(E, Q); S.Pass(Q, T); S.Say(Q, T, TEXT("degrees")); Any(N, T, TEXT("a little|a bit|hard|slightly"));
			S.Pass(S.State(), T); Any(V, T, Way); Any(F, T, TEXT("port|starboard|to port|to starboard"));
		}

		void Go()
		{
			enum : int32 { First = SlonkEar::FSayings::First, Last = SlonkEar::FSayings::Last };
			const int32 Top = S.State(), Order = S.State(), Done = S.State(); S.Pass(First, Top); S.Pass(Top, Order); S.Opens(Top); S.Opens(Order); S.Opens(Done);
			// (With another order straight behind it, unless the two are as likely to have been one.)
			S.Pass(Done, Top, 3.f); S.Pass(Done, Last); Manners(Order);
			Calls(Top, Top); Calls(Done, Done); Any(Top, Top, TEXT("right|all right|very well|good|yes|aye|okay|very good|excellent|understood|thank you|good work|well done")); Any(Done, Done, TEXT("please|now|immediately|at once|right away|quickly|thank you"));
			for (const TCHAR* Asks : { TEXT("could you"), TEXT("can you"), TEXT("would you"), TEXT("will you"), TEXT("i want you to") }) { S.Say(Top, Order, Asks, FString(Asks) + TEXT("~")); }
			// (With nothing of the kind listed, nobody says what can be done with it.)
			// (Nor is anything listened for that is of a board, or of somebody reading, when there is none. What goes with an option may be said in
			// the same breath with it.)
			const uint32 Is = Around.Is | (Around.Is & When::Board ? (uint32)(When::Chosen | When::Fresh) : 0u);
			for (const Heard::FRule& R : Heard::Rules()) { if (R.Fits(Is) && (Around.bFinds || !R.Id.ToString().StartsWith(TEXT("reading.")))) { All(R.Ways, Order, Done); } }
			Turns(Order, Done); static const TArray<FPhrase> Both = Heard::Phrases(TEXT("fire phasers torpedoes [at|on <foe>]; fire phasers torpedoes at|on [<hers>] <part>")); All(Both, Order, Done);
			// Somebody is told something, or is to do something.
			const int32 Told = S.State(), Whom = S.State(), What = S.State(); Any(Order, Told, TEXT("tell|ask|order|signal|inform|warn|advise|instruct")); Manners(Told); { const int32 It = S.State(); S.Pass(Told, It); Any(Told, It, TEXT("the|our")); Things(It, Whom); } Any(Told, Whom, TEXT("klingons|romulans|orions|their captain|her captain")); S.Pass(Whom, What); Any(Whom, What, TEXT("to|that"));
			const int32 Us = S.State(); Calls(Told, Us); S.Say(Us, Order, TEXT("to"), TEXT("to~"));
			for (const Heard::FWordsTo& X : Heard::ToStrangers()) { All(X.Ways, What, Done); } for (const Heard::FWordsTo& X : Heard::ToFriends()) { All(X.Ways, What, Done); }
			for (const bool b : { true, false }) { All(Heard::ToTraps(b), What, Done); } static const TArray<FPhrase> Join = Heard::Phrases(TEXT("join [forces] [with]; come with|along; fly with; follow; escort")); All(Join, What, Done);
			if (Around.bChannel)
			{
				const int32 Her = S.State(); S.Pass(Order, Her); Any(Order, Her, TEXT("you|you will|you must|you should")); for (const Heard::FWordsTo& X : Heard::ToStrangers()) { All(X.Ways, Her, Done); }
				for (const FString& L : Around.Lines) { S.Say(Order, Done, Aloud(L)); }
			}
			for (const FString& L : Around.Hands) { S.Say(Order, Done, Aloud(L)); }
			// Nothing at all; and what is said on any bridge and is no order, so that it is not taken for the nearest thing to it that is one.
			S.Pass(First, Last);
			for (const TCHAR* X : { TEXT("good morning"), TEXT("good evening"), TEXT("good night"), TEXT("good afternoon"), TEXT("hello"), TEXT("hi there"), TEXT("how are you"), TEXT("what is it"), TEXT("what is that"), TEXT("what was that"), TEXT("where are we"), TEXT("who is that"), TEXT("i see"), TEXT("i know"), TEXT("i don't know"), TEXT("let me see"), TEXT("wait a moment"), TEXT("one moment"), TEXT("you're welcome"), TEXT("excuse me"), TEXT("i'm sorry") }) { const int32 C = S.State(); S.Say(First, C, X, TEXT("~")); S.Pass(C, Last); Calls(C, Last); }
			if (Around.bAsked) { for (const TCHAR* X : { TEXT("yes"), TEXT("aye"), TEXT("affirmative"), TEXT("do it"), TEXT("confirmed"), TEXT("that is correct"), TEXT("correct") }) { S.Say(First, Last, X, TEXT("yes")); } for (const TCHAR* X : { TEXT("no"), TEXT("negative"), TEXT("belay that"), TEXT("never mind"), TEXT("cancel that") }) { S.Say(First, Last, X, TEXT("no")); } }
		}
	};

	uint32 WhenToo = 0;

	uint32 WhenIs(const AStarshipPawn& Us)
	{
		const UGameInstance* GI = Us.GetGameInstance(); const UCrewSpeech* V = GI ? GI->GetSubsystem<UCrewSpeech>() : nullptr; const bool bLeft = V && V->IsHushed(), bCut = V && V->WasCalledOver();
		uint32 N = (V && V->IsReciting()) || bCut ? When::Reads : 0u; if (bLeft) { N |= When::Left; }
		// (A question on the display is over whatever else is on it.)
		if (ULcarsPopup::Up(Us)) { return N | WhenToo | When::Asks; }
		const ULcarsBrowser* B = ULcarsBrowser::Up(Us); if (!B) { return N | WhenToo; } const UMissionPanel* M = Cast<UMissionPanel>(B); N |= When::Page | (M ? M->WhenIs() : 0);
		// (Cut short by an alarm, or a report, it has not been asked yet. The captain who cuts in may be answering.)
		if (bLeft && !bCut) { N &= ~(uint32)When::Put; } return N | WhenToo;
	}

	FAround FAround::Of(AStarshipPawn& Us)
	{
		const UReadingsComponent* const Finds = UReadingsComponent::Of(&Us); FAround A; TSet<FString> Had; auto Add = [&Had](TArray<FString>& To, const FString& X) { bool bHad = false; if (X.Len() > 1) { Had.Add(X, &bHad); if (!bHad) { To.Add(X); } } };
		if (AStarshipHUD* Hud = Us.PlayerHUD())
		{
			// (Who is near before who is far, and no more than anybody could have in mind.)
			TArray<FNavObject> All = Hud->GetNavObjects(true); const FVector Here = Us.GetActorLocation(); All.Sort([&Here](const FNavObject& X, const FNavObject& Y) { return FVector::DistSquared(X.Location, Here) < FVector::DistSquared(Y.Location, Here); });
			for (const FNavObject& O : All) { if (O.Actor && O.Actor != &Us && A.Things.Num() < 120) { Add(A.Things, O.Label); if (const FString Whose = Heard::PeopleOf(Us, O.Actor); !Whose.IsEmpty()) { Add(A.Things, Whose.Left(1).ToUpper() + Whose.Mid(1)); } } }
			// (What is on no chart goes by what it is as well, once that is known.)
			if (Finds && Finds->HasAny()) { A.bFinds = true; for (const TCHAR* X : { TEXT("reading"), TEXT("probe"), TEXT("wreck"), TEXT("rock") }) { if (Finds->ByWord(X)) { Add(A.Things, X); } } for (const FString& X : Finds->Names()) { Add(A.Things, X); } }
			A.Things.Sort();
		}
		Had.Reset();
		if (Us.Systems) { for (const FOfficer& O : Us.Systems->GetOfficers()) { TArray<FString> Its; O.Name.ParseIntoArrayWS(Its); if (Its.Num() > 0) { Add(A.Crew, Its.Last()); } } }
		const UGameInstance* GI = Us.GetGameInstance(); if (const UCrewRosterSubsystem* Crew = GI ? GI->GetSubsystem<UCrewRosterSubsystem>() : nullptr) { for (const FCrewMember& M : Crew->GetRoster()) { if (A.Crew.Num() < 60) { Add(A.Crew, M.LastName); } } }
		// (As it stands in the dock's list, and with a rank or without one.)
		if (const FCrewMember* M = Us.DockPilot && Us.DockPilot->IsInside() && !Us.DockPilot->IsBusy() ? Us.DockPilot->Junior() : nullptr) { const FString Name = M->LastName.IsEmpty() ? M->FirstName : M->LastName; A.Hands = { FString::Printf(TEXT("Let %s take her out"), *Name), FString::Printf(TEXT("Let %s %s take her out"), M->Rank >= ECrewRank::LieutenantJG ? TEXT("Lieutenant") : TEXT("Ensign"), *Name) }; }
		// What is up on the display, and what goes with it.
		A.Is = WhenIs(Us); if (const ULcarsPopup* Ask = ULcarsPopup::Up(Us)) { A.Answers = Ask->Buttons; }
		if (const UMissionPanel* Panel = A.Is & When::Chosen ? UMissionPanel::Up(Us) : nullptr) { if (const UCrewRosterSubsystem* R = ULcarsPanel::SystemFor<UCrewRosterSubsystem>(Us)) { for (int32 Id : Panel->MayGo()) { if (const FCrewMember* M = R->Find(Id)) { A.Party.AddUnique(M->LastName.IsEmpty() ? M->FirstName : M->LastName);
			// (Of two with one name, the first name tells which.)
			for (const FCrewMember& C : R->GetRoster()) { if (C.Id != Id && C.IsAboard() && !M->FirstName.IsEmpty() && C.LastName == M->LastName) { A.Party.AddUnique(M->FirstName + TEXT(" ") + M->LastName); break; } } } } A.Party.Sort(); } }
		if (UShipConductComponent* Line = SlonkCorner::Channel(Us)) { A.bChannel = true; for (int32 h = 0; h < (int32)SlonkMind::EHail::Count; ++h) { A.Lines.Add(SlonkMind::HailText((SlonkMind::EHail)h, Line->GetMind().GetMood())); } }
		return A;
	}

	void Speakable(const FAround& Around, SlonkEar::FSayings& Out) { FSpeaker{ Out, Around }.Go(); Out.Finish(); }

	AActor* Whom(AStarshipPawn& Us, const FString& Words) { Heard::FReader R(Us, Words); return R.W.Num() > 0 ? R.Thing(0, R.W.Num()) : nullptr; }

	bool ReadAll(AStarshipPawn& Us, const FString& Said, TArray<FOrder>& Out, FString* Answer)
	{
		Heard::FReader R(Us, Said); const bool bRead = R.Read(Out);
		if (R.bRest && Answer) { *Answer = TEXT("Say the rest again, Captain?"); }
		if (!bRead) { Out.Reset(); if (Answer) { *Answer = R.bBelayed ? FString(TEXT("Belayed, Captain.")) : !R.Unknown.IsEmpty() ? FString::Printf(TEXT("I know of no \"%s\", Captain. Say again?"), *R.Unknown) : FString(R.bWhich ? TEXT("Which of them, Captain?") : TEXT("Say again, Captain?")); } }
		return bRead;
	}

	bool Read(AStarshipPawn& Us, const FString& Said, FOrder& Out) { TArray<FOrder> All; if (!ReadAll(Us, Said, All) || All.Num() != 1) { return false; } Out = All[0]; return true; }
}
