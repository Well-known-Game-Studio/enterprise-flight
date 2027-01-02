# The interface

The panels, the flight display and what is said on it. LCARS throughout: a coloured frame of elbows and blocks round
black, orange for what is lit, condensed capitals for names and figures. The rest of this page is what that is made to
do, because a game told in text stands or falls by how it reads.

## 1. What it is for

- **What there is to read has the room.** A list is wide while it is looked through and draws in to a strip of numbered
  caps when one of its items is opened; the text takes what it leaves, set at reading size on lines short enough to
  follow.
- **Nothing is out of reach.** Any list may be longer than its place: the column of buttons, the rows of a list, the
  choices under a mission, the people to send. Each scrolls, and says that there is more.
- **What can be done is beside what it is about.** A choice shows what it costs before it is made, and the people are
  picked by pressing their cards.
- **It moves to show what changed,** and stops when it has. A setting shortens that or does away with it.

## 2. The parts

| File | What it is |
|---|---|
| `LcarsTheme` | colours, type, measures of the frame, how long things move |
| `LcarsWidgets` | the button that takes a colour, the part that is let in from the side, the list, the rich text |
| `LcarsProse` | text taken apart: paragraphs and points, a log's entries, names and *marked* words (no widgets in it) |
| `LcarsPanel` | the frame every panel stands in, its column of buttons, the pieces panels are put together from |
| `LcarsBrowser` | a panel that is a list and what is chosen from it: the missions, the crew, the science log |
| `FlightDisplay` | what stands over the view in flight and on foot, what is said, the loading screen |
| `StarshipHUD` | reads the figures for the display; draws what goes with things in the view: reticle, marks, map; knows what is under the pointer |
| `PointerLayer` | the clear pane that takes the mouse in flight; the list of orders beside what was clicked |
| `CornerDisplay`, `CornerRows` | the tabs at the bottom right, and what stands on each in words |
| `CornerPictures`, `CornerParts` | the same tabs drawn; what both of them read of the ship and of who is about |
| `OkudaInk`, `ShipViews.inl` | the pen that such drawings are made with, and the ship's lines from above and from the side |
| `SlonkUIRoot` | the layers: the display at the bottom, menus over it, dialogs over those; `Message` says a thing |

### Type

Three settings. *LCARS*, the default: Antonio for headings, labels and figures, Roboto for what is to be read.
*Condensed*: Antonio throughout. *Standard*: Roboto throughout, which is half as wide again, so what is measured for the
narrow face is set smaller in it. (There were two before: whoever had chosen the plain one now has LCARS, and may choose
*Standard* again in the settings.)

Text comes from the missions as plain lines. `SlonkProse` finds the paragraphs and the points in it, marks the names of
the crew and the ships, and makes safe whatever would be read as markup. A log's lines become entries: the hour, what
was done, how it came out on a ground of its colour, and what came of it.

### The column of buttons

