# Power and damage control

[The ship](the-ship.md) · [Orders by voice](voice-design.md) · [Hull repairs](hull-damage.md)

Say **“Open engineering board”** or press `,` to see the ship's systems. You can give engineering orders with the board closed. Enable **Orders by voice** in settings, then hold Left Ctrl to speak in **While held** mode or choose **All the time**.

![Engineering shows shields at 175% power, the reactor at 111% and the port trunk at 112% during overdrive.](media/engineering_power.jpg)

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

## Bypass a damaged conduit

A ship can have working shields and still lose the power that feeds them. Ask for an **“Engineering casualty report”** to find out which side was hit. The upper row on the engineering board is port and the lower row is starboard. Each number is the condition of that line. A bright connector shows the selected side, even when the line is cut. The power gauges show what reaches the equipment after any transfers and battery support.

1. If the port shield line takes a hit, say **“Switch shields to starboard.”** The ship refuses to switch onto a severed line. With both lines intact, either one can carry the entire normal load.
2. If several systems lose power, say **“Reroute power around damaged lines.”** Engineering selects the healthier side for each system in one operation. Ties leave the current selection unchanged.
3. If both sides are cut, transfer power from another system or use the battery. Both enter downstream of the break. Say **“Repair shield conduits”** to send team one. The team fixes the selected line before the standby line and shares its time with any damaged shield hardware.

A penetrating hit damages the line on the side struck, serving the compartment hit or the closest machinery if the compartment has no assigned system. A hit fully absorbed by shields leaves the lines intact. A hit also reduces the capacity of the trunk on that side. A hit in engineering or the reactor compartment can reduce the output available to both trunks. After a bypass, check the load on the other side before switching more systems onto it.

If a system's line is cut and you give no order, the chief switches it to the other side after about four seconds, provided that line can carry it. Once the cut line is mended the load goes back to it. A line that is only damaged is left for you to judge. Shields that lose their power let go of their charge over ten seconds, so a quick switch saves most of it.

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
| Engineering casualty report | **Conduit Report** lists damaged systems, the selected side and the condition of each line. |
| Switch shields to starboard | Select the lower switch below **Shields**. |
| Switch warp drive to port | Select the upper switch above **Warp**. |
| Bypass damaged lines | **Bypass Damage** selects the better line for every system. |
| Transfer power from phasers to shields | Select **From** on phasers, then **Power** on shields. Select **From** again to cancel a pending selection. |
| Divert power to sensors | Select **Power** without selecting a source. The other systems share the cost. |
| Emergency power to life support | Select **Aux** on life support. |
| Secure emergency power | Select **Aux** on the system using the battery. The other transfer stays in place. |
| Balance power | **Balance Power** ends overdrive, clears the transfer and disconnects the battery. Conduit selections stay in place. |
| Send repair team one to shields | **Team 1** on shields |
| Send repair team two to warp drive | **Team 2** on warp drive |
| Automatic repairs | **Auto Repair** |

Substitute shields, phasers, torpedoes, warp drive, impulse engines, sensors or life support. The integrity bars show where the teams are working, marked **T1** and **T2**. The power gauges run to 200%. Gold marks the system on battery power and green marks a transfer destination. The route and the battery readout identify the connections.

## What the numbers mean

- The reactor and both trunks supply the grid. The selected conduit and the equipment’s regulator further limit each local feed. A healthy line can deliver full power down to 50% equipment integrity. Below that, the regulator limits power to twice the remaining integrity.
- One transfer can move up to 50 percentage points. A donor keeps at least 50%, or 75% for life support. A feed already below the floor contributes nothing. Losing the named donor interrupts the transfer. A new valid transfer replaces the old one.
- The battery can feed one system independently. A full charge lasts 30 simulation seconds at maximum draw. A disconnected battery recharges in 120 simulation seconds when the ship has gone eight seconds without a hit. Battery charge, conduit conditions and selected sides survive a save and reload. Cross-feeds, battery connections and team assignments are temporary.
- Power affects output alongside hardware condition and crew readiness. Dead equipment needs repairs before it can accept power. Restoring the feed alone cannot mend a breach.
- Team one repairs at the chief's base rate, team two at 67% of that rate. Other damaged systems get 33% apiece. Available crew and spare parts affect all three rates. An idle team helps with the worst remaining damage. Failing life support comes first, and a damaged standby line comes after anything in service that is below 50%. Assigning one team to the other's priority swaps their priorities. Once the systems are sound the crews can patch the hull.
