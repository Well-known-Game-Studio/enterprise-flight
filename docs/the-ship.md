# The ship

[Back to the README](../README.md) · [All the docs](README.md)

You are the captain of the Enterprise-A: 305 metres of ship with five hundred and two people aboard. This page is about the ship herself. The people are in [crew and missions](crew-and-missions.md).

<img width="49%" alt="Enterprise backlit by the sun, floodlights on the saucer" src="media/still_enterprise.jpg" /> <img width="49%" alt="Starbase 11 on its night side, windows and docking ring lit" src="media/still_station.jpg" />

## Combat

Phasers, photon torpedoes, shields with a visible bubble, hull damage and a tractor beam. Torpedoes burst against the hull where they land (the engine's radial damage never reached a hull this long: it measured from the ship's centre, so the ships take a burst directly, at the nearest point of the hull). Lock the nearest target and fire; the HUD tracks shields and hull. Phasers reach 30 km. A torpedo reaches a ship that lies still at 50, goes faster the further it has to, and aims ahead of one that moves; tactical does not send one after a ship that it could not catch, and fires from further off at what is coming towards us. A lock is lost when its target goes to warp. The Borg are not met in ordinary flight: `ship meet borg 150` puts a cube 150 km off for a fight whenever one is wanted. On the Enterprise-A the phaser banks fire from the emitters painted on the hull, twin beams from each dual bank, and the RCS plumes leave its painted thruster ports; both come from one scan of the hull textures (`tools/rcs_ports/find_ports.py`).

https://github.com/user-attachments/assets/77b4a194-d3a0-4cb2-a4f4-148228e0b8bb

## Command

The ship is a crewed machine. Seven systems carry their own integrity and power share: shields, phasers, torpedo launchers, warp drive, impulse engines, sensors and life support. A hit that gets through the shields breaks one of them, and a broken system shows: shield emitters at half mean a half-size grid that recharges slowly, damaged phaser banks lose beam strength, a warp drive below eighty per cent cannot hold its top factor, dead impulse engines crawl. The senior staff are named and report to the captain: Lt. Cmdr. Rhys Dahl in engineering calls out what broke and when the damage-control team has it back, Lt. Sorek at tactical calls alerts and locks.

Say “Open engineering board” or press `,` for system integrity, power distribution and the bridge log. Try “Transfer power from phasers to shields” or “Send repair team two to warp drive”. [Engineering](engineering.md) covers the two repair teams, the emergency battery and the equivalent board controls. `.` opens tactical: alert state, shields, phasers, tubes, the locked target and the contacts in range with bearing, kind and hull, and the orders to lock, clear and fire. 5, 6 and 7 are condition green, yellow alert and red alert: at green the shields are down, whatever charge the grid holds, and stop nothing, so a collision marks the hull and not the grid; yellow raises them, which takes two and a half seconds, turns the HUD amber and warms the bridge lighting; red turns both red, pulses the bridge lights, stiffens the shields and gets the crew bracing, so a hit breaks less. Every order has a console form too: `ship order alert red`, `ship order power shields`, `ship order repair warp`, `ship order report`.

![Both shield feeds are cut. A temporary bypass supplies 50% power while the teams head to main engineering and the shield generators. Phasers are at 175%.](media/engineering_power.jpg)

