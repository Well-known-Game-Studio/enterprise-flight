# Flying

[Back to the README](../README.md) · [All the docs](README.md)

## Scale

The system is real size. Planets are thousands of kilometres across, orbits are tenths of an AU to tens of AU apart, and the ship is 305 m long, so nothing is faked with a skybox: the planet behind the station below really is 23,000 km away. Full impulse is a quarter of the speed of light, with a throttle curve that still gives km/s precision near a station.

https://github.com/user-attachments/assets/96eae552-1a59-4d7b-ac8a-1a73c8f5f434

https://github.com/user-attachments/assets/c0b3dcb8-a531-453d-9af0-8e594d3b8e7c

Looking aft from beside Starbase 11: a slow drift past the station, then full impulse. The station is gone in a blink and the Earth-like world behind it shrinks to a coin in ten seconds.

## Impulse and warp

Warp speed follows the show's curve (warp 1 is light speed, warp 3 is 39 c), so a hop between orbits takes seconds and crossing the system takes a minute. Two warp looks are built in, switched with U (or `ship warpvis classic` and `ship warpvis real` in the console): the classic streak-and-flash below, which is the one you start with, and the relativistic view.

https://github.com/user-attachments/assets/77f7650e-2cd8-475f-9d0e-addd550871f8

In the classic view transwarp has a look of its own too: the streaks take cycling rainbow hues and run longer and faster, the radial blur splits into a prism along every streak, and a prismatic ring sweeps out from the vanishing point. The same run-up from warp 5 to 9.99:

https://github.com/user-attachments/assets/d1a76720-41e4-4bc3-ae41-177799456d21

What the relativistic view shows, and why, is in [warp and relativity](warp-and-relativity.md).

## Out of Spacedock

The game begins moored in Spacedock, with the doors shut and the crew at their stations. Click the view for the orders that can be
given there, or say one (`ship say take us out` in the console does the same):

- **"Take us out"**: the helm backs her out of the cradle on thrusters, comes about on the apron, waits for the doors and takes her
  through. She stops outside, clear of the lane, or takes up the course you had laid in. It takes about a minute and a half.
- **"Let the ensign take her out"**: the same, with a junior helm officer at the conn. You can ask for one by name. Nobody forgets
  their first time.
