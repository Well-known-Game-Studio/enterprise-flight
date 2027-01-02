# Orders

[Back to the README](../README.md) · [All the docs](README.md)

Everything a captain can have done from the bridge is one named order: "Raise shields", "Hail the Long Haul", "Come to
213 mark 15". A click on a thing in the view, a line of the corner display and a sentence all give the same order, and
the officer it is for carries it out and answers.

## 1. Why

- **The mouse should be enough,** without a key to remember for each thing.
- **So should a voice.** Some of those who will play this cannot use a mouse or a keyboard. What can be said is the same list
  as what can be clicked, and [the ear](voice-design.md) is made from the same phrases as the reader.
- **An order says why not.** "She's out of hail, Captain" is worth more than a button that does nothing.

## 2. What an order is

`SlonkOrders::FOrder` (Orders.h): which (`helm.to`), about whom, and how much. Each kind has, in one table in Orders.cpp:

| | |
|---|---|
| whose it is | helm, tactical, operations, science, engineering: who answers |
| its words | in a list under the thing's name ("Hail"), and whole ("Hail the Long Haul") |
| why not | what there is against it now, in the officer's words; nothing when it can be given |
| the doing of it | the same functions that the keys call |

`Why` is asked for every button that shows an order, so that what can be clicked can be done. `About(ship, thing)` is the
list for a thing, likeliest first, with nothing in it that has an objection. Firing is in it only for a ship that we have
already locked on, and in its own colour.

## 3. In words

`Read` (OrderWords.cpp) makes orders of a sentence. The rule is that **a sentence is an order only when a phrase that we
know fits it from its first word to its last.** "Fire", "open fire" and "fire at the Hood" are phrases; "don't raise the
shields", "her shields are down" and "why did we fire" have words left over, and nothing is ever done for the sake of one word in the
middle of something else. What cannot be made out is asked for again, and never guessed at. A name that we do not know is
said back: "Fire on the Potemkin" is answered with "I know of no Potemkin", and never with shots at somebody else.

- **Numbers** as they are said: "two one three", "twenty five", "three fifteen", "six point five".
- **Names** with or without "the" or "USS", and "the station", "the planet", "the enemy".
- **A people's name** with "the" ("the Klingon") is the ship of theirs that we are about, or the nearest. That works once the sensors
  have made out whose she is, and not before.
- **A part of a ship** by what it is called: "her port nacelle", "the Hood's engines", "the enemy's weapons". Which of her
  sections that is, [SectorNames.cpp](../unreal/Source/Slonk/SectorNames.cpp) says. What is *done* to a part ("take out", "disable") needs whose it is said with it, for "disable
  shields" may be about ours. "Target her port nacelle and fire" fires at that nacelle. "The enemy's" is never a
  ship's that says who she is, for all that we may be locked on to her. The part has to be said in one with whose it is:
  "Fire on her, and lower the shields" is of no lower shields of hers.
- **"Her"** is whoever was spoken of last, who is locked on, who is on the channel or who the course is for; or else the one
  ship that is near. Of two that are about as near it is asked which. After "next target" or "nearest target" it is that one.
- **"Lock phasers"**, on nobody in particular, keeps whom we are locked on to. Only with nobody locked on is it the nearest.
- **A burst that was ordered is finished on the ship it was meant for**: "Fire phasers. Next target." gives the first three
  seconds of phasers and locks on to the second. To give the lock up ends it, and so does "cease fire".
- **Several at once.** "Red alert, raise shields", "Set a course for the Hood, warp six. Engage." Each part has to be
  understood, or none of it is done. Then each is judged by itself, and what one of them hangs on is settled before any is
  carried out: "Target the Hood and fire" with the Hood too far off fires at nobody.
- **To hold fire does not wait.** "Cease fire", "don't fire", wherever in it that is said, whoever is named with it and
  whether we know them or not. If the rest is not understood fire is held all the same, and only the rest is asked for
  again. A stop in the middle changes nothing: "Stop! Fire!" is somebody short of breath.
- **Nobody fires in the breath that held it.** "Hold your fire until they shoot. Then fire at will" holds fire and asks
  for the rest again: what is to be done *then* is not done now.
- **"Belay that"** takes back all that was said before it in the same breath, whatever it was. Said by itself it is for
  what was ordered last: the helm, or a scan.
- **Manners** are passed over: "please", "Mister Sulu", "now", "would you". Any other question is no order. A name that we
  do not know is somebody of ours if commas set it off ("Worf, raise the shields"); a word that something is ordered with
  never is, so "lower shields and surrender" is asked for again.
