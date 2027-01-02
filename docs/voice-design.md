# Orders by voice

[Back to the README](../README.md) · [All the docs](README.md)

The captain says it, and it is done: "Hail the Long Haul", "Twenty degrees to port", "Red alert, raise shields". It is for
whoever wants to sit in the chair as if it were one, and first of all for those who cannot use a mouse or a keyboard.

It is off until it is chosen in the settings (*Orders by voice*):

- **While held.** Hold Left Ctrl, or the button at the foot of the view, and speak. Or only touch it, and speak then: it
  listens to the next thing that is said.
- **All the time.** Nothing needs to be held. The button at the foot of the view stops it and starts it again.

The strip with that button is there whenever somebody may be listened to, also under a panel, and says whether it listens.

Try “Transfer power from phasers to shields”, then “Power report”. See [Engineering](engineering.md) for battery and repair team orders. “Engineering casualty report” identifies damaged lines. “Switch shields to starboard” changes one feed. “Reroute power around damaged lines” selects the healthier side for each system.

“Reactor report” checks the load and heat. “Overdrive shields” deliberately exceeds safe limits. The recognizer uses the stricter confidence threshold for starting overdrive. Say “End overdrive” to stop or “Restore safe limits” to cancel the burst. [Engineering](engineering.md) explains the risks and how the sensor circuit extends hailing range.

Ask for “Engineering advice” or a “Repair report” to hear the current recommendation or team ETAs. If both feeds fail, say “Emergency bypass to shields” and later “Disconnect bypass”. “Cooling system status” or “Coolant report” checks stores. Try “Flush the cooling system” if “Flush coolant” is hard to recognize. This order uses the stricter confidence threshold because it consumes a charge and ends any active burst.

