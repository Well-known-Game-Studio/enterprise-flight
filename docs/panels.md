# Panels and the flight display

[Back to the README](../README.md) · [All the docs](README.md)

The panels are LCARS, in the style Michael Okuda drew for the films, and built with the engine's CommonUI plugin. They take the mouse and pause the ship's controls while they are up; Escape, or the gamepad's B, closes the one on top.

| Key | Panel |
|---|---|
| Escape | main computer: the ship's status, and the way to everything else |
| M | stellar cartography |
| - | missions: the board, the inbox, the log, the fleet |
| = | crew: the roster, and a file on everyone aboard |
| / | the science log |
| , . ; ' | engineering, tactical, sickbay, and the master systems display |
| H | the controls, and the console commands |

![A mission with a choice made and who goes, a crew file, stellar cartography, and the flight display off a lava world](media/ui_panels.jpg)

## Lists and pages

The missions, the crew and the science log are each a list and what is chosen from it. When something is opened the list draws in to a strip and the text has the room. Any list may be longer than its place: it scrolls, and the column of buttons says how many are out of sight.

## The star chart

Drag to pan, wheel to zoom about the cursor, right-drag to tilt and turn. A click selects a body, or one of the other systems listed at the top right; a double-click or Set Course makes it the nav target, and Autopilot goes there. The nav filter (I, or the drop-down at the chart's top right) hides kinds from the map and from the click alike, so a world is easy to pick out from under a nebula.

It has three scopes, on tabs above the map or the 1, 2 and 3 keys:

- **Sector** shows the suns about the current star with their distances, in their own colours, with stems to the plane.
- **System** shows the planets, belt and traffic about the star.
- **Local** centres one world, drawn at true size with its moons on their orbits and whatever else lies within four hundred radii.

The grid rings are labelled in km, AU or light-years to suit. A tick marks what has been scanned, and hovering over it shows the readings.

## Settings

Settings, from the main computer, picks the typeface (Antonio for headings and figures with Roboto to read, or either throughout), how much the panels move (full, quick or not at all), how far out the ground is drawn in detail (near to the horizon), the warp view, the overlays, what the mouse does in flight, and whether the corner display is drawn or in words and turns by itself. All but the warp view and the overlays are kept between sessions.

## The flight display

In flight the figures stand in blocks at the left of the view, in the alert's colour at yellow and red alert, and what the bridge says goes up from the bottom left. The shields read DOWN at condition green; an enemy, or a ship that has not said who she is, has a line with the weapons, with her bearing and what she is doing. A ship that waits for an answer from us has a line of her own, with the seconds she will wait and the key that opens a channel. N hides the nav markers. Tab hides all of it but what the bridge says.

At the bottom right is the corner display: the map, and a tab for each station.

| Tab | What stands on it, and what a click does |
|---|---|
| Map | the nav objects about us; a dot opens the list of what can be ordered of it |
| Tactical | the condition, the shields and each side of them (reinforce), phasers and torpedoes, and who is about (lock on) |
| Systems | each system as it is (repair first) and its share of power (give it more) |
| Comms | who is in hail; with the channel open, what was said and what can be said, how likely it is to be taken well, and "Close" |
| Science | the sweep, a search for what is on no chart, a probe, and what there is to scan |
| Mission | what we are about and where (lay in a course), the board and the messages |

It is drawn like the ship's own screens; the settings have it in words only. Point at a thing on it and the foot says what a click does, or why it can not be done now.

"..." beside a thing opens the list of everything that can be ordered of that ship or place, and "6 more" the board that has the rest. Tactical comes up by itself when somebody means us harm, and Comms when somebody waits for an answer; that, and whether the mouse is a pointer or flies the ship, is in the settings.

### The consoles of the bridge

![The bridge from the captain's chair and to starboard, and close up tactical at red alert, science with a ship just scanned, engineering, and the master situation display](media/bridge_consoles.jpg)

The screens of the bridge show the same things as the corner display, and some that it has no room for. They are live: what a console says is what the ship has to say at that moment, and at red alert the stations are headed in red. Get out of the chair to read them close up. Under the picture of a station is who has it, and what they said last.

| To starboard, from the front | Shows |
|---|---|
| Weapons | the phaser banks, each torpedo tube, a lamp for every torpedo in the magazine, and how far off everybody is, with the reach of the phasers |
| Tactical | the corner's Tactical |
| Science | the corner's Science |
| Engineering | the reactor, the two trunks, and the line that feeds each system, with the reserve, the heat and the coolant |

| To port, from the front | Shows |
|---|---|
| Environment | damage between the decks, a lamp for everybody aboard (blue fit, yellow hurt, red critical, dark lost), the air, and the beds of sickbay |
| Navigation | the map |
| Sensors | everything around the ship by its bearing, ahead in the middle and astern at the edges |
| Communications | the corner's Comms |

Aft are broad ones for science, tactical, engineering and operations, with the master situation display between them; under that and operations is what anybody has said last. At the helm are the compass, the throttle and the course.

These are for reading, and the strips of keys under them are painted. The display in front of the captain's chair and the main viewer are for the captain to choose.

### The captain's display and the main viewer

![From the chair with tactical on the main viewer, leaned over the captain's own display, two displays side by side on the viewer, and the list of what can be put there](media/bridge_displays.jpg)

Click the display in front of the chair to lean over it. Along its top is a key for everything it can show: the six tabs of the corner display, and the scope, the weapons, the power, the decks, the sensors, the ship, the helm and the course. What is on it can be clicked as in the corner display, "..." beside a ship included. It shows the same thing the next time the game is started.

"To main viewer" puts what it shows up on the main viewer as well, on the starboard half. A second one goes to the port half, "Off main viewer" takes this one down again, and "Clear viewer" both. Click a display on the viewer to read it close up, and again for a list of what else can be there.

Click beside a display, press the right button, or take the stick, to sit back. While you read one, the figures and names that stand over the view are put away; what the bridge says stays. The mouse is a pointer as long as you do, also when it flies the ship otherwise.

| By voice, or in the order line | |
|---|---|
| "Tactical on my display", "switch my display to sensors" | on the captain's own |
| "Put the map on the main viewer", "... on the port side of the main viewer" | on the viewer |
| "Put that on the main viewer" | what is on the captain's own |
| "On screen", "put her on the main viewer" | whoever is on the channel, on the viewer |
| "Take the map off the main viewer", "clear the main viewer" | that one down, or nothing but the view ahead |
| "Let me see my display", "show me the main viewer", "sit back" | lean over one, or back |

With no side named, an order puts a panel in the place of the last one that was put up. Name a side to choose: "put tactical on the port half", "take the map off the starboard side of the main viewer".

From the chair a click on the empty view is a heading only where you see out, through the main viewer.

How all this was designed is in [ui-design.md](ui-design.md).
