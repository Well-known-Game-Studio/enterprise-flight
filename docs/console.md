# The console

[Back to the README](../README.md) · [All the docs](README.md)

Everything in the game can also be done, or looked at, from the console. Press the backtick key (`` ` ``) and type `ship` followed by a command. `ship help` prints this list in the game. Many of them are for testing, and some change the campaign that is saved.

```
ship nav target <name> | nav next | nav clear | nav filter [all|stars|worlds|moons|stations|ships|nebulae] | nav markers | nav map
ship autopilot [warp|impulse|off] [standoff km] [seconds]      ship jump  (to the nav target, dev)
ship cruise <seconds> [level] <x> <y> <z> ...  (for filming: fly a smooth curve through those points, in radii of the nav target, x toward its star, z up its pole)
ship say <an order in plain words>  (hail the Long Haul; twenty degrees to port; come to 213 mark 15; ahead one quarter; raise shields; show tactical)
ship voice off | held | always  (orders by voice: not at all, while Left Ctrl or the button is held, or all the time) | ship voice play <file.wav>  (a recording, as if it had just been said)
ship pointer on|off | click <x> <y> [right|middle] | move <x> <y> [stay] | press <x> <y> | release <x> <y> | key <key> | pick <name> | drag <x> <y> <dx> <dy> [right|middle|fire]  (the mouse, at a place in the window from 0 to 1; fire: held to steer with the trigger pulled, till the next click; stay: whatever the real mouse does, till the next move or click)
ship warp [on|off] | warpfactor <f> | impulse <1-4> | throttle <0-1> | stop | orbit [on|off]
ship clock [<scale 1-3600>|up|down]  (the game clock; 8 and 9 step it; held at x1 in a fight, near a body, in a warp transition)
ship chart [list|here|name <name>|reveal <designation>|contacts|reset]  (the sector catalogue: uncharted stars, charted by arrival; the peoples met)
ship frontier [list|propose <outpost|colony|starbase> [<system>]|dev found <kind> [<system>]|reset]  (the Federation's outposts, colonies and starbases in charted space)
ship impact [status|raise [<world>]|deflect|shatter|hit]  (a rock on a course for an inhabited world; the dev ops for testing)
ship camera [chase|bridge|cinematic|front|port|starboard|top|bottom|stern] | zoom <x> | look <yaw> <pitch> [s]
ship warpvis [classic|real] | cscale <0..1> | systems | shipwarp [km] [far]
ship meet <borg|stranger|klingon|romulan|orion|andorian|vulcan|tellarite|freighter|a class> [km] [degrees off the bow]  (another ship, whenever one is wanted; the Borg come for you from 200 km)
ship company [call|with|attack|hold|cover|go]  (a Starfleet ship called to join us, and orders for those who are with us; alone it lists who could come)
ship snare [shadow|lurk|call|off] [true|false]  (somebody lies in wait, or calls for help, at once; true and false: whether harm is meant; alone, how it stands) | ship snare <callout|ask|accuse>  (what we say to it) | ship probe  (one sent to look)
ship visitors <on|off|now [class or people]|back>  (the ships of other peoples that come by of themselves; one at once; one that has met us before)
ship standing [reset]  (what the peoples think of us, and the ships that remember us, in the log)
ship hover <m> [canyon] | hover off | terrain goto <canyon|mesa|badlands|cliffs|city|mountain|dune|coast|river|stream|lake|lake:<pink, peat, algae...>|meeting|fall|delta|estuary|linea|green|forest|giants|geology|land|substellar|ring|nightcap|arch|monolith|greatring|reef|mound|shell|skyrock|landmark|geyser|spring|steam|mud|plume> <alt m> [across|sun|away|along|uphill|giant] [night] [off <m>|near|at] | terrain watch <geyser|spring|steam|mud|plume|dir:x,y,z> [m off] [m up] [degrees round] | terrain watch off | terrain rocks [on|off|density <x>|check]
ship fauna [status|on|off|density <x>|only <flier|herd|mote|leaper|floater|all>|startle|time <s>|strange <0..1>|cells|plans|habitat [km]] | fauna goto <flier|herd|leaper|floater> <alt m> [night] [species <n>] | fauna goto mote <alt m> [night|dusk|day] | fauna watch [kind|any] [m] [low|off]  (the animals of the world below: flocks, herds, motes, leaping fish, the strange worlds' sky-jellies; slonk.Fauna.Splash 0 throws no splashes)
ship target [nearest|clear] | phasers [off] | torpedo | tractor | spawnplanet <archetype> [radius km] [hazy] [strange <0..1>] [seed <n>] [locked] [day <hours>] [storms <kind>] [star <m|k|g|f|a>] [geology <kind>] [landmarks <kind|all>] [kind <rocky|icy|lava>] | people [none|stone|iron|industrial|modern|starfaring] [organic] [cliff]
ship shuttle  (launch the shuttlecraft; aboard it, dock when the bay is within 500 m) | ship takeoff | ship bay [open|close]
ship stand | ship away  (out of the chair, and out by the airlock; on foot the word is away: away use | away board | away jump | away boots on|off)
ship scan [stop]  (sensors on the locked / nav target; landed: survey the ground) | ship sweep  (what is cloaked within 12 km, for a moment) | ship science [reset]
ship readings [<probe|spy|wreck|rock|ground|ghost> [seed] | search | off | reset]  (what is on no chart at this star; with a kind, one of those near us; off: all of them laid out afresh, from what is on record; reset: as if nothing had been found or done anywhere)
ship ui menu | chart | science | engineering | tactical | medical | crew | msd | controls | settings | close | click <button> | key <key>   (the LCARS panels)
ship crew list [dept] | show <name> | trouble | promote|demote|commend|reprimand <name> [why] | watch <name> alpha|beta|gamma | post <name> <dept> | leave <name> [days] | talk <name> listen|encourage|order|promise | recruits | signon <n> | discharge <name> | memorial | check <skill> <difficulty> [group:<people>] [names] | experience <tag> [intensity] [group] [place:<name>] [choice] [names] | trust | time <hours> | stardate | reset [seed]
ship consoles [save | <0-15>]  (the bridge's live screens: how often they were drawn and what one costs; all of them as pictures into Saved/Consoles; on foot on the bridge, to stand before one of them)
ship order alert red|yellow|green | power <system>|balance | repair <system>|auto | shields fore|aft|port|starboard|even | triage critical|walking | resupply | report
ship mission [list|log|inbox|read <n>|show <id>|accept <id>|act [<id>] <option>|party <id> <names>|abandon <id>|here <id>|reset]  (the missions, as their panel has them)
ship fleet [list|show <ship>|transfer <name> <ship>|request <ship> <name>|reset] | fleet trouble <ship> [<kind>] | fleet work|mission|summon <ship>  (Starfleet's other ships; the last four for testing)
ship flora [status|plans|strange <0..1>|star <m|k|g|f|a>] | flora goto <cover|bush|tree|cold|giant|slot <n>> <alt m> [night]
ship weather here | weather goto <rain|snow|storm|fog|seafog> [m up] | weather flash [km] [degrees] [ground|cloud]  (what falls here, where to find it, and a lightning flash now)
ship aurora | aurora storm [0..1] | aurora cme [0..1] [hours] | aurora goto [km] [degrees off] | aurora ground [km]  (a world's auroras, a storm from its star, and where to see them)
ship wormhole spawn [throat km] | wormhole info | wormhole goto <throat radii> | wormhole fly <km/s> | wormhole remove  (a pair of mouths, for testing)
ship spacedock [<bay 1-3>] [<diameters out>] | spacedock in <seconds>  (for filming: before an entrance of the nearest Spacedock, and in by it)
ship script <file>  (a file of these, a line each, without the word ship) | ship exec <console command>
```

## Scripts

`-SlonkScript=<file>` on the command line runs a file of these, a line each, once the ship is in play. A few more words are understood there: `wait <seconds>`; `waitpilot`, `waitwarp`, `waitglide`, `waitwalk` and `waitfoot`, until the autopilot, the jump to warp, a glide or cruise, a walk or the way out of the chair is done; `waitterrain [seconds]`, until the land in view is made, or that long at most; `quit`; and `#` before a remark. It is how the pictures and clips in these pages were filmed.
