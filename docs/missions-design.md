# Missions

How missions come to the ship, how they run, and what they leave behind. The crew's side of this (checks, parties,
experiences) is in `crew-design.md` §4 and §8; this is the mission side. Code: `unreal/Source/Slonk/Missions.h/.cpp`,
`MissionPanel.h/.cpp`; the texts and figures of the everyday ones are in `EverydayMissions.h/.cpp`.

## 1. Three sources

A mission is one of three things, and the game says which it was.

- **Starfleet's orders** arrive over subspace as messages in the inbox, every six to fourteen ship's hours while
  fewer than two of Starfleet's are open. Each names an admiral, a brief and a deadline in stardates: the leg to the
  target at warp 7 plus two to four days (a board's one and a half to three), so it is reachable at any pace. Surveys,
  parleys, outbreaks, patrols, supply runs: the fleet's work, and never the same kind twice running. What is asked of her goes by
  what Starfleet thinks of her (§4). They are *offered*: accept them or let them lapse.
  Letting one lapse costs 2 of Starfleet's regard, and dropping one accepted costs half of what it was worth; the crew notice too. An
  offer that she could not reach in time any more, at twice the pace that it was given for, goes to another ship (`WarnOfDeadlines`); but a ship
  that is taken up again at a dock gets as many days more as that is further off than where she was left (`WayHours`). A ship that has been beaten and can only
  crawl is sent nothing new, and the days of what she was to travel to wait till she is mended (`KeepDays`).
- **A starbase's board** fills when the ship comes alongside a station (within resupply range): three postings of three kinds for
  any ship that will take them, whatever Starfleet thinks of her, shorter deadlines, lesser regard, the station's own concerns (supplies for a colony,
  a survey nobody got to, a dispute, a fever). Posted once per station per ship's day, whatever became of the last batch.
- **What happens in space** happens on its own: a distress call, a dark hull across the course, an Orion freighter
  with her transponder off, a reading the sensors cannot classify, once in a while a ship of no known design. The next
  comes four to eight ship's hours after the last, and looks again in one to three if the ship is busy then. No everyday kind comes again within
  two days, and no rock within four (`RollEvent`), which with five kinds makes it about one in nine hours for a ship that sees to each as it comes
  (half of them within eight). It comes while she is under way at impulse, not alongside, not fighting or with an enemy closing, and not
  already in the middle of one (a beacon's signal keeps, and holds nothing off). These are *active* at once, with a day to deal with them (nine hours, where that is all the air they have: then what takes longer is not to be done any more), and the ones with a vessel spawn one a few hundred
  kilometres off the bow (`ASpaceTraffic::SpawnNamedShip`), holding station: the freighter venting, the derelict,
  the stranger. Each hull is named uniquely (the freighters from a list, Orion freighters by name, an unknown contact by
  its number) so range checks and Set Course find the right one; when the mission closes the hull is retired, and
  beyond three retired hulls the oldest leaves the world. If she is destroyed, or goes, the mission is over with her
  (`HullGone`): destroyed by the ship, it is held against her, and a people first met like that is recorded as hostile. An
  inquest's salvager is the exception: her house sends another. There is no accepting. Nobody had ordered it, so to let one
  go by is no failure, and mostly costs nothing with Starfleet. To leave a call for help unanswered costs a third of what it is worth. Where there is an order that
  lets a thing go, to drop it costs what giving that order costs, and the price is said before (`LeftToIt`). To let its day run out is to have given no
  order, good or bad: it costs nothing then, but the same people think the same of it, and what came of it is heard all the same (`LetBe`).

## 2. The shape of a mission

A mission is a kind, a source, a target, a group, a deadline, and one to three **stages**. A stage is a situation
in a few sentences and two or three **options**. An option names the skill checked, the difficulty, the department
whose people lead the attempt, the experience tag each outcome gives the crew, the text each outcome reads, where
each outcome leads (the next stage, or the end), a risk (the chance that a failure hurts someone of the party) and
science points a success earns.

### The everyday ones

Eleven kinds make up the ship's ordinary days: Anomaly, Rescue, Derelict, Smuggler and Contact on the way, and Survey, Delivery,
Diplomacy, Medical, Patrol and Explore by order. Each is **told in three or four ways** (36 in all), which differ in how things stand and not
only in the words: a rescue is a freighter with a bad reactor, two hundred pilgrims with nine hours of air, a master who will not leave his ship, or a
wreck turning over once in eight seconds. All of a kind are told before any is told again, and never the same twice running,
of those that can be true where it is (`SlonkEveryday::Choose`, `Fits`): no dead star is found by Earth, no starbase sits in the dark for want of a generator. A telling is a function in `EverydayMissions.cpp`, which reads as a list:

    FWay(text, skill, department, difficulty, done, not done).Bold().Pays(1.3f).Sits(0.1f, -0.05f).Or(TEXT("Letters"))

- **Bold** ways can go wrong whoever goes. Over and above the check, luck takes one time in four from those who are only just up to it, and
  one in ten from those who are far beyond it (`UCrewRosterSubsystem::IllLuck`). For a new ship's crew that comes to between one time in eight and one in four,
  by what it is. Nobody is thought the less of for bad luck. Every situation has a way without luck in it, which a new crew nearly always carries, and which is worth less. (At a star to be charted the bold way, a
  boat to one world of it, is the quick one instead, and is worth less than the whole survey.)
  The difficulties are set from what new crews bring (about 95 to 100 with their help, but 60 in diplomacy), and `Slonk.Missions.EverydayRisk` measures it.
- **Pays** is the share of the mission's regard that this way is worth, and what is left of it if it goes badly: a third where that is the end of it, six tenths where there is
  more to come, or what is written. The shares multiply from stage to stage (`FMission::Worth`). To steer clear, to report it and go on, or to let a smuggler go
  is worth nothing or next to it, and counts as having left it (`bLetGo`). Less than nothing is held against her: to let a man go with forty people in his hold, for one.
- **Sits** is how the people it is about take it, done or not. Their regard (`UStandingSubsystem`) moves by that much at once, and their ships treat the
  Enterprise by it from then on: who hails, who keeps off, who shoots first. The same goes for the first meeting with a people, by how that went.
- **Or** names the way out, for what is heard of it later. 32 of them have a word to come, three to seven days on: from the people who were helped, or from
  Starfleet about what was in those crates. It comes to the inbox and the mission's own log, and may move Starfleet's regard, the people's and the crew's (`Laters`).
  What the text says will be remembered has to be there, or the text may not say it.
- **Apart** says that what the crew live in it is not about those people: nobody thinks the better of slavers for having freed forty people from them.

The board says what each way is worth on its line, and under it what it is worth if it goes badly and who would think the better or the worse of us.

The ten kinds of the first round: Survey, Rescue, Diplomacy, Delivery, Anomaly, Medical, Patrol, Contact, Derelict,
Smuggler; the fleet added Support and Assist; exploration (`exploration-design.md`) added Explore (an order), and
FirstContact, PreWarp and Beacon, raised as events by the sector itself on arrival in a catalogue system
(`RaiseEvent`), with a vessel event's hull in a stranger's colours; the frontier (`frontier-design.md`) added
Outpost, Colony and Starbase (orders and postings, carried in stages that each have a place of their own: a
Station with no name is any starbase alongside) and Impact (an event or an order, a real rock in the world, the
deadline its landing). Each is a template in `MakeMission`; the target comes from the galaxy's own names (`PickTarget`: a world
with a surface in another system for a survey; a world that somebody lives on, and who knows that there is anybody else, for an
outbreak, a cargo or talks, or a station for any of the three (Earth asks for neither doctors nor supplies); a station other than the one alongside; another system for a patrol), so every
mission points at somewhere the ship can actually go, and arrival is simply the target's name turning up in the
ship's neighbourhood (the same nearby list the crew's ties use) or the ship being in the named system.

## 3. Acting

