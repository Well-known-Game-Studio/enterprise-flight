# Crew and missions

[Back to the README](../README.md) · [All the docs](README.md)

The campaign is saved as you go: the crew, the missions, the fleet, the chart and the science log.

## The crew

Everyone aboard is a person: five hundred and two records with a name, species and home, a rank, department, posting and
watch, skills that grow with use, facets of character, traits, needs, mood and stress, desires and fears, bonds
with others, family and friends elsewhere (on worlds, aboard other ships, at stations: letters come from them,
a ship in range is a channel home, a station alongside an evening ashore), a personal log and a service record.

The ship's day runs on the game's clock, in real time at ×1 (8 and 9 change it): three watches
rotate through postings, quarters, mess and rec deck, and every hour each person lives a little: needs drift,
experience accrues, memories fade, moments happen (friendships, quarrels, letters, breakthroughs, a scare at red
alert, a birthday in the mess). Hits wound and kill people by name from the compartment struck, friends grieve,
heads of department who fall are succeeded by their seconds, and a starbase offers recruits for the vacancies.

Each person reads what happens through who they are: an enemy destroyed or spared, a first contact, a rescue,
civilians lost, a promise kept or broken, the captain's fairness, all land as their own memories and move their
trust in the captain and their dispositions toward peoples and powers; grudges slow friendships and start
incidents the captain is asked to answer, and count against a parley with that people.

The crew panel (`=`) lists the roster by department with a personnel file for each, and the captain's hand is the
sidebar: commend, reprimand, promote, leave, a word. `ship crew ...` does the same from the console, with
`check <skill> <difficulty>` for the mission checks. The design is in [crew-design.md](crew-design.md).

### How the watch judges an engineering order

After an [overdrive run or emergency bypass](engineering.md), ask **“How did the crew react?”** for a count
of the people who gained or lost trust. **“Show crew reactions”** opens the same page as **Crew → Reactions**.
Choose two people and compare their accounts of the last decision. The signed figures show the change
in trust and stress in points. The report counts trust changes greater than half a point in either direction.
Smaller shifts show in blue on the list and count as neutral. The personnel file shows the current condition.

![The watch reacts to phaser overdrive in the crew panel](media/crew_reactions.jpg)

- Fit department heads hear about the decision. On watch, command, engineering and the department using
  the affected system weigh in. A lost feed or tripped breaker reaches the entire active watch. The captain
  does not judge their own orders.
- An officer who likes taking risks may welcome a short burst. A seasoned engineer may stay calmer yet
  object more strongly if heat keeps climbing. Recent hits and active rescue work give the risk a purpose.
  En route, a rescue counts for propulsion when the autopilot is heading to that mission's destination.
  At the destination it can justify nonweapon systems. Raising alert alone gives no credit.
- An uneventful burst under two seconds is ignored. A flush is judged at the heat reached before cooling.
  A bypass has to restore more than five points of power. Each person can gain trust from a burst and
  benefit from a bypass once each per 15 minutes. Bursts that you stop at or below the heat
  warning can cost trust and nerves as well, and several within 15 minutes cost no more than the worst
  of them. Trips, cutoffs, lost feeds and every run past the warning count in full each time. These are
  your own minutes, like the heat and the cooling. They do not run faster with the ship's clock.
- A strong impression goes into memory. Memories fade and color later judgments about overdrive.
  Significant changes and faults also enter the service history. The crew save keeps those records, the
  latest account and the time limits. Stress and trust already affect skill checks.

### Impulse inside Spacedock

Regulations are thrusters only until a ship is clear of the doors. A captain can order impulse all the same, and what comes of it
hangs on three things.

- **Will they?** An officer with courage who trusts you does it gladly. One who goes by the book asks whether you mean it. One who
  has no faith in you, or is badly shaken, refuses, and the order is not carried out. More impulse is more to ask.
  Giving way to them is remembered as well: you listened. Calling the order off and giving it again does not change how it goes.
- **Can they?** The run through the doors is one check of helm skill, harder at full impulse than at a quarter. A good
  helm officer goes out by the middle. A lesser one passes close to the door, or takes some paint off on it.
- **What does everybody else think?** The department heads and the people on watch make up their own minds. The bold ones and those who
  trust you are proud of a clean run; those who go by the book think less of you even so. A near thing frightens most of them, and
  a scrape costs you with nearly everybody. Friends of the helm officer think better of a run that touched nothing. How the last run went counts
  the next time you ask. **Crew → Reactions** has each of them in their own words.

Nobody is won over by the same thing twice in a day. A scrape counts every time.

To let a junior officer take her out is the other choice to be made there. The first time does a lot for their trust in you
and for their skill, and goes in their service record.

### Hearing the watch out

