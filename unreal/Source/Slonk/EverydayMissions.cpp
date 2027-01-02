// Slonk - the everyday missions: their texts and figures (EverydayMissions.h).
//
// {T} is the place, {S} the other ship, {G} the people it is about, {a G} one of them and {Gs} all of them.

#include "EverydayMissions.h"

namespace SlonkEveryday
{
	using S = ECrewSkill; using D = ECrewDepartment;

	namespace
	{
		const TCHAR* None = TEXT("");

		// A way out. Bold: luck has a part in it, whoever goes. Pays: the share of what the mission is worth (and the share there is when it
		// goes badly: a third, unless it is said). Sits: how the people it is about take it, done or not.
		struct FWay
		{
			FMissionOption O;
			FWay(const TCHAR* Text, ECrewSkill Skill, ECrewDepartment Who, float Hard, const TCHAR* Done, const TCHAR* Not) { O.Text = Text; O.Skill = Skill; O.Party = Who; O.Difficulty = Hard; O.SuccessText = Done; O.FailText = Not; }
			FWay& Lived(const TCHAR* Good, const TCHAR* Bad) { O.SuccessTag = Good; O.FailTag = Bad; return *this; }
			FWay& To(int32 Done, int32 Not) { O.NextOnSuccess = Done; O.NextOnFail = Not; return *this; }
			FWay& Bold() { O.bBold = true; return *this; }
			FWay& Pays(float Done) { O.Pays = Done; return *this; }
			FWay& Pays(float Done, float Not) { O.Pays = Done; O.PaysIfNot = Not; return *this; }
			FWay& Sits(float Done, float Not) { O.Theirs = Done; O.TheirsIfNot = Not; return *this; }
			FWay& Hurts(float Risk) { O.Risk = Risk; return *this; }
			FWay& Learns(int32 Science) { O.Science = Science; return *this; }
			FWay& Takes(float Hours) { O.Hours = Hours; return *this; }
			FWay& Or(const TCHAR* Exit) { O.Exit = Exit; return *this; }
			FWay& Lost() { O.bFailEndsMission = true; return *this; }
			FWay& LetGo() { O.bLetGo = true; return *this; }
			FWay& EndsHer() { O.bEndsHer = true; return *this; }
			FWay& Apart() { O.bApart = true; return *this; }
		};
		/** An order, carried as it is given: nobody can do it well or badly. */
		FWay Order(const TCHAR* Text, ECrewDepartment Who, const TCHAR* Done) { FWay W(Text, S::Command, Who, 0.f, Done, Done); W.O.bSure = true; W.O.Pays = 0.f; return W; }

		void Put(FMission& M, const TCHAR* Title, const TCHAR* Text, bool bAtTarget, std::initializer_list<FWay> Ways)
		{
			FMissionStage& St = M.Stages.AddDefaulted_GetRef(); St.Title = Title; St.Text = Text; St.bAtTarget = bAtTarget;
			for (const FWay& W : Ways) { St.Options.Add(W.O); }
		}

		// ---- what is come across on the way ----

		void Anomaly(FMission& M, int32 n)
		{
			M.Standing = 8;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Sensor anomaly");
				M.Brief = TEXT("The science station has something that it cannot classify: a region of space that returns readings it should not. It is close enough to look at.");
				Put(M, TEXT("Readings"), TEXT("The readings are like nothing in the catalogue. Closer, they get stranger."), false,
				{
					FWay(TEXT("Take the ship in for a close scan"), S::Science, D::Science, 72.f, TEXT("The sensors come back with something new under the sun: a paper's worth, and there is an argument already about whose."), TEXT("The ship takes a buffeting, and the sensors come back with noise.")).Bold().Hurts(0.2f).Learns(250).Lived(TEXT("Discovery"), TEXT("Away.Danger")),
					FWay(TEXT("Send a probe, and keep clear"), S::Operations, D::Science, 45.f, TEXT("The probe sends clean data for eleven minutes, and then none. Eleven minutes is a good deal."), TEXT("The probe is lost in the first minute. The data is thin.")).Pays(0.5f).Learns(100).Lived(TEXT("Discovery"), None),
					Order(TEXT("Steer clear, and log it"), D::Helm, TEXT("Logged, for somebody else to look at.")).Learns(10).Or(TEXT("Logged")).LetGo(),
				});
				break;
			case 1:
				M.Title = TEXT("A star out of its place");
				M.Brief = TEXT("The navigator has a star two seconds of arc from where the chart has it, and the chart is not wrong. Something dark lies between, heavy enough to bend the light.");
				Put(M, TEXT("The dark between"), TEXT("It gives no light and no heat, and there is nothing of it on any chart. Ships come this way: not many, and not looking for it."), false,
				{
					FWay(TEXT("Go in along the edge of it, and take its measure"), S::Helm, D::Helm, 76.f, TEXT("She goes round it with the hull groaning, and comes out with its mass to four figures and its size to three: a dead star, older than the arm it lies in."), TEXT("It is heavier than it looked. She is a long hour getting out, and what was measured was mostly that.")).Bold().Hurts(0.25f).Learns(300).Lived(TEXT("Discovery"), TEXT("Away.Danger")),
					FWay(TEXT("Work it out from the stars behind it"), S::Science, D::Science, 48.f, TEXT("Forty stars, each a little out of its place, and by the evening there is a mass and a position. Nobody had to go near it."), TEXT("Forty stars, and forty answers. It is there; that much is sure.")).Pays(0.6f).Learns(120).Takes(4.f).Lived(TEXT("Discovery"), None),
					FWay(TEXT("Lay a warning buoy, and go on"), S::Operations, D::Operations, 30.f, TEXT("The buoy lights, and says what it has to say to anybody who comes: not this way."), TEXT("The buoy lights. Its bearing is a little out, but it is better than nothing.")).Pays(0.3f).Learns(20).Or(TEXT("Buoy")),
				});
				break;
			case 2:
				M.Title = TEXT("Something keeping station");
				M.Brief = TEXT("A cloud no bigger than the saucer is keeping pace with the ship, forty thousand kilometres out. The helm has changed course twice. So has the cloud.");
				Put(M, TEXT("Company"), TEXT("Dust, by every reading: dust, and a charge that goes round in it, and a faint hum on a band that nobody uses. It has come a little closer since it was seen."), false,
				{
					FWay(TEXT("All stop, and let it come"), S::Command, D::Command, 70.f, TEXT("It goes through the ship from bow to stern like a draught. For one second every screen aboard shows the same picture: this ship, small, from a long way off. Then it is gone, and it seems to have been satisfied."), TEXT("It goes through the ship from bow to stern, and takes the charge out of everything on its way. The lights are back in an hour. It is not.")).Bold().Hurts(0.15f).Learns(260).Lived(TEXT("Contact.First"), TEXT("Away.Danger")),
					FWay(TEXT("Hum back at it, on its own band"), S::Science, D::Science, 52.f, TEXT("It stops. It hums a third higher. They are at it for two hours, and at the end of it science has four pages of something that might be a grammar, or a tune."), TEXT("It stops, and listens, and goes. Somebody must have said something.")).Pays(0.7f).Takes(2.f).Learns(150).Lived(TEXT("Discovery"), None),
					Order(TEXT("Warp one, and leave it behind"), D::Helm, TEXT("It falls astern and is lost in the dark. The hum is the last of it to go.")).LetGo(),
				});
				break;
			default:
				M.Title = TEXT("A place where nothing is heard");
				M.Brief = TEXT("The subspace bands have gone quiet, one after another, and not because nobody is talking. There is a patch of space ahead that no signal comes out of. A navigation buoy went into it nine days ago, and has not been heard since.");
				Put(M, TEXT("The quiet"), TEXT("The edge of it is as sharp as a wall. On this side, forty stations. On the other, not even the stars' own noise."), false,
				{
					FWay(TEXT("Take her in on impulse, and out on the other side"), S::Helm, D::Helm, 74.f, TEXT("Twenty minutes with no voice in them but the ship's own. The buoy is there, lit, and calling: it had been calling all the time. Science knows now what the quiet is made of, and where it ends."), TEXT("Twenty minutes become four hours, by dead reckoning, with the sensors as deaf as everything else. She comes out a long way from where she meant to.")).Bold().Hurts(0.15f).Learns(260).Lived(TEXT("Discovery"), TEXT("Away.Danger")),
					FWay(TEXT("Send a probe in on a wire"), S::Engineering, D::Engineering, 50.f, TEXT("Three hundred kilometres of wire, and the chief has views on who is to wind it in. What comes back along it is clear as a bell."), TEXT("The wire parts at two hundred kilometres. What came back along it till then is filed.")).Pays(0.6f).Takes(3.f).Learns(120).Lived(TEXT("Discovery"), None),
					FWay(TEXT("Mark its edges on the chart"), S::Operations, D::Operations, 32.f, TEXT("It is on the chart, with its corners, and a line in small type about what to expect."), TEXT("It is on the chart, more or less.")).Pays(0.3f).Learns(30),
				});
				break;
			}
		}

