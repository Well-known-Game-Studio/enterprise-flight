# Orders

[Back to the README](../README.md) · [All the docs](README.md)

Everything a captain can have done from the bridge is one named order: "Raise shields", "Hail the Long Haul", "Come to
213 mark 15". A click on a thing in the view, a line of the corner display and a sentence all give the same order, and
the officer it is for carries it out and answers.

## 1. Why

- **The mouse should be enough,** without a key to remember for each thing.
- **So should a voice, later.** Some of those who will play this cannot use a mouse or a keyboard. What can be said is
  already the same list as what can be clicked; a microphone has only to turn speech into the sentence.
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

`Read` makes an order of a sentence. It knows numbers as they are said ("two one three", "twenty five", "six point
five"), names with or without "the" or "USS", and "her", "the station", "the planet". What begins with a question word is
no order. What it cannot make out is asked for again, and never guessed at.

What another ship is to be told is said to her: "Tell her to stand down", "Ask the Hood to join us", "Tell them we mean no
harm". "Her" is then whoever is on the channel. "Stand down" by itself is for our own crew, and what we can make nothing of
in a message to somebody else is never carried out by us instead.

`ship say <words>` in the console gives one.

## 4. The helm

Orders for the helm are the kind given on a bridge, never movements of a stick.

- **Turn:** "twenty degrees to port", "come up ten degrees", "bring us about", "come to 213 mark 15", "put our nose on the
  station". So many degrees are counted from where her head is when the order is given.
- **Correct:** "a little more", "a little less" (from where she is being brought to), "steady as she goes", "belay that".
- **Speed:** "ahead one quarter", "all stop", "back her off", "faster", "warp six", "drop out of warp".

The helm holds what it was told until something else is said or somebody touches the stick. How quickly and how cleanly
she comes round is the officer's: their skill, and how well they are.

Still to come: holding a place ("follow her", "keep her to starboard", "down to 300 metres and follow the ground"), and
manoeuvres in a fight ("evasive", "put that moon between us").

## 5. Trying it

`Slonk.Orders.*` are tests of the words, of the lists, and of turns flown by the real movement; `Slonk.Pointer.*` of what
is under the pointer, of the list, and of every tab of the corner display at three window sizes and in three typefaces.