Try **“Open engineering debrief”** after a burst. It opens the engineering head's account of the most recent
decision. An available engineering witness can stand in if the chief is away. You can also press `=`,
choose **Reactions** and open any witness's file.

![An engineering debrief in the crew panel](media/crew_debrief.jpg)

1. **At the time** shows what the order did to that person's trust and stress. The signed changes stay
   fixed. A short exchange below the account gives another witness's view when one is available.
   Crew with a personal connection or a different judgment are more likely to weigh in.
2. **For next time** records that person's recommendation. It stays with the order as the ship cools or
   the teams finish repairs. **Current engineering advice** uses the live grid, like the voice order
   **“Engineering advice”**. An engineer can remember a close call even after the ship is safe again.
3. Say **“Hear them out”** or choose the matching button in the open file. The conversation can ease
   up to half the stress added by this decision and recover one quarter of the trust it cost.
   **Heard out** shows the actual adjustment. The original reaction and the trust tally stay as they were.
   Each witness gets one conversation per decision, even after reloading. The ordinary personnel file
   still has **Talk: Listen** for personal concerns unrelated to this order.

In the example above, Dahl wanted a power transfer and Uribe thought the burst was worth it. Dahl lost
1.1 trust points and gained 3.6 stress points. Listening restored 0.3 trust points and relieved 1.8 stress
points, rounded for display. The personnel file and later skill checks use the updated values. The
reaction report still counts Dahl among the people who lost trust in the original order.

A senior officer on duty may speak up in the bridge log after a bypass, a lost feed, a trip or a burst that
reaches 30% heat. The bridge waits for four quiet seconds. Red alert, incoming fire, an active burst and
other reports take priority. An unspoken line expires after 16 seconds, and the watch leaves at least
45 seconds between spontaneous comments. Private recommendations and the result of listening stay in
the crew file. Loading a save restores the account without replaying the announcement.

### Trust across missions

Say **“Show command history”** or open **Crew → Command history**. The list includes senior staff and
crew who have brought you advice. The file shows the current trust score, what the person is waiting
to see, their last assessment and up to four recent mission snapshots.

![Command history and the last recommendation](media/command_history.jpg)

In the capture, Dahl ended mission #1 at +7.9 trust. The transfer earned +1.6. By the end of mission #2
trust had reached +10.7. The +2.8 covers everything that happened between those two checkpoints, including
the transfer. Trust changes for individual actions appear separately so the captain can see what mattered.

Try this with an engineer who recommended a transfer. Choose **Hear them out**, then check the request
in the file. If they asked for more phaser power, **“Transfer power from sensors to phasers”** can satisfy it.
Check the donor first. A rejected command, an unchanged power level or a transfer to shields leaves the
request open. A second phaser burst before the transfer can count against the captain.

| What the person asked for | What counts |
| --- | --- |
| Power transfer | A transfer or a diversion that raises power on the named system, or one already in place, before the next burst. |
| Short burst | A manual stop or coolant flush at or below 60% heat on that system. An early failure is inconclusive. |
| Preflight check | A power, coolant or engineering casualty report as requested, before the next burst. Reading a panel does not issue the order. |
| Repair crew | A team actually assigned to the named system by a dispatch order. Nothing is asked for with a team on it already, and the request closes when the repair is done. |

A person tracks one request at a time. Reading an account creates no obligation. Hearing another
recommendation replaces the open one without a penalty. Unresolved requests expire after two active
mission closures. Under fire or on rescue duty, overriding advice has no extra trust cost. The immediate
effects of a failure still apply. A fit officer still checks a request after going off watch. Finish a
burst before discussing a new recommendation for that system.

Every followed request appears in the tally. For 15 minutes after earning credit, further
follow-through gives no extra trust or influence on the next mission checkpoint. Advice passed over again
within 15 minutes costs no more trust, but it does weigh on the next checkpoint. Casual listening
has its own 15-minute limit per person. It cannot resolve an outstanding engineering request.

The first active mission to close establishes a baseline. Later entries show the change since the previous
snapshot, including personal events, losses, commendations and other decisions. Offered jobs and later
reclassifications of closed missions do not count. The title marks when trust was measured. A success or
failure alone grants no engineering trust. Recent follow-through has more influence than older history
on how an officer interprets a borderline risk. A later change in the captain's behavior can reverse that
expectation. Personal counters, pending requests and history survive a save.

## Missions