An option is taken from the panel (a button per option) or `ship mission act <id> <option>`. The stage must be at
the target if it says so. The **party** is the captain's named one for the mission (`ship mission party <id>
<names>`; if none of them is fit and aboard the option is refused rather than sent with others), else the option's
department: its head and second if fit, then the two best aboard at the skill. The
check is the roster's (`UCrewRosterSubsystem::Check`) with the mission's group, so the party's skills, mood,
stress, facets and their biases toward the people concerned all count, and the summary names who carried it or let
it slip. Then:

- the outcome's text goes in the mission log, and the crew live it: the party as those who were there, the ship
  hearing of it, with the group and the place, and as the captain's choice (`FCrewExperience`);
- a failure with risk may wound or kill someone of the party, through `UShipSystemsComponent::HurtCrewMember`, so
  the medical counts and the roster move together and the next reconciliation agrees;
- science points accrue to the mission and are paid into the science log as one record when it completes;
- the mission moves to the next stage or closes: Completed (the full regard, or a third of it when the last option
  failed but did not end the mission; the everyday ones by their shares, above), or Failed (half the regard lost). `Comes` is the one place that
  says what an option comes to, for the board and for the mission itself. To make contact with a people who have not left their world breaks the Prime Directive, and costs more than such a
  mission is worth even when it goes well.

## 4. Standing and the log

Starfleet's regard is one number, saved, with a title from "facing a board of inquiry" to "the fleet's finest";
it is the campaign's score, and it decides what Starfleet asks of her (`TrustAt`, `IsAskedAt`):

| Starfleet's regard | What she is sent |
|---|---|
| anything | surveys and supply runs; and a rock on its way to people is anybody's |
| −40 and up | patrols as well |
| −10 and up, where a new ship starts | outbreaks, and charts of new space |
| 20 and up | talks, and outposts |
| 60 and up | colonies and starbases |

When that changes Starfleet Command writes to say so, at most once in a ship's day. A game saved before these rules is put right once when it is loaded: what was held
against the ship for things that nobody had ordered, or for orders that she never answered, is given back but for what it costs now (`GiveBack`), and a message says so.

The mission log keeps every
closed mission with its stage-by-stage lines. All of it is in the "Missions" save slot, written a couple of seconds
after any change and loaded with the game instance, like the crew.

## 5. The panel, the HUD, the console

`-` (or Missions from the main computer, `ship ui missions`) opens the board: a tab each for the board (what is
open and what is offered), the inbox, the log and the fleet, with the list and a summary of what is chosen in it. Opened, a mission has the
panel: its situation and its log set to be read, its choices under them, and at the right what the chosen one takes, who
is to go (press their cards) and the button that carries it out ([ui-design.md](ui-design.md)). Sidebar: Accept, Abandon
(confirmed), Set Course (nav target on the mission's target), Crew, Main Menu. The choices are numbered, by the order they stand in: the
number is the key for it and the word for it, and all of the board can be worked by voice ([voice-design.md](voice-design.md#3-the-mission-board-by-voice)). Six
can be swapped into a party at a time, and *Others* brings the next six. The HUD shows one MISSION line: the active mission with the nearest deadline, whether its target
is in range, how long there is, how many more are active and what waits on the board. What is nearly out of time is said once,
while there is still time to go (`WarnOfDeadlines`). The board opens on what has come up since it was last open, and what
dropping or failing something costs is said before it is done. The bridge log carries the operations officer's
"subspace message from Starfleet" and the sightings that start an event. Console: `ship mission list | log | inbox
| read <n> | show <id> | accept <id> | act [<id>] <option> | party <id> <names> | abandon <id> | here | dev <kind>
[orders|board|event] [<telling>] | reset`.

## 6. Puzzles in text: the fold in time

A mission can be a puzzle played on the board, and the mission system has the pieces for one. The first is a **loop
in time** (`EMissionKind::TimeLoop`, "A fold in time": one event in sixteen, never within ten days of the last, or
`ship mission dev timeloop`): one stage the ship lives over and over until she is got out of it, by one of four ways
that each cost something different. What makes it a puzzle and not a list:

- **Acting takes time, and there is not time for everything.** An option can cost hours (`FMissionOption::Hours`,
  on its button). They are lived, carried or not: the crew live them and the stardate moves. A pass has five
  (`PassHours`; `FMission::HoursLeft`), so no pass can do everything, and an option the pass has not the hours for
  is on the board dimmed and refused. The hours are spent by acting and by nothing else: the clock takes none of
  them, and while the ship is held it runs at ×1, so the board can be read at leisure.
- **What is learned is kept; what is made ready is not.** A success can teach the mission something (`GivesMark`,
  kept in `FMission::Marks` from pass to pass), and the option that taught it leaves the board: a thing is found
  out, and its science earned, the once. A success can also make something ready for the rest of the pass
  (`MakesReady`, `FMission::Readied`, undone when the pass ends; `NeedsReady`, `SaferWhenReady`). The stage's text
  is written again each time from both: the same watch, then one line a thing known.
- **Options appear, and close.** An option can need a thing known, or two, or a pass reached (`NeedsMark`,
  `NeedsMark2`, `MinPass`): until then it is not on the board, the console does not list it, and `Act` refuses it.
  It can be closed by a thing learned (`NotIfMark`), and a failure can teach too (`FailGivesMark`).
- **Clues, and a guess that can be wrong.** A mission rolls its particulars (`FMission::Secret`), so the answer is
  another one each time. An option can be a wrong guess (`bWrong`): it fails whoever makes it, with no check, and
  nothing the board or the console shows of it differs from the right one. A wrong guess can cost: a blow to the
  ship (`WrongBlow`), a shorter pass from then on (`FailShortensPass`). What tells right from wrong is in the text
  of what was found.
- **An order is not an attempt.** An option can be carried as given, with no check (`bSure`): there is no skill to
  be got from repeating it.
- **More than one way out.** An option that ends the mission can name the way out it is (`Exit`, kept in
  `FMission::Exit`) and Starfleet's regard for that way (`ExitStanding`); what follows is the way's own. The board
  says what each way will cost, as far as the crew can see it, before it is taken.
- **Later missions remember.** The mission system keeps what earlier missions left (`Remembers`, saved, for good):
  a later one is made differently for it.

A pass ends when its hours are spent, the moment the ship goes to warp to run for it, or when an option's outcome
says so (`ComeRound`). A loop the ship is in does not run out and cannot be abandoned, and the twelfth pass is the
last: no crew is held for good, whatever its checks. Each pass wearies the crew a little (`Time.Loop`). While the
ship is held (`IsHeldInTime`) no orders reach her from Starfleet, no call from the fleet, no starbase's board, and
no other event; the drive is let go the moment it is engaged, and the autopilot with it. The stars' time goes on
with every hour spent: an hour off every other mission's deadline (a rock already in flight keeps its own time).
A burned world's call that she was on her way to can still be come to after it, by a ship that goes straight on.

### The fold

A lock left on an old road by the people who raised the rings and the standing stones. It holds a ship with a live
drive in one closed watch. What there is to find, and what each costs:

| Found by | Hours | Needs | It teaches |
| --- | --- | --- | --- |
| Scan the fold | 2 | | The fold has the ship by her drive's field; there is a dead hull in it, and a hard point at the seam |
| Hail Starfleet | 1 | | The hail comes back before it is sent |
| Ask the doctor | 1 | the second pass | What a watch learns is carried through the closing; a ship might be |
| Send a probe to the hard point | 3 | the fold | The stone: a lock, calling in five beats, wanting an answer |
| Board the dead hull | 2 | the fold | The answer her people gave, which did not serve them |
| Read the stone's faces | 2 | the stone | An answer its makers would not have taken |
| Rig for a blow | 1 | the fold | (made ready, this pass only: a third of every blow, and of the risk) |
| Run for clear space | 0 | | (an order: the pass is given up, and the next begins) |

The stone takes one answer of three (its call as given, its call turned about, silence for its length). The dead
hull rules out one wrong answer and the stone's faces the other; either alone leaves an even guess. A wrong answer
is refused: a blow to the ship (25 hull points by her own model of a blow with no place to it: a system damaged,
casualties), the pass over, every pass after an hour shorter (never under three), and the answer known for wrong.

| Way out | Hours | Needs | Regard | What follows |
| --- | --- | --- | --- | --- |
| Answer the stone | 1 | the stone | 50 | Science 250. The road knows the ship: every later fold's stone is known at sight (its scan and probe are not there to be done again) |
| Shut the core down cold | 4 | the fold | 35 | Science 60. No warp for twelve hours while the core is lit again |
| Torpedo the hard point | 1 | the fold | 20 | A blow to the ship (70 hull points; a third if she was rigged). Every later stone is harder to answer (95 for 80). It can be done without ever learning what the hard point was |
| Ride the closing through | 1 | the fold, the echoes | 30 | Science 150. Thrown five to eleven days on: other missions' deadlines pass. The crew's own days do not move (a promise is no nearer broken) |
| (none: the twelfth pass) | | | 0 | The fold lets a worn ship go. The core is cold, as above |

The regard is less three for every pass after the first, never under ten. Torpedoing can be done on the first pass
(scan, rig, fire); every other way on the second at the soonest, by a crew whose checks all carry; a full
investigation and the right answer is two passes with not an hour to spare (scan and probe; hull, faces and the
answer). Guessing blind costs a wrong answer on the average, and its blow.

## 7. A puzzle with a body: the leviathan alongside

The second puzzle is built of the same pieces as the fold (§6), and has a body in space that the ship herself can
act on (`EMissionKind::Leviathan`, "A leviathan alongside"; the body is `ALeviathan`, Leviathan.h). It comes one
event in sixteen (the sixteenth after the fold's, of the same separate draw, so every other event falls as it did),
never within ten days of the last, and only in open space with a core that could take the ship away from it; or
`ship mission dev leviathan`.

A living thing nine kilometres long, cased in rock and wreck, a light in every seam of its case and one worked stone
of the old road's make set in its head, comes up from astern and lays itself along the starboard beam. It wants one
thing of the ship, of four, another each time (`FMission::Secret`): **plate** for its case, **quiet** (her drive
lies across its hearing of the road), **lee** from the star's flare, or **hands** to clean what it cannot reach.
Four officers read it four ways on the board, each with what acting on that reading would cost.

- **The hours are the distance.** It has so many hours of work before it is against the hull (seven;
  `PassHours`, `HoursLeft`, as a fold's pass has, and the one pass only). Acts on the board spend them, carried or
  not, and the first shot of the ship's guns into it takes one; nothing else does: the clock is held at ×1 while it
  is alongside (`IsCompanyAlongside`) and the mission does not run out. It lies 1 km off the beam and 1.3 km more for every hour left (`ALeviathan::StationCm`: ten
  kilometres at seven hours, inside the phasers' and the torpedoes' reach from the first), and comes on as they are
  spent. At no hours nothing is forced: what costs hours is refused, and the captain stands fast, fires, or runs.
- **Three findings, each striking out one reading.** Its call (1 h), its track (2 h) and what a boat sees along it
  (2 h) each say one thing against one want it has not, a different one each: all three leave the one it has, two
  leave an even pair. Three findings and the gift fit seven hours unless the gift is the cold core. The findings'
  checks are surer than the gifts' (55, 60 and 65 against 70 and 75), so that a crew which carries a gift only three
  times in four still does better by finding out than by guessing (by a few points of regard, the science, and the
  prices spared).
- **Every way's price is on the board before it is taken**, in words that do not tell what it wants: each gift's
  beside the officer who reads it so; that a wrong gift, a shot and a leaving are each held against the ship when
  the right thing is given; what standing fast can take besides the blow; what leaves it astern, and that a cold
  core does not.
- **Four gifts, one of them wanted.** Nothing the board or the console shows of a gift tells which. A gift it does
  not want is done as ordered, with no check: its hours and one more, its price all the same where the price is in
  the giving, twelve off the regard when the right one is found, and that gift off the board.

| Gift | Hours | Its price |
| --- | --- | --- |
| Plate | 1 | The spare-parts lockers emptied and 35 off the hull, wanted or not |
| Quiet (the core shut down cold) | 3 | No warp for twelve hours, wanted or not; and a cold ship cannot leave it at warp |
| Lee | 2 | Wanted: a day and a night in her shadow (22 hours more, lived at once: every other deadline so much nearer) |
| Hands | 2 | Wanted: a watch on its hide (6 hours more). Unwanted, or the check failed: someone of the party may be hurt (0.35) |

| Way of parting | Regard | What follows |
| --- | --- | --- |
| Given what it wants | 45 | Science 200, and the findings' 240. Less 12 for each wrong gift and for a shot fired into it, less 6 for each time it was left astern, never under 5. Its kind know the ship: the next one's call is read as it comes up (`Leviathan.Given`) |
| Stood fast (an order: no hours, no check, always on the board) | 10 | Science 150. It takes what it came for in its own way: a hard blow (60 hull points by the ship's own model of a blow: a system damaged, casualties), and by what it wanted a strake of hull (35) or the core out (twelve hours cold). Nothing remembered |
| Driven off by the ship's own guns | 0 | Science 120 (pieces of its case). The first shot into it costs an hour and is held against her; 600 points of damage turn it, and it strikes as it goes (35 hull points). The crew carry it (`Beast.Harmed`, the kinder the harder), and its kind remember: the next comes on with two hours fewer (`Leviathan.Blooded`) |
| Left astern (warp with a live core; or down into a world's air, or to ground) | 0 | Closed as the captain's leaving, not a mission completed. What was learned is kept (a shot fired and the gifts it refused with it), and the same creature with the same want and the same body is the next of its kind to come, once two days are out and the board is clear (`Leviathan.Astern`; a fold in time drawn first still comes first), with two hours fewer each time, never under three. The third leaving is the last: it turns back to its road |

Given what it wants and one burned unsay each other. What the old road left counts too: a ship that answered a
lock (`Lock.Answered`) can show it the road's five beats (an order, one hour) and it gives her three hours back,
the once; one that broke a lock (`Lock.Broken`) gets an hour fewer, unless its kind have had better of her since.

**In space.** The body keeps the ship's course and speed (it is placed from her each frame, once she has moved and
the origin has shifted, so her helm, her beam, her phasers and the HUD all find it where it is: at impulse a frame
of her travel is more than a thousand kilometres), turns as she turns, and is nearer with every hour spent. (Her
torpedoes fly in the world's own frame, as at anything that keeps pace with a ship under way: they are sure of it
only from a ship at rest.) It shows
what is done: a pale band of light down its length for a finding or the beats, amber for a thing misread or a shot,
blue when a tractor beam is tried, the ship's or her shuttle's (which finds nothing it can hold: Engineering says
so); a lash, white from end to end and in along the hull, as it takes what it came for or is driven off; and its
lights low as it goes with what it wanted. Going, it draws off ahead and away as the ship sees it; left astern, it
stays where it was and the ship goes. The ship flies through it unchecked. Only the ship's own guns count against
her (a cube's torpedo that bursts on it is not her shot); they land on any part of it, and it is never destroyed.
The scanner makes nothing of it: what is to be learned is on the board. When it comes alongside the autopilot is
let go and the way it had on her taken off, the once (a leg that went to warp of itself, or carried on down into a
world's air, would leave it astern with nobody having chosen to).

## 8. A puzzle that answers in centuries: a world under glass

The third puzzle (`EMissionKind::GlassWorld`, "A world under glass"; the rules are `SlonkGlass` and the body
`AGlassWorld`, both in GlassWorld.h). It comes one event in sixteen (the sixteenth after the leviathan's, of the same
separate draw), never within ten days of the last, and only with a live core and nothing else about: no world or
station within thirty thousand kilometres, no star within ten of its radii and thirty thousand
kilometres more, and no wormhole (`FMissionShipState::bDeepSpace`). Or
`ship mission dev glassworld`.

A shell of glass four hundred kilometres across stands off the bow, with a sea, weather and towns under it, and a
people who have a name. A century goes by in there to the ship's hour. There is no sun under the glass, only a lamp
that goes round, and it has eight hours left in it. When it goes out they go with it.

**What is to be done** is on the board from the first line. The shell opens from inside: two wheels, one at each
pole, turned in the same hour. For that they need flight and wireless, treaties that are kept, and nobody left who
takes the ship for a sign or a god; and they have to be told of it. The board says at every hour how they stand on
each of the three, and the captain compares.

**What is to be found out** is what sort of people they are. The ship can put one thing into each century, and what
they make of it is by their temper, one of four, which nothing on the board tells:

| | Sums and metals | Other worlds' peace | What the ship is | Nothing |
| --- | --- | --- | --- | --- |
| **Makers** | two steps of learning, one of peace lost | a step of peace | a step less wonder | a step of learning, one of peace lost |
| **Keepers** | one step | one step | one step | no change at all; and the same thing twice running is taken for a copy |
| **Rivals** | one step of learning, one of peace lost | nothing, until they are in armed camps; then two steps | one step | a step of peace lost |
| **Waiters** | nothing while the ship is a sign, else one step; and a step more wonder | nothing while the ship is a sign, else one step | two steps | a step of learning lost while the ship is a sign |

Rivals in armed camps learn a step a century from fear, but for the century they are sent the peace in. A sending whose
check fails is a century with nothing in it. At war from pole to pole with engines they lose the engines and begin
again from the mills; with more than engines they burn, and it is over.

- **Watching is how it is learned.** Each century's account goes on the board in their own words and stays there (the
  last four; the rest in the log), with how they stood after it. The accounts are told so that each belongs to one
  people only, and none says the rule. Two or three centuries are enough to know them by, and they are not lost ones,
  since the first sendings are wanted in any case.
- **It can be done, and not by rote.** Every temper from every start can be brought to open the shell in four to seven
  centuries. A captain who knows what they are and plays it as well as it can be played, with checks that carry nine
  times in ten, sees it open about eight times in ten at the worst. No one order of eight sendings opens more than
  ten of the sixteen worlds there can be, however lucky the checks.
- **An officer can go and live there.** One is put down for a minute of the ship's: no hour of the lamp, and twenty
  months of that officer's life. They come back that much older, with a mark in their file for good, and (if it went
  well) with what those people are, in their own words, on the board. The board says who it would be. It is the one way
  to be told, and somebody pays for it.
- **The hours are spent by acts alone.** The clock is held at ×1 in range (`IsOffGlassWorld`) and takes nothing from the
  lamp; out of range nothing can be done and nothing is lost by it, until she is a million kilometres off and has left
  them (the helm says so as she goes out of hail). The core's output buys three hours, the once, for a core
  twelve hours cold and a step more wonder.

| Way of parting | Regard | What follows |
| --- | --- | --- |
| Opened from inside | 50 | Science 300, a friend on the record. Less 8 for each war on the way and 12 if the ship fired on the shell, never under 15. What is learned of the lamp gives the next world an hour more (`Glass.Opened`) |
| Opened by one house over the rest (told, and still in armed camps) | 0 | They come out as a power, and no friend: a hard blow to the ship as they pass (`Glass.Armed`) |
| Broken from outside, by the order or by her guns (900 points of damage) | 5, or −30 | With steam and iron and no worse than rivals to each other most of them live (5, neither friend nor enemy). With less nobody does (−30, failed). With engines, in armed camps, they come out shooting (as above). `Glass.Broken` in each case |
| Those who would come taken off | 8 to 22 | One hour, and by what they take the ship for: 24 of them from a ship, 60, 400, 800 from a god. The rest stay with the lamp (`Glass.Few`) |
| Left, by order, at warp, or a million kilometres off | 10, or 0 | 10 if nothing was sent: the directive kept. With something sent it counts as the captain's leaving. Either way Science watches it astern, and what they do alone is known when they do it: they may open it (30, a friend), come out armed, burn, or go dark |
| Burned by themselves | −20 | Failed (`Glass.Burned`) |
| The lamp out | −10 | Failed (`Glass.Dark`) |

What the old road left counts here too: a ship that answered a lock (`Lock.Answered`) knows the marks on the wheels,
and an officer can be put down with no check and no risk; one that broke a lock (`Lock.Broken`) finds the lamp an hour the shorter. The
crew carry what they saw (`World.Opened`, `World.Broken`, `World.Lost`). Its people are on the record as met at the
glass, and not at the star it stood near.

**In space.** It is placed 640 km off the bow, or whichever way there is room for it, and kept there from the ship
until she has come to rest, or gone to warp, or shown in half a minute that she will not stop (at impulse she would
cross its whole width in a frame); the autopilot and any hold are let go and the throttle closed, the once. From then it stays where it is and she comes and goes. Its shader (`GlassWorld.ush`) draws
the shell and the ground under it by ray: the snows come and go with a year of thirty-six seconds, the lamp's ring runs
round between them, and what the ship has sent is seen on the ground. Fields and the towns' lights grow with what they
learn, roads run between them under treaties, fires burn between armed camps, a war is a great many of them, and a ring
of fires stands on the ground under the ship for as long as she is a sign to them. The light reddens as the lamp fails.
Opened, the shell parts from the poles down and the day comes in; broken, it cracks first. The ship is slowed coming up
to it as to any world, and stopped by it (at the edge of their air, once the shell is gone). The guns reach it from thirty kilometres off the shell, and the first shot is
felt under it for a year. `slonk.Glass.Look`
draws it in any state, for looking at.

## 9. A puzzle that has happened already: one of our own boats

The fourth puzzle (`EMissionKind::LostBoat`, "One of our own boats"; the rules are `SlonkBoat` and what is seen of it
`ALostBoat`, both in LostBoat.h). It comes one event in sixteen (the sixteenth after the glass world's, of the same
separate draw), never within ten days of the last, and on the leviathan's terms: open space, and a live core. Or `ship
mission dev lostboat`; with `slonk.Boat.Hour` set (0 and up) it is always that hour, and the ways through it are put in
the log.

A boat comes in over the bow, burned black down one side. By the number on it, it is in the ship's own bay at that
moment. There is one aboard it: an officer who is also on duty, and is twenty to thirty-five years the younger there.
The ship was lost today, the old one says, and has the recorder of it.

**What is to be done.** The place the boat came through goes where the ship goes, and in five hours of work it opens,
for eleven minutes. The captain has five standing orders for it, each one way or the other, given and taken back for
nothing at any time up to the last: she stands off or goes close in, the core is lit or out, the shields are up or
down, her bow is to it or her stern, the old boat stays in the bay or is out with the old one in it. Thirty-two ways to
meet it. Two of them bring her through, and the way she stands is not one.

**What is to be found out** is what loses her. There are six to nine losses in the hour, and each is *two* orders
together ("Minute 7, the core lit and her bow to it"); a way of meeting it is good if it has none of them. The recorder has a page
for whatever orders she stands by, and stops at the first thing that takes her.

- **Two ways of finding out, and neither is enough.** A page is sure, and gives one loss or none. But it is the old one
  who reads it, and has lived one of them. Two more can be borne; and after the second there is no staying on this ship.
  A question (the seam sounded, the old boat's drive taken down, the officer sat down with the old one) is a check, and
  a hard one (85: a fresh crew carries it about nine times in ten, a worn one less), and finds two losses that turn on
  one of the orders: where she stands, the core, the boat. It says when there are no more. The two orders nobody can ask
  about are found by the others and by reading.
- **It can be worked out.** Every question takes orders away in pairs, and the board keeps every loss that is known and
  says of the orders as they stand whether one of them is in it. A captain who asks the three, reads and asks again
  comes through better than nine times in ten if every question is carried, and better than three in four with a crew
  that carries three in four; by reading alone, about half the time; by a guess among the orders the first page is not against, one time in twelve. No one set of
  orders is good for more than one hour in eight.
- **The two ways through are not the same.** Three times in four one of them keeps the boat in the bay, and the other
  does not. The rest of the orders have prices of their own, all on the board from the first line.
- **The hours are spent by acts alone.** The clock is held at ×1 while it is off the bow (`IsHourComing`) and takes
  nothing. When they are gone it is opening: nothing more can be looked into, orders can still be given, and it waits
  for the captain's word.

| Way of parting | Regard | What follows |
| --- | --- | --- |
| Through, the boat in the bay | 45 | Science 200. Nothing is left of the hour the old one came from, and the old one has nowhere to go back to: they ask for a berth, and are in the crew's book from then, the older by the years and the better at the work (`Boat.Whole`, `Boat.Elder`). Not if two pages were read |
| Through, the boat away | 35 | Science 200. The boat goes back to where it came from with the old one in it, and the younger has it to do yet (`Boat.Circle`) |
| Lost | −15 | Failed. The old one puts the boat into it ahead of her: a hard blow to the ship when the wave gets to her, and the last of the old one (`Boat.Lost`) |
| Gone away from, by order, at warp, or down in a world's air | −10 | A buoy is left with the orders as they stand. A freighter is next on that line and cannot be turned: some hours later it meets it by those orders, and comes through (15) or does not (10 the less, and the crew carry it). The old one stays, on the same terms (`Boat.Left`) |

What the orders cost, if she stands to it and come well or ill: close in, a quarter of the hull; the core out, twelve
hours to relight. If she comes through by them: the shields down, somebody burned; the boat away, the old one. Her stern
to it, nothing. A ship that goes away pays none of it.

What the old road left counts here too: a ship that answered a lock (`Lock.Answered`) knows one thing more of the hour
at sight, and so does one with somebody aboard who has met such an hour before (`Boat.Elder`, and
only while the old one is of the ship's company); one that broke a lock
(`Lock.Broken`) has an hour the less.

**In space.** The seam stands forty kilometres off, twenty degrees off the bow, a scratch of light fourteen kilometres
long that keeps its bearing in the world and its distance from the ship whatever she does, and is left where it is when
she goes to warp, and taken away when it is a hundred thousand kilometres astern. Left by order at rest, it draws off. Ordered to lie bow or stern to it, the
helm takes the way off her and brings her round then and there, unless the captain has the stick
(`AStarshipPawn::ComeAbout`). Ordered close in she has it at thirteen; ordered out, the boat lies off her beam with its light going.
At the hour the seam opens in a second and a half and a wave comes out of it that goes over the ship; the boat runs for
it, if it is to go; and it shuts (`Seam.ush`).

## 10. A puzzle that asks what the ship has been: the assize

The fifth puzzle (`EMissionKind::Assize`, "The assize"; the rules are `SlonkAssize` and what is seen of it
`AAssizeBench`, both in Assize.h). It comes one event in sixteen (the sixteenth after the boat's, of the same separate
draw), never within twenty days of the last, in open space with a live core. A ship with too little on her record is not
stopped. Or `ship mission dev assize`; with `slonk.Court.Bench` set (0 to 59) it is always that bench, and what it hears is
put in the log.

The old road had a court that rode circuit, and nobody has told it that the road is shut. It stops the ship, reads her
own log back to her, and calls six deeds out of it. They are the ship's own missions as they were closed, by their own
names: every campaign is heard on its own record.

**What is to be found out** is what the judges listen for. A deed is good or bad by each of five measures: what was meant,
what came of it, who paid for it, whether it was by orders, whether it was asked of her. The board gives all that can be
said for each deed, and what it does not give is against it. There are three seats. Each hears one of the five and is
deaf to the rest, no two hear the same, and they do not say what. Put a deed, and each seat's lamp shows white for good or
goes out for bad.

- **A deed that is put is spent.** It is heard once. So the deed that would tell the most may be the one to keep for the
  judgment. There are four sittings, each an hour by the ship's clock; she rests her case on whichever deed she says she does, and at the last sitting on
  whatever is put.
- **It can be worked out.** There are sixty benches it could be. A captain who puts each deed for what it will tell, and
  stops when there is nothing more worth hearing, comes away with some two thirds as much regard again as one who
  rests at once on the best looking deed (about 20 against 12). Two deeds that are good and bad by the same measures show the same
  lamps: one of them can be put to learn what the other would be.
- **What is called is what can be argued over.** Nothing that was good by four of the measures or five is called, nor by
  none. The six are chosen to tell the measures apart; if they would not tell four of the five apart, there is no court.
- **Science can read the stone** for a sitting: a hard check (90: a fresh crew carries it nearly nine times in ten), and
  if it is carried, what one of the three hears.
- **It has a deed of its own.** It shut the road on those who were on it: well meant, by its orders and asked of
  it, but no good came of it and others paid. That can be put to it. On three benches in ten more lamps go out than show white.

| Way of parting | Regard | What follows |
| --- | --- | --- |
| Three white | 40 | Science 150. Honoured, and what the road had against her for breaking a lock is struck out (`Court.Honoured`) |
| Two | 15 | Science 100. Let go (`Court.Free`) |
| One | 0 | Science 60. A day with the core cold (`Court.Sentenced`) |
| None | −15 | Science 40. Failed. The stones strike her: a hard blow (`Court.Condemned`: a sitting fewer each time after, till it has honoured her) |
| Its own deed, and it finds against itself | 45 | Science 250. The stones fall, and there are no more of them (`Court.Closed`) |
| Its own deed, and it does not | −20 | Science 40. Failed, in contempt: the same blow, and `Court.Condemned` |
| A judge given it | 10 | Science 100. One of the crew leaves the ship for good, the one the captain names or the best head for command of those who are nobody's head (`Court.Seated`) |
| Its sentence taken unheard | 5 | Science 40. Two days with the core cold (`Court.Unheard`) |

All of it is on the board from the first line. The warp drive does not answer while it sits, the clock is held at ×1
(`IsBeforeTheBench`) and spends no sitting, and it cannot be abandoned.

**What a closed mission is by the five** (`SlonkAssize::FactsOf`), by what its own log says happened:
- *well meant* if anything was tried on it and the captain did not let it go by;
- *good came of it* if it was completed, and not "done, though not well";
- *nobody else paid* if nobody outside the ship was lost or hurt by an act that failed, or lost a day by it (a rescue whose
  tow pulled the stern off, guests at a first meeting made ill by the air, another ship's survey muddled); and, where people
  were waiting on it (a rescue, a plague, settlers, a parley, a cargo, a call for support), only if it was done, and done
  well; of a rock, if it did not land;
- *by her orders* if it was Starfleet's or a starbase's, and was tried;
- *asked of her* if it was Starfleet's or a starbase's at all, a call for help, or another ship of the fleet's.

The four puzzles before this one are read by the way each was got out of, and a world or a seam she went away from by what
became of it: it is not called till that is known, and nor is a rock that is still on its way. Nor is anything called that a court has heard before, nor an offer that
lapsed; but one the captain turned down is a deed like any other.

**In space.** Three dark standing stones, five kilometres high, worn and chipped, stand in a row thirty kilometres off the
bow and go where the ship goes (`Assize.ush`, `M_AssizeStone`). A lamp at the head of each is an ember till the first deed
is heard; then it is white, and its light runs down the signs cut in the stone, or it is out. When it rises
the lamps stand a few seconds as the judgment left them, and the stones draw off; when one of the crew has been given to it
the middle lamp goes out first and is lit again a warmer white; and when it has found against itself they go over, one
after another.

## 11. A puzzle with the calendar in it: a storm on its way

A star flares by its kind (`SpaceWeather.h`), and the strongest flares throw off a cloud of its own stuff with a field wound
through it, which crosses to its worlds in hours or days. Where one is on its way to a world with people on it, hard enough to
matter (0.6 of the greatest) and eight to fifteen hours off, it is brought to the captain (`UMissionSubsystem::RaiseStorm`, asked by the star
watch in `Exploration.cpp`), if nothing else is in hand and none has been in ten days. One event in sixteen brings one too,
where there is a world with people on it in the system. The rules are in `StarStorm.h`, with nothing of the world in them.

**The hours are real.** This is the first of these puzzles whose hours are the calendar's and not only spent by what is done:
it comes when it comes, wherever the ship is. While she lies at that world the clock is held at ×1 (`IsStormComing`), so
the board can be read in minutes.

**The rule is on the board from the start.** Where a storm's field runs against a world's own lines it takes hold of them, and
everything with a wire in it feels the pull; where it runs the same way it slides by; where it runs across it gets no grip.

- **The storm** has a front, a heart and a tail, wound like a rope: north, across, south; south, across, north; or a heart that
  runs north or south between two halves that run across. A probe reads it.
- **The world's** lines run north, as the Earth's do, or south, and always the same way for the same world. A map shows it.
- **The people** have fires (nothing for it to take hold of), wires, a grid (everything hangs on it), ships and stations, or are
  a colony of ours on one line and one plant. Listening tells it. A people that has not left its world but has met the ship
  already (spoken to before, or told of an earlier storm) is no stranger: there is no rule against telling it.

One storm in four has no part that runs against the world: it will go by, and all there is to do is to know it.

| What can be done | Hours | |
| --- | --- | --- |
| Put a probe through it | 3 | a check at 87: a fresh crew carries it nine times in ten |
| Map the world's field | 2 | a check at 85: nineteen in twenty |
| Listen to how they live | 2 | sure |
| Turn its front, its heart or its tail about | 5 | a check at 84, four in five; one part only; the right one takes the bite out of it, the wrong one puts it in. An hour less once it has been done (`Storm.Turned`) |
| Put their lights out from orbit | 4 | a check at 84, four in five, once they have been listened to, and where there are lights. They go out there and then, to be seen from orbit, and are out till the night after it has come. A fifth of the harm. If it fails they have seen the ship |
| Tell them | 1 | a check at 54 for a people apart, three in four (few aboard are diplomats); ours, and those with ships, are only told, unless they have met us and it went badly: then it is the same check. A third of the harm: enough for any but a grid in the greatest (0.85 and up). For a people apart it breaks the Directive, and they are met |
| Stand in its way | the rest | half of it, and a hard blow to the ship: enough for wires and for ships, for a colony but in a great one (0.7), for a grid never |
| Stand off, and let it come | the rest | |

There are not the hours for all of it, so what is not looked at is guessed at. What is done adds up: told, and stood by.

| How it went | Regard |
| --- | --- |
| The part that would have hurt them turned about | 45 |
| Known to be harmless, and let go by | 30 |
| Ours told, or those with ships, or a people who know us, of one that would have hurt them | 30 |
| Stood in the way of, and it was enough | 30 |
| Stood in the way of, and it was not | 5 |
| Their lights put out | 20; a people apart's 14 |
| Harmless, and nobody knew | 8; and 5 if they were told of it for nothing |
| Let come on a people apart, as her orders are | −15 where it ruins them, 5 where it hurts them |
| Let come on ours | −25, −5 |
| A people apart told | 60 less |
| Seen at it | 20 less |
| Turned on them, when it would have gone by | 20 less |

**What is left behind.** The ovals of that world go down toward its equator while the storm is on it, and the less where nothing
of it bites. Lights put out are out for the night; burned out, for three days, and the world is the dimmer for it after
(`ScarWorld`); a colony counts its dead. Told, they sit through that night in the dark. A world that was told is on the record as
met, and is not found again as a world of strangers (`Storm.Told`, `HaveMet`).

## 12. A puzzle with the answer days off: an inquest on a burned world

Some empty worlds were somebody's, and every city on them was burned to glass (`SlonkCivs::Perish`). When the ship comes into a
system that has one, and nothing else is in hand, it is brought to the captain (`UMissionSubsystem::RaiseInquest`, asked by
`Exploration.cpp` once whoever lives in the system has been seen to), the once for each world. There are three days to go and
look, and nothing is lost by not going: nothing else that would have come is kept from her till she does. The rules are in `Inquest.h`, with nothing of the world in them.

**There are ten hours.** A salvager has a buoy in orbit. It sees the ship come, and calls her; she is there ten hours after, by
the calendar, wherever the ship is (`IsAtInquest` holds the clock at ×1 while the ship is there, as with a storm). Once she is
there nobody can look any further, and she is in the way of what is to be done with the place; and if the ship goes, it is hers.
A game loaded again has the ship somewhere else, so she has three days once more to go back, with what was found kept.

**What burned them is the world's own** (`SlonkInquest::CauseOf`): the same whoever asks. In eight worlds, two wars, two burned
by somebody from outside, two by their own hand to stop something spreading, one accident, and one that was taken.

| | All in one hour | From above | They were ready |
| --- | --- | --- | --- |
| A war among themselves | yes | yes | yes |
| Somebody from outside | no | yes | no |
| Their own hands | no | no | yes |
| A thing of their own that failed | yes | no | no |
| Taken | no | yes | no |

The board says from the start what each of the first four would leave behind it, and any two of the three looks settle which it
was. The fifth is not on it. It looks like somebody from outside, but there is one thing more in every report that does not fit
(no iron in the glass, a square edge, no bones), and nobody aboard will say the name of it till somebody has looked for what is
missing.

| What can be looked into | Hours | |
| --- | --- | --- |
| Date the glass, city by city | 3 | a check at 86 |
| Cut down through the middle of one | 3 | a check at 83 |
| Send a party through the streets | 3 | a check at 83; if it fails somebody may be hurt |
| Find the last thing they wrote | 1 | a check at 83. It says what they believed, which is right half the time; but nobody writes that they did it themselves who did not |
| Look for what ought to be there and is not | 2 | a check at 84. An hour, for a ship that has met it before (`Burned.Taken`) |

Each of the first three takes an hour less once one has been worked out (`Burned.Read`).

**Then it is said**: one of the four, or the fifth, or that it cannot be told. The board does not say whether that was right. It
is not known for three days, when Starfleet's own people have been over the place.

**And then there is the place itself**, which is another choice, and goes by what it really was and not by what was said:

| What is done | At once | Later |
| --- | --- | --- |
| Reported, and a buoy set over it | 10 | after three days, 30 if it was right and known (40 for a world that was taken), 15 if it was right by luck, 5 if it was honestly not known, 0 if it was and we did not say so, −20 if it was wrong |
| Left out of the log, and everybody kept off it | 0 | nothing: nobody is told. The crew think well of it, and it is remembered (`Burned.Quiet`) |
| The best of it brought up (two hours) | −15, and 250 of science | what killed them may be among it: a weapon that wakes, a sickness, an engine that fails again, something that calls. Only a world burned from outside is safe to rob |
| Left to the salvager | −5, and what there is at a star nobody of ours has been to | after two days there is word of her: −10 where what killed them was still there |
| Gone away from | −5 | the same |

With the salvager there, she has to be seen off first for either of the first two: a check at 83, and if it fails she goes down.

**What comes of it**: people go and dig there, unless it was left out of the log, and in three of the five cases they wake something
(section 13).

**What is left for later missions**: what one of these turned out to be (`Burned.War`, `Burned.Strangers`, `Burned.Fever`,
`Burned.Works`, `Burned.Taken`, once it is known), `Burned.Wrong`, `Burned.Quiet`, `Burned.Armed` (a weapon of theirs is
aboard) and `Burned.Called` (something was called). They are kept, and nothing reads most of them yet.

## 13. A puzzle in what a thing does: what still runs

An inquest is not always the end of a world. Where it was war, a fever or a failed machine that burned the cities
(`SlonkSentry::Leaves`), and the ship left the place to anybody at all, people go and dig there, and from a day to four days after
the last word of the inquest one of them wakes something. They call, and it is brought to the captain wherever she is
(`UMissionSubsystem::RaiseSentry`, asked by the inquest itself: `InquestStirs`). A place that was left out of the log is a place
nobody digs in, and nothing is woken there; the log says so. There are four days to come in, and more where the voyage at warp 7
takes more (`DaysToCome`; an inquest that was begun gives the same to come back in after a load). Nothing else is kept from her till she
is there. The rules are in `Sentry.h`, with nothing of the world in them.

**Twelve people are under it**, with one boat between them that will lift once. It has a hole in it, and it has already been fired
on. There are eight hours in its cells from when the ship is there, and they are spent by what is done, not by the clock: the time
to think is free.

**What it goes by.** It looks at five things about a craft: the lamps, the voice, the drive, the shields, and whether there is one
or two. Three of the five matter to it, and it wants each of those one way and not the other. That is eighty ways it could have
been made, less the ten that would let by anything that hides: seventy.

| Of its three, how many are right | What it does | What that does to a boat | And to the ship |
| --- | --- | --- | --- |
| none | fires at once | eight of the twelve lost | 60 |
| one | looks, and fires | five | 45 |
| two | follows a long way, and fires | two | 25 |
| three | lets it by | nobody | nothing |

So what it does says how many were right, and never which. The board keeps everything that has gone by it, and how many of the
seventy ways are left. What a craft would show it is five orders, given or taken back at a press and costing nothing; what tests
them is a probe, and there are three.

**What it is for** is a second puzzle in the same reports, by which way a craft was going when it was fired on:

| | Fires on what comes down | Fires on what goes up | Asks | Wants to be told |
| --- | --- | --- | --- | --- |
| A gun the other side left (a war) | yes | yes | whether it is over | that there is nobody left |
| A gate they shut on themselves (a fever) | no | yes | whether they are well | that there is nobody left |
| A guard against falling stones (a failed machine) | yes | no | how many got through | that it has done what it was for |

| What can be done | Hours | |
| --- | --- | --- |
| Order what a craft shows it | 0 | five orders |
| Send a probe down past it and up again | 1 | three of them. One that is shot down says nothing about the way up |
| Ask the camp what else went by it | 1 | a check at 83: something from before their boat |
| Go over it with the sensors | 2 | a check at 86: what it is for, and one of the two things it takes no notice of. An hour, for a ship that has met one (`Runs.Known`) |
| Set out what follows | 1 | certain. What is known for sure is kept on the board from then on |
| Make a bay ready to keep them apart in | 1 | certain, and only a gate makes it matter: what they were shut in with comes up with them |

The checks can fail, and what is seen before they are made is not enough. Of the seventy ways about twenty-seven are left by the
first report, and three probes well spent find the right one nine times in ten without any help, and always with either of the two.

**Getting them out**

| | |
| --- | --- |
| They lift | they show it what is ordered, and are lost by the first table. To a guard it does not matter |
| The ship goes down for them | nobody of theirs is hurt. Everything meant for them lands on her, once for each way it cares about, and never more than 90 |
| The ship goes up to it (one hour) | showing it all three right she is taken for one of its own, and it asks its question. Wrong, she is fired on, and there is nothing to be had by showing it the same again |
| It is broken up | a check at 84. If it fails, it answers, looks at nothing before it fires from then on, and three are lost at the camp |

She can also be flown down past it herself: it does to her what it would do to anything, and the board has it. Down there with
them she has only to bring them aboard, and has then to go up past it. The same with her own guns: the first shot rouses it,
each 250 of damage after that is answered at the ship and at the camp, and 750 breaks it.

**What is seen of it** (`ASentry`): a black ring four hundred metres across, two pieces of it gone, with a black ball in the
middle and a collar of light round the ball, which is an iris to whatever it looks at and a halo to whatever it does not. It
comes to the ship once she is all but at rest and not low (`IsLow`: 200 km), keeps its place off her bow till she has stopped, and
stays there; if she moves more than 25 km it comes round to her again. Low over a world the ship is carried round with its
turning, and it is carried as she is; and in an orbit held about that world it goes round with her (`OnTakenRound`, which the
inquest's salvager goes by too). A tractor beam gets a hold of it, and it does not come. What goes by it is seen to go by, and
what it does about it; with the board open, that waits till the board is shut. It goes as it was left: dark and slowly turning,
away home, back to watching the sky, or in pieces.

**And then there is the thing itself.** Once nobody is under it there is no hurry about that (no hours are kept):

| How it is left | At once | Two days later |
| --- | --- | --- |
| Told that there is nobody left | 25 | a gun: 10, and there is a second list of cities. A gate: 15, for the names of everybody it turned back. A guard: −15; it was the only thing keeping the stones off |
| Told that it has done what it was for | 25 | a guard: 15; it goes on. A gun: −15; it goes home, finds nothing, and comes back. A gate: −15; it opens |
| Broken up | 15 | a gun: nothing. The other two: −10 |
| Left with a buoy over it | 20 | 5 if the buoy says what to show it, −5 if it only says to keep off, which is all there is to say of one that has been fired on |
| Gone away from with nobody under it | 20 | −5 |
| Gone away from with people under it | −10 | they lift by the last orders given: 5 if all twelve came through it, less 3 for each who did not |

Each of the twelve who was lost takes 3 off the first figure. The board says what each thing would mean for people before it is
done, but it does not say which answer is the right one: that is in what the thing is for.

**What is left for later missions**: `Runs.Known`; and what became of the thing, in the mission's own record.

## 14. A puzzle on the star chart: where they went

Some of the worlds that burned were left by somebody first. Where it was a war, strangers, a fever or a machine that failed
(`SlonkArk::Leaves`: a world that was taken let nobody go), a book turns up a day or three after the last word of what still ran
over the place; or after the last word of the inquest, where it was strangers, who leave nothing running (`BookTurnsUp`). It is the
book of a ship, kept by those who built her and were not going, and it says where she was bound, in the words of people who had
their own names for the stars. There is none where the captain left the place out of the log, or where none of the twelve who were
working there came out of it: nobody has been there to find it. The rules are in `Ark.h`, with nothing of the world in them.

**The first half is a star.** The book has five lines about it. Each is a true thing about one star of our own chart as it stood in
*their* sky, worked out from where the stars are:

| The book has | Is read against |
| --- | --- |
| how far she could go | the distance from the burned world's sun |
| the sun they wanted | small and red, orange, yellow, white: either sun, where there are two |
| one sun or two | the star's companion |
| how far off the brightest star they had | the angle between the two, in eighths of a turn |
| how bright it was | its place among the stars of that sky, two either way |

The first two are copied out before the captain is called. From most burned worlds they leave three or four stars, and the whole
book leaves one (`Choose` looks for a star that makes it so). How far she could have gone past the star, and where it stands among
the five places that the book gives for its brightness, are different from one book to another: were they always the same, the
answer would be the last star in reach and the middle one of the five. A star that people of ours live by, or have come to live by
since, is none of them: she would have been seen.

| What can be done | Hours | |
| --- | --- | --- |
| Read more of the book | 2 | a check at 85, for the next line of it. It can be tried again |
| Lay their sky over our chart | 1 | certain. The board then has every star she could have reached, as they saw it: how far, what suns, how bright, how far from the brightest. Which of them it is, is for the captain to read off |
| Have it worked out which it could be | 24 | certain, once their sky is there. The board then has only those that all of the lines read so far fit |
| Buy the rest of it | 1 | certain, and only where the place was let go or sold: the salvager has every page. For 5 of Starfleet's regard |

Where the best of the place is in our own hold, one line more is read already.

There is no answer to press. The ship *goes* there: a course can be laid in from the page for any star that the board still has
(`ArkMight`), with the days that it is off, and that is all that the page knows of it. A star where there is nothing is crossed
off, and what it cost is the voyage; the board never says which is the right one. The salvager who had a claim on the place has
read the book too, and is as long on the way as anybody would be, after making up her mind for six days (fourteen, where a buoy was
set and she has only what she remembers). From then on she takes two hundred of them off every third day, to be sold: there were
four thousand. After ninety days it is too late to go, and the board says so from the first. Where the place was hers to empty, and
what she took from it was not safe to take, she is not the one: she had sold the book by then. The board has the days that have gone by; how many are left in her
nobody knows till she is found.

**The second half is the ship** (`AArk`): a mile of her, a drum that turns and an engine that has gone cold, and very few lamps. What
burned home is what is the matter aboard. A captain who held the inquest well knows what to look for, and one who wrote down the
wrong thing is led wrong by the ship's own log, till she is gone over from outside:

| What burned home | How she is found | The way aboard | Any other way |
| --- | --- | --- | --- |
| A war | two voices, each of which says not to listen to the other | at both ends at once | the half that was not come to shuts the valve: a quarter are lost |
| Strangers | nobody answers, and the lamps go out | lie off dark and silent till they come | she lights her engine alongside: a tenth lost, and 40 to the ship |
| A fever | asked whether we are all well, and since when | in suits, and nobody let in or out | six of ours are down with it |
| A failed machine | they are warm, and have always been warm | in by the engine, and its fire put out first | it goes: a third lost, two of ours hurt, and 25 to the ship. She has no engine any more, and cannot be mended |

Hailing her costs nothing; going over her from outside takes an hour and is certain. The first says what the second explains. Going
in at the door, like anybody, is right for none of them.

**And then they ask what became of home**, and there is what to do with them. The board says beforehand what each would mean, and
does not say which is right.

| They are told | Later |
| --- | --- |
| what our log has | 10; or −10 where the log has it wrong and nobody has put it right |
| what it was, and our log put right (where it is wrong, or could not say) | 10, and 5 less at once |
| that there is nobody there | 3 |
| that it does not answer | −5 |

| They go | Later |
| --- | --- |
| home | 10 where the place was kept for them, −15 where it was sold or emptied; −10 if they were not told what they would see |
| down to a world here, if there is one that nobody has | 15, and there is a settlement there from then on (`UFrontierSubsystem::Settle`). People whose machine burned their world begin to build another, if nobody has told them (−5) |
| on, in their own ship, mended (a check at 84, 4 hours) | 5; 10 for those who would open to nobody, and those who cannot be let out among others |
| nowhere, with a buoy by them | −5, and 15 less at once |

Finding them is worth 25 at once, 15 less if she was gone aboard by a wrong way, whoever it was that paid for it. Gone away from
with nobody spoken to is −10, and −5 with them half known; and −5 again when Starfleet has had to send somebody else. There are no
thanks then for what they were told, but what they were told wrongly still counts. The board says that a word can cost, that a
buoy does, and that to go to warp is to leave them, before any of it is done. Taken up again after a load, a ship that was found
is still found, and there are the days to go back to her in.

## 15. A puzzle in arithmetic: the same hand

Whoever burned a world came from somewhere, and where it was strangers nobody knows from where. But a burning world is a new star in
everybody's sky, and its light goes a light-year in a year. Every people round about saw it on the night that the light got to them,
and wrote that down, and many of them count their years from it. **Only those who did it can have written it down too soon.** The
rules are in `Hand.h`, with nothing of the world in them.

An Orion trader has a drawer of old calendars, and it turns up a day or three after the last word of those who got away, or of the
inquest itself where there was no ship to look for (`HandTurnsUp`). There is none where the captain left the place out of the log.
A world that was *taken* has a drawer too, and that is the rare one.

**The first half is a sum.** The board has a line for each people whose calendar has been read: how far they live from the burned
world, and how many years ago the night of the star was. The peoples are those of the chart (`UExplorationSubsystem::PeoplesAt`, the
six nearest within thirty light-years), how far they are is how far they are, and a year of theirs is as long as their world
takes to go round its sun. Two of ours are always there, in our own years: Vulcan, and Earth, or Andoria where Earth was not looking
up yet. Years ago and light-years added together say when it must have burned, and for all but one of them that comes to the same
year, or later.

- The glass over the ground says it only to a hundred years (to ten, under a thousand), so it cannot be told by that alone.
- The first to have written of it is as a rule not who it was: they only live nearer. (`Draw` chooses who did it, and when their ships
  came home, so that it is so wherever it can be.)
- One of them was a lifetime late in looking up. Too late is no crime.
- It is at least four years too soon by all the rest, so that no rounding of a year can do it.

| What can be done | Hours | |
| --- | --- | --- |
| Have another of the calendars read | 2 | a check at 85; it can be tried again |
| Have all of it put in our own years | 1 | certain. What is left is to add |
| Have it worked out whose it was | 24 | certain, of those that have been read; it says so if some have not |
| Say that it was nobody who lives here | 0 | right for a world that was taken, and wrong for any other |

As with the star of section 14 there is no answer to press: the ship goes there. A course can be laid in for any people whose
calendar has been read, and those who only saw it are crossed off when she comes. The drawer is for sale in sixty days, on the board
from the first; after that somebody else has done the sum.

**The second half is who lives there now.** That was a thousand years ago or five thousand. How they keep the night can be seen from
above (an hour) and listened to (three), and there is one way of asking for each; done any other way the reason is lost for good.
How they can keep it goes by how far along they are (`Draw`): only those who have heard of nobody since have forgotten it, to hide a
thing takes a government, a victory needs only kings, and to answer a call takes a people who are modern, or have met us before.

| They keep it | What is seen, and heard | The way to ask | Any other way |
| --- | --- | --- | --- |
| as a feast, and nobody knows what for | paper ships on every roof; a word in the song that nobody understands | among them, dressed as they are | they had not known of us, and we are in the song now |
| as nothing, by order | a house with no windows, on none of their maps; "there is nothing to be seen tonight" | by night, where it is written down | smoke from that house, for as long as they are polite |
| as a night of mourning | black glass in the middle of every town; a list of towns that are not here | call them, and ask | it had never been locked, and now it is |
| as a victory | a column, with little burned houses round the foot of it; drums | as guests | stones: three of ours are hurt |

Asked rightly, those who mourn put out every lamp on the world for it, and it can be seen from the ship.

They had one of four reasons: a ship that nobody could account for, an answer to somebody, the wrong star, or they wanted the place.

**Then it is what they are told**: all of it, all of them; or those who keep it and nobody else, where it is a secret; or nothing.
To tell a people from the sky what they are is what Starfleet does not do, and the board says so where they do not know. And last it
is what is done about it, each with its price on the board:

| What is done | Later |
| --- | --- |
| those who got away are told who it was (if they were found, section 14) | 20 with the reason, 5 without it or where they had only wanted the place, −10 if those whom they would ask do not know, or are glad of it |
| these people are asked to look after what is left of the world | 15, or 5 where it was sold or emptied. Only those who know can be asked, and not those who are proud of it till they have been shown |
| Starfleet has it, and puts it away | 10 with the reason, 0 without |
| it is left out of the log | −5, and −15 where Starfleet has people at the place, who can count; and 10 less where they were asked wrongly |

Finding them is worth 25 at once (nothing, where it is left out of the log), less for having asked wrongly (15, or 25 where they had not known of us) and for telling those who
did not know (10, or 5). To call a people, or come to them as guests, who have no ships that go from star to star and have never met
us costs 5 as well (it is in the 25 already), and the board says so first. To go away is allowed and costs only the days. Not settled by the time that the
drawer is sold, or given up once it is known who it was, somebody else is sent.

**Where the world was taken, it was none of them**, and the sum says so. Said, there is a second page: every one of those calendars
has *another* new star in it some years on, and they lie in a line. It is not said what goes along it. It can be listened for (a check at 84,
six hours): it speaks with one voice, and it is going away. It goes to Command by hand (25, and 20 later, or 30 if it is known where
it is going), or those on its way are warned, who had never heard of us (10, and 10 or 15), or it is left out of the log (−20), which
is what it comes to if nothing is done.

## 16. Later

Options that need a real away party in the field (the shuttle down, people on foot: the crew figures and the
interiors first), events between systems and at warp, missions that chain (a smuggler's manifest leads to a
starbase's investigation), a starbase's board that remembers what the ship turned down, rewards in stores and
recruits, the admirals' tone by Starfleet's regard, time pressure that bites (a rescue's survivors dwindling by the hour), and a mission's stages
tied to real events (the freighter actually towed, the derelict actually boarded) once the ship's interiors and
the crew's figures exist to show them.
