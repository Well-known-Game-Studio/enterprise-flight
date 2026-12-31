# Power and damage control

[The ship](the-ship.md) · [Orders by voice](voice-design.md) · [Hull repairs](hull-damage.md)

Say **“Open engineering board”** or press `,` to see the ship's systems. You can give engineering orders with the board closed. Enable **Orders by voice** in settings, then hold Left Ctrl to speak in **While held** mode or choose **All the time**.

![Engineering after four voice orders. Phasers feed shields, sensors use the battery, and the teams repair shields and warp drive.](media/engineering_power.jpg)

## Responding to a hit

Suppose shields are at 20% integrity and warp drive is damaged. You need the shields back, but want to keep sensors and impulse at full power.

1. Say **“Transfer power from phasers to shields.”** With healthy phasers the shield feed rises from 40% to 90%. Phasers drop to 50%. The shield hardware still needs repair.
2. Say **“Send repair team one to shields”** and **“Send repair team two to warp drive.”** The two crews work simultaneously.
3. Say **“Emergency power to shields.”** The battery adds another 50 percentage points. As repairs restore the local feed, the battery supplies less and disconnects when the load reaches its limit.
4. Ask for a **“Power report”** or **“Repair report.”** Say **“Balance power”** to return to local feeds and **“Automatic repairs”** to release both priorities.

If the voice strip asks you to confirm, check the proposed order and say **“Yes”** to carry it out or **“No”** to cancel. An order awaiting confirmation leaves the current route in place.

## Orders and controls

| Spoken order | Engineering board |
| --- | --- |
| Transfer power from phasers to shields | Select **From** on phasers, then **Power** on shields. Select **From** again to cancel a pending selection. |
| Divert power to sensors | Select **Power** without selecting a source. The other systems share the cost. |
| Emergency power to life support | Select **Aux** on life support. |
| Secure emergency power | Select **Aux** on the system using the battery. The other transfer stays in place. |
| Balance power | **Balance Power** clears the transfer and disconnects the battery. |
| Send repair team one to shields | **Team 1** on shields |
| Send repair team two to warp drive | **Team 2** on warp drive |
| Automatic repairs | **Auto Repair** |

Substitute shields, phasers, torpedoes, warp drive, impulse engines, sensors or life support. The integrity bars show where the teams are working, marked **T1** and **T2**. The power gauges run to 150%. Gold marks the system on battery power and green marks a transfer destination. The route and the battery readout identify the connections.

## What the numbers mean

- Each local feed can deliver full power down to 50% integrity. Below that its capacity is twice the remaining integrity. This models redundant conduits through each system's condition. There are no separate conduit hit locations.
- One transfer can move up to 50 percentage points. A donor keeps at least 50%, or 75% for life support. A feed already below the floor contributes nothing. Losing the named donor interrupts the transfer. A new valid transfer replaces the old one.
- The battery can feed one system independently. A full charge lasts 30 simulation seconds at maximum draw. A disconnected battery recharges in 120 simulation seconds when the ship has gone eight seconds without a hit. Charge survives a save and reload. Connections and team assignments are temporary.
- Power affects output alongside hardware condition and crew readiness. Dead equipment needs repairs before it can accept power. Restoring the feed alone cannot mend a breach.
- Team one repairs at the chief's base rate, team two at 67% of that rate. Other damaged systems get 33% apiece. Available crew and spare parts affect all three rates. An idle team helps with the worst remaining damage. Assigning one team to the other's priority swaps their priorities. Once the systems are sound the crews can patch the hull.