Missions come three ways. Starfleet's orders arrive over subspace as messages in the inbox, the first a few ship's
hours out and more every six to fourteen (9 puts the clock on): surveys, parleys, outbreaks, patrols, supply runs, each
with an admiral's name and a deadline in stardates;
a starbase posts its own board as soon as the ship comes alongside (and both ask for charts of new space; see
[exploration](#exploration)); and space brings the rest unasked while under way: a
distress call, a derelict across the course, an Orion freighter with her transponder dark, a reading the sensors
cannot place, now and then a ship of no known design, the ones with a hull spawning one off the bow; and, rarely, a puzzle
(below). Something of the kind turns up every eight hours or so, and nobody has ordered you to stop for it. Only a
call for help is held against a ship that passes it by; but what came of the rest may find its way back to you.

Each mission points at a real place in the galaxy and runs through one to three situations, mostly with two to four options; an option
is a check on the crew (the captain's named party or the department's head, second and best hands), read through
their skills, mood and biases toward the people concerned, and either way the crew live the outcome as their own
experience, a failed risky option may wound or kill someone of the party by name, science points pay into the
science log, and Starfleet's regard rises or falls.

The bold choice is worth more and can go wrong however good your people are, between one time in ten and one in four. The careful one is safer and worth less, and to do
nothing is worth nothing. The board says what each is worth before you choose. What you do is not forgotten:

- **Peoples hear of it.** Deal fairly with the Klingons and their ships are the friendlier for it. Cheat them, and the next one you meet has heard.
- **Word comes back.** Days later somebody writes: Starfleet Medical, about the vaccine from a ship of the dead, or Starfleet, about the crates that you let go by.
- **Starfleet sends you what it trusts you with.** Everybody gets surveys and freight. Patrols, outbreaks and new space, then talks and outposts, and at last
  colonies and starbases come as its regard for the ship rises, and go again if it falls.

`-` opens the board (the open missions, the inbox, the log, the
selected mission's options as buttons, Set Course to its target); the HUD shows the mission to steer by; `ship
mission ...` does it all from the console. The design is in [missions-design.md](missions-design.md).

### The puzzles

Most missions are one to three situations and a few choices. A rarer kind is a puzzle on the board, spent in hours, with several ways out and a price on each:

| Mission | |
|---|---|
| A fold in time | five hours that come round again, till somebody works out why |
| A leviathan alongside | something nine kilometres long has come up beside the ship and wants one thing of her |
| A world under glass | a century goes by down there to the ship's hour |
| One of our own boats | one of the ship's own shuttles comes home from an hour in which she was lost |
| The assize | a court that judges the ship, and hears her on her own log |
| A storm on its way | a star has flared, and a world with cities is in the way |
| Who burned them | every city on a world went to glass, and there are ten hours to work out why |
| What still runs | people are digging on that world, and something over it fires on whatever it does not know |
| Where they went | four thousand of them got away, and their book says to which star, by the names that they had for the stars |
| The same hand | every people round about wrote down the night that a new star came, and one of them wrote it down too soon |

## Science

Every world, star, station, ship, belt and nebula can be scanned into a science log. Pick it as the nav target (or lock it with T), close to sensor range, which the HUD shows, and press Enter: the scan runs for a few seconds while the target stays ahead of the ship, then the readings go on screen and into the log with the points they earned. Planets report their class, size, gravity, day, orbit and zone, atmosphere, oceans, ice, rings, moons and city lights; stars their spectral class and planets; stations and ships their type and condition. Some scans turn up a discovery, dilithium, ruins, life, a protostar, worth extra.

A ship met on the way, a derelict, a distress call, an Orion with her transponder dark, an unknown vessel, is better dealt with by people who know what they are going into. Scan her first and every check in that mission is the easier for it; the board says under the captain's choice whether she has been scanned. (Such a ship has other things to think about. [Others may object](the-ship.md#scanning-another-ship).)

Points add up to a Starfleet Science rating, from Field Researcher to Daystrom Fellow, and scanning every star and planet of a system completes its survey for a bonus. Land the shuttle and Enter surveys the ground instead: elevation, slope, a core sample and the air, a record of its own on top of the orbital scan. The log is saved between sessions; `/` opens the catalogue.

### What is on no chart

There is something at every star that nobody has put on a chart. In orbit, or near one of the worlds, lies a probe that one of our own ships sent out and never heard from again, a dead ship, a rock without a name, or another people's probe, watching. On some worlds it is on the ground.

Lie within a few radii of a world with nothing worse to do, and after a minute or so the officer at science says what they have: "metal, no bigger than a shuttle, and no power". It goes on the list and on the chart as *Reading 1*. That is all that is known of it until somebody looks: scan it, send a probe to it, or go within 60 kilometres, in the ship or in the shuttle. Now and then it is nothing at all. "Search the system" looks for everything that lies in the open, from wherever in the system we are; it takes the sensors for twenty seconds. What is on the ground, or hides, has to be come near to.

What it is settles what can be done about it. Click it, or say so:

| What it is | What can be done |
|---|---|
| A lost probe of ours | "Read its memory", or "beam it aboard", within 1,000 km and with our shields down. Some have a memory worth having and some have not |
| A spy probe | Scan it openly and it knows. A Klingon scout runs, a sentry blows itself to pieces and whoever is near it, a Romulan one cloaks, an Orion one calls somebody. Scan it *quietly* and it goes on as it was, and can be beamed aboard whole. If its makers find out who has it they think the less of us. Andorians, Vulcans and Tellarites only do research, and say so: leave theirs where it is |
| A wreck | "Tell her people". They think the better of whoever says where she lies. There is nobody aboard: she answers no hail, and nobody minds what is done to her |
| A rock | "Name it after yourself": whoever found it has it on the chart under their name |
| Something on the ground | Go low over it, or take the shuttle down |

"Take us to it" stops some kilometres short. To see one from the bridge go nearer: "close to five hundred metres of the wreck". The helm says so if that is closer than is good for the ship.

![A rock that bears its finder's name, a Klingon scout on the run, a sentry that has blown itself up, and a wreck on the main viewer](media/on_no_chart.jpg)

"Leave it be" takes it off the list. It is still there, and the next search or scan of it puts it back. What has been done about each is kept between sessions; a spy probe that was onto us and had somewhere to go is gone when we come back. The spy probes come and go: after forty days there are others, and more often than not where somebody lives.

![Scanning a planet, a held scan, the science log and a surface survey from the shuttle](https://github.com/user-attachments/assets/3ab08e46-2304-4a96-90c0-8d6876c8adcf)

## The fleet

The other Starfleet ships are crewed ships with lives of their own. Each USS gets a record the first time it is
seen: a captain and senior staff from the same name pools as our crew, a home station, morale, condition and a
regard for us; on the ship's clock she takes missions of her own (a survey, a supply run, talks, a patrol, a
distress call) at the worlds and stations of her system, warping there and patrolling about the place, or out of
sight to another star for the long runs.

At work she can run into trouble, an engineering failure, a medical
crisis, hostiles, a party pinned down, and sends a request for support over subspace that lands on our board with
a day to answer; when we are in range of a ship at work the board offers a way to lend a hand. Our crew's family
and friends aboard these ships are named people in their records; news of the ship reaches them, a loss aboard
her is a bereavement by name.

People transfer either way, one of ours to her with her thanks, one of hers to us
when there is family aboard or her captain thinks well of us. The missions panel's Fleet view lists the ships
and their files; `ship fleet ...` does the rest. The design is in [fleet-design.md](fleet-design.md).

## Exploration

Beyond the three charted neighbours the sky holds sixteen uncharted stars within thirty light-years, the same in
every game, each a point with a catalogue number (`UFC 2461`) in the nav list and the star chart's sector view
until the ship goes there. Within a light-year its worlds are generated from its seed, with nothing of Starfleet
in them; arriving charts it, mission or not: the science officer reports the star and its worlds, the chart earns
regard and science, and the captain can name it (`ship chart name <name>`).

Starfleet's most common order while
unknown stars remain is a chart, carried by the real survey (the star and every world scanned) or a shuttle down,
and filed under the captain's name for the system or the catalogue's own.

What the sector holds there comes as
events: a first contact with a people nobody has met, a vessel of no known design off the bow and three situations
from the approach through the exchange to terms, the people named, recorded as friendly, wary or hostile for the
next ship to meet them, and the crew's biases toward them beginning from nothing; a pre-warp civilisation on a lit
world under the Prime Directive, observed, visited in disguise, or contacted at the risk of a breach; and an
ancient beacon whose decoded coordinates point at the next unknown star, one chain into the dark. The HUD's CHART
line reads the system's state and the survey's progress; `ship chart` lists the sector and the peoples met. The
design is in [exploration-design.md](exploration-design.md).

## The frontier

What the Federation does with charted space, and what the ship does when a world is in danger. Starfleet's orders
(and a starbase's board, and the captain's own proposal, `ship frontier propose <kind> [<system>]`) found
**outposts** (a small station off a solid world, loaded at a starbase and raised in the system), **colonies**
(eight hundred settlers carried from a starbase to a habitable world that is nobody's, lit from their first night
and growing every ship's day) and **starbases** (a Spacedock with its own patrol ships, three days of works from
the keel to the commissioning, where Starfleet's regard for the ship is high); each order is carried in stages
with a place of its own (the starbase to load at, then the system), the settlements are saved and replayed, and
the chart's CHART line shows them.

And **impact**: an asteroid or comet on a course for an inhabited world (a
colony, a pre-warp world, a lit world of the home system), a real rock in the nav list moving under the game clock,
with a day or two to its landing; tracked and the world warned, then diverted at the rock by the crew's checks, or
by the ship herself: the tractor beam held on it pushes it off its course the longer it holds, phasers and
torpedoes break it. A rock that lands dims the world, empties a colony and costs Starfleet's regard. `ship
frontier` and `ship impact` on the console; the design is in [frontier-design.md](frontier-design.md).