“How did the crew react?” and “Crew reaction report” give the last engineering decision and the trust tally.
“Show crew reactions” opens the [individual accounts](crew-and-missions.md#how-the-watch-judges-an-engineering-order).

“Open engineering debrief” or “Show engineering concerns” opens an engineer's account of the last order.
In an open reaction file, “Hear them out” or “Listen to their concerns” acknowledges that person's account
once. [Hearing the watch out](crew-and-missions.md#hearing-the-watch-out) explains the follow-up.

“Show command history” or “Show officer trust” opens the [longer-term record](crew-and-missions.md#trust-across-missions).
**Missions** can be played from the first word to the last without touching anything: [the board by voice](#3-the-mission-board-by-voice).

An order and a report can sound similar. “Power report” only checks supply. “Transfer power from sensors
to phasers” changes it.

## 1. What happens to a sound

1. **The microphone** (`CaptainsVoice`) is the system's own. It is open only while somebody is listened to, and never while
   another window has the keyboard: what was half said then is dropped, and not gone on with later. Nothing it gives is kept,
   and nothing leaves the computer. If it is pulled out the strip says so, what was half said is dropped, and
   where it listens all the time it is looked for again every few seconds (else when the button is touched).
   Where the crew have [voices](../tools/crew_speech/README.md), to hold the key cuts them short, and so does the button in
   *While held*. Where it listens all the time they wait till the captain has finished, but for an emergency. While one of them
   speaks the microphone would hear only that, so nothing counts, nor the rest of an order that was begun before it was quiet
   again: the end of "hold your fire" is another order. A quarter of a second of quiet is enough, or, where the captain was heard
   to begin, as much as ends any order; and what cannot be taken back is asked about when it follows them that closely. The strip
   says that it does not listen then, and a question stands for three seconds more.
2. **A turn** (`VoiceTurn`): what was said at one go, cut out of the sound by how much louder it is than the room, with a
   little before and after. A breath does not end it, and most of a second without a word does. A room that is loud all the
   time is not a voice, and a door is not either.
3. **The net** (`VoiceNet`) says for every 40 ms how likely each of 1,024 pieces of English words is. It is NVIDIA's small
   Conformer, run on the processor by the engine's own runner: about 25 ms for an order.
4. **The ear** (`VoiceEar`) knows *everything that may be said just now*: every phrase that the orders are read by, every
   number and heading, the names of the ships and worlds around us, of our own officers and crew, and what stands to be said
   to whoever is on the channel. All of that is one graph of about 50,000 states, made again in the background (35 ms) when
   who is about has changed. The ear finds the way through it that fits the sound best: under 10 ms.
5. **The reader** (`OrderWords`) makes orders of the words, as it does of words that are typed.

The phrases are in one table, and both the reader and the ear are made from it. A new phrase can be said as soon as it can be
read.

### Why not a net that writes down whatever is said?

The three that we tried wrote down 18 to 47 of 67 orders right, from clear recordings. "Phasers" came out as "phases" or
"faces", and no net knows a ship that was named this morning. Held to what may be said, the same small net gets 65. It
also has a measure of doubt, for free: how much better the sound would fit if any words at all were allowed. The
orders in our recordings were off by 14 at the most and seldom by more than 7; people talking about something else, by 30
and more.

**Words that the net was never taught** it writes as others that sound the same: "fasers", "a head" for "ahead", and "in a cell"
for a nacelle. The ear knows these second spellings (`Alike` in VoiceEar.cpp), and takes them for the word that was meant. If a
new phrase is heard badly, see first what the net makes of it when it may write whatever it likes.

## 2. What is done with it

| How far off | An order | One that cannot be taken back |
|---|---|---|
| up to 5 | done | done |
| 5 to 7 | done | "Did you say...?" |
| 7 to 18 | "Did you say...?" | "Did you say...?" |
| more | "Say again, Captain?" if the key was held, or nothing | the same |

What cannot be taken back: a shot, the shields lowered, condition green, words to somebody on the channel, an order to
another ship or something asked of her. A question about a shot says whom it is at, if that was said. It is answered with
"yes" or "no", said or pressed, and forgotten after ten seconds; a new order takes its place, and in another ship (the
shuttle is one) it is not asked any more. A "yes" that is said has to be as clear as the order itself would have had to be.

When it listens all the time, talk in the room is passed over without a word. Now and then somebody will say an order without
meaning one; that is why the button is there, and why holding a key is the better choice in company.

## 3. The mission board by voice

"What are our orders?" is answered from anywhere, in a sentence or two: what we are at, where it is to be done, how long there is, and
what else waits. "Read me the mission" brings up the board and reads it. "Read me the messages" does that with the newest message.

| What is up | What can be said |
|---|---|
| anything | what are our orders, read me the mission, read me the messages, show me the mission log, set a course for the mission, take us to the mission (warp six), accept the mission, abandon the mission |
| a list, or something out of one | open number two, the next one, go back one, the last one, back to the list, scroll down, read it to me |
| an offer | accept it, no |
| a mission in hand | what are our options, option two (or "the second one"), carry it out, who goes, who else is there, send Hale (or "let Hale do it"), keep Rao here, leave it to the department |
| another ship's page | option one: one of hers, for whom her captain can be asked |
| the court | option three, let the court hear it, rest our case on it |
| a question on the display | the words on its buttons, or yes and no |
| somebody reading | that's enough, go on |

- **The lines have numbers**, the same that are on the keys. "Option two" chooses it, and says what it takes, who would go and how
  likely it is; then it is asked whether to carry it out, and "yes" does. "Option two. Carry it out." does both in one breath.
- **"Yes" is an answer only to what was asked**, aloud, and for 20 seconds after that. It has to be all that is said: "very well, raise
  the shields" answers nothing. With nothing asked it does nothing. At the court, where there are two things to be done with a deed, it is
  no answer either. A question that the display asks has its own words too: "no, keep it", "yes, ask her". Two answers that differ are none.
  While it waits, nothing else is asked: a mission that is read again ends with that question.
- **"Make it so", "proceed" and "go ahead" are the helm's words**, and are of the board only just after something was chosen on it, or asked:
  for half a minute, or till anything else is ordered. "Carry it out" is of what is chosen, whenever that was.
- **A number is for what is said with it.** "Option nine. Carry it out.", with no option nine, does nothing, and lets go of what was chosen
  before; so does a number in the list that opens another mission. Places that a course can be laid in for, where nobody knows which of them
  it is, have the numbers after the options.
- **"Number one"** is somebody, unless nothing else is said.
- **Of two people with one name** it is the one who can go, of the rank that was said, and who is not going yet; or, to be kept here, who is.
- **What cannot be taken back** is heard as strictly as a shot: to carry an option out, to rest a case, to say yes to a question on
  the display. To drop a mission is asked about first.
- **The ear only listens for what can be said there.** Without the board "the second one" and "carry it out" are not among the phrases, so
  they can be taken for nothing, and take nothing from the other orders. `When` (Orders.h) is the list of these states, `WhenIs` says
  which are so, and a line of the phrase table may name the ones that it belongs to.
- **Who reads** is the communications officer, by the [crew's voices](../tools/crew_speech/README.md). Without those it says that it is on the
  display, and everything else works all the same. What is read is cut into pieces of a breath or two (`CrewRecital.h`), and any
  other order, another choice, a turn of the page, a question on the display or its answer, or the board shut ends it. Reports come between two pieces, and before the next one. "That's enough" ends
  it as well, and "go on" takes it up again where it was, for a minute and a half. Where it listens all the time there is a pause between the pieces
  that is long enough to begin to speak in, because nothing is heard while one of the crew speaks.
- **A mission says its own text** (`MissionVoice.cpp`): what has happened, what there is to do with its number and its price, what came of
  it. The other pages are read as they stand.
- On the hint line of the board are the words instead of the keys, where orders by voice are on.

## 4. How well it does

The recordings of the trial are 67 orders and 20 lines of talk in two of Windows' own voices, also made harder. What would be
done with them, of 132 orders (each at the limits above):

| | done right | asked, rightly | asked, wrongly | say again | done wrong |
|---|---|---|---|---|---|
| as they are | 124 | 6 | 1 | 0 | 1 |
| noise, 15 dB under the voice | 120 | 7 | 0 | 5 | 0 |
| noise, 5 dB under it | 93 | 20 | 7 | 12 | 0 |
| deeper and slower | 120 | 11 | 1 | 0 | 0 |
| higher and faster | 120 | 7 | 0 | 3 | 2 |
| across the room | 100 | 16 | 4 | 10 | 2 |

Of 240 lines of talk none was done, and one was asked about. (What was done wrong: "two seventeen" for "two seventy", "stop" for
"stop the scan", and across the room a turn of one degree and one of ten.)

Another 32 orders are about parts of a ship ("target her port nacelle", "fire phasers and torpedoes at her engines"), each in both
voices at two speeds. Of those 128, 118 would be done right, 3 asked about rightly and 7 wrongly, and none done wrong. The 7 lost
the word "port" or a ship's name, nearly all in the faster voice. None of 28 lines of talk about somebody's engines was taken for an order.

**These are voices made by a computer.** Nobody's own voice has been tried yet, nor an accent, nor a voice that illness has
changed, and those are the ones that matter. What was made of them can be had in the log, with `log LogSlonkVoice verbose` in
the console: `"raise shields", off by 1.2: done`. Without that the log has only the orders that were carried out and what the
bridge answered, as it has with those that are clicked or typed.

## 5. Trying it

- `Slonk.Voice.*`: the sound against numbers from the net's makers, the search, sentences of every kind heard and read, the
  cutting of turns in quiet and loud rooms, what is done with each answer, when a microphone is open and what comes of one that
  is pulled out (with a stand-in), the strip in windows of five shapes. No test opens a real one.
- `Slonk.Voice.Board`, `.Fold` and `.Court`: everything on the board, a whole fold in time and a whole sitting of the court, each
  order both read as it is written and heard from the sound that the net would make of it.
- `ship voice off | held | always`, and `ship voice play <file.wav>`: a recording, as if it had just been said.
- `SLONK_VOICE_TRIAL=<folder>` before the tests: `Slonk.Voice.Net` then hears every recording in it that is named in its
  `trial.txt` (`file.wav|what is said`, or nothing after the bar for talk that is no order) and writes `heard.txt` beside them.
  Without it no test puts a real voice through the net: run it after any change to the net, its list or the bands.
- `-NoMicrophone` on the command line keeps it shut, whatever the settings say.

## 6. The net

`unreal/Content/Slonk/Voice/orders.onnx` (46 MB) and `orders.txt`, its list of pieces. It is `stt_en_conformer_ctc_small` by
NVIDIA, under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), converted to ONNX and quantized to 8 bits by the
[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) project. The engine's NNERuntimeORT plugin runs it on Windows, Linux and
the Mac.

Only Windows has been tried. On a Mac a program has to say in its Info.plist why it wants to listen
(`NSMicrophoneUsageDescription`): the engine's editor does, and a packaged game would have to be given a line of its own. For
Linux the engine has no microphone at all.

## 7. Still to come

- Real voices, and what they show.
- Learning a player's own way of saying a phrase, from a few examples of it.
- "Did you mean...?" for what is no phrase of ours but means the same as one.
- English is all it knows.

## Spoken bridge responses

For optional local voice output in development builds, see [Local bridge speech](../tools/crew_speech/README.md).