		void Rescue(FMission& M, int32 n)
		{
			M.Standing = 15;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Distress call: the {S}");
				M.Brief = TEXT("A civilian freighter, the {S}, is calling for help: a reactor fault, her crew in the forward sections with the air going. She is close.");
				Put(M, TEXT("Alongside"), TEXT("She is venting from the stern, and eleven people are on the wrong side of a bulkhead. There is not long."), true,
				{
					FWay(TEXT("Send a damage-control party, and save the ship as well"), S::Engineering, D::Engineering, 78.f, TEXT("The party cuts through, gets the air back and shuts the reactor down by hand. She will fly again. So will they."), TEXT("The party gets them out, but the deck comes apart round them while they do it. She is a wreck.")).Bold().Hurts(0.4f).Lived(TEXT("Rescue"), TEXT("Away.Danger")).To(1, 1),
					FWay(TEXT("Beam them across, and let her go"), S::Operations, D::Operations, 52.f, TEXT("Every one of them comes through, coughing and alive. An hour later she goes up with everything her master owned, and he watches it from a port."), TEXT("The transporter cannot hold a lock through the leak. By the time it does, not all of them are breathing.")).Pays(0.7f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).To(1, 1).EndsHer(),
					FWay(TEXT("Tow her clear of her own leak first"), S::Helm, D::Helm, 70.f, TEXT("Clear of it she holds together long enough, and there is something left of her to tow home."), TEXT("The tow opens her up aft, and two of her crew are lost before the rest can be got across.")).Bold().Pays(0.9f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).To(1, 1),
				});
				Put(M, TEXT("Sickbay"), TEXT("Her crew have come across, and most of them are hurt. Sickbay has them."), false,
				{
					FWay(TEXT("Treat them, and see them on their way"), S::Medicine, D::Medical, 45.f, TEXT("All who came across will live. The freighter's master asks the ship's name, and writes it on his hand."), TEXT("Two of them do not see the morning. The rest go on their way, and do not say much.")).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
				});
				break;
			case 1:
				M.Title = TEXT("Nine hours of air: the {S}");
				M.Brief = TEXT("The {S} has two hundred pilgrims aboard, a sound engine and no air plant. It burned out this morning. They have nine hours, and they have been singing for two of them.");
				Put(M, TEXT("Two hundred"), TEXT("Her master has counted the hours himself, twice. He would sooner not say the number where his passengers can hear."), true,
				{
					FWay(TEXT("Build her a new plant out of our spares, in eight hours"), S::Engineering, D::Engineering, 80.f, TEXT("It is two-thirds water recycler and one-third bad language, and it runs. They go on to their shrine with the chief's name in their prayers."), TEXT("At eight hours it runs, and at eight and a half it does not. They are got across in a hurry, all but four.")).Bold().Takes(8.f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Take all of them aboard, and her in tow"), S::Operations, D::Operations, 50.f, TEXT("They sleep in the corridors and the shuttle bay, and the galley has never been so busy. At the next port they line the rail, such as it is, and sing."), TEXT("They are got aboard, and there are three who do not wake. For two days there is no corner of the ship without somebody crying in it.")).Pays(0.75f).Takes(5.f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Give her our own reserve tanks, and a course for the nearest port"), S::Command, D::Command, 46.f, TEXT("It is enough, with an hour over. She signals from port: all well, and thank you."), TEXT("It was enough by the book. They breathe more than the book does: they make port with eleven in a coma.")).Pays(0.5f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).Or(TEXT("Tanks")),
				});
				break;
			case 2:
				M.Title = TEXT("The master of the {S}");
				M.Brief = TEXT("The {S} has lost her drive and is falling towards a star, a day out from the end of it. Her crew of nine want to be taken off. Her master does not: she is everything he has, and he has locked the bridge.");
				Put(M, TEXT("One man and a door"), TEXT("He has been up for two days, and he is perfectly polite. He says that he can mend her. His engineer, on the other channel, says that he cannot."), true,
				{
					FWay(TEXT("Talk to him, one captain to another"), S::Command, D::Command, 74.f, TEXT("It takes three hours, and most of it is about other ships. Then the door opens. He brings the log, and the cat."), TEXT("He listens to all of it and thanks the captain. Then he shuts the channel, and it does not open again. The nine are got off. He is not.")).Bold().Takes(3.f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).Or(TEXT("Talked")),
					FWay(TEXT("Put our engineers on his engine"), S::Engineering, D::Engineering, 82.f, TEXT("He was nearly right. It wanted four people, and a part that he had not got. She pulls out with half a day over, and he unlocks the door to shake hands."), TEXT("He was wrong, and so are we. There is just time to take everybody off, and he comes last, and does not look back at her.")).Bold().Pays(1.3f).Takes(10.f).Hurts(0.25f).Lived(TEXT("Rescue"), TEXT("Away.Danger")),
					FWay(TEXT("Take off the nine, and cut the door"), S::Security, D::Security, 50.f, TEXT("It is done in ten minutes, and nobody is hurt. He does not say a word to anybody aboard, then or afterwards."), TEXT("It is done, and he breaks a wrist at it, and one of ours a tooth. He says a good deal.")).Pays(0.6f).Lived(TEXT("Rescue"), TEXT("Contact.Hostile")).Or(TEXT("Cut")),
					Order(TEXT("Take off the nine, and leave him to it"), D::Operations, TEXT("Nine come across. The tenth wishes them luck. The {S} is on the sensors for another day.")).Pays(0.2f).Lived(TEXT("Loss.Civilians"), None).Or(TEXT("Left")),
				});
				break;
			default:
				M.Title = TEXT("Collision: the {S}");
				M.Brief = TEXT("The {S}, in ballast, has run into a rock that was on nobody's chart. She is open along one side and turning over once in eight seconds, with fourteen people in what is left of her.");
				Put(M, TEXT("Once in eight seconds"), TEXT("The transporter cannot keep hold of anybody who goes round like that, and a boat cannot dock with it. First she has to be stopped, or they have to jump."), true,
				{
					FWay(TEXT("Stop her with the tractor beam, a little at a time"), S::Helm, D::Helm, 52.f, TEXT("It takes two hours, and the beam never pulls harder than a hand on a shoulder. When she is still, they walk out of her."), TEXT("It takes two hours, and a third of her comes away in the first. Twelve walk out of her.")).Pays(0.7f).Takes(2.f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Match her with the shuttle, turn for turn"), S::Helm, D::Helm, 76.f, TEXT("From the shuttle she hangs there perfectly still, and it is the stars that go round. Fourteen come across in two trips, and the pilot is sick in a bucket."), TEXT("They match her for six minutes, and it wanted seven. The shuttle comes home bent, with nine aboard. The other five are picked up by their lights, and four of them are alive.")).Bold().Pays(1.2f).Hurts(0.4f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Have them jump, and pick them up one by one"), S::Operations, D::Operations, 70.f, TEXT("They go at the top of the turn, one each time round, with somebody counting aloud on the channel. Fourteen lights, and the transporter has every one of them."), TEXT("They go at the top of the turn, one each time round. The ninth goes late. Thirteen lights.")).Bold().Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
				});
				break;
			}
		}

		void Derelict(FMission& M, int32 n)
		{
			M.Standing = 10;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Derelict: the {S}");
				M.Brief = TEXT("A hull without power drifts across the course: the {S}, lost from the registers some years ago. Dark, cold, and worth a look.");
				Put(M, TEXT("Dark hull"), TEXT("Her airlocks will take a boarding party. What took her crew may still be aboard."), true,
				{
					FWay(TEXT("Board her with a security party"), S::Security, D::Security, 74.f, TEXT("It was the coolant: an hour of it, and nobody woke. The party brings back her log, and twenty-two names for people who have been waiting to hear."), TEXT("The deck gives way under the second of them. They come back with less than they went for, and faster.")).Bold().Hurts(0.4f).Learns(100).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")).Or(TEXT("Names")),
					FWay(TEXT("Read what can be read from here"), S::Science, D::Science, 46.f, TEXT("Her recorder answers, faintly. The registers are put right. Why it happened is not in it."), TEXT("She is too cold to read. The registers can say that she was found.")).Pays(0.4f).Learns(50).Lived(TEXT("Discovery"), None),
					Order(TEXT("Mark her, and leave her be"), D::Operations, TEXT("She is on the chart, as a hazard. Somebody will come for her, some year.")).Pays(0.1f).LetGo(),
				});
				break;
			case 1:
				M.Title = TEXT("Every boat gone: the {S}");
				M.Brief = TEXT("The {S}, found drifting: lights on, air good, not a mark on her. There is nobody aboard. All four of her boats are gone.");
				Put(M, TEXT("The table laid"), TEXT("There is a meal on the table, eleven days old by the mould. The last line of her log is a bearing, and nothing else. There is a rock on that bearing, two hours off."), true,
				{
					FWay(TEXT("Follow the bearing"), S::Helm, D::Helm, 76.f, TEXT("Four boats, drawn up in a row on a rock with no air, and a dome made out of their canopies. Sixteen of them, thin and furious: her computer had told them that she was about to blow up, and it was lying."), TEXT("Four boats, drawn up in a row on a rock with no air, and a dome made out of their canopies. They had nine days of it. We are two days late.")).Bold().Takes(2.f).Learns(60).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).Pays(1.6f).Or(TEXT("Boats")),
					FWay(TEXT("Put a prize crew aboard, and bring her in"), S::Engineering, D::Engineering, 50.f, TEXT("She is no trouble at all. Halfway there her computer tells the prize crew, quite calmly, that she is about to blow up. They switch it off. It occurs to somebody then to wonder."), TEXT("She is a good deal of trouble. Halfway there her computer says that she is about to blow up, and they leave by the nearest lock. She does not.")).Pays(0.6f).Takes(6.f).Learns(60).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")).Or(TEXT("Prize")),
					Order(TEXT("Report the bearing to Starfleet, and go on"), D::Operations, TEXT("Reported. Somebody will look into it when there is a ship to spare.")).Pays(0.1f).Or(TEXT("Bearing")).LetGo(),
				});
				break;
			default:
				M.Title = TEXT("The yellow light: the {S}");
				M.Brief = TEXT("The {S} drifts with a yellow lamp burning, thirty-one years after it was lit. It is the oldest signal there is: plague aboard, keep away, and whoever finds her is asked to burn her.");
				Put(M, TEXT("What they asked"), TEXT("It was her surgeon who lit it, by the log that the lamp repeats. There were nineteen of them, and she gives no names. She asks that nobody come aboard, and says please."), true,
				{
					FWay(TEXT("Burn her, as they asked"), S::Tactical, D::Tactical, 38.f, TEXT("One long burst, and the lamp goes out. The bridge is standing, though nobody gave the order."), TEXT("It takes three, which is two more than it should. The lamp goes out with the last.")).Pays(0.9f).Lived(TEXT("Discovery"), None).Or(TEXT("Burned")).EndsHer(),
					FWay(TEXT("Send the doctors aboard, in suits"), S::Medicine, D::Medical, 78.f, TEXT("It died when the last of them did. There is a letter for everybody's family, in the surgeon's hand, and there are samples from which a vaccine could be made. Then she is burned."), TEXT("It did not die when the last of them did. One of ours has a torn glove, and a bad fortnight. Then she is burned, as they had asked in the first place.")).Bold().Hurts(0.9f).Learns(160).Pays(1.5f).Lived(TEXT("Discovery"), TEXT("Away.Danger")).Or(TEXT("Letters")).EndsHer(),
					FWay(TEXT("Read her log from here, and then burn her"), S::Science, D::Science, 52.f, TEXT("Her log gives up the names, all nineteen, and the surgeon's notes to the last day. They are read out on the bridge before the phasers are."), TEXT("Her log gives up six of the names. They are read out on the bridge before the phasers are.")).Learns(70).Takes(1.f).Lived(TEXT("Discovery"), None).EndsHer(),
					Order(TEXT("Leave her as she is, and mark the place"), D::Operations, TEXT("The lamp is good for another thirty years. Whoever comes next is asked the same.")).LetGo(),
				});
				break;
			}
		}

		void Smuggler(FMission& M, int32 n)
		{
			M.Standing = 12;
			switch (n)
			{
			case 0:
				M.Title = TEXT("The Orion freighter {S}");
				M.Brief = TEXT("An Orion freighter crosses the course with her transponder dark and a manifest that is a work of fiction. She is within the ship's right to inspect.");
				Put(M, TEXT("Inspection"), TEXT("She heaves to, slowly, and her master invites the ship aboard with a smile that means nothing."), true,
				{
					FWay(TEXT("Board her, and go through her holds"), S::Security, D::Security, 74.f, TEXT("Behind the third bulkhead there are four hundred disruptors, for somebody's war. They are impounded, and her master, charming to the last, is for the next starbase."), TEXT("The holds are clean, and the party is kept an hour in the last of them with the door shut, by mistake.")).Bold().Hurts(0.25f).Pays(1.2f, 0.2f).Sits(-0.08f, -0.06f).Lived(TEXT("Contact.Hostile"), TEXT("Away.Danger")),
					FWay(TEXT("Ask her master over for a drink, and talk"), S::Diplomacy, D::Command, 34.f, TEXT("He talks for two hours and admits to nothing. But he leaves the name of a moon on the table, under his glass."), TEXT("He talks for two hours, admits to nothing and finishes the bottle.")).Pays(0.5f, 0.f).Takes(2.f).Sits(0.04f, 0.f).Lived(TEXT("Contact.Friendly"), None).Or(TEXT("Talked")),
					Order(TEXT("Let her go"), D::Command, TEXT("She goes, and dips her lights. The security watch has opinions.")).Sits(0.05f, 0.f).Lived(TEXT("Combat.ShipSpared"), None).Or(TEXT("Guns")).LetGo(),
				});
				break;
			case 1:
				M.Title = TEXT("Medicine, by the back way");
				M.Brief = TEXT("The Orion freighter {S} is carrying fever medicine under a false label. It was stolen from a Federation warehouse. It is going to a colony that has a fever, and has been on the list for that medicine since the spring.");
				Put(M, TEXT("Two wrongs"), TEXT("Her master does not trouble to deny it. He asks only that it be settled quickly, because his buyers are in a hurry, and some of them are children."), true,
				{
					FWay(TEXT("Impound it, as the law has it"), S::Security, D::Security, 44.f, TEXT("It is counted, sealed and signed for. It will go back to the warehouse, and then out again by the list."), TEXT("It is counted, sealed and signed for, and a third of it is broken in the doing.")).Sits(-0.06f, -0.06f).Lived(TEXT("Order.Refused"), TEXT("Order.Refused")).Or(TEXT("Impounded")),
					FWay(TEXT("Write it an honest manifest, and send her on with it"), S::Diplomacy, D::Command, 40.f, TEXT("By the time the ink is dry it is a Federation relief shipment, carried by the {S} under contract. Her master reads it twice. He has never been legal before, and it seems to worry him."), TEXT("She has gone, and the medicine with her, when Starfleet reads the manifest as well, and asks who signed it.")).Bold().Pays(1.3f, -0.5f).Sits(0.1f, 0.06f).Lived(TEXT("Parley.Held"), TEXT("Order.Refused")).Or(TEXT("Sent")),
					Order(TEXT("See nothing, and let her by"), D::Command, TEXT("The sensors are looked at, all at once, for dust. She goes by.")).Sits(0.08f, 0.f).Lived(TEXT("Combat.ShipSpared"), None).Or(TEXT("Passed")).LetGo(),
				});
				break;
			default:
				M.Title = TEXT("Forty in the hold: the {S}");
				M.Brief = TEXT("The Orion freighter {S} has machine parts in her after hold, by the manifest. By the sensors they are warm, and there are forty of them, and they are breathing.");
				Put(M, TEXT("Machine parts"), TEXT("Her master has seen that we have seen. He has his hand on something below the edge of the screen, and it is probably the hold's outer door."), true,
				{
					FWay(TEXT("Beam a party into the hold, now"), S::Security, D::Security, 78.f, TEXT("They are between him and the forty before his hand comes down. He finds that the door does not work, and then that he is under arrest."), TEXT("His hand comes down. The party has the door shut again in nine seconds. There are thirty-four in the hold.")).Bold().Apart().Hurts(0.4f).Pays(1.6f, 0.4f).Sits(-0.1f, -0.1f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Ask him what he was going to be paid"), S::Diplomacy, D::Command, 32.f, TEXT("It is not very much. It is paid, out of a fund with a dull name, and forty people come aboard blinking. He goes, and he has made his profit, and everybody aboard knows it."), TEXT("It is a great deal, and then it is more. It is paid. Forty people come aboard, and he goes, smiling.")).Apart().Pays(0.7f, 0.4f).Takes(1.f).Sits(0.04f, 0.04f).Lived(TEXT("Rescue"), TEXT("Rescue")).Or(TEXT("Paid")),
					FWay(TEXT("Say nothing of it, and follow him to whoever is buying"), S::Helm, D::Helm, 76.f, TEXT("A day at the edge of his sensors, and he takes us to a moon with a landing field, and three hundred more. Starfleet is sent for, and comes."), TEXT("A day at the edge of his sensors, and then he turns into an ion storm, and does not come out on the side he should. Forty people.")).Bold().Apart().Takes(20.f).Pays(2.2f).Sits(-0.15f, 0.f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).Or(TEXT("Followed")).Lost(),
					Order(TEXT("Let him go"), D::Command, TEXT("He goes. Nobody on the bridge says anything, and it goes on for some time.")).Pays(-1.f).Sits(0.02f, 0.f).Lived(TEXT("Loss.Civilians"), None).Or(TEXT("Forty")).LetGo(),
				});
				break;
			}
		}

		void Contact(FMission& M, int32 n)
		{
			M.Standing = 20;
			switch (n)
			{
			case 0:
				M.Title = TEXT("An unknown vessel");
				M.Brief = TEXT("A ship of no known design holds station off the bow. She is not hailing, not running, and not firing. Nobody has seen her like.");
				Put(M, TEXT("She waits"), TEXT("She waits. Whatever is said in the next hour, somebody will have to write down."), true,
				{
					FWay(TEXT("Hail her with everything we have, every protocol"), S::Diplomacy, D::Command, 40.f, TEXT("An answer: numbers first, and then something that might be good morning. They are traders, a long way from their own roads. They give us a star for a star, off their charts and ours, and go on."), TEXT("An answer, and it is a shriek on every band at once. She has turned and gone before the speakers stop ringing. It will be a while before anybody tries those people again.")).Bold().Pays(1.f, 0.f).Learns(220).Lived(TEXT("Contact.First"), TEXT("Contact.Hostile")),
					FWay(TEXT("Listen to her for an hour before we say anything"), S::Science, D::Science, 50.f, TEXT("She hums, and she clicks. By the end of the hour there are eleven words that are probably words. We say three of them. She says them back, corrected."), TEXT("She tires of being listened to, and goes.")).Pays(0.7f).Takes(1.f).Learns(140).Lived(TEXT("Contact.First"), None),
					Order(TEXT("Hold still, and show our lights"), D::Command, TEXT("Forty minutes, two ships, side by side in the dark. Then her lights go round once, and she leaves. Nobody can say what it was. It was civil.")).Pays(0.3f).Learns(40),
				});
				break;
			case 1:
				M.Title = TEXT("A ship with nobody in it");
				M.Brief = TEXT("The thing off the bow is a ship, near enough: an engine, a hull, and a dish that has just turned to look at us. There is nobody in it. By the pitting on it, it has been under way for nine thousand years.");
				Put(M, TEXT("The messenger"), TEXT("There is a plate on its side with marks cut in it, worn nearly smooth, and one hatch, about the size of a hand. It has slowed down for us."), true,
				{
					FWay(TEXT("Open the hatch"), S::Engineering, D::Engineering, 80.f, TEXT("It was meant to be opened. Inside there is a disc of gold, a seed and a milk tooth. It shuts its own hatch again, gathers way, and goes on with what it was sent to do."), TEXT("It was not meant to be opened by anybody in a hurry. The charge that goes through the party is nine thousand years old, and as good as new. When they can see again, it has gone.")).Bold().Hurts(0.3f).Learns(280).Lived(TEXT("Contact.First"), TEXT("Away.Danger")),
					FWay(TEXT("Read the plate, and touch nothing"), S::Science, D::Science, 50.f, TEXT("It is a map, and a count of years, and the same short line eleven times over in eleven scripts. Nobody can read it. Everybody aboard has a theory."), TEXT("It is worn too smooth. There was something on it, once.")).Pays(0.6f).Learns(140).Lived(TEXT("Discovery"), None),
					FWay(TEXT("Turn our dish to it, and tell it our own name"), S::Operations, D::Operations, 44.f, TEXT("It takes the name down; it can be seen to do it. Then it puts its dish back where it was, and goes on. Somebody will get that, in another nine thousand years."), TEXT("It listens to all of it, and asks for it again, and again. In the end it goes on without.")).Pays(0.4f).Learns(40).Lived(TEXT("Contact.First"), None),
				});
				break;
			default:
				M.Title = TEXT("Our own lights, given back");
				M.Brief = TEXT("A ship has come up on the beam, and her running lights are ours: the same colours, the same places, the same blink. Ten minutes ago they were not. She has no saucer to put them on.");
				Put(M, TEXT("The copyist"), TEXT("When we turn, she turns. When we dimmed the bridge, she dimmed something. Tactical does not care for it. Communications thinks that she is trying to talk, and has only got our half of it."), true,
				{
					FWay(TEXT("Give her something new to copy"), S::Command, D::Command, 76.f, TEXT("The whole saucer, deck by deck, light out and light on, in a wave: cadets do it on their last night. She does it back, and adds a bit. By the end of the watch there are forty signals that both sides know, and one of them is a joke."), TEXT("She copies it, and copies it wrong, and something aboard her burns. She backs away with half her lights out. Nobody meant it.")).Bold().Pays(1.f, 0.f).Takes(2.f).Learns(240).Lived(TEXT("Contact.First"), TEXT("Contact.Hostile")),
					FWay(TEXT("Copy her"), S::Science, D::Science, 52.f, TEXT("It is slower. But when her lights change at last to her own, two long greens and a flutter, and ours follow, she comes in by half a kilometre, and stays for an hour."), TEXT("We copy her, copying us. After an hour of it she goes.")).Pays(0.7f).Takes(1.f).Learns(140).Lived(TEXT("Contact.First"), None),
					Order(TEXT("Raise the shields, and see if she can copy that"), D::Tactical, TEXT("She cannot. She stops copying altogether, and presently she goes. Tactical sleeps the better for it, and communications does not.")).Pays(0.1f).Lived(TEXT("Contact.Hostile"), None),
				});
				break;
			}
		}

		// ---- Starfleet's ordinary orders ----

		void Survey(FMission& M, int32 n)
		{
			M.Standing = 10;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Survey {T}");
				M.Brief = TEXT("Starfleet wants {T} charted: a full sensor survey and, if the ground allows, samples.");
				Put(M, TEXT("In orbit"), TEXT("{T} turns below. The science watch is ready. The question is how close to go."), true,
				{
					FWay(TEXT("Send a landing party straight down for samples"), S::Science, D::Science, 74.f, TEXT("The party is down and back with its cases full, and the sweep is done from the ground up. Starfleet's cartographers are pleased."), TEXT("The ground is worse than it looked. The party comes back shaken, and short of everything.")).Bold().Hurts(0.3f).Learns(220).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")),
					FWay(TEXT("Sweep it first, and put them down where it is good"), S::Science, D::Science, 52.f, TEXT("Six hours of sweeping, for twenty minutes on the ground, and not a boot put wrong."), TEXT("Six hours of sweeping, and there is nowhere that anybody would call good.")).Pays(0.9f).Takes(6.f).Learns(180).Lived(TEXT("Away.Routine"), None),
					FWay(TEXT("A full sensor sweep from orbit, and no more"), S::Science, D::Science, 44.f, TEXT("The sweep maps it end to end, and the catalogue is the better by a world."), TEXT("The sweep is patchy, and the map has holes in it.")).Pays(0.6f).Learns(100).Lived(TEXT("Discovery"), None),
				});
				break;
			case 1:
				M.Title = TEXT("{T} does not add up");
				M.Brief = TEXT("Two ships have weighed {T}, thirty years apart, and it has lost one part in ten million of itself in between. Worlds do not lose weight. Starfleet wants a third opinion.");
				Put(M, TEXT("A third opinion"), TEXT("{T} turns below, looking like any other. Either there is something wrong with a survey that everybody has gone by for thirty years, or there is something wrong with {T}."), true,
				{
					FWay(TEXT("Put a gravimeter on the ground"), S::Engineering, D::Engineering, 76.f, TEXT("There is a hollow under the northern plain the size of a small sea, and it was not there thirty years ago. Whatever was in it has been pumped out. There are the footings of a derrick, and no flag on it."), TEXT("The ground is hollow, and the party finds it out the hard way. They are got out. The gravimeter is not.")).Bold().Hurts(0.3f).Pays(1.4f).Learns(200).Lived(TEXT("Discovery"), TEXT("Away.Danger")).Or(TEXT("Hollow")),
					FWay(TEXT("Weigh it again from up here, twice over"), S::Science, D::Science, 50.f, TEXT("It has lost it, and it is losing it still: a little since breakfast. Somebody will have to go and ask it how."), TEXT("Two answers, and neither of them is either of theirs. Starfleet thanks us for a fourth opinion.")).Pays(0.7f).Takes(6.f).Learns(110).Lived(TEXT("Discovery"), None),
					Order(TEXT("Sign for the first figure, and go on"), D::Command, TEXT("Signed. It was probably right.")).Or(TEXT("Signed")),
				});
				break;
			case 2:
				M.Title = TEXT("A weather station for {T}");
				M.Brief = TEXT("Starfleet wants a weather station on the ground at {T}. It weighs two tons, it is said to be easy to put up, and there is bad weather over every place where anybody would want one.");
				Put(M, TEXT("Two tons"), TEXT("There is a gap in the weather over the southern shelf, and it will last for fifty minutes. The next one like it is in fourteen hours."), true,
				{
					FWay(TEXT("Take it down now, through the gap"), S::Helm, D::Helm, 76.f, TEXT("Forty-one minutes, with the chief reading out the instructions. It is sending before the shuttle is off the ground. It says that the weather is getting worse."), TEXT("The gap shuts at thirty. They come up through it backwards, with two tons of weather station still in the back.")).Bold().Hurts(0.35f).Pays(1.1f).Learns(120).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")),
					FWay(TEXT("Wait for the next one"), S::Operations, D::Operations, 45.f, TEXT("Fourteen hours, and then forty minutes' work in the quiet. It is sending."), TEXT("Fourteen hours, and the next one is not like it. It is up, and it leans.")).Pays(0.9f).Takes(14.f).Learns(120).Lived(TEXT("Away.Routine"), None),
					FWay(TEXT("Leave it in orbit, looking down"), S::Engineering, D::Engineering, 40.f, TEXT("It can see the tops of the weather very well. Starfleet will say that it asked for the bottoms."), TEXT("It can see the tops of the weather, on the days when it is pointing at them.")).Pays(0.4f).Learns(40),
				});
				break;
			default:
				M.Title = TEXT("A landing ground at {T}");
				M.Brief = TEXT("A mining company has asked for a landing ground at {T}, and for that it needs a ship of Starfleet's to say that there is nothing there to harm.");
				Put(M, TEXT("Nothing there to harm"), TEXT("There is something under the stones. It is brown, it is a hair's breadth thick, and it creeps to the other side when a stone is turned over. The company's agent, on the other channel, calls it dirt."), true,
				{
					FWay(TEXT("Report it as life, and shut the ground to them"), S::Science, D::Science, 46.f, TEXT("{T} is closed to landing, by the general order for that. The agent asks for the spelling of everybody's name."), TEXT("It is reported, and the samples with it are spoiled. The agent says that he never saw better dirt.")).Learns(150).Lived(TEXT("Discovery"), None).Or(TEXT("Shut")),
					FWay(TEXT("Find them other ground, with nothing under the stones"), S::Operations, D::Operations, 74.f, TEXT("There is some ninety kilometres on, and it is nearer to the ore. The agent is almost civil about it. The stones are left as they were."), TEXT("There are stones everywhere, and there is something under most of them. The agent has stopped taking notes, and has started taking names.")).Bold().Pays(1.3f).Takes(6.f).Learns(150).Lived(TEXT("Discovery"), None),
					Order(TEXT("Sign it. It is dirt"), D::Command, TEXT("Signed. The agent sends over a case of something, which is sent back.")).Pays(0.5f).Lived(TEXT("Order.Refused"), None).Or(TEXT("Dirt")),
				});
				break;
			}
		}

		void Delivery(FMission& M, int32 n)
		{
			M.Standing = 8;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Supplies for {T}");
				M.Brief = TEXT("{T} needs medical stores and spare parts, and the ship can carry them. A milk run.");
				Put(M, TEXT("The manifest"), TEXT("{T} is in range, and the cargo is on the pads. Somebody over there apologises. Their generator went last week, and what they need now is not on the manifest."), true,
				{
					FWay(TEXT("Fit them up with a spare of our own"), S::Engineering, D::Engineering, 74.f, TEXT("It is the wrong size, the wrong voltage and the wrong colour. By midnight it is running. They put a plate on it, with the ship's name."), TEXT("It runs for an hour and a quarter, and takes their switchboard with it. They were better off in the dark.")).Bold().Pays(1.5f).Takes(5.f).Lived(TEXT("Shore"), None),
					FWay(TEXT("Stay, and mend theirs"), S::Engineering, D::Engineering, 50.f, TEXT("It wanted a bearing and half a day's patience. It is as good as it ever was, and they know how to do it next time."), TEXT("It wanted more than a bearing. It goes, if somebody stands by it.")).Pays(1.2f).Takes(12.f).Lived(TEXT("Shore"), None),
					FWay(TEXT("Send over what is on the manifest"), S::Operations, D::Operations, 35.f, TEXT("Delivered and signed for. They say thank you very nicely, and go back to the dark."), TEXT("A fault in a pad spoils a third of it. They say that it does not matter.")).Pays(0.5f),
				});
				break;
			case 1:
				M.Title = TEXT("A passenger for {T}");
				M.Brief = TEXT("One passenger for {T}: an old man with one bag, who wrote the song that every child in the Federation has to learn. He is going home. He is in no hurry, and he would like that understood.");
				Put(M, TEXT("One bag"), TEXT("{T} is in range. He asks whether the ship might go round it once, slowly, before he is put off. Sickbay has looked at him, and knows how long he has. Nobody has told him that it is less than he thinks."), true,
				{
					FWay(TEXT("Tell him what sickbay knows"), S::Medicine, D::Medical, 76.f, TEXT("He knew. He wanted to see whether anybody would say so. He talks until four in the morning, and goes ashore with all of it written down, forty pages, in the yeoman's hand."), TEXT("He did not know. He goes ashore very quietly, and the bag is left on the pad.")).Bold().Pays(1.4f).Lived(TEXT("Contact.Friendly"), TEXT("Captain.Unfair")),
					FWay(TEXT("Go round it once, slowly"), S::Helm, D::Helm, 40.f, TEXT("He stands at the port the whole way round, and says the names of things. At the end of it he says that that will do, and picks up his bag."), TEXT("It is done rather fast. He says that it was very kind.")).Pays(0.8f).Takes(3.f).Lived(TEXT("Shore"), None).Or(TEXT("Round")),
					Order(TEXT("Put him ashore: he is expected"), D::Operations, TEXT("There is a band. He had hoped that there would not be.")).Pays(0.5f),
				});
				break;
			default:
				M.Title = TEXT("Nine hundred hens for {T}");
				M.Brief = TEXT("Live cargo for {T}: nine hundred laying hens in crates, with a Mr. Ochoa who goes with them. Starfleet has asked that nobody make a joke of it.");
				Put(M, TEXT("Deck seven"), TEXT("The crates came open in the night. There are hens in the turbolifts. {T} is in range, and is expecting nine hundred."), true,
				{
					FWay(TEXT("Beam them over from wherever they are"), S::Operations, D::Operations, 80.f, TEXT("Nine hundred life signs, one at a time, out of ducts, bunks and the captain's chair. All of them arrive. So does a crewman, who is sent back."), TEXT("Eight hundred and sixty-one arrive. Mr. Ochoa counts them twice. The rest are still aboard, as far as anybody knows.")).Bold().Pays(1.3f).Lived(TEXT("Shore"), None),
					FWay(TEXT("All hands to catch hens"), S::Command, D::Command, 45.f, TEXT("It takes four hours, and it is the best drill that the ship has had this year. Nine hundred and two are delivered. Nobody can account for the two."), TEXT("It takes four hours, and there are some who will not talk about it. Most of the hens are delivered.")).Takes(4.f).Lived(TEXT("Shore"), None),
					Order(TEXT("Deliver those that are still in the crates"), D::Operations, TEXT("Five hundred and ten. Mr. Ochoa writes something down. For the rest of the month there are eggs in unexpected places.")).Pays(0.3f).Or(TEXT("Hens")),
				});
				break;
			}
		}

		void Diplomacy(FMission& M, int32 n)
		{
			M.Standing = 20;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Talks with the {Gs} at {T}");
				M.Brief = TEXT("A dispute at {T} with {a G} delegation has gone past what the local administrator can settle: eleven ships held on each side, over a harbour due. Starfleet wants it settled without a shot.");
				Put(M, TEXT("Opening"), TEXT("The {G} delegation has come aboard: formal, wary, and watching whom we bring to the table."), true,
				{
					FWay(TEXT("Open by the book, form by form"), S::Diplomacy, D::Command, 30.f, TEXT("The forms are observed, and the room warms by a degree."), TEXT("A form is missed, and is taken for a slight.")).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")).To(1, 1),
					FWay(TEXT("Show them round the phaser banks first"), S::Tactical, D::Tactical, 72.f, TEXT("They look at everything and say nothing, and come to the table quieter."), TEXT("They look at everything. Then they go back to their ship, and put her shields up.")).Bold().Pays(1.15f).Sits(-0.04f, -0.08f).Lived(TEXT("Contact.Hostile"), TEXT("Parley.Failed")).To(1, -1).Lost(),
					FWay(TEXT("Find out below decks what they came for"), S::Command, D::Command, 74.f, TEXT("It was never the harbour due. It is one old man's pride, and now we know which old man."), TEXT("It is noticed, and it is taken as it was meant.")).Bold().Pays(1.25f).Sits(0.f, -0.04f).Lived(TEXT("Contact.Friendly"), TEXT("Parley.Failed")).To(1, 1),
				});
				Put(M, TEXT("Terms"), TEXT("The last day is the hard one. They will sign something tonight, or go home."), false,
				{
					FWay(TEXT("Hold out for all of it"), S::Diplomacy, D::Command, 42.f, TEXT("Signed, at ten to midnight, with nothing left out. They will keep to it, and they will not forget who made them."), TEXT("They sign nothing, and go home. The ships stay where they are.")).Bold().Pays(1.25f).Sits(-0.04f, -0.05f).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")).Lost(),
					FWay(TEXT("Split the difference"), S::Diplomacy, D::Command, 34.f, TEXT("Signed by supper. Neither side likes it, which is how it is known to be fair."), TEXT("Signed, and then read again, and signed again with a line through the third paragraph.")).Sits(0.04f, 0.f).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")),
					Order(TEXT("Give them the harbour due, and get the ships out"), D::Command, TEXT("Signed in ten minutes. They are delighted, and puzzled. Starfleet is only puzzled.")).Pays(0.35f).Sits(0.1f, 0.f).Lived(TEXT("Contact.Friendly"), None),
				});
				break;
			case 1:
				M.Title = TEXT("The envoy's funeral");
				M.Brief = TEXT("The {G} envoy at {T} is dead, in his bed, after a reception. Our doctors say that it was his heart. His own people say that it was the dinner.");
				Put(M, TEXT("His heart"), TEXT("They have come for him with an honour guard, and with a list of everybody who was in the kitchen. They want him, and they want the list. It is not clear which they want more."), true,
				{
					FWay(TEXT("Let their own surgeon open him, in our sickbay, with the doors open"), S::Medicine, D::Medical, 76.f, TEXT("Their surgeon takes four hours, and comes out, and says to all of them in their own language: his heart. It is the last thing that anybody had expected to hear."), TEXT("Their surgeon finds something in the stomach that he cannot put a name to, and will not be told that it was mint.")).Bold().Takes(4.f).Pays(1.2f, -0.3f).Sits(0.1f, -0.12f).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")),
					FWay(TEXT("Stand our own guard for him, beside theirs"), S::Command, D::Security, 48.f, TEXT("Twelve hours, in dress uniform, beside people who would like to hit them. Nobody moves. In the morning the kitchen is not mentioned."), TEXT("Twelve hours, and in the ninth somebody laughs at something. It was nothing to do with him. It has to be said so a good many times.")).Pays(0.8f).Takes(12.f).Sits(0.08f, -0.02f).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")),
					FWay(TEXT("Give them their dead, and every record that we have"), S::Diplomacy, D::Command, 30.f, TEXT("Nine hundred pages and a coffin. They take both. They will be reading for months, and nobody fires on anybody while he is reading."), TEXT("Nine hundred pages and a coffin. They take the one, and leave the other on the pad.")).Pays(0.7f).Sits(0.02f, -0.02f).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")),
					Order(TEXT("Give them the cook"), D::Command, TEXT("He goes, because he is asked to. He had only made the soup.")).Pays(-0.6f).Sits(0.05f, 0.f).Lived(TEXT("Captain.Unfair"), None).Or(TEXT("Cook")),
				});
				break;
			default:
				M.Title = TEXT("The one who stayed behind");
				M.Brief = TEXT("An officer off {a G} ship has walked into the Federation office at {T}, and asked not to be sent back. His captain has asked for him by name, politely, twice.");
				Put(M, TEXT("Not to be sent back"), TEXT("He is nineteen. He will not say what he did, or what he saw. His captain says that he is a thief. There are two more of their ships on the way, and they are not hurrying."), true,
				{
					FWay(TEXT("Ask his captain over, and let him say it to his face"), S::Diplomacy, D::Command, 42.f, TEXT("It is out in a quarter of an hour. He had seen somebody else do the stealing, and it was somebody with a name. His captain goes grey. He goes home on his own feet, as a witness."), TEXT("He says it, and his captain hears him out. Then there is a knife, and it is over before security is through the door.")).Bold().Pays(1.4f, -0.3f).Sits(0.12f, -0.04f).Lived(TEXT("Parley.Held"), TEXT("Loss.Civilians")),
					Order(TEXT("Let him stay"), D::Command, TEXT("He is given a blanket and a form. His captain looks out of the screen for a while, and says that he will remember the name of the ship.")).Pays(0.7f).Sits(-0.15f, 0.f).Lived(TEXT("Rescue"), None).Or(TEXT("Stayed")),
					Order(TEXT("Send him back"), D::Security, TEXT("He goes without a word. At the door he gives back the blanket.")).Pays(0.3f).Sits(0.08f, 0.f).Lived(TEXT("Captain.Unfair"), None).Or(TEXT("Back")),
				});
				break;
			}
		}

		void Medical(FMission& M, int32 n, bool bAboard)
		{
			M.Standing = 18;
			switch (n)
			{
			case 0:
				M.Title = bAboard ? TEXT("Outbreak aboard {T}") : TEXT("Outbreak on {T}");
				M.Brief = bAboard ? TEXT("{T} reports a fever on every deck, and more sick than her own doctors can see to. The ship's sickbay is the nearest help.")
					: TEXT("{T} reports a fever moving through its towns faster than its doctors can answer. The ship's sickbay is the nearest help.");
				Put(M, TEXT("The sick"), bAboard ? TEXT("Her sickbay is full, and so are the corridors outside it. The ship's doctors want to go across, and might bring it back with them.")
					: TEXT("The hospitals are full, and so are the streets outside them. The ship's doctors want to go down, and might bring it back with them."), true,
				{
					FWay(bAboard ? TEXT("Send the medical staff across") : TEXT("Send the medical staff down"), S::Medicine, D::Medical, 76.f, TEXT("The fever breaks under the ship's doctors, and the beds begin to empty."), TEXT("The fever is ahead of them, and comes home with one of them.")).Bold().Hurts(0.5f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).To(1, 1),
					FWay(TEXT("Treat it from the ship: supplies, and word of what to do"), S::Medicine, D::Medical, 50.f, TEXT("It is slower, and it holds. Nobody from the ship is ever in the same room with it."), TEXT("From here it is not enough. It burns itself out in the end, and it has had its share by then.")).Pays(0.7f).Takes(6.f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")).To(1, 1),
				});
				Put(M, TEXT("Where it came from"), TEXT("The worst of it is over. The fever came from somewhere, and nobody has found out where."), true,
				{
					FWay(TEXT("Trace it to its source"), S::Science, D::Science, 52.f, bAboard ? TEXT("A fault in her water plant, and it is put right. It will not come again from there.") : TEXT("One bad well, and it is capped. It will not come again from there."), TEXT("Nine hours, and every sample is clean. It came from somewhere.")).Takes(9.f).Learns(80).Lived(TEXT("Discovery"), None),
					Order(TEXT("Leave that to them, and go"), D::Command, TEXT("They say that they will see to it, when there is somebody to do it.")).Pays(0.7f).Or(TEXT("Source")),
				});
				break;
			case 1:
				M.Title = bAboard ? TEXT("The leak aboard {T}") : TEXT("The fire at {T}");
				M.Brief = bAboard ? TEXT("A coolant line burst on the sleeping decks of {T} in the small hours. Sixty-one came out of it, and all of them have been breathing it. She has one doctor aboard.")
					: TEXT("There was a fire in the deep workings at {T}, under the oldest of its towns. Sixty-one came out of it, and all of them have been breathing it. There is one doctor.");
				Put(M, TEXT("Sixty-one"), TEXT("There is treatment for forty in the ship's stores, and there are sixty-one of them. The doctor there has already drawn a line across the list, in pencil, and would be glad to be told to rub it out."), true,
				{
					FWay(TEXT("Make more of it in our own laboratory, against the clock"), S::Science, D::Science, 80.f, TEXT("The last of it comes out of the still at four in the morning, and it is the right colour. Sixty-one."), TEXT("It is the wrong colour. By then there are some it would have been too late for.")).Bold().Pays(1.4f).Takes(5.f).Learns(60).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Half a dose for everybody"), S::Medicine, D::Medical, 72.f, TEXT("It is enough. Nobody could have sworn to it beforehand, and the doctor does not pretend to have."), TEXT("It was half enough.")).Bold().Pays(1.2f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
					FWay(TEXT("Treat the forty who need it most"), S::Medicine, D::Medical, 50.f, TEXT("Forty, and they live. Of the others, nineteen do as well. The doctor keeps the list."), TEXT("Forty are treated. It is not always the forty who should have been.")).Pays(0.7f).Lived(TEXT("Rescue"), TEXT("Loss.Civilians")),
				});
				break;
			default:
				M.Title = bAboard ? TEXT("Those who will not have it, aboard {T}") : TEXT("Those who will not have it, on {T}");
				M.Brief = bAboard ? TEXT("There is a wasting sickness aboard {T}, and there is a cure for it: one needle. Four hundred people there will not have it. They have nothing against us. It is the needle.")
					: TEXT("There is a wasting sickness in the hill towns of {T}, and there is a cure for it: one needle. Four hundred people there will not have it. They have nothing against us. It is the needle.");
				Put(M, TEXT("One needle"), TEXT("They are polite, and they are firm, and they have made tea. Their children are playing outside the door, and three of them are coughing."), true,
				{
					FWay(TEXT("Sit down with them, for as long as it takes"), S::Diplomacy, D::Medical, 40.f, TEXT("It takes ten hours, and the doctor has to hear about a good many grandmothers. Then the oldest woman there rolls up her sleeve, and says that it had better be a clean one."), TEXT("Ten hours, and a great deal of tea. They thank the doctor for coming.")).Bold().Pays(1.3f).Takes(10.f).Lived(TEXT("Parley.Held"), TEXT("Parley.Failed")),
					FWay(TEXT("Treat those who ask, and leave the rest of it with their midwife"), S::Medicine, D::Medical, 48.f, TEXT("Ninety ask. The rest of it is left in a cold box with a label on it, and with somebody whom they trust more than us."), TEXT("Thirty ask. The rest of it is left in a cold box, and the midwife does not say what she means to do with it.")).Pays(0.7f).Lived(TEXT("Rescue"), None).Or(TEXT("Midwife")),
					FWay(TEXT("Take the children first. The law allows it"), S::Security, D::Security, 48.f, TEXT("The law does allow it. Every child there will live, and not one person there will speak to a Starfleet doctor again."), TEXT("The law does allow it. Eleven of them are hidden somewhere, and nobody will say where.")).Pays(0.6f, 0.f).Lived(TEXT("Captain.Unfair"), TEXT("Captain.Unfair")).Or(TEXT("Law")),
				});
				break;
			}
		}

		void Patrol(FMission& M, int32 n)
		{
			M.Standing = 12;
			switch (n)
			{
			case 0:
				M.Title = TEXT("Patrol {T}");
				M.Brief = TEXT("Starfleet has reports of {G} ships near {T}. Show the flag, sweep the system, and deal with what is there without starting a war.");
				Put(M, TEXT("Sweep"), TEXT("{T}, swept once. There is a contact at the edge of range, and she is not answering."), true,
				{
					FWay(TEXT("Lie dark behind something, and see what she is doing"), S::Science, D::Science, 74.f, TEXT("She is laying buoys, one every hour, very neatly, on our side of the line. When she has gone home we go round and take them up again."), TEXT("She finds us before we find her out. There is nothing so awkward as to be found behind a rock.")).Bold().Pays(1.4f).Takes(8.f).Learns(60).Sits(0.f, -0.04f).Lived(TEXT("Discovery"), TEXT("Contact.Hostile")),
					FWay(TEXT("Close with her, shields up, and see her off"), S::Tactical, D::Tactical, 72.f, TEXT("She goes. Starfleet notes that the line was held."), TEXT("She goes, and puts a shot across us on her way that takes the paint off. Starfleet notes that the line was held, and asks what with.")).Bold().Hurts(0.15f).Sits(-0.05f, -0.1f).Lived(TEXT("Contact.Hostile"), TEXT("Contact.Hostile")),
					FWay(TEXT("Hail her, and hold where we are"), S::Diplomacy, D::Command, 28.f, TEXT("She answers: {a G} survey ship, lost, and embarrassed about it. Courtesies are exchanged, and a heading."), TEXT("She answers with a sensor lock, and leaves at speed.")).Pays(0.7f).Sits(0.04f, 0.f).Lived(TEXT("Contact.Friendly"), TEXT("Contact.Hostile")),
				});
				break;
			case 1:
				M.Title = TEXT("An ear at {T}");
				M.Brief = TEXT("Somebody has been reading Starfleet's mail from somewhere near {T}. The {Gs} have said that it is not them, and they had not been asked.");
				Put(M, TEXT("The ear"), TEXT("It is on a rock of no account, under a net the colour of the ground: a dish, a power cell, and a hut with one chair in it. The chair is still warm."), true,
				{
					FWay(TEXT("Leave it where it is, and give it something to listen to"), S::Operations, D::Operations, 78.f, TEXT("It hears about a fleet that does not exist, on its way to a place of no interest. By the evening somebody is asking somebody else about it, in {G}."), TEXT("They know by the evening. The next thing it sends is a line of our own cipher, with the mistakes corrected.")).Bold().Pays(1.4f).Takes(6.f).Learns(40).Lived(TEXT("Discovery"), None).Or(TEXT("Fed")),
					FWay(TEXT("Take it to pieces, and bring the pieces home"), S::Engineering, D::Engineering, 76.f, TEXT("It comes apart in the right order. The cipher people will be happy until the spring."), TEXT("It comes apart all at once. Somebody had thought of that.")).Bold().Hurts(0.4f).Pays(1.25f).Learns(80).Sits(-0.06f, -0.03f).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")),
					FWay(TEXT("Leave a note on the chair"), S::Command, D::Command, 40.f, TEXT("It says that we have been, and that the roof leaks. Before the ship is out of the system the hut has been taken down, and somebody has sent a receipt for it."), TEXT("It says that we have been. Nobody can agree afterwards on who signed it.")).Pays(0.6f).Sits(0.05f, 0.f).Lived(TEXT("Contact.Friendly"), None),
				});
				break;
			default:
				M.Title = TEXT("Over the line at {T}");
				M.Brief = TEXT("{a G} ship has crossed into {T}, on our side, without a word to anybody. Starfleet wants her seen off.");
				Put(M, TEXT("On our side"), TEXT("She is not raiding. She is drifting. Her drive is out, her captain has not mentioned it, and he is not going to. There is a good deal of frost on her ports."), true,
				{
					FWay(TEXT("Send our engineers across"), S::Engineering, D::Engineering, 76.f, TEXT("Nine hours, and four of them spent persuading him. She goes home on her own drive, and he sends over a bottle of something that the doctor locks up."), TEXT("Halfway through it somebody over there takes a spanner for something else. They are got back. She is adrift still, and now she is angry.")).Bold().Hurts(0.25f).Pays(1.3f).Takes(9.f).Sits(0.2f, -0.06f).Lived(TEXT("Rescue"), TEXT("Away.Danger")),
					FWay(TEXT("Say nothing about it, and offer her a tow"), S::Helm, D::Helm, 50.f, TEXT("He says that he had been thinking of going that way. She is let go a little over the line. He does not say thank you. He dips her lights, once."), TEXT("He says that he had been thinking of going that way. The tow parts twice, and he has something to say about it each time.")).Pays(0.8f).Takes(4.f).Sits(0.1f, 0.03f).Lived(TEXT("Contact.Friendly"), None),
					FWay(TEXT("Take her in charge, crew and all: she is over the line"), S::Security, D::Security, 74.f, TEXT("It is the law, and it is done by the law. There are sixty of them in the cargo bay, and none of them will eat."), TEXT("It is the law. He blows her locks himself, sooner than have it done to her. There are forty of them in the cargo bay.")).Bold().Apart().Pays(1.2f, 0.f).Sits(-0.2f, -0.3f).Lived(TEXT("Contact.Hostile"), TEXT("Loss.Civilians")).Or(TEXT("Charged")),
					Order(TEXT("Tell her to go, as ordered"), D::Tactical, TEXT("He is told to go. He says that he will, when he is ready. He is told again the next day, and there is nobody aboard her then to hear it.")).Apart().Pays(0.3f).Takes(20.f).Sits(-0.1f, 0.f).Lived(TEXT("Loss.Civilians"), None),
				});
				break;
			}
		}

		void Explore(FMission& M, int32 n)
		{
			M.Standing = 20;
			M.Title = n == 0 ? TEXT("Chart {T}") : n == 1 ? TEXT("{T}, forty years on") : TEXT("Room at {T}");
			M.Brief = n == 0 ? TEXT("Starfleet wants {T} charted: nobody has been there. The leg is a long one, and the chart is the ship's to make: the star, its worlds, and whatever waits there.")
				: n == 1 ? TEXT("Starfleet sent a probe to {T} forty years ago. It got there, sent one picture, and stopped. Nobody has been since. The chart is the ship's to make, and somebody would like to know about the picture.")
				: TEXT("Six thousand people have been on a waiting list for eleven years, and somebody has put a pin in the chart at {T}. Nobody has been there. They would like to know whether it will do.");
			FWay Sv(TEXT("Complete the survey: the star and every world scanned"), S::Science, D::Science, 0.f, TEXT("Every body in the log. The chart is the best that Starfleet will see this year."), None);
			Sv.Learns(300).Lived(TEXT("Discovery"), None).To(1, 1); Sv.O.bNeedsSurvey = true;
			Put(M, TEXT("In the system"), TEXT("The star fills the forward screen, and the sensors count its worlds. Starfleet wants a chart, and a chart means the survey."), true,
			{
				Sv,
				FWay(TEXT("Send the shuttle down to the likeliest world, and call that a chart"), S::Science, D::Science, 74.f, TEXT("Samples, pictures, and a flag on a ridge. The chart is thin, but one world of it is known."), TEXT("The landing is rough, and the party comes back with less than they went for.")).Bold().Pays(0.7f).Hurts(0.3f).Learns(180).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")).To(1, 1),
			});
			switch (n)
			{
			case 0:
				Put(M, TEXT("The chart"), TEXT("The data is in. It wants a name and a signature."), false,
				{
					FWay(TEXT("Name it, and file the chart"), S::Command, D::Command, 25.f, TEXT("Filed. The name goes on the charts of every ship in the fleet."), TEXT("Filed, after a fashion. The cartographers will tidy it.")).Learns(60).Lived(TEXT("Discovery"), None),
				});
				break;
			case 1:
				Put(M, TEXT("The picture"), TEXT("The probe is where it stopped, in a slow orbit of the star. The picture was of this: the star, and a dark mark on it. There is no mark on it now. Starfleet has always said that it was dirt on the lens. The lens is clean."), true,
				{
					FWay(TEXT("Bring the probe aboard, and ask it"), S::Engineering, D::Engineering, 76.f, TEXT("It has one more picture in it, which was never sent. It is the same as the first, but for the mark. The mark has moved."), TEXT("Forty years of cold have made glass of it. It is brought aboard with a dustpan.")).Bold().Pays(1.3f).Learns(220).Lived(TEXT("Discovery"), None),
					FWay(TEXT("Look for the mark"), S::Science, D::Science, 54.f, TEXT("A cloud of dust and small ice, on an orbit of forty-one years. It will be back in the spring, and now there is a date for it."), TEXT("Six hours, and the star is as clean as the lens.")).Takes(6.f).Learns(120).Lived(TEXT("Discovery"), None),
					Order(TEXT("File the chart. It was dirt on the lens"), D::Command, TEXT("Filed. Somebody in the science section will not let it go.")).Pays(0.7f),
				});
				break;
			default:
				Put(M, TEXT("Will it do?"), TEXT("There is nothing here that anybody would call home at first sight. There is somewhere that could be made into one, by people who meant it. Six thousand of them are going to read whatever is written here."), true,
				{
					FWay(TEXT("Live on it for a day and a half, and then say"), S::Science, D::Science, 74.f, TEXT("They come back filthy and cheerful, with a list of what to bring. It is the most-read thing that Starfleet has put out in years."), TEXT("They come back the worse for it, and say very little. The report is one line.")).Bold().Pays(1.3f).Hurts(0.25f).Takes(36.f).Learns(120).Lived(TEXT("Away.Routine"), TEXT("Away.Danger")),
					FWay(TEXT("Write down the truth of it, the bad with the good"), S::Science, D::Science, 50.f, TEXT("Four thousand of them take their names off the list. The others ask what to pack."), TEXT("It reads like a manual. Nobody can tell from it whether we liked the place.")).Learns(60).Lived(TEXT("Discovery"), None),
					Order(TEXT("Tell them no"), D::Command, TEXT("They stay on the list. Somebody moves the pin.")).Pays(0.6f),
				});
				break;
			}
		}

		constexpr EMissionKind Kinds[] = { EMissionKind::Anomaly, EMissionKind::Rescue, EMissionKind::Derelict, EMissionKind::Smuggler, EMissionKind::Contact, EMissionKind::Survey, EMissionKind::Delivery, EMissionKind::Diplomacy, EMissionKind::Medical, EMissionKind::Patrol, EMissionKind::Explore };
		constexpr int32 Counts[] = { 4, 4, 3, 3, 3, 4, 3, 3, 3, 3, 3 };

		using K = EMissionKind;
		const TCHAR* Fleet = TEXT("Starfleet Command");
		const FLater Laters[] = {
			{ K::Anomaly, 0, TEXT("Logged"), 5.f, Fleet, TEXT("A survey ship has been to look at what we had passed by. It took the front off her, and eleven people are hurt. Her captain has read our log of that day, and asks whether that was all that there was to say about it."), -2, 0.f, TEXT("Captain.Unfair") },
			{ K::Anomaly, 1, TEXT("Buoy"), 4.f, TEXT("A tanker, outward bound"), TEXT("Thirty-one aboard, and we passed your buoy at two in the morning, and turned. My compliments to whoever left the light on."), 3, 0.f, TEXT("Rescue"), true },
			{ K::Rescue, 1, TEXT("Tanks"), 6.f, TEXT("The pilgrims"), TEXT("We are at the shrine, all two hundred of us, and there is a lamp lit for the ship. It has her name on it. We hope that it is spelled right."), 2, 0.f, TEXT("Rescue") },
			{ K::Rescue, 2, TEXT("Talked"), 7.f, TEXT("The master of the {S}, as was"), TEXT("I have another ship. She is small and she leaks, and I have called her the Open Door. The cat has settled."), 2, 0.f, TEXT("Contact.Friendly") },
			{ K::Rescue, 2, TEXT("Cut"), 5.f, Fleet, TEXT("The master of the {S} has written to us. It is a very fair letter, which makes it worse. He asks only whether anybody had thought of talking to him."), -2, 0.f, TEXT("Captain.Unfair"), true },
			{ K::Rescue, 2, TEXT("Left"), 4.f, Fleet, TEXT("There has been an inquiry into the loss of the {S}. It asks whether her master was told everything, and whether he was asked twice."), -3, 0.f, TEXT("Loss.Civilians") },
			{ K::Derelict, 0, TEXT("Names"), 6.f, TEXT("The families of the {S}"), TEXT("Twenty-two letters have come for the boarding party. One of them is from a woman who is older now than her father was."), 2, 0.f, TEXT("Contact.Friendly") },
			{ K::Derelict, 1, TEXT("Prize"), 5.f, Fleet, TEXT("Somebody has thought to follow the last bearing in the log of the {S}. There are four boats there, drawn up on a rock. They were alive when our prize crew went by."), -6, 0.f, TEXT("Loss.Civilians"), true },
			{ K::Derelict, 1, TEXT("Bearing"), 4.f, Fleet, TEXT("Another ship came by, and followed the bearing that her boats had gone on. There were four boats on a rock, and sixteen people. She was in time for nine of them."), -3, 0.f, TEXT("Loss.Civilians") },
			{ K::Derelict, 2, TEXT("Letters"), 7.f, TEXT("Starfleet Medical"), TEXT("The vaccine from the {S} has been used for the first time, on eleven hundred people who would have needed a yellow lamp. They have named it for her surgeon."), 4, 0.f, TEXT("Rescue") },
			{ K::Smuggler, 0, TEXT("Talked"), 4.f, Fleet, TEXT("The moon whose name was left under a glass has a warehouse on it, or had. We have not said where the name came from."), 4, 0.f, TEXT("Discovery") },
			{ K::Smuggler, 0, TEXT("Guns"), 6.f, Fleet, TEXT("Four hundred disruptors have turned up in somebody's war. They came by the {S}. It is in her log that she met a ship of ours on the way, and that there was nothing to report."), -6, 0.f, TEXT("Loss.Civilians") },
			{ K::Smuggler, 1, TEXT("Impounded"), 5.f, Fleet, TEXT("The medicine off the {S} has gone out again, by the list. The colony that she was bound for was ninth on it. It had eleven children fewer by then."), -4, 0.f, TEXT("Loss.Civilians"), true },
			{ K::Smuggler, 1, TEXT("Sent"), 4.f, TEXT("The colony's council"), TEXT("The {S} came in with it on the Tuesday, and there has been nobody new in the ward since the Friday. Her master wants it known that he was under contract."), 4, 0.03f, TEXT("Rescue"), true },
			{ K::Smuggler, 1, TEXT("Passed"), 4.f, TEXT("No name given"), TEXT("It got there. You did not see us, and we did not see you. There are some children here who say thank you to nobody in particular."), 0, 0.03f, TEXT("Rescue") },
			{ K::Smuggler, 2, TEXT("Forty"), 5.f, Fleet, TEXT("Thirty of the forty have been found, on a world without a name. They were asked who had let them go by. They could not say, but one of them had read the name on the hull."), -8, 0.f, TEXT("Loss.Civilians") },
			{ K::Smuggler, 2, TEXT("Paid"), 6.f, Fleet, TEXT("The master of the {S} has been back to the same market, with our money. Everybody there knows now that we pay."), -4, 0.02f, TEXT("Captain.Unfair"), true },
			{ K::Smuggler, 2, TEXT("Followed"), 5.f, TEXT("Three hundred and forty people"), TEXT("We are all home, or somewhere that will do. There were two hundred names to sign this, and then there was no more room."), 4, 0.f, TEXT("Rescue"), false, true },
			{ K::Survey, 1, TEXT("Hollow"), 5.f, TEXT("Starfleet Security"), TEXT("The derrick at {T} belonged to a company that did not exist. It had eleven other worlds on its books. It does not have them now."), 4, 0.f, TEXT("Discovery") },
			{ K::Survey, 1, TEXT("Signed"), 5.f, Fleet, TEXT("A surveyor's party has put down on the northern plain of {T}, by our figure, and has gone through it. Nobody was killed. It is our signature on the figure."), -5, 0.f, TEXT("Captain.Unfair") },
			{ K::Survey, 3, TEXT("Shut"), 7.f, TEXT("The Academy of Sciences"), TEXT("What was under the stones at {T} is a kind of life that nobody has met before, and it is older than we are. The company has withdrawn its complaint."), 4, 0.f, TEXT("Discovery"), true },
			{ K::Survey, 3, TEXT("Dirt"), 7.f, TEXT("The Academy of Sciences"), TEXT("There was one patch of it left at {T} when somebody thought to look. It was alive, and it was like nothing else there is. The rest is under a landing ground. We are told that a ship signed for it."), -12, 0.f, TEXT("World.Lost") },
			{ K::Delivery, 1, TEXT("Round"), 6.f, TEXT("{T}"), TEXT("He died in his sleep, three nights after you left, at his own window. There was one more song: four lines, about going round a place slowly and saying its names. He said that the ship was to have it first."), 2, 0.f, TEXT("Contact.Friendly") },
			{ K::Delivery, 2, TEXT("Hens"), 3.f, TEXT("Mr. Ochoa"), TEXT("Five hundred and ten. I have it in writing that it was to be nine hundred. Could I have the others?"), -1, 0.f, None },
			{ K::Diplomacy, 1, TEXT("Cook"), 5.f, TEXT("{T}"), TEXT("The cook is back. Their surgeon said that it was the envoy's heart. He has not said anything about it himself, and he has not gone back to the kitchen."), -3, 0.f, TEXT("Captain.Unfair") },
			{ K::Diplomacy, 2, TEXT("Stayed"), 5.f, TEXT("Starfleet Intelligence"), TEXT("He has begun to talk. He was not a thief. He had seen what was being loaded at a moon that we had taken for a farm."), 6, 0.f, TEXT("Discovery") },
			{ K::Diplomacy, 2, TEXT("Back"), 5.f, Fleet, TEXT("We have asked after the young officer who was sent back from {T}. There is nobody of that name in their service. They say that there never was."), -4, 0.f, TEXT("Captain.Unfair") },
			{ K::Medical, 0, TEXT("Source"), 5.f, TEXT("{T}"), TEXT("It is back. It was in the water all the time. We have found it now ourselves, and it took us longer than it need have, and it cost more."), -5, 0.f, TEXT("Loss.Civilians") },
			{ K::Medical, 2, TEXT("Midwife"), 7.f, TEXT("{T}"), TEXT("All four hundred have had it, one at a time, by the back door and after dark. Nobody here has changed her mind, you understand. The midwife asks for another box."), 5, 0.f, TEXT("Rescue"), true },
			{ K::Medical, 2, TEXT("Law"), 6.f, TEXT("{T}"), TEXT("There has been another sickness among them, a small one. They did not send for anybody. We heard of it when it was over."), -6, 0.f, TEXT("Loss.Civilians"), true },
			{ K::Patrol, 1, TEXT("Fed"), 4.f, TEXT("Starfleet Intelligence"), TEXT("Two of their squadrons have gone to a place of no interest to look for a fleet that does not exist. It will be a month before they are sure."), 4, 0.f, TEXT("Discovery") },
			{ K::Patrol, 2, TEXT("Charged"), 5.f, Fleet, TEXT("Those taken at {T} have been exchanged for three of ours, whom nobody had told us about. It was done on a bridge, at night, and nobody shook hands."), 3, 0.05f, TEXT("Rescue"), true },
		};

		int32 IndexOf(EMissionKind Kind) { for (int32 i = 0; i < UE_ARRAY_COUNT(Kinds); ++i) { if (Kinds[i] == Kind) { return i; } } return INDEX_NONE; }
	}

	int32 Tellings(EMissionKind Kind) { const int32 i = IndexOf(Kind); return i == INDEX_NONE ? 0 : Counts[i]; }

	bool Fits(EMissionKind Kind, int32 Telling, const FPlace& At)
	{
		using K = EMissionKind; if (Telling < 0 || Telling >= Tellings(Kind)) { return false; }
		switch (Kind)
		{
		case K::Survey: return Telling < 2 || At.bAir;   // (weather, and what lives under stones)
		case K::Anomaly: return Telling != 1 || !At.bHome;   // (nobody finds a dead star on Earth's doorstep)
		case K::Rescue: return Telling != 2 || At.bStar;   // (she is falling towards one)
		case K::Derelict: return Telling != 2 || !At.bHome;   // (nor a plague ship that has burned her lamp for thirty-one years)
		case K::Contact: return !At.bHome;
		case K::Delivery: return Telling != 0 || !At.bBase;   // (a starbase does not sit in the dark for want of a generator)
		case K::Medical: return Telling != 1 || !At.bBase;   // (and has more than one doctor)
		case K::Diplomacy: return Telling != 2 || !At.bHome;   // (Earth is not an office there)
		default: return true;
		}
	}
	bool FitsAny(EMissionKind Kind, const FPlace& At) { for (int32 n = 0; n < Tellings(Kind); ++n) { if (Fits(Kind, n, At)) { return true; } } return false; }
	float HoursFor(EMissionKind Kind, int32 Telling) { return Kind == EMissionKind::Rescue && Telling == 1 ? 9.f : 24.f; }

	TConstArrayView<const TCHAR*> Whom(EMissionKind Kind, int32 Telling)
	{
		static const TCHAR* Any[] = { TEXT("Klingon"), TEXT("Romulan"), TEXT("Orion"), TEXT("Andorian"), TEXT("Tellarite") };   // (Vulcans do not fall out over a harbour due)
		static const TCHAR* Stately[] = { TEXT("Klingon"), TEXT("Romulan"), TEXT("Andorian"), TEXT("Tellarite") };
		static const TCHAR* Across[] = { TEXT("Klingon"), TEXT("Romulan"), TEXT("Orion") };
		static const TCHAR* Empires[] = { TEXT("Klingon"), TEXT("Romulan") };
		if (Kind == EMissionKind::Diplomacy) { return Telling == 0 ? TConstArrayView<const TCHAR*>(Any) : Telling == 1 ? TConstArrayView<const TCHAR*>(Stately) : TConstArrayView<const TCHAR*>(Across); }
		if (Kind == EMissionKind::Patrol) { return Telling == 0 ? TConstArrayView<const TCHAR*>(Across) : TConstArrayView<const TCHAR*>(Empires); }
		return {};
	}

	const TCHAR* const WentIll = TEXT("WentIll");
	const TCHAR* const LeftAlone = TEXT("nothing was done about it");

	int32 Choose(EMissionKind Kind, const TArray<FMission>& Told, const FPlace& At, FRandomStream& R)
	{
		const int32 N = Tellings(Kind); if (N == 0) { return -1; }
		TArray<int32> Times; Times.Init(0, N); int32 Last = -1;
		for (const FMission& M : Told) { if (M.Kind == Kind && Times.IsValidIndex(M.Telling)) { ++Times[M.Telling]; Last = M.Telling; } }
		int32 Least = MAX_int32; TArray<int32> Best;
		for (int32 n = 0; n < N; ++n)
		{
			if (n == Last || !Fits(Kind, n, At) || Times[n] > Least) { continue; }
			if (Times[n] < Least) { Least = Times[n]; Best.Reset(); } Best.Add(n);
		}
		if (Best.Num() > 0) { return Best[R.RandRange(0, Best.Num() - 1)]; } return Fits(Kind, Last, At) ? Last : 0;   // (the same again, where nothing else can be true there)
	}

	FString Named(const TCHAR* Text, const FMission& M)
	{
		const FString G = M.Group.IsNone() ? FString(TEXT("foreign")) : M.Group.ToString(), T = M.TargetName.IsEmpty() ? FString(TEXT("here")) : M.TargetName;
		FString Ship = M.TargetName; for (const TCHAR* Kind : { TEXT("S.S. "), TEXT("Orion freighter ") }) { Ship.RemoveFromStart(Kind); }
		const TCHAR First = G.Len() > 0 ? FChar::ToLower(G[0]) : TEXT('x'); const FString One = (First == TEXT('a') || First == TEXT('e') || First == TEXT('i') || First == TEXT('o') || First == TEXT('u') ? TEXT("an ") : TEXT("a ")) + G;
		FString Out = Text; Out.ReplaceInline(TEXT("{T}"), *T); Out.ReplaceInline(TEXT("{S}"), *Ship); Out.ReplaceInline(TEXT("{G}"), *G); Out.ReplaceInline(TEXT("{Gs}"), *(G + TEXT("s")));
		if (Out.StartsWith(TEXT("{a G}"))) { Out = One.Left(1).ToUpper() + One.Mid(1) + Out.Mid(5); }
		Out.ReplaceInline(TEXT("{a G}"), *One);
		return Out;
	}

	void Tell(FMission& M, int32 Telling, const FPlace& At)
	{
		M.Telling = Telling; M.Stages.Reset();
		switch (M.Kind)
		{
		case EMissionKind::Anomaly: Anomaly(M, Telling); break;
		case EMissionKind::Rescue: Rescue(M, Telling); break;
		case EMissionKind::Derelict: Derelict(M, Telling); break;
		case EMissionKind::Smuggler: Smuggler(M, Telling); break;
		case EMissionKind::Contact: Contact(M, Telling); break;
		case EMissionKind::Survey: Survey(M, Telling); break;
		case EMissionKind::Delivery: Delivery(M, Telling); break;
		case EMissionKind::Diplomacy: Diplomacy(M, Telling); break;
		case EMissionKind::Medical: Medical(M, Telling, At.bStation); break;
		case EMissionKind::Patrol: Patrol(M, Telling); break;
		case EMissionKind::Explore: Explore(M, Telling); break;
		default: return;
		}
		const auto Name = [&M](FString& Text) { Text = Named(*Text, M); };
		Name(M.Title); Name(M.Brief);
		for (FMissionStage& St : M.Stages) { Name(St.Text); for (FMissionOption& O : St.Options) { Name(O.Text); Name(O.SuccessText); Name(O.FailText); } }
	}

	const FLater* Later(const FMission& M)
	{
		if (M.Exit.IsNone()) { return nullptr; }
		for (const FLater& L : Laters) { if (L.Kind == M.Kind && L.Telling == M.Telling && M.Exit == FName(L.Exit)) { return L.bEither || !M.Marks.Contains(FName(WentIll)) ? &L : nullptr; } }
		return nullptr;
	}
	TConstArrayView<FLater> AllLater() { return Laters; }

	float Share(const FMissionOption& O, bool bSuccess) { return bSuccess ? O.Pays : O.PaysIfNot > FMissionOption::AThird ? O.PaysIfNot : O.Pays * (O.NextOnFail >= 0 ? 0.6f : 1.f / 3.f); }

	TConstArrayView<const TCHAR*> Civilians()
	{
		static const TCHAR* N[] = { TEXT("Calypso"), TEXT("Meridian"), TEXT("Brightwater"), TEXT("Alderaan Dawn"), TEXT("Kestrel"), TEXT("Halcyon"), TEXT("Tanager"), TEXT("Sable Coast"), TEXT("Wayfarer"), TEXT("Elan"), TEXT("Marigold"), TEXT("Tycho's Hope"),
			TEXT("Arabella"), TEXT("Corncrake"), TEXT("Dunlin"), TEXT("Evangeline"), TEXT("Fulmar"), TEXT("Gallant Maid"), TEXT("Harbinger"), TEXT("Isolde"), TEXT("Jessamine"), TEXT("Kittiwake"), TEXT("Larkspur"), TEXT("Mirabelle"), TEXT("Nightjar"), TEXT("Ondine"), TEXT("Pelican Bay"), TEXT("Quillon"),
			TEXT("Rosamund"), TEXT("Sandpiper"), TEXT("Thistledown"), TEXT("Umbra"), TEXT("Verbena"), TEXT("Whimbrel"), TEXT("Xanthe"), TEXT("Yellowhammer"), TEXT("Zephyrine"), TEXT("Bellwether"), TEXT("Candlemas"), TEXT("Dover Beach"), TEXT("Esmeralda"), TEXT("Fairweather Jane"), TEXT("Guillemot"), TEXT("Hollyhock") };
		return N;
	}
	TConstArrayView<const TCHAR*> Orions()
	{
		static const TCHAR* N[] = { TEXT("Vashti"), TEXT("Kessa"), TEXT("Zhalan"), TEXT("Oreth"), TEXT("Tamuro"), TEXT("Belisk"), TEXT("Narava"), TEXT("Qel-Dorn"),
			TEXT("Ashkara"), TEXT("Borosh"), TEXT("Dhelani"), TEXT("Emirra"), TEXT("Ghantu"), TEXT("Hezzik"), TEXT("Irundal"), TEXT("Jorvanna"), TEXT("Lazhir"), TEXT("Mekhane"), TEXT("Olvessa"), TEXT("Pashtal"), TEXT("Rhozen"), TEXT("Suvanni"), TEXT("Tirzhet"), TEXT("Uldara"), TEXT("Vezhan"), TEXT("Yasmeth") };
		return N;
	}
}