[Earlier engineering board and bridge log clip](https://github.com/user-attachments/assets/39a22321-0c0b-4f47-a523-e08d594336e1)

![Tactical at condition green and at red alert; the bridge lit for red and for yellow alert](https://github.com/user-attachments/assets/1bf5ede7-269c-41d7-8b36-f9a30604fddc)

### Contacts and the watch

A Starfleet ship, a station or a merchant says who she is. A ship that keeps her name to herself is first only a contact: with whole sensors something is seen to be there from 50,000 km, what she is can be made out from 3,000 km, and who she is takes a scan, or a look at her hull from within 25 km. Damaged sensors reach less far. Till then the markers, the nav list, the chart, the tactical board and the crew all call her what the bridge has of her, "Contact 3" or "Contact 3, Klingon D7", and a ship nobody has seen is on none of them.

Somebody watches the board while the captain does other things. The officer at tactical says when strangers turn up and when they can be made out, one word for however many there are, and names anyone who means harm: that she is there, that she is coming on, that her weapons are charging, that she is firing, each once, with her bearing and range till she fires. One scanned on another day is known again as soon as she can be made out, and one that cloaks or drops off the board and comes back within ten minutes is the same contact as before. Before the first shot the shields are up, since the watch goes to yellow alert by itself for a foe made out, a ship that cloaks in plain sight, a hit from nowhere, or our own fire on another ship. A sharp officer sees it in half a second and a poor or missing one takes over two, and it is the same with the ripple of a ship that is coming out of her cloak. The flight display names the worst of them, with where she is and what she is about, and an arrow at the edge of the view points to her.

What the watch raised it lowers again after forty quiet seconds. It leaves the captain's own orders alone: a red alert is kept till it is lifted, with a word when the board has been clear for a minute, and a captain who goes to green with an enemy lying there has it at green till she does something more, and one who does it with our own guns going has it till they have been silent for half a minute and begin again.

![Two strangers told of at condition green, one of them made out; the same two on the tactical board; the shields under a Borg cube's beam; and the board in the middle of it](media/contacts_watch.jpg)

### Scanning another ship

To scan a ship is to look through her walls, and she knows when it is done. Starfleet's do not mind. An ally or a merchant may have a word to say about it, and leaves it at that. A Klingon, a Romulan or an Orion tells us to stop, puts up her shields and jams us, so that the scan goes at less than half its speed: some ten seconds in which the captain can still call it off. Called off, she is content, if our weapons are not on her. Carried through, we know all there is to know of her, and she remembers it: some fight for it if they get no answer, some leave. Hail her and say that we mean no harm, and she may let us look.

"Scan her quietly" goes by what comes from her of itself. It takes four times as long and has to be done from beyond 30 km, and she never knows. It tells what she is, who she is, how she is and what she has to fight with, but not who is aboard nor how she is put together: to aim at a part of her takes an open scan.

An open scan gives the frequency of her shields too, and our phasers are matched to it. They take 40% more from her shields, and no more from her hull, until forty seconds after the first hit. Then she has found out and changed it, Science says so, and another scan finds it again. The tactical tab has a button for that, and "match phasers to her shields" does the same.

![A Klingon read quietly; the same ship objecting to an open scan; a mission's better odds once the ship in it is scanned; phasers matched to her shields](media/scanning.jpg)

### Other captains

Every other ship has a captain with a temper, a voice and a memory. A Klingon answers a blow with a blow, a Romulan strikes from hiding, an Orion counts what there is in it, a Vulcan stands on the law, a freighter runs and calls for help. They warn before they fight: a ship that wants us further off, or has our weapons locked on her, puts up her shields, says so and waits for an answer, and the flight display shows how long she will wait. What happens next depends on what we do and on how the two ships measure up, friends on both sides counted.

In a fight they fly: runs in and past for the small ones, broadsides from a distance for the great ones, with shields, beams and torpedoes of their own. They break off when they are hurt, some strike, and those who never wanted it leave off as soon as we do. They aim by eye: throw the ship about ("evasive manoeuvres") and part of their fire goes by, more of it with a good officer at the helm, though our own aim suffers too. Get a moon between you and them, and they have to come round it, or lose you. Or turn your strongest shield to them, or break off and run. Once it is settled, by a surrender or by words, the torpedoes still in flight on either side are stood down. A ship of the same side within 500 km comes to help one that is fired on. A station has shields, protests, and brings her patrols.

Backspace opens a channel to a ship within 3,000 km, the one that waits for an answer first. The channel shows her range, shields, hull, how she looks at us and what she last said, with what we may say to her: a greeting, that we mean no harm, that she is to stand down, that we are going, or that we strike. Beside each is how likely she is to take it, which goes by her temper, what she thinks of us, how the fight stands and who aboard is best at talking. The clock keeps to real time while there is anything to settle.

![A Klingon that has our weapons on her, on the hail panel with what we may say; a fight with another, close by; the end of it, with the Enterprise crippled and let live; and the same captain, met again](media/captains.jpg)

### Lying in wait

Now and then somebody does not mean to be seen. In Romulan space, and between the empires, a cloaked ship may fall in behind us and keep nine kilometres astern wherever we go. In Klingon space and beyond the Federation, raiders may wait behind the world we are at, dark, with the world between us however we go round it, and come round it at us in thirteen seconds. And a freighter may call for help from somewhere at the same star. Most of those who call need it. Some have a raider on either side of them, lying dark, and a gun at the captain's head. Near home nobody lies in wait, and hardly a call is false. It never happens twice within twenty-five minutes. A ship that is crippled, landed, low over a world or busy with a mission is let be.

Nobody strikes without having given herself away at least twenty-five seconds before. A follower bends the starlight for a moment, leaves our wake wrong, or changes course when we do, and she shows sooner if we turn. Raiders leave a drive trail that goes behind the world and does not come out, or a scrap of a carrier wave. A false call repeats itself to the word, comes from a ship nobody expects here, or from engines that are not hurt at all. Whoever is at the station it concerns speaks up. How soon goes by how sharp the officer at tactical is, and the tactical board says what it all amounts to. When there is enough to be sure, the officer on watch raises the shields without being asked.

There is more to do about it than wait:

- **Shields up in time.** A Romulan counts on the surprise and will not come at raised shields. Raiders weigh what we are worth against what they are. A Klingon comes all the same.
- **Look.** A sweep shows a follower. A probe (*Send a Probe* on the tactical board) goes round the world, back along our wake, or to the ship that calls, and shows who is there. Found, they have lost their surprise, and most would sooner talk or go.
- **Speak.** On the hail panel the captain can tell whoever is out there to show themselves, with better odds the more we have to go on. A ship that calls can be asked what only her captain would know, and somebody of ours listens to how she answers. She can be told to her face that it is a trap. If it is, the more we have to go on the likelier they are to give it up, and if they do not, or there was nobody, the answer is the same: she says that we are wrong. It is a poor thing to say to a crew that is running out of air. She thinks the less of us for it even when we have helped her, and telling her again does nothing until something new has come to light.
- **Go.** At warp nobody follows us, and nobody waits for ever.

When a cloaked ship catches us with the shields down, what her first blows cost is how long the watch took to see what was coming: about a tenth of the hull with a sharp officer at the board, and a third with a poor one.

A ship that truly needs help is saved by going to her and staying within 30 km for half a minute, while our people are across. She remembers it, and so does the crew. She can last eleven minutes. If nobody comes she is lost with everyone aboard. A freighter that was held is free, and as grateful, if those who held her are destroyed, give in, go off or are talked out of it. If it is we who go, or we are beaten, they still have her. And if we fire on her ourselves she has nothing to say to us.

### Calling Starfleet

The last line on the hail panel is always a call to any Starfleet ship, and it says who could be here and how soon. Who comes is one of the fleet's own ships at this star, with her own captain, crew and work ([fleet-design.md](fleet-design.md)). One already out in space is on her way in seconds, one on station has to get clear first, and one that is badly hurt or in trouble of her own says so and stays. For company alone nobody leaves a mission or comes to a captain they dislike. If we are being fought they come all the same, slower if they think little of us, though a ship on a medical run or a rescue leaves it only for a friend. Nobody comes to us against one of their own if it was we who began it. A ship at another star is days away and cannot be called. A Starfleet ship within 500 km that sees us attacked comes without being asked.

She comes out of warp near us, wherever we have got to by then, takes a place off the bow and keeps it at any speed, and follows when we go to warp inside the system. On the channel she can be told to stay with us, attack our target, hold where she is, cover us or go back to her work. Up to three can be with us at once. Our own lock passes her over when it looks for the nearest target, and our beams and torpedoes go by her unless they are meant for her.

She is not ours to do as we like with. She does not fire on a friend, on a ship that has struck, on one that has made her peace with us or on one that has done nothing, and if we fire on a friend of hers in front of her she is with us no longer. If we began it she keeps the other off us, but will not hunt her down unless she thinks well of us. She breaks off when she is badly hurt, and does not come back into the same fight. When it has been quiet for a minute one that left work for us goes back to it, though she stays by a crippled ship for ten. Fighting side by side raises her regard for us. Her own mission waits while she is here, and what a fight did to her she takes home with her. If she is lost at our side the other captains hear of it, and think a little less of us.

![The USS Crockett off the bow over a planet; what she can be told on the hail panel; both ships firing on a Klingon; and the tactical board with the two of them and the call for help](media/company.jpg)

### Losing

A lost fight does not end the ship. At the end of her hull she is crippled: people are hurt and some die, and the victor takes something and goes. A Klingon takes torpedoes, an Orion the spares and medicines, a Romulan what is in the computers. A crippled ship is let be, till she fires on somebody. The damage-control team can then mend her only so far (a quarter of the guns and shields, about warp three), and she needs a starbase, which takes three times as long over it as usual. Giving in before it comes to that costs only what they came for.

### Who comes by, and who remembers

Ships of other peoples turn up in the system the Enterprise is in, are about there for some minutes, and go on: friends and traders near home, a Klingon or a Romulan patrol in its own space, which will ask what we are doing there, and anybody at all in between. They stay away while the ship is on the ground or in a fight, and while a mission has something out there to be met.

What we do to them is remembered, by the ship and by her people. Firing first, destroying a ship, or destroying one that has struck costs us their regard; letting one go, talking it out, or leaving when asked earns some. A people's mind goes back in time to what it was, but a ship does not forget, and one with something to say about the last time may come and find us to say it, with a grievance to be answered or a crate of spare parts. Firing on the Federation's own costs Starfleet's regard as well. The same courtesy twice in a day counts once, mercy is worth less from whoever made it needful, and taking our weapons off a ship again earns nothing. The Peoples page of the missions panel shows how we stand with the seven peoples we know, and every ship of theirs that remembers us and why.

### The crew under fire

The crew are counted too: 502 aboard, every one fit, wounded, critical or dead. A hit through the shields wounds people in proportion, a third of them critically, and a hard enough hit kills; at red alert the decks are braced and it hurts less. Sickbay has 24 beds and treats a few people a minute, stabilising the critical into the wounded and returning the wounded to duty, with the triage order choosing which comes first; the critical beyond the beds, or without supplies, slip away. Fewer fit hands means slower repairs and sloppier systems.

Life support at half or better keeps the air; below that the decks slowly lose it and people go down with it, until power is diverted or the team gets it back. A heavy hit can put a senior officer in sickbay, when their junior takes the post and the reports, or lose them outright. `;` opens sickbay: the crew by condition, the air, supplies, beds, the staff and who is standing in for whom, and the medical and operations log.

Stores run out: torpedoes come from a magazine of 96, repairs use spare parts, treatment uses medical supplies, and with the lockers empty the chief cannibalises and the doctor can only keep people alive. All of it is made good alongside a starbase: within fifty kilometres at all stop, Resupply on the engineering or sickbay board (or `ship order resupply`) takes about forty-five seconds, with the station's repair teams aboard, the wounded going across and replacements coming on.

![Sickbay after a battering, the air failing with life support at 18 %, engineering alongside Starbase 11 resupplying, and sickbay afterwards](https://github.com/user-attachments/assets/7817e2ad-81d4-425d-937a-5730cc1d83a0)

### Where a hit lands

See [hull damage and repairs](hull-damage.md) for a close look at the outside of the ship, what the crew can patch under way and when to return to a station.

Hits land somewhere in particular. The ship carries a compartment map in her own frame, laid out from the refit's deck plans and measured against the hull mesh: the bridge, computer core and quarters in the saucer, sickbay and the armoury on G deck, phaser control and the sensor bay beneath, impulse engineering at the saucer's rear, the shield generators and the torpedo bay in the neck, the deflector, environmental control, main engineering, the reactor, the cargo and shuttle bays along the secondary hull, and the two nacelles.

A phaser or torpedo hit is traced into the first compartment on its line, and what lives there takes most of the harm: a hit in environmental control hurts life support, one in the nacelles the warp drive, one in the quarters mostly people. The chief names the place in his report, and only an officer whose post was hit can be the one carried to sickbay.

The shields are four facings, fore, aft, port and starboard, each with its own strength and recharge; a hit drains the facing it lands on and goes through where that one is down, so coming about to present a fresh shield is a real helm decision. Reinforce one facing from the tactical board or `ship order shields fore`, and it gets half again at the other three's expense.

`'` opens the master systems display, two drawings of the hull's own silhouette rasterised from its mesh. The elevation has the deck lines through it and the decks drawn over it, quarters, sickbay, engineering, the bays, each a gauge filled by its system's integrity, or by the state of its bulkheads where no system lives, green, gold and red by the level, pulsing while the team is on it. The plan is the tactical drawing: the shield facings as a ring round the hull, each arc filled by its strength and lit when struck, the nacelles port and starboard where they belong, and the fighting systems, phasers, torpedoes, shield generators and impulse. A hit flashes where it landed in either view, pale where the shield held and warm where it reached the hull. A click on any compartment gives its details and the orders to send the team or the power there; a click on a facing's arc reinforces it, and a second evens the grid again.

![The master systems display in elevation and in plan: hits flashing where they landed, the starboard nacelle selected, the aft shield reinforced](https://github.com/user-attachments/assets/e3ecf24d-f14a-452c-a71c-606465985377)

## Traffic and stations

A starbase orbits each planet, the deep-space stations (K-7, Regula, Epsilon IX, Vanguard) sit out on their own beyond seven AU, beside the nebulae where there are any, and every one of them has traffic: Constitution, Miranda and Excelsior class ships patrol between stations and warp when they leave. Hulls carry running lights, floodlights and rows of lit windows that show through on the dark side; stations have hub and ring windows, a strobe chase and beacons.

A Spacedock can be flown into. Come slowly at one of its three entrances and the doors open, the guide lights run ahead to a free berth, and the ships already moored lie alongside. Near the station the drive is held to 250 m/s, and the clock to x1 while she moves, so she can be brought in by hand: the flight display names the bay and which way to go, the arrow keys move her sideways and back, and any service ship in the channel turns back to let her by. Or [tell the helm](flying.md#out-of-spacedock) to take her in or out. While she is moored the camera looks for the side of her from which most of her can be seen, and stays within the walls.

![The Enterprise inside a Spacedock, beside a berth and the lit galleries of its core](media/still_spacedock.jpg)

Other peoples build to their own taste. A people nobody has met gets one of six families, which its ships and its station share, so that a world's traffic looks as if one shipyard made it.

![Three unknown peoples' ships, each beside the station the same people built](media/vessel_cultures.jpg)

Klingon, Romulan, Orion, Andorian, Vulcan and Tellarite hulls each have a line of their own too, the Romulans with a cloak that a sensor sweep (`\`, or `ship sweep`) shows through for a moment. They can be placed in the editor, and are not in the game's own traffic yet. How the designs are made, and the seeds to see each by: [ships and stations](vessel-generation.md).

https://github.com/user-attachments/assets/c3715b89-3650-4fff-abd2-6414bca71515

https://github.com/user-attachments/assets/9d4fed35-9918-4979-8f7b-9d059d708661

## The shuttle

C launches a shuttle from the fantail bay (the ship has to be out of warp and under 500 m/s), and you fly it in place of the ship: the same controls, a few kilometres a second flat out, no warp, and it answers the throttle in a few seconds whatever the speed, so a tap shows at once and a full stop from flat out takes a dozen seconds.

Near a world every craft rides the world's spin, as if the air carried it: the HUD speed is speed over the ground, zero throttle hovers over one spot, and nobody has to match the half kilometre a second an Earth-size surface does to set down. Page Down sinks the shuttle at a few metres a second close to the ground; ease it on below walking pace and it sets down on the slope and turns with the planet; throttle or Page Up lifts it off again.

The ship stays parked where you left it, over the same valley, and is the nav target, so the way home is the marker; within 500 m of the bay, C flies the shuttle back in and puts you on the bridge again.

![The shuttle slides out of the fantail bay](https://github.com/user-attachments/assets/3ca96bce-d4c3-4beb-946a-583ea673f5a5)

## On foot

F stands the captain up out of the chair. The senior officer on the bridge takes the conn and holds whatever course, speed and orders were set, and the display names who has the ship. If an enemy turns up while you are away, or she is fired on, the officer of the watch goes to yellow alert, which raises the shields, and calls you to the bridge.

W A S D walks, Shift runs, the mouse looks, and V changes between the helmet's view and a view of yourself. F uses what you stand at: the chair, a lift door, a console, the shuttle, the transporter pad.

### Getting about aboard

F at a lift door brings the car. You step in and choose a deck, the decks are called off as it runs, and the doors open on the deck you asked for. There are twenty-one decks, A to U, laid out at the ship's real size inside the hull she flies: ring corridors round the saucer with spokes between them, a corridor down the neck, a trunk the length of the secondary hull, and the plans' rooms off them by the hundred, each furnished by kind and named on the display as you cross its sill.

Some of them are sets, modelled after the films:

- **The bridge**, on deck A, with officers at the stations and the viewscreen showing what is really ahead, or [whatever the captain puts on it](panels.md#the-captains-display-and-the-main-viewer).
- **The airlock's staging area**, on B, with the suits; F at its hatch puts you out on top of the saucer.
- **The officers' mess** on C, **the captain's quarters** on D, **the crew quarters** on F.
- **Sickbay, the transporter room and the rec deck** on G.
- **The torpedo bay** on M, **main engineering** on O with the intermix shaft rising through its well, **the shuttle bay** on Q, **the cargo bay** on S.

F at a room's console opens its board, and the board keys work from anywhere aboard.

![Up from the chair, the bridge from the lift, the turbolift panel, the engineering board on foot, sickbay, the shuttle bay, the transporter room, beamed down, and the shuttle out of the bay](https://github.com/user-attachments/assets/357bd9e3-e28f-4c4f-bdc2-3bd7e7f2f062)

### The shuttle bay and the transporter

F beside the shuttle launches her. The clamshell doors at the fantail swing open, she lifts off, backs out, and the doors close behind her; docking is the same the other way. Both are filmed from fixed cameras in the ship's frame, and V leaves the film early. When she docks you step out of her on your feet in the bay, and the officer of the watch keeps the conn until you reach the chair.

F on the transporter pad beams you down to the ground under the ship, when she is within reach of a world that has any. F on the ground beams you back up while she is within forty thousand kilometres.

![The transporter's shimmer: dematerialising on the pad, materialised on the surface, beaming up from the ground](https://github.com/user-attachments/assets/d6fa712a-8cf4-4963-a3cc-5160bea25c99)

### Outside

Out of the airlock you are on top of the saucer in a suit with magnetic boots and a thruster pack; from a landed shuttle you step out of the port door onto the ground. On a world you walk under that world's own gravity, worked out from its size and the density of its kind: a jump takes off at the same speed everywhere, so it is half a metre on an Earth and six on a small moon, and the HUD reads the gravity and the height of the last jump. The terrain is the same height field the shuttle lands on, down to the quarter-metre cells, so slopes, ledges and canyon walls are real; anything steeper than fifty degrees stops you.

On the hull the boots hold wherever they touch: the saucer top, up the bridge module, round the rim and on to its side, down a ledge, and across to a nacelle; Space pushes off, and the pack flies with the ship's thruster keys (W S fore and aft, A D sideways, Page Up and Page Down up and down, Q E roll, the mouse pitching and yawing, X killing the relative motion). Armed boots take the hull again on contact; B switches them off to float free. Near a world you fall when nothing holds you, and the pack's two and a half metres per second squared will out-climb a moon's gravity but not a planet's.

Everyone rides the world's actual turn as the craft do, so a parked ship and a person on its hull or beside it stay together through the longest frame. V swaps the chase view for the helmet. F boards again from anywhere on the craft's hull or within ten metres of the hatch; the craft sits where you left it and is the nav target while you are out.

## How the rooms were made

The Star Trek VI bridge is built from code in Blender (`blender/bridge-st6`) and imported as one mesh with its Okudagram screens bound to live readouts. From the captain's chair the viewscreen shows the real view ahead.

Main engineering, sickbay, the shuttle bay, the transporter room, the airlock's staging area, deck G's corridor, the rec deck, the officers' mess, the captain's quarters, the crew quarters, the torpedo bay and the cargo bay are built the same way (`blender/rooms/build_rooms.py`, one mesh per room plus the parked Type-4 shuttle), laid out after the sets of the first six films and walked on their own triangles; their slots bind to the Okudagram screens, the lit strips and panels, the glowing core and pad, and a glass material. Rooms off a corridor have open doorways and are shown together with it, so the room beyond shows through the door and its walls are solid from both sides.

The rest of the ship's plan (`unreal/Source/Slonk/ShipPlan.cpp`) is generated at her real size from the Strategic Design deck plans inside the hull mesh's measured skin (`tools/plan/measure_hull.py`): the corridor kit is the deck G set's section built from instanced boxes zone by zone as you come near, and the generated rooms are furnished from a dozen kits by kind ([interiors-design.md](interiors-design.md)).

![Main engineering from the lift and from the well, the sickbay ward, the landing bay from the lift, the transporter room and its pad](https://github.com/user-attachments/assets/61fdb61c-d8b7-4784-ac0b-04d0603995d4)

https://github.com/user-attachments/assets/28b77f79-c31d-487a-ac32-dce1ff09c396

The plan's skeleton beside the ship, every bay, room and lift shaft drawn as lines with the saucer's measured section (`ship plan draw`), then drawn through the hull. The hull mesh's saucer plate is 5 m thick, one deck's worth, where the published plans draw three, so only deck F runs out to the rim; G and H keep to the lower dome.

https://github.com/user-attachments/assets/324cc4f9-d1d0-43f8-a0d6-229c8f22a928

https://github.com/user-attachments/assets/390b75a6-5065-4572-a760-b9a782c1b2c9

Walking it: the turbolift from the bridge down to deck F and out along the core corridor into the arc; the outer ring round its curve; a corridor lift door called, the ride to deck O and the trunk aft; deck O's bypass junction; stepping back into the car's doorway as the doors shut, then the ride to G.

https://github.com/user-attachments/assets/d9b1eea4-6bd3-45a7-8fea-17435e94ad92

https://github.com/user-attachments/assets/d15b2e8b-3ce0-4983-8ca6-124efe9f1e8d

https://github.com/user-attachments/assets/54c2cae3-3afb-49d2-81d5-3d539d1159cc

https://github.com/user-attachments/assets/1e400784-28ef-4c2f-aa62-a075fca010fe

https://github.com/user-attachments/assets/56729b38-52b7-4a1f-b5b3-bfd0ff541275

The plan of the decks, and how the rooms are laid out in it, is in [interiors-design.md](interiors-design.md).
