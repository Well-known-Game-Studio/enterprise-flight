# Power and damage control

[The ship](the-ship.md) · [Orders by voice](voice-design.md) · [Hull repairs](hull-damage.md)

Say **“Open engineering board”** or press `,` to see the ship's systems. You can give engineering orders with the board closed. Enable **Orders by voice** in settings, then hold Left Ctrl to speak in **While held** mode or choose **All the time**.

![Both shield feeds are cut. A temporary bypass supplies 50% power while the teams head to main engineering and the shield generators. Phasers are at 175%.](media/engineering_power.jpg)

## Choosing when to exceed safe limits

Ask for a **“Reactor report”** to check load and heat. Each system normally draws one unit. The reactor supplies seven units and each trunk can carry 4.25. Switching a fifth healthy load to one side makes it compete with the other four. The grid automatically reduces power on that side. It protects the first 75% of life support as far as the available supply allows. Transfers move existing power, and the battery has its own supply.

Normal orders keep protection enabled. For a short burst, say **“Overdrive shields”** or select **Push** on the shield row and confirm. Say **“Restore safe limits”** or **“End overdrive”** to stop early. **Balance Power** also stops the burst and clears transfers and emergency power. Only one system can run in overdrive at a time.

| Order | Effect |
| --- | --- |
| Overdrive shields | 45% more shield capacity and recharge rate. The extra capacity still needs to fill. |
| Overdrive phasers | 45% more beam damage and faster recharge. |
| Overdrive impulse engines | 45% more full impulse speed. |
| Overdrive torpedoes | Launcher cooldown drops to about 69% of normal. Magazine size stays the same. |
| Overdrive warp drive | 30% more cruise speed at the selected warp factor. Proximity limits still apply. |
| Overdrive life support | Can help damaged equipment maintain atmosphere. There is no benefit when it can already maintain full atmosphere. |
| Overdrive sensors | 45% more scanner range. |
| Overdrive communications | The sensor array also carries communications. Normal hail reach grows from 3,000 to 5,250 km for eligible contacts. Cloaking and contact checks still apply. |

These figures assume a cold start at normal power, healthy equipment and a fully staffed ship. Overdrive can add 75 percentage points to one system, up to 200% delivered power. Neither trunk nor reactor can exceed 125% of its current rating. A weak line can reduce or prevent the burst.

### How much risk to take

A cold grid gives you 15 seconds. Heat rises while you push and takes 40 seconds to dissipate from full. Both timings follow the captain's clock, even during accelerated travel. Starting again before the grid cools leaves less time and raises the immediate risk. Starts are blocked at 80% heat or above.

The displayed **trip risk** estimates the chance of failure between now and the automatic cutoff if the load stays the same. For a fully repaired ship on its normal routes, the chance of a shield trip is about 4% in the first five seconds, 14% by ten seconds and 33% over the whole burst. Stopping early leaves the remaining heat. A damaged feed, trunk or reactor raises the hazard.

On a trip, the breaker isolates the failed line and selects the backup if it works. The trunk loses 45 percentage points of condition and the reactor loses 12. The grid reduces other loads as needed. Engineering repairs the reactor and then the trunks using spare parts. Full station service restores the grid and puts every system back on its usual line. Heat and damage survive a save, while an active overdrive order ends on reload.

### Cooling the grid

Ask for **“Cooling system status”** before committing to a second burst. A full ship carries four emergency flushes. **“Flush the cooling system”** ends overdrive immediately and removes up to 35 percentage points of heat. At 100% heat, a flush takes you down to 65%, enough for about five seconds of overdrive. This still carries the higher risk of a hot start. At less than 10% heat the chief saves the coolant.

Natural cooling is free. Coolant use survives a save and only full station service refills the supply. The chief warns once per burst at 60% heat. Ask for **“Engineering advice”** at any time to hear what the chief recommends given the heat, available feeds, capacity and damage.

### Ask the watch