Tabs (the panel's views) at the top, actions under them. They are full height when they fit and are drawn in evenly when
they do not, to the least that can be read. Past that the column scrolls, with a block at each end that says how many
are out of sight ("25 more below") and goes there when pressed.

A text that may be cut goes through `Lcars::Cut`. The engine cuts by what clips a text, and one that does not clip itself
runs on under whatever stands beside it.

### Lists

`ULcarsList` makes the rows in sight and no more, so the five hundred of the crew cost what a screenful does. The arrow
keys go through it, Enter opens, Backspace goes back to the whole list.

When what is in a list changes while it is open, the list follows the chosen row if that was in sight, and stays where it
was scrolled to if it was not. Whoever's file is open stays in the list till it is shut, whatever has become of them.

### The keys

Everything that is ordered at a panel can be ordered without the mouse; moving the star chart about is all it is needed
for. The arrows go from button to button by where they stand on the panel, and through the rows of a list; what they are
on is lit, and scrolls into sight. Enter (or the space bar) presses it. Tab goes round the panel's views, Page Up and
Page Down read on, Esc closes. On a gamepad these are the pad or the left stick, A, the shoulders, the right stick, B.
In a panel that is a list Up and Down choose from it, Left goes to the column of buttons and Right to what can be done
about what is open. The lines of a mission have their numbers on them, which are the keys for them too. On the star chart and the systems display Page Up and Page Down (the right stick) go through the
bodies and the compartments. A key held down goes on through a list or a page and does nothing else twice. A dialog
begins on the answer that changes nothing. A press of the mouse lets go.

What the keys are on is let go when its page or its panel is shut, or another page of the panel is gone to, and a thing
chosen on a page likewise: Enter carries out only what is chosen in front of the captain.

### What comes back from an order

It stands on the hint line for a while in place of the keys. More than the line has room for stands there a piece at a
time; things said together come one after another, each for as long as it takes to read, and a thing said later takes
the place of what was there. The first ten pieces are given; the log has the rest.

### Motion

The frame is drawn in, the blocks and the rows are let in from the left one after another, a page comes up as it is
opened, a bar goes to its new figure. Each of these takes at most about half a second, one after another a little over
a second for a panel full of buttons, and none of them keeps anybody waiting: a button works while it is still arriving. *Quick* is the same in two fifths of the time with nothing
pulsing. *No motion* puts everything where it goes at once.

## 3. The flight display

The left column has blocks for the helm, the warp drive, the ship, the arms and the captain's duty (missions, the chart,
the science log); the right has the view and the time; the corner display is under it at the bottom right, and what is being said
goes up from the bottom left. The course stands at the head of the view. Away from the ship the column is the suit's;
aboard, the deck's.

- **A line has a rank.** When there is more than the column holds, the notes of the least go first, then those lines,
  and so on up; a line of the first rank stays as long as anything can, and the foot of the column says how many more are
  on the boards.
- **At yellow and red alert** the blocks take the alert's colour, and at red they pulse (not with *Quick* or *No
  motion*).
- **What is said** stands as long as it takes to read. The last has the room it needs, those before it what is left. What
  is said in one breath with no speaker is one message, so a list asked for at the console reads from the top; what there
  is no room for is in the log. While a panel is open it stands on the panel's hint line instead. Tab puts the figures
  away, not what is said.
- **Marks and names.** The marks are drawn first, then the names, the ones that matter most first, each beside its mark
  where there is room or not at all. A world near enough to be seen as one has no diamond on it, and the course's ring
  goes round it. Everything keeps off the display's own parts; an enemy behind one of them is pointed at from its edge.
  Distances are to the surface, and over a world to the ground.

### The pointer

A pane under everything else takes the mouse in flight, so the display's own buttons come before it. What a press means is
the controller's: the left button acts when it comes up, and not if it has gone more than eight pixels; held, the right
steers and the middle looks. With the right one held the left is a trigger, and it stops only what it began: phasers that
the tactical officer was told to fire go on. The second click of a double click is no order, and neither is a click on
the view that brings the window back to the front. When a button that steers or looks comes up the pointer is where it
was when it went down.

What is under the pointer is looked for in the order that the eye would: the marks, the nearest first; their names; and
then the things themselves, the first that lies that way. A ship before a world is the ship, and a world before a ship is
the world. A ship near enough to be seen as one is met by the box that she is built in, so past her bow is the sky; one
whose own mark has been put away, and that is too far off to be seen, is not there to be clicked. With all the marks off
(N) a ship is as large to the pointer as her mark would be, so that she can still be found. What it is on is ringed and
named in white.

The list opens beside the place, wholly in the window. Its rows stay where they are while it is up: what can no longer be
done goes dull and nothing takes its place under the hand. Its heading goes by the name that we have for the ship, and
changes when we learn it. When the watch loses her the list closes, since a list that stayed would tell where she is. A click on something else opens that thing's list; one on the empty view closes it, and does no
more than that.

### The corner display

Eight rows and six tabs. Each row has one to four cells; a cell with a ground of its own can be clicked. A row is made
anew only when what it does has changed, and never between a button going down and coming up. A click on any of it goes no
further, though there be nothing there to press: behind it is the view, and there the button is a trigger.