- **Our own side** is never fired on, whatever is said. "Fire" with nothing locked is answered with "At what?"

What another ship is to be told is said to her: "Tell her to stand down", "Ask the Hood to join us", "Tell them we mean no
harm". "Her" is then whoever is on the channel. So is what is said to her face: "Hood, stand down", "stand down, Klingon",
"will you stand down?", "I want you to stand down". "Stand down" by itself is for our own crew, and what we can make
nothing of in a message to somebody else is never carried out by us instead. That goes for a ship that is nowhere about,
too: "Defiant, lower shields" is answered with "I know of no Defiant". When somebody else is called in the middle of
several sentences, nothing of it is done, for nobody can say which of them was for whom.

"Klingons! Red alert!" only cries out about them, and is an order to us.

**No shot is fired and no guard is let down on a sentence that may have been meant for somebody else.** The guard is the
shields and the alert. That is one rule for all of these, and any other order in them is carried out:

- somebody is called whom we do not know ("Kang, lower the shields"), or a people is ("Klingons! Stand down!"; but "Klingons!
  Shields up! Fire!" is ours, for nobody tells them that). Our own are
  the crew by their names, the stations ("Tactical, ..."), "Captain", "Commander", and the best known of Starfleet's
  officers;
- a ship is on the channel, and "you", "Captain" or "Commander" is said, which may be she;
- it comes after a word to another ship: "Tell the Hood to stand down and lower shields". With "our" in it it is ours:
  "Hail the Hood and lower our shields";
- it is asked: nobody is fired on for "can you fire?".

`ship say <words>` in the console gives one.

**Scans** are of two kinds. "Scan her" is with all our sensors, and she notices. "Scan her quietly", "run a passive scan", "have a
quiet look at her", "scan her without being noticed" is the other (`scan.quiet`); it is in the list of a ship that is not at us or
with us, if it can be done from where we are. Science says beforehand when a ship is likely to object. "Stop the scan" and "call off
the scan" are heard at any time, and "belay that" is for the scan if that was ordered last, or if there is nothing else to belay. What
is not ahead of us is scanned as soon as it is, and the answer says so. "Match phasers to her shields" and "find the frequency of her
shields" (`scan.match`) are a scan by what it is for.

**What is on no chart** (`Readings.h`, `ReadingsComponent.h`) has orders of its own: "search the system" (`scan.search`), "beam it aboard"
(`reading.take`), "read its memory" (`reading.read`), "tell her people" (`reading.tell`), "name it after yourself" (`reading.name`) and
"leave it be" (`reading.leave`). The ear listens for them only while something of the sort is listed. A find goes by its number, "reading one", and by what it is once
that is known, "the wreck", "the probe". Before that nobody on the bridge lets on that they know: every one of them is refused the same
things in the same words, is offered the same orders, and is not among the contacts (`Slonk.Readings.Unknown` compares them).
"It" is the one that was last found by itself, scanned or ordered about in the last minute and a half (`OnMind`), or else the one we are
scanning, locked on to or steering for; an order about anything else ends that. "Her" is a ship, and a wreck only if she was named in the
same breath or there is no ship about. Where nobody has said
which, "beam it aboard" is about the one that it can be done to. "Leave it be" never guesses: it wants a name, or an "it" that can only be
one of them. "Tell them about the wreck" is not said to whoever is on the channel. A scan, a quiet one, a course and a probe are ordered
of it as of anything else.

**The mission board** has orders of its own as well (`mission.*`, and `page.*` for any panel that is a list; `popup.answer` for a question on the
display). Most of them are words only while that is up: "the second one", "carry it out", "yes". A line of the phrase table says so by
the state that it belongs to (`When`), and both the reader and the ear leave it out in any other. "What are our orders?" is one of the few
questions that are an order. "Show me the missions" opens the board, and said again it stays open.
[The board by voice](voice-design.md#3-the-mission-board-by-voice) has the list.

A ship can be named by what sort she is, once that has been made out: "the freighter", "that cruiser", "the bird of prey". Of several
it is the one we are about or locked on, then one that is at us, then the one everybody calls so, then the nearest. For the sensors a
world is "it" and "her" is a ship, if there is one within their reach: "scan her" with a course laid for a world is not about the
world.

## 4. The helm

Orders for the helm are the kind given on a bridge, never movements of a stick.

- **Turn:** "twenty degrees to port", "come up ten degrees", "bring us about", "come to 213 mark 15", "put our nose on the
  station". So many degrees are counted from where her head is when the order is given.
- **Correct:** "a little more", "a little less" (from where she is being brought to), "steady as she goes", "belay that".
- **Speed:** "ahead one quarter", "all stop", "back her off", "faster", "warp six", "drop out of warp".
- **A course:** "take us to the station", "lay in a course for the Hood, warp six", "engage", "hold orbit", "take off".
- **A place by another ship:**
  - "Follow her", "stay on her tail", "follow the Hood at ten kilometres": behind her, nose on her, as fast as she goes.
    When nobody says how far off, it is where we are, or near enough to see her by.
  - "Keep her to starboard", "keep them off our port bow", "circle her": one that lies still is gone round, as far off as
    she was and as fast as the captain has set, but never faster than the ship can turn. One that is under way is run with,
    and is on that side of us all the way; the speed is then the helm's to find.
    A distance that is named is held on every side of us. At rest, she gets under way for it at a quarter, and says so.
    One that drifts away while we lie still is stayed with as well.
  - "Match course and speed": where we are by her now, on her course and at her speed. "Come alongside": abeam of her, on
    the side that we are on, about a kilometre off. Alongside a station means going there.
  - "Close to five kilometres", "stay ten kilometres off": the same place, nearer or farther.
  - "Her" is whoever we keep a place by, before whoever we are locked on. By a world, the distance is over its ground.
- **A height:** "take us down to 300 metres and follow the ground", "level off", "climb to two kilometres", "follow the
  canyon". She goes down or up on her lifters and then keeps that height, on an even keel; turns and speed stay the
  captain's. An order that puts her nose up or down lets the height go. "Level off" and "hold this altitude" are of the
  height that she has. She comes down to a named height from as far up as 500 km.

The helm holds what it was told until something else is said or somebody touches the stick. How quickly and how cleanly
she comes round is the officer's: their skill, and how well they are.

A place is flown, not fixed: every frame the helm works out where her head should be and how fast she should go, and uses
the same rudder, throttle and thrusters as the captain (`HelmPlaces.cpp`). So she lags a little when the other ship turns
hard, and can be left behind by one that is faster. What ends it:

- Any other order to the helm, "all stop", "belay that", or the stick.
- A hand on the throttle, except when going round somebody, where that is how fast. Behind her, our nose stays on her.
- She goes to warp, is destroyed, or cloaks. The helm says so, and does not go after her.
- She comes to fly in company with us, and keeps her place by us.
- She attacks us, when it was her course and speed that we matched. One that is at us goes as we go, and has none to match.
- We run into something, land, or leave the chair for a shuttle or a spacewalk.

She comes no nearer to anybody than two and a half times their size and her own length. With a world, a star or a
station between them she waits, and the helm says what is in the way, though not more than once in twenty seconds. While a place is kept the clock is held to what the
helm can fly at that distance (`PlaceClock`).

### In and out of a dock

`UDockPilotComponent` (`DockPilot.h`) is the helm in a Spacedock: it flies the ship through the same movement as a hand does, in
the station's own frame, by the measures of the doors and the cradles in `Spacedock.h`. A run is *In*, *Out* or *Out on impulse*.

- **In**: to a place before the entrance, in by the middle of the lane, across the apron, into the cradle, and the moorings are made
  fast. She keeps out of the lane while the bay's own ship is in it or comes about before it. Told to come in while she is on her
  way out, she turns on the apron or outside, never between the doors.
- **Out**: the same the other way. She waits on the apron, nose to the doors, until they are open.
- **Out on impulse**: as the doors open she goes for them from the apron. How near she passes to the door is settled as
  she begins, by one check of the helm officer's skill: nearly the middle, close, or a scrape, which costs some hull. That check is
  made once for each officer and each stay: belaying the order and giving it again changes nothing. Ordered when her bow is
  already between the doors, impulse waits till she is through them. The station and the crew have seen it from the moment she is
  in the doors, whatever is ordered after that.
- **Another hand**: she can be given to a junior officer before she leaves, or on her way until she is lined up with the doors. The
  course she was to take up stands. An order for impulse does too, but the new officer was not asked about it, and is.

The officer may ask before an order to use impulse in there. The question stands beside the ship as a list of two, and is answered
by a click, by "you heard the order" or "do it", by "thrusters, then", or by giving the order again. "That's an order" behind
another order belongs to that one, and answers nothing. Left alone for twenty
seconds it is dropped, and she goes on with what she was about. "Do it" means something only while a question stands. More impulse
than was asked about is a new question.

"Ahead" and "slow ahead" are on thrusters in there; more has to be said. "Belay that" stops her where she is.

"Take us in" means the dock whose harbour she is in, or the one that is the target, or else one within 250,000 km. With an enemy near and no dock spoken of, the helm
asks what is meant.

Moored, she does not move, and the helm says so when a hand is on the stick or the throttle, or warp is ordered. A course given in a
dock takes her out first. It is taken up when she is clear, and if the station lies in the way she goes round it. Near the station
the helm keeps her until she cannot turn toward it, because the autopilot turns her with way on. An order for warp in that time is for
the course, and a click beside it asks first, as on any leg. Another course laid
in while she is bound for a dock is the one she is flown by after three seconds, and then she does not dock.

### In a fight

Four orders (`HelmFight.cpp`, and the places in `HelmPlaces.cpp`):

- **"Evasive"**: a manner and not a course. Whatever else she is doing, and whoever steers her, the helm throws her about with the
  thrusters across the line of fire. It works because of how other ships aim (`GunAim.h`): her course, her speed and her turns
  are on a gunner's plot, but what her thrusters do to her he sees a moment late, and his beam goes where he points it. A ship
  that lies still, goes straight on or turns as hard as she likes is hit every time. One that is thrown this way and that is
  missed for part of it, and the beam is seen to go by. No dice are rolled for this. How
  much is missed depends on the helm officer's skill, on how good that people's gunners are, on the range, and on whether the
  shields are up, for they stand well out from the hull. A torpedo that is nearly on us has one chance to lose her, by the officer's
  skill, and the helm says so when it has gone by. It costs some of our own aim, and small parts of a ship suffer most by that. Held in
  an orbit she is thrown about within it, and the orbit goes on. A cube's beam follows us whatever we do, and the helm says that too. It ends by "stop evading", "steady as she
  goes", "belay that" or "all stop", at warp, in harbour, or when nobody has been at us for twenty seconds. A hand on the
  thrusters has them for as long as it is there, but in an orbit, where it only makes the orbit higher or lower.
- **"Put that moon between us"**, "take cover": a place on the far side of a world or a station from all who are at us. She goes
  round it as they do. In the open nobody who is after us is ever left behind, but close by a world they go no faster than they can
  turn round it, and that is what makes a far side of it. How soon we are there is the helm officer's skill. They come round after us
  for as long as they have patience; out of sight for three quarters of a minute, and with nobody of theirs who sees us, they have lost
  us. A station stops part of what they fire, but nobody is lost behind one: it is taken only where there is no world, or by name.
  Once one of them has cloaked we stay there for a minute, since she may be anywhere. How near we lie to it is the helm's: "hold at 500 kilometres" does not
  take us out of there, but "close to 500 kilometres" does, for that is to the enemy.
- **"Keep our strongest shield to her"**: she is turned so, and turned again when another side is clearly the better. No way is
  put on her for it.
- **"Get us out of here"**, "break off", "retreat": round to where there is nobody and nothing, full impulse as her nose comes on, and
  then warp, at five or more or as it is ordered ("get us out of here, warp six"; "break off, ahead one half" is on impulse). What is ordered of her speed while she is still
  turning is for when she is round; after that it is done at once. "Belay that" ends it, and warp that is still charging, whoever ordered that.
  From low over a world it is up and away from it, by as much as 15 degrees over the horizon: the lower, the steeper. "Stop following her" and "cancel the autopilot"
  end that alone, and not warp that was ordered besides.

"Withdraw", "break off" and "take cover" are also what one says to the other side, or to one's own people. In a message ("tell them to
stand down and withdraw"), in a question to whoever is on the channel ("will you withdraw?"), to "Captain" with a channel open, or to
security or the crew, whether they are named before it or after it, they are not done by us. With "us" or "our" in it they always are.

By the mouse they stand in the list of whoever is at us, and the second in the list of a world or a station. The tactical corner has a
key for "evasive" while somebody is at us; it is lit for as long as she evades, and ends it. It has the
place of "release" then, which is in the list of whoever we are locked on as well.

## 5. Trying it

`Slonk.Orders.*` are tests of the words, of the lists, and of turns flown by the real movement; `Slonk.Helm.*` of the
places and heights that the helm keeps, by ships that lie still, turn, run and attack; `Slonk.Pointer.*` of what
is under the pointer, against the picture that the engine makes in windows of five shapes; of every way that two buttons
can go down and come up, sent through the engine's own routing with a mouse of the test's own; of the list; and of every
tab of the corner display at three window sizes and in three typefaces. `Slonk.Consoles.Chosen` clicks its way through the
captain's display and the main viewer from the chair.