Say **“Crew reaction report”** after a burst or an effective bypass, then **“Show crew reactions”**
to see how individual officers judged the order. [Crew reactions](crew-and-missions.md#how-the-watch-judges-an-engineering-order)
explains who responds and how the outcome affects later decisions.

Ask for an [engineering debrief](crew-and-missions.md#hearing-the-watch-out) to compare a witness's
recommendation with what the chief would do under current conditions. **“Hear them out”** acknowledges
the selected account. It does not switch feeds, expend coolant or dispatch a team.

Say **“Show command history”** to check [which advice is still open](crew-and-missions.md#trust-across-missions).
The crew compares later actions with that request, including the system that received power.

## Bypass a damaged conduit

A ship can have working shields and still lose the power that feeds them. Ask for an **“Engineering casualty report”** to find out which side was hit. The upper row on the engineering board is port and the lower row is starboard. Each number is the condition of that line. A bright connector shows the selected side, even when the line is cut. The power gauges show what reaches the equipment after any transfers and battery support.

1. If the port shield line takes a hit, say **“Switch shields to starboard.”** The ship refuses to switch onto a severed line. With both lines intact, either one can carry the entire normal load.
2. If several systems lose power, say **“Reroute power around damaged lines.”** Engineering selects the healthier side for each system in one operation. Ties leave the current selection unchanged.
3. When **both** lines are below 50%, say **“Emergency bypass to shields”**. The ship has one temporary cable. It draws from the selected trunk and can supply up to 50% power. The regulator and shared grid limits still apply. Overdrive is unavailable on that cable.
4. Say **“Repair shield conduits”** to prioritize that work for team one. The team repairs the selected line first and shares its time with any damaged shield equipment. At 50% line health, the cable disconnects automatically. To free it sooner, say **“Disconnect bypass”**. Check that another supply can carry the load first.
5. A transfer or the battery can also supply equipment downstream of a break. If the reactor is offline, use the battery.

A penetrating hit damages the line on the side struck, serving the compartment hit or the closest machinery if the compartment has no assigned system. A hit fully absorbed by shields leaves the lines intact. A hit also reduces the capacity of the trunk on that side. A hit in engineering or the reactor compartment can reduce the output available to both trunks. After a bypass, check the load on the other side before switching more systems onto it.

If a system's line is cut and you give no order, the chief switches it to the other side after about four seconds, provided that line can carry it. Once the cut line is mended the load goes back to it. A line that is only damaged is left for you to judge. Shields that lose their power let go of their charge over ten seconds, so a quick switch saves most of it.

## Dispatching repair teams

Team one starts in main engineering. Team two starts in phaser control. A nearby team can finish a small job sooner even if it works more slowly. Ask for a **“Repair report”** or read the two team rows under the breakers. An ETA means the team is still travelling. Work begins when the team arrives.

The chief sends crews to damaged compartments, including individual nacelles. The ship estimates travel from the compartment centers at three meters per second along corridors and six meters per second in the lift, with a two-second wait for deck changes. ETAs run in ship time. Repeating an order preserves progress. Redirecting a team starts from its estimated location. A free team waits at its last site until another job comes up.

Each team can work on one system at a time. The next casualty waits for a free team. Reactor and trunk maintenance runs separately. **“Automatic repairs”** releases both priorities. Crews finish their current jobs and take the worst remaining damage next. Only failing life support interrupts a job, and never one you ordered.

## Responding to a hit

Suppose both conduits are intact, shields are at 20% integrity and warp drive is damaged. You need the shields back, but want to keep sensors and impulse at full power.

1. Say **“Transfer power from phasers to shields.”** With healthy phasers the shield feed rises from 40% to 90%. Phasers drop to 50%. The shield hardware still needs repair.
2. Say **“Send repair team one to shields”** and **“Send repair team two to warp drive.”** The two crews work simultaneously.
3. Say **“Emergency power to shields.”** The battery adds another 50 percentage points. As repairs restore the local feed, the battery supplies less and disconnects when the load reaches its limit.
4. Ask for a **“Power report”** or **“Repair report.”** Say **“Balance power”** to return to local feeds and **“Automatic repairs”** to release both priorities.

If the voice strip asks you to confirm, check the proposed order and say **“Yes”** to carry it out or **“No”** to cancel. An order awaiting confirmation leaves the current route in place.

## Orders and controls

| Spoken order | Engineering board |
| --- | --- |
| Reactor report | **Reactor Report** gives reactor and trunk loads, heat and any active overdrive. |
| Overdrive shields | Choose **Push** on the shield row, then confirm. |
| Restore safe limits | **End Overdrive** keeps existing transfers and battery connections. |
| Engineering advice | **Ask Chief** asks the chief for a recommendation. |
| Cooling system status | **Coolant Report** gives heat and remaining flushes. |
| Flush the cooling system | **Flush Coolant** spends one charge and ends overdrive. |
| Repair report | **Repair Report** gives destinations and arrival times or current repair progress. |
| Emergency bypass to shields | **Bypass** on the shield row connects the temporary cable. |
| Disconnect bypass | Select the gold **Bypass** button again to disconnect. |
| Engineering casualty report | **Conduit Report** lists damaged systems, the selected side and the condition of each line. |
| Switch shields to starboard | Select the lower switch below **Shields**. |
| Switch warp drive to port | Select the upper switch above **Warp**. |
| Bypass damaged lines | **Bypass Damage** selects the better line for every system. |
| Transfer power from phasers to shields | Select **From** on phasers, then **Power** on shields. Select **From** again to cancel a pending selection. |
| Divert power to sensors | Select **Power** without selecting a source. The other systems share the cost. |
| Emergency power to life support | Select **Aux** on life support. |
| Secure emergency power | Select **Aux** on the system using the battery. The other transfer stays in place. |
| Balance power | **Balance Power** ends overdrive, clears the transfer and disconnects both the battery and temporary cable. Conduit selections stay in place. |
| Send repair team one to shields | **Team 1** on shields |
| Send repair team two to warp drive | **Team 2** on warp drive |
| Automatic repairs | **Auto Repair** |

Substitute shields, phasers, torpedoes, warp drive, impulse engines, sensors or life support. The integrity bars show where the teams are working, marked **T1** and **T2**. The power gauges run to 200%. Gold marks the system on battery power and green marks a transfer destination. The route and the battery readout identify the connections.

## What the numbers mean

- The reactor and both trunks supply the grid. The selected conduit and the equipment’s regulator further limit each local feed. A healthy line can deliver full power down to 50% equipment integrity. Below that, the regulator limits power to twice the remaining integrity.
- One transfer can move up to 50 percentage points. A donor keeps at least 50%, or 75% for life support. A feed already below the floor contributes nothing. Losing the named donor interrupts the transfer. A new valid transfer replaces the old one.
- The battery can feed one system independently. A full charge lasts 30 simulation seconds at maximum draw. A disconnected battery recharges in 120 simulation seconds when the ship has gone eight seconds without a hit. Battery charge, conduit conditions and selected sides survive a save and reload. Cross-feeds, the temporary cable, battery connections and team assignments are temporary. Crews dispatch from their starting locations after a reload.
- Power affects output alongside hardware condition and crew readiness. Dead equipment needs repairs before it can accept power. Restoring the feed alone cannot mend a breach.
- Team one repairs at the chief's base rate, team two at 67% of that rate. Available crew and spare parts affect both rates. An idle team helps with the worst remaining damage. Failing life support comes first, and a damaged standby line comes after anything in service that is below 50%. Assigning one team to the other's priority swaps their priorities. Once the systems are sound the crews can patch the hull.