A list has the likeliest in it: who we have locked, those who mean us harm, then the nearest. (On Comms: who waits for an
answer, who has something to do with us, who we have locked, then the nearest.) Once in it a thing keeps its row, whatever
it does, until it is gone or something that matters more needs the room: a ship that has turned on us, or one of the same
sort at less than half the distance. Turned to anew, the list is made anew. What there is no room for is counted
("6 more"), and the count opens the board that has all of it. "..." opens the list of all that can be ordered of the thing
in that row. Prose has as many rows as it is given, and ends in dots.

A tab comes up by itself for somebody new: a second ship that opens fire is news, though we have been in a fight for a
minute. It goes back when it is over. It does not come up in the middle of something that was picked, nor late for what
came up meanwhile; the tab has a light on it then.

On Comms, whoever was called is on the channel, and whoever says something to us is if nobody else is. Another who waits
stands over them, with the seconds that are left. "Close" closes the call: one that was waiting goes on waiting, on the
list with the others, until there is something new to say.

It turns by itself for two things: somebody means us harm (tactical), somebody waits for an answer (comms). The newest
comes up; when it is over the display waits six seconds and goes back to where it was. A tab that the captain picks is
left alone, for half a minute in any case and for as long as that same thing lasts; the tab that wants to be seen pulses.

### The corner display, drawn

The tabs are drawn as the ship's own screens are: the ship from above in the middle of a scope on Tactical, from the side
over a column for each system on Systems, a trace of the voice on Comms, the scanners' scope and a spectrum on Science,
the legs of the mission as a line on Mission, the system on the Map. *Text only*, in the settings (The flight display,
Corner display drawn), has the eight rows instead. Both are given the same readings (`CornerParts.h`) and have the same
orders, and a test holds them to it.

- **It is one drawing.** `UOkudaPicture` calls a function with a pen, `FOkudaInk`, at every frame, and all that it draws is one
  lot of triangles and one of words. There is no texture in it, so it is sharp at any size of the window, every edge has half a
  pixel of its own to fade in, and a figure that changes makes nothing anew.
- **What can be clicked is laid down with it.** `Touch` marks a box or a part of a ring as the place of one of the
  readout's things: a side of the shields is the arc that is drawn there. A press counts when it comes up on the thing
  that it went down on; while it is down, nothing on the display changes. The foot of the drawing says what a click
  would do, or why it can not be done now.
- **Distances go by tens.** On both scopes each ring is ten times as far off as the one within it (a hundred, where the
  nearest and the farthest are that far apart). The edge of Tactical is where the farthest of those about us fits in, and is written
  beside it.
- **Names give way.** A name is put at whichever of eight places round its mark is free, a figure before a name; one that has
  no place is left out, unless it is that of the ship we have locked. A word that is too long is set a little
  smaller, then cut with dots. Only names are ever cut: the tests look for any other word that is.
- **The ship is her own model.** `tools/okudagram/trace_ship_views.py` takes her outline and her lines from the views that the
  bridge's screens are made of, and writes `ShipViews.inl`. The shuttle has outlines of her own, made by hand (`OkudaInk.cpp`).
- **It tells no more than is known.** A contact that has not been made out has no kind and no figures of her shields or
  hull. The drawing asks again at every frame whether she can still be seen, so a ship that cloaks is gone from it though a
  button be held down. A trace is an arc of thirty degrees, no button, and under whoever is one.
- **What was read stays up.** For a quarter of a minute after a scan Science has what was found, with the next thing to
  scan on the button beside it.

## 4. Trying it

- `ship ui <panel>`, `ship ui click <label>`, `ship ui key Down Enter`, `ship ui close`; `ship help` opens the console's page of the controls.
- `ship pointer click 0.5 0.4`, `ship pointer pick the station`, `ship say show tactical`: the mouse and the corner without a hand on them.
- `slonk.UI.Crowd 40`: forty more of every button, row and choice than there are, in every panel opened after it.
- `slonk.UI.Loading 0.4`: the loading screen as it is at that much done; below 0, only while the game loads.
- The `Slonk.UI` tests lay the panels and the display out in windows that are nowhere, and look for what cannot be
  reached, read or told apart ([testing.md](testing.md)).
