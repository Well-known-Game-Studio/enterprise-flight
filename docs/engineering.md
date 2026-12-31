# Power and damage control

[The ship](the-ship.md) · [Orders by voice](voice-design.md) · [Hull repairs](hull-damage.md)

Say **“Open engineering board”** or press `,` to see the ship's systems. You can give engineering orders with the board closed. Enable **Orders by voice** in settings, then hold Left Ctrl to speak in **While held** mode or choose **All the time**.

![The two rows of conduit switches and the active connections to each ship system.](media/engineering_power.jpg)

## Bypass a damaged conduit

A ship can have working shields and still lose the power that feeds them. Ask for an **“Engineering casualty report”** to find out which side was hit. The upper row on the engineering board is port and the lower row is starboard. Each number is the condition of that line. A bright connector shows the selected side, even when the line is cut. The power gauges show what reaches the equipment after any transfers and battery support.

1. If the port shield line takes a hit, say **“Switch shields to starboard.”** The ship refuses to switch onto a severed line. With both lines intact, either one can carry the entire normal load.
2. If several systems lose power, say **“Reroute power around damaged lines.”** Engineering selects the healthier side for each system in one operation. Ties leave the current selection unchanged.
3. If both sides are cut, transfer power from another system or use the battery. Both enter downstream of the break. Say **“Repair shield conduits”** to send team one. The team fixes the selected line before the standby line and shares its time with any damaged shield hardware.

A penetrating hit damages the line on the side struck, serving the compartment hit or the closest machinery if the compartment has no assigned system. A hit fully absorbed by shields leaves the lines intact. Each system has two independent branches. There is no shared trunk capacity limit in this version.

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
| Engineering casualty report | **Conduit Report** lists damaged systems, the selected side and the condition of each line. |
| Switch shields to starboard | Select the lower switch below **Shields**. |
| Switch warp drive to port | Select the upper switch above **Warp**. |
| Bypass damaged lines | **Bypass Damage** selects the better line for every system. |
| Transfer power from phasers to shields | Select **From** on phasers, then **Power** on shields. Select **From** again to cancel a pending selection. |
| Divert power to sensors | Select **Power** without selecting a source. The other systems share the cost. |
| Emergency power to life support | Select **Aux** on life support. |
| Secure emergency power | Select **Aux** on the system using the battery. The other transfer stays in place. |
| Balance power | **Balance Power** clears the transfer and disconnects the battery. Conduit selections stay in place. |
| Send repair team one to shields | **Team 1** on shields |
| Send repair team two to warp drive | **Team 2** on warp drive |
| Automatic repairs | **Auto Repair** |

Substitute shields, phasers, torpedoes, warp drive, impulse engines, sensors or life support. The integrity bars show where the teams are working, marked **T1** and **T2**. The power gauges run to 150%. Gold marks the system on battery power and green marks a transfer destination. The route and the battery readout identify the connections.

## What the numbers mean

- The local supply is limited by the selected conduit and by the equipment's regulator. A healthy line can deliver full power down to 50% equipment integrity. Below that, the regulator limits power to twice the remaining integrity.
- One transfer can move up to 50 percentage points. A donor keeps at least 50%, or 75% for life support. A feed already below the floor contributes nothing. Losing the named donor interrupts the transfer. A new valid transfer replaces the old one.
- The battery can feed one system independently. A full charge lasts 30 simulation seconds at maximum draw. A disconnected battery recharges in 120 simulation seconds when the ship has gone eight seconds without a hit. Battery charge, conduit conditions and selected sides survive a save and reload. Cross-feeds, battery connections and team assignments are temporary.
- Power affects output alongside hardware condition and crew readiness. Dead equipment needs repairs before it can accept power. Restoring the feed alone cannot mend a breach.
- Team one repairs at the chief's base rate, team two at 67% of that rate. Other damaged systems get 33% apiece. Available crew and spare parts affect all three rates. An idle team helps with the worst remaining damage. Assigning one team to the other's priority swaps their priorities. Once the systems are sound the crews can patch the hull.
