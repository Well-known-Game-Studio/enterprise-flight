# Stars, moons and nebulae

[Back to the README](../README.md) · [All the docs](README.md)

## Star systems

The Sun's three nearest real neighbours are in the sky at their true bearings and distances: Alpha Centauri (a yellow star with an orange companion 23 AU out, 4.37 light-years), Barnard's Star (a red dwarf, 5.96) and Sirius (a white star with a white-dwarf companion 20 AU out, 8.6). Each is a full system generated from a seed at play start: a star of its spectral class, four to seven planets placed by temperature band (lava and Venus-like worlds inside, Earth-like and ocean worlds in the temperate zone, giants and ice worlds beyond), a companion star with a few worlds of its own where there is one, rings and moons where the giants roll them, a belt in two systems out of three, a station with patrol ships at every planet, and a nebula past each ringed giant. Every body of a system hangs from one anchor, so the floating origin moves a system as a unit and a world keeps its exact place after a light-year crossing.

Beyond them the sky holds a dozen uncharted stars within thirty light-years, the same in every game, and four rarer ones among them. What the ship finds there, and what charting them is worth, is in [crew and missions](crew-and-missions.md#exploration).

Getting there is a transwarp leg. Below warp 9.9 the drive follows the show's curve; above it the curve climbs toward the warp 10 asymptote, and warp 9.99 crosses a light-year in about fifteen seconds. In the console `ship systems` lists the systems with their distances, `ship nav target Sirius` picks one (or I filters the nav list to stars and L cycles to it) and P hands the leg to the autopilot, and the HUD reads distances in light-years. The neighbouring suns are visible from home as points of their own colour, and on arrival the sunlight, the sky and the horizon hand-overs all belong to the new star.

The leg to Alpha Centauri, flown by the autopilot: the jump beside the Earth-like world and the transwarp streaks, then the drop ten AU out with the two suns ahead:

https://github.com/user-attachments/assets/d3d34352-bdb5-4363-a01e-ef90f61cbeea

On to Alpha Centauri IV, the system's Earth-like world, its twin suns in the sky:

https://github.com/user-attachments/assets/1217dacf-b4f1-4b20-89b8-4c7c6707035b

<img width="100%" alt="The two suns of Alpha Centauri from ten AU out" src="media/still_acen_suns.jpg" />

## Rarer stars

Not every star is an ordinary one:

- **Young stars**, still in the disk of gas and dust their worlds will come from, with jets from their poles.
- **Close pairs**, near enough that one is drawn out into a teardrop and feeds a disk round the other.
- **Planetary nebulae**, the shells a dying star has thrown off, which can be flown into.
- **Black holes**, with the light of the disk and of the sky behind bent round them.

`ship nav filter stars` leaves only stars for L, the markers and the chart, `ship chart` lists them, and transwarp gets to any of them.

## Moons

Every ringed giant has an icy moon the size of Europa just outside its rings and a hazy moon the size of Titan further out. The icy moons carry lineae, long double-ridged cracks in the crust stained brown along their floors; the hazy moons keep an orange photochemical haze from 60 km up that turns the sky from below, over hills of pale ice cut by dark valleys, methane seas at the poles and dunes about the equator. `ship terrain goto linea 300 giant` stops three hundred metres over a crack, facing the giant. The icy moon has a sea under its ice that vents to space: jets of vapour and ice stand hundreds of kilometres high along four great cracks near one pole, seen from orbit and from the ground at their feet (`ship terrain goto plume 60000 across off 150000`).

https://github.com/user-attachments/assets/ca04ed83-7e29-4f07-84c4-5a8dba818034

<img width="49%" alt="The hazy moon from 60 km inside its haze: an orange sky" src="media/still_hazymoon.jpg" /> <img width="49%" alt="The lineae of Caerulea I from 100 km" src="media/still_lineae.jpg" />

## Nebulae

A nebula is a sphere of gas the ship can fly into: the material ray-marches it from the camera to the far side or the first thing in the way, through domain-warped noise that thins toward a ragged edge, scattering the star's light and the gas's own glow, and the transmittance left over veils whatever lies behind. One a light-second across lies beyond each ringed giant; the nav list knows them.

https://github.com/user-attachments/assets/3abcee09-5a24-4f47-a9fd-c78f1c2a2cbb

<img width="49%" alt="The Planet4 Nebula from three radii out" src="media/still_nebula.jpg" /> <img width="49%" alt="A moon of the giant seen from inside the nebula's edge, its night side lit by the glow" src="media/still_nebula_moon.jpg" />

## Space weather

Stars flare. A small red star does it often and hard for its size, a quiet yellow one seldom. A storm from one takes hours or days to cross the system, and when it meets a world with a magnetic field the auroras brighten and come down from the poles toward the equator, over the poles as well as round them. A world with cities can lose its lights to a strong one, which is a [mission](crew-and-missions.md#missions) if the ship is near enough to do something about it.

`ship aurora` reads out the nearest world's field, the wind on it and where its auroras lie; `ship aurora cme 1 0` has a storm from its star at full strength arrive now, and `ship aurora storm` sets the auroras it has breaking out.