- **"Take us out on one quarter impulse"**: against regulations inside the dock, and everybody aboard knows it. Whether the helm
  does it at once, asks whether you mean it, or refuses depends on who has the helm and on what they think of you; how near she
  goes to the door depends on how good they are. [Trust](crew-and-missions.md#impulse-inside-spacedock) has the details.
- **"Clear all moorings"** and take the stick yourself. A hand on the stick takes her from the helm at any time, and "belay that"
  stops her where she is.

**"Take us in"**, near a Spacedock or with one as the target, brings her to an entrance, waits for a free lane and the doors,
and moors her in a berth. She can be told so on her way out as well. "Dock at Starbase 11" does the same for the one you name; from far off
the autopilot takes her there first.

Start the game with `-SlonkStart=open` to begin in open space instead.

![Moored with the orders open; the helm asks about impulse; out through the doors; and in again](media/spacedock_orders.jpg)

## Getting somewhere

L steps through what there is to steer for and I filters the list by kind; M opens the star chart, where a click picks a target. P hands the ship to the autopilot: a warp leg when the target is far, an impulse approach when it is near. O holds an orbit round the target at the height the ship has.

Close to a world, `ship hover <m>` follows the ground at a height, and `ship terrain goto <what> <height>` parks the ship over a canyon, a lake, a city or a geyser. [Worlds](worlds.md#finding-things) lists what it knows.

## Time

Everything in the world runs on one clock, in real time at ×1: the hull's travel, the traffic's warps, repairs, sickbay, the crew's day, the missions and the fleet. The player scales it: 8 and 9 step through ×1, ×10, ×60, ×600 and ×3600 (`ship clock <n>` in the console), and the HUD's TIME line shows the scale in effect, the stardate and the hour. A fight, a warp charge or drop, a landing, the atmosphere, or a body or station the ship is closing on holds it at ×1 and says so; the request comes back when the moment passes. Steering, the camera, the effects and the panels keep real time whatever the scale.

The autopilot drives the clock on a warp leg: it picks a cruise (the drive's setting, raised until the leg fits about a minute of real time, never past 9.9 unless transwarp was already set) and dilates so the remaining distance is about a minute, falling back to ×1 for the last stretch and the drop. Fleet ships' legs and mission deadlines are the distances at warp, so "9 h out" is when she arrives and a deadline is reachable at any pace. The design is in [time-design.md](time-design.md).

## Controls

In flight the mouse is a pointer.

- **Click a thing**, in the view or on the map: a ship, a world, a station, or its name. A short list opens beside it with what can be ordered of it now: hail her, scan her, lock weapons on, tractor beam, take us there, lay in a course, hold orbit, put our nose on it, follow her, circle her, match her course and speed. On the world under you it has "follow the ground".
- **Click the empty view** and the helm turns there. In a held orbit or under the autopilot it asks first.
- **Hold the right button** and the mouse steers; the left button is then the trigger for the phasers. **Hold the middle button** to look round, with the wheel for zoom. Otherwise the wheel is the throttle.
- **The corner display** at the bottom right has a tab for the map and one for each station: tactical, systems, comms, science and the mission. What stands on them can be clicked: a contact to lock on, a shield to reinforce, a system to repair or to give power to, an answer to a ship that hails us. It turns to tactical in a fight and to comms when somebody waits for an answer, and back after; a tab you have just picked stays. If you would rather read than look, the settings have it in words only.

Whoever would rather fly with the mouse all the time can have that in the settings (The flight display, The mouse); there is then no pointer to click with, and the corner display turns by itself or by `ship say show tactical`. It can be told to stay where it is put as well. The left stick steers as well, A and D roll, Q and E turn her flat; H opens the controls panel with the full key list. How an order is made and given is in [orders](orders-design.md).

| | |
|---|---|
| W / S, mouse wheel | throttle; 1 to 4 set quarter to full impulse, X all stop, Z reverse |
| J, [ and ] | warp on/off, warp factor down/up (past 9.9 is transwarp) |
| 8, 9 | the clock slower, faster (×1 to ×3600; held at ×1 in a fight, near a body, in a warp transition) |
| L, K | next nav target, clear it (or click what you want to steer for) |
| I | nav filter: all, stars, worlds, moons, stations, ships, nebulae and belts (applies to the markers, the map and L; in the chart it is also a drop-down at the top right) |
| P | autopilot to the nav target: a warp leg when it is far, an impulse approach when it is near; P again disengages |
| O | orbit hold round the nav target or the nearest body |
| C | shuttlecraft: launch from the bay; aboard it, dock when within 500 m of the bay |
| F | in the chair: stand up (an officer takes the conn); on foot: use what you stand at (the chair, a turbolift door, a room's console, the shuttle, the transporter pad), board from the hull or the hatch, or beam up; in the shuttle: out of the door (W A S D walk, Q E turn, Shift run, Space jump or push off, B boots, Page Up / Down and X the pack) |
| Enter | scan the locked target, else the nav target; aboard a landed shuttle, survey the ground |
| \ | sensor sweep: shows for a moment what is cloaked within 12 km |
| Escape | main computer: status, star chart, science log, controls, quit |
| M | stellar cartography: the full star chart, course setting and autopilot (1, 2, 3 pick Sector, System or Local) |
| / | science log: every scan on record, points, rating and the system survey |
| , . ; ' | engineering board (power, repairs, stores), tactical board (alert, weapons, facings, contacts), sickbay (crew, air, supplies, triage), master systems display (the cutaway) |
| = - | the crew panel (the roster, a personnel file, the captain's hand); the mission board (offers, the inbox, the log, the options) |
| 5 6 7 | condition green (shields down), yellow alert (shields up), red alert |
| Backspace | hail a ship within 3,000 km: what we may say to her, and how likely she is to take it |
| H | controls panel |
| T, Y | lock / clear a weapons target; left mouse phasers (with the right button held), Space or G torpedo, B tractor beam |
| V, R, middle mouse | cycle camera (chase, bridge, cinematic, front, port, starboard, top, bottom, stern), reset, free look |
| N, Tab, U | nav markers, the whole flight display but for what the bridge says, classic / relativistic warp view |
| Page Up / Down, arrows | vertical and RCS thrusters; in a panel, read on, and go from button to button (Enter presses, Tab changes the view; [ui-design.md](ui-design.md)) |

The nav target is the pulsing ring with four ticks (white to blue), the weapons lock the orange corner box.

## By voice

Say it as you would on the bridge: "twenty degrees to port", "come to 213 mark 15", "ahead one quarter", "put our nose on the station", "follow her at ten kilometres", "keep her to starboard", "take us down to 300 metres and follow the ground", "hail the Long Haul", "red alert, raise shields", "target her port nacelle and fire", "evasive manoeuvres", "put that moon between us", "belay that". Choose it first in the settings (The flight display, Orders by voice): *while held* listens while Left Ctrl or the Voice button at the foot of the view is held, or to the next thing said after either is touched; *all the time* needs no hands at all.

What was heard stands beside the button. If the bridge is not sure it asks "Did you say...?", which is answered with "yes" or "no", said or pressed. For a shot, or to lower the shields, it wants to be surer, and if you named a target it asks with that name. All of it is made out on your own computer, and nothing is kept or sent anywhere. [How it works](voice-design.md).

The same words can be typed in the console: `ship say come to 213 mark 15`.

## The console

Everything else is a console command: press the backtick key (`` ` ``) to open the console and type `ship` followed by the command. `ship help` lists them; the ones used most are `ship nav target <name>`, `ship nav filter <kind>`, `ship autopilot warp|impulse|off`, `ship warpvis classic|real`, `ship camera <view>`, `ship systems`, `ship hover <m> [canyon]`, `ship terrain goto <feature> <altitude m>`, `ship cscale <0..1>` and `ship shipwarp` (sends the nearest patrol ship to warp).

The panels are described in [panels](panels.md), and the commands in [the console](console.md).
