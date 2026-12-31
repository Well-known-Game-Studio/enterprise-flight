# Orders by voice

[Back to the README](../README.md) · [All the docs](README.md)

The captain says it, and it is done: "Hail the Long Haul", "Twenty degrees to port", "Red alert, raise shields". It is for
whoever wants to sit in the chair as if it were one, and first of all for those who cannot use a mouse or a keyboard.

It is off until it is chosen in the settings (*Orders by voice*):

- **While held.** Hold Left Ctrl, or the button at the foot of the view, and speak. Or only touch it, and speak then: it
  listens to the next thing that is said.
- **All the time.** Nothing needs to be held. The button at the foot of the view stops it and starts it again.

## 1. What happens to a sound

1. **The microphone** (`CaptainsVoice`) is the system's own. It is open only while somebody is listened to, and never while
   another window has the keyboard. Nothing it gives is kept, and nothing leaves the computer.
2. **A turn** (`VoiceTurn`): what was said at one go, cut out of the sound by how much louder it is than the room, with a
   little before and after. A breath does not end it, and most of a second without a word does. A room that is loud all the
   time is not a voice, and a door is not either.
3. **The net** (`VoiceNet`) says for every 40 ms how likely each of 1,024 pieces of English words is. It is NVIDIA's small
   Conformer, run on the processor by the engine's own runner: about 25 ms for an order.
4. **The ear** (`VoiceEar`) knows *everything that may be said just now*: every phrase that the orders are read by, every
   number and heading, the names of the ships and worlds around us, of our own officers and crew, and what stands to be said
   to whoever is on the channel. All of that is one graph of about 30,000 states, made again in the background (20 ms) when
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

## 2. What is done with it

| How far off | An order | One that cannot be taken back |
|---|---|---|
| up to 5 | done | done |
| 5 to 7 | done | "Did you say...?" |
| 7 to 18 | "Did you say...?" | "Did you say...?" |
| more | "Say again, Captain?" if the key was held, or nothing | the same |

What cannot be taken back: a shot, the shields lowered, condition green, words to somebody on the channel, an order to
another ship. The question is answered with "yes" or "no", said or pressed, and forgotten after ten seconds. A new order
takes its place.

When it listens all the time, talk in the room is passed over without a word. Now and then somebody will say an order without
meaning one; that is why the button is there, and why holding a key is the better choice in company.

## 3. How well it does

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

**These are voices made by a computer.** Nobody's own voice has been tried yet, nor an accent, nor a voice that illness has
changed, and those are the ones that matter. What is wrong with them will be seen in the log: `Voice: "raise shields", off by
1.2: done`.

## 4. Trying it

- `Slonk.Voice.*`: the sound against numbers from the net's makers, the search, sentences of every kind heard and read, the
  cutting of turns in quiet and loud rooms, what is done with each answer, the strip in windows of three shapes. No test
  opens a microphone.
- `ship voice off | held | always`, and `ship voice play <file.wav>`: a recording, as if it had just been said.
- `SLONK_VOICE_TRIAL=<folder>` before the tests: `Slonk.Voice.Net` then hears every recording in it that is named in its
  `trial.txt` (`file.wav|what is said`, or nothing after the bar for talk that is no order) and writes `heard.txt` beside them.
- `-NoMicrophone` on the command line keeps it shut, whatever the settings say.

## 5. The net

`unreal/Content/Slonk/Voice/orders.onnx` (46 MB) and `orders.txt`, its list of pieces. It is `stt_en_conformer_ctc_small` by
NVIDIA, under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), converted to ONNX and quantized to 8 bits by the
[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) project. It runs on Windows, Linux and the Mac through the engine's
NNERuntimeORT plugin. (On a Mac the system asks once whether the game may listen. We have not tried it there.)

## 6. Still to come

- Real voices, and what they show.
- Learning a player's own way of saying a phrase, from a few examples of it.
- "Did you mean...?" for what is no phrase of ours but means the same as one.
- English is all it knows.
