# Clouds of Jupiter and Saturn: layers, patterns, life cycles, appearance

Research notes, compiled 2026-12-12. These notes are numbers first, and every cited line carries its source. Pressures are in bar. "PG" means planetographic latitude and "PC" means planetocentric. The web-search budget ran out before every gap could be chased (see the Gaps sections). A few figures come from Wikipedia where no primary source could be fetched; they are flagged.

## 1. Vertical structure: equilibrium cloud model vs. what Juno, Galileo, VLT/MUSE and Cassini found

### Takeaway
The textbook three-deck stack still frames the problem: NH3 ice near 0.6-0.9 bar, NH4SH near 1-2 bar and H2O near 3-7 bar on Jupiter, all roughly 2-3x deeper on Saturn. Observations since 2017 revise it in four ways:
- The bright, optically thick deck we actually see is at about 1-2 bar. It is probably not NH3 ice (Braude 2020; Irwin 2025; Irwin July-2026 preprint).
- NH3 ice exists only as a thin cloud near 0.55-0.7 bar.
- The red-brown chromophore is a thin layer sitting on or in the main deck ("crème brûlée"), at about 0.2 bar in the GRS.
- Ammonia is depleted down to about 50-60 bar everywhere except a narrow equatorial plume, probably by ammonia-water "mushball" hail from shallow storms that make lightning at only about 1-2 bar.

### Cited Findings
**Classic equilibrium layers (Jupiter)**
- NH3 ice clouds sit at 0.6-0.9 bar, NH4SH/sulfide clouds at 1-2 bar, and water clouds at 3-7 bar; the water clouds are the densest layer. The tropospheric haze is at 200-500 mbar and the stratospheric haze at 10-100 mbar. — [Wikipedia, Atmosphere of Jupiter](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Thermal frame (Jupiter):
  - The tropopause is about 50 km above the 1-bar level, at about 0.1 bar and 110 K.
  - The 10-bar level is about 90 km below 1 bar, at about 340 K.
  - Gas density at 1 bar is 0.16 kg/m^3.
  - The stratosphere warms to about 200 K at about 320 km (1 µbar).
  - The Galileo probe stopped transmitting 132 km below 1 bar.
  - Source: [Wikipedia, Atmosphere of Jupiter](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)

**Galileo probe, in situ (Dec 1995, entered a 5-µm hot spot, i.e. an unusually clear region)**
- The Net Flux Radiometer measured from about 0.44 to 14 bar in five channels. — [Sromovsky et al. 1998, NTRS](https://ntrs.nasa.gov/citations/19990040424); [U. Arizona record](https://experts.arizona.edu/en/publications/galileo-probe-measurements-of-thermal-and-solar-radiation-fluxes-/)
- Upper cloud: small NH3-ice particles of 0.5-0.75 µm radius, optical depth 1.5-2 at 0.5 µm. — [Sromovsky et al. 1998, NTRS](https://ntrs.nasa.gov/citations/19990040424)
- Second cloud: a presumed NH4SH cloud base near 1.35 bar. It was seen in the solar upflux but not in the solar net flux, so it is a conservative (non-absorbing) scatterer of sunlight. — [Sromovsky et al. 1998, NTRS](https://ntrs.nasa.gov/citations/19990040424)
- Water: there was no evidence of a water cloud between 0.6 and 10 bar, because gaseous opacity was very low. Later work notes the probe sampled an unusually transparent region, and Cassini VIMS bottom-cloud results agree with the 1.35-bar detection. — [Sromovsky et al. 1998](https://ntrs.nasa.gov/citations/19990040424); [Sromovsky & Fry, arXiv 1503.04097](https://arxiv.org/pdf/1503.04097)
- During early descent the Sun was at about 25° elevation. — [PDS NFR instrument document](https://pds.nasa.gov/data/gp-j-asi-3-entry-v1.0/gp_0001/DOCUMENT/SSRNFR.ASC)

**The chromophore and the "crème brûlée" model**
- Sromovsky et al. 2017 proposed a single "possibly universal" red chromophore for Jupiter's colours. — [Icarus doi:10.1016/j.icarus.2016.12.014](https://doi.org/10.1016%2Fj.icarus.2016.12.014)
- Braude et al. 2020 (VLT/MUSE, 480-930 nm, 2014-2018):
  - One chromophore fits the belts and the GRS, but it needs a steeper blue-absorption slope than the Carlson et al. 2016 lab compound.
  - The chromophore is no deeper than 0.2 ± 0.1 bar in the GRS, i.e. in or above the upper tropospheric haze, and about 0.7 ± 0.1 bar elsewhere (≤0.6 ± 0.1 bar in belts).
  - A thick, nearly invariant global cloud sits at 1.4 ± 0.3 bar. Its refractive index is close to NH3 ice, yet it is too warm there for NH3 to condense.
  - Source: [Braude et al. 2020, arXiv 1912.00918](https://arxiv.org/abs/1912.00918)
- Later papers report that the crème brûlée scheme struggles to reproduce the limb-darkening of red features. A 2021 PSJ study found it can still fit the visible spectrum with either the Carlson chromophore or modified optics. (Attribution is from a search excerpt and was not checked in full text.) — [arXiv 2012.06740](https://web3.arxiv.org/abs/2012.06740)

**2025-2026 revision: the main deck is deeper than NH3 condensation**
- Irwin et al. 2025 (*JGR Planets*) used a band-depth method (developed by amateur Steve Hill) on VLT/MUSE data. The primary visible clouds lie at higher pressure and temperature than expected, too warm for NH3 condensation. The team suggests NH4SH mixed with photochemical "smog" products that give the red and brown colours. — [Oxford Physics news](https://www.physics.ox.ac.uk/news/citizen-science-reveals-insight-jupiter); [ScienceDaily, Jan 2025](https://sciencedaily.com/releases/2025/01/250106133204.htm); [ESO POTW 2502a](https://messenger.eso.org/public/videos/potw2502a)
- **Preprint, 28 Jul 2026 (not peer reviewed):** Irwin et al. fit 0.35-5.15 µm data (VLT/MUSE, Cassini/VIMS, IRTF/SpeX, Juno/JIRAM) for the equatorial atmosphere from 0.1 to 10 bar. Their model has:
  - (a) an optically thick lower cloud at 1-2 bar, particle radius about 10 µm;
  - (b) an optically thin upper cloud at about 0.55 bar, radius about 10 µm, with a 3-µm absorption band (possibly NH3 ice), sitting at the NH3 condensation level;
  - (c) chromophore particles of radius about 0.2 µm inside the lower cloud.
  - Ammonia starts to drop at the lower cloud.
  - The lower cloud scatters strongly in the visible, "so sunlight reaches the deep atmosphere and is Rayleigh-scattered back". At 5 µm its particles are more absorbing, and their spectra may fit water ice.
  - Belt/zone 5-µm contrast comes mainly from changes in the lower cloud's single-scattering albedo and secondarily from its opacity.
  - No separate upper photochemical haze is needed. Methane-band features come from changes in the upper cloud's opacity and vertical extent.
  - Source: [Irwin et al., arXiv 2607.25542](https://arxiv.org/abs/2607.25542)
- The same group's 2026 search summary says NH3-ice clouds are widespread but of much lower opacity than the 1-2 bar lower cloud, and are mixed with other particles. — [arXiv 2607.25542](https://arxiv.org/html/2607.25542)

**Ammonia depletion (Juno MWR)**
- Li et al. 2017: NH3 is low almost everywhere down to about 50-60 bar, except within a few degrees of the equator. The NEB is the most depleted. The deep abundance is 362 ± 33 ppm (the Equatorial Zone is close to an ideal adiabat). — [Li et al. 2017, GISS abstract](https://www.giss.nasa.gov/pubs/abs/li01900n.html)
- Ingersoll et al. 2017: an NH3-rich plume at 0-5°N (320-340 ppm) runs from 40-60 bar up to the NH3 cloud base at 0.7 bar. At higher latitudes, NH3-rich deep air appears blocked by an NH3-poor layer between 3 and 15 bar. — [Ingersoll et al. 2017, ADS](https://ui.adsabs.harvard.edu/abs/2017GeoRL..44.7676I)

**Mushballs and shallow lightning (Aug 2020)**
- Becker et al. 2020 (*Nature*), using Juno's Stellar Reference Unit:
  - The flashes are small and come from shallow storms, more than 25 km above the water clouds, at temperatures below -88 °C.
  - Ammonia acts as antifreeze there, so an ammonia-water liquid can exist.
  - Classic Voyager-era lightning was placed 45-65 km below the visible clouds, at about 0 °C.
  - Source: [JPL release](https://www.jpl.nasa.gov/news/shallow-lightning-and-mushballs-reveal-ammonia-to-nasas-juno-scientists/)
- Mushball physics (Guillot et al. 2020, *JGR Planets* I and II):
  - Mushballs form from a liquid of about 2/3 water and 1/3 ammonia.
  - They are layered water-ammonia slush and ice under a thicker water-ice crust.
  - Grown hailstones hold up to about 30% NH3.
  - Because the NH3 sits in the core, it is carried deeper than the water, and the stones evaporate at depth.
  - Sources: [JPL release](https://www.jpl.nasa.gov/news/shallow-lightning-and-mushballs-reveal-ammonia-to-nasas-juno-scientists/); [Eos](https://eos.org/research-spotlights/mushballs-may-drive-ammonia-transport-on-jupiter); [Caltech record](https://authors.library.caltech.edu/records/a912t-6dh95)
- Wikipedia (unchecked secondary) puts mushball formation at 1.1-1.5 bar. — [Wikipedia, Atmosphere of Jupiter](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)

**Water**
- Li et al. 2020 (Juno MWR): water in the Equatorial Zone is 2.5 (+2.2/-1.6) × 10^3 ppm, which is 2.7 (+2.4/-1.7) × protosolar O/H. Whether this is the global value is unconfirmed, because the deep atmosphere varies with latitude. — [Li et al. 2020, Nature Astronomy](https://www.nature.com/articles/s41550-020-1009-3); [JPL release](https://www.jpl.nasa.gov/news/findings-from-nasas-juno-update-jupiter-water-mystery/)
- **Conflicting, Jan 2026:** Yang, Hyder, Hu and Lunine (*PSJ* 7:2, 2026; 1D chemical kinetics plus 2D hydrodynamics) infer O at 1.0-1.5× solar. They require vertical diffusion 35-40× slower than usually assumed, so crossing a layer takes weeks rather than hours. They contrast this with a recent study that claimed about 1/3 solar. — [ScienceDaily (U. Chicago), Jan 2026](https://www.sciencedaily.com/releases/2026/01/260131084138.htm); [phys.org](https://phys.org/news/2026-01-jupiter-hidden-depths-simulation-planet.html)

**Below the clouds: the "jovicline"**
- Fletcher et al. 2021 (Juno MWR):
  - Belts are bright and zones dark in the microwave down to about 5 bar.
  - The pattern reverses deeper than about 10 bar.
  - The transition (the "jovicline") sits at the water-condensation level (5-10 bar), about 65 km below the water clouds.
  - Sources: [Eos](https://eos.org/research-spotlights/a-transition-zone-below-jupiters-cloud); [arXiv 2110.14620](https://arxiv.org/abs/2110.14620v1); [JPL 3D-view release, Oct 2021](https://www.jpl.nasa.gov/news/nasas-juno-science-results-offer-first-3d-view-of-jupiter-atmosphere/)

**Saturn**
- Equilibrium layers:
  - NH3 ice at about 0.5-2 bar (100-160 K).
  - NH4SH at 3-6 bar (190-235 K).
  - Water ice from 2.5 to 9.5 bar (185-270 K).
  - Water droplets with dissolved NH3 at 10-20 bar (270-330 K).
  - Source: [Wikipedia, Atmosphere of Saturn](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn)
- Atreya & Wong 2005 predicted NH3 ice a little above 2 bar and NH4SH near 5 bar. Infrared data sensitive to depth find no evidence for those two separate decks above 10 bar. A single deck at 1-5 bar under the tropospheric haze is preferred, between the predicted NH3 and NH4SH bases; it may be a mixture of the two. — [Cassini/VIMS 4.6-5.2 µm study, arXiv 1601.02978](https://arxiv.org/pdf/1601.02978)
- Sromovsky and colleagues' stack, top down:
  - a generally thin stratospheric haze;
  - a thick upper cloud of unknown composition (diphosphine, P2H4, is the leading candidate);
  - an NH3 condensate layer whose 3-µm signature is mostly hidden.
  - Sources: [arXiv 1908.08092](https://arxiv.org/pdf/1908.08092); [West, Saturn Science Conf. 2014](https://www.ssec.wisc.edu/meetings/21st_saturn/program/Oral_Presentations/Oral_Presentations_08062014/1.%20West_oral_SatSciConf2014.pdf)
- North polar region (2012-2017 data): a deeper cloud, possibly an NH4SH/water-ice mix, at 2.7-4.5 bar. — [arXiv 2108.00322](https://arxiv.org/pdf/2108.00322)
- The 2010 storm head had a composition of about 55% NH3, 22% water ice and 23% NH4SH, i.e. deep material brought up to the cloud tops. — [Wikipedia, Great White Spot](https://en.wikipedia.org/wiki/Great_White_Spot) citing [Sromovsky et al., arXiv 1502.05893](https://ar5iv.arxiv.org/html/1502.05893)
- Saturn lightning sources lie 125-250 km below the upper cloud layer. — [Fischer et al. (HAL)](https://hal.sorbonne-universite.fr/hal-02178180/document)
- A June 2026 review describes Saturn's "muted" atmosphere in contrast to Jupiter's belts. — [Melin 2026, arXiv 2606.29362](https://arxiv.org/abs/2606.29362)

### Inferences
- For a renderer, the best-supported Jupiter column (2026), top down:
  - (1) stratospheric haze, 10-100 mbar (polar haze is much thicker; see section 4);
  - (2) tropospheric haze, 0.2-0.5 bar, carrying the chromophore in the GRS at about 0.2 bar;
  - (3) a thin, patchy NH3-ice cloud at about 0.55-0.7 bar, optical depth about 1-2 where measured (in a hot spot);
  - (4) **the main visible deck at about 1-2 bar**: optically thick, conservative in the visible, with the chromophore inside or on top at about 0.6-0.7 bar, and possibly NH4SH or water-ice-like;
  - (5) the water cloud at 3-7 bar: dense, broken, convective;
  - (6) clear, Rayleigh-scattering H2 below.
- The game's "top deck at the face's height" therefore corresponds to layer 4 (about 1-2 bar), not to the NH3 condensation level. The NH3 cloud is a thin veil above it.
- Saturn's equivalent column is roughly 2-3× deeper in pressure. Using a pressure-height mapping, the NH3/upper deck would be at about 1.5-2+ bar and water at about 10-20 bar (from the layer figures above).
- Vertical distances on Jupiter, using the Wikipedia thermal frame:
  - 0.1 bar is about +50 km;
  - 1 bar is 0 km;
  - 10 bar is about -90 km;
  - the water deck at about 5 bar is roughly -60 to -70 km (interpolated);
  - the GRS top is about +8 km above surrounding clouds;
  - convective towers span about 100 km from 5-7 bar up to 0.2-0.5 bar (section 3).
- Shallow (1-2 bar) ammonia-water storms are a second, higher source of lightning and precipitation, distinct from water-cloud storms. A storm model with two lightning altitudes (shallow small flashes; deep large ones) is supported.

### Gaps
- No full-text number for typical visible optical depths of zones vs belts at 1-2 bar was found; only the Galileo hot-spot value (τ ≈ 1.5-2 for the NH3 cloud) is sourced. Braude 2020 and Irwin 2026 likely give them in full text.
- No sourced number was found for the stratospheric haze optical depth vs latitude.
- The conflict over Jupiter's oxygen and water abundance (2.7× solar from Juno MWR in the EZ vs 1.0-1.5× from the 2026 model) is unresolved.
- Saturn's main deck composition (diphosphine?) is unresolved; no quantitative haze optical depths for Saturn were retrieved.

## 2. Belts, zones and jets: widths, speeds, circulation and colour changes

### Takeaway
Jupiter has about a dozen bands between ±50°, with jets of 100-150+ m/s at 0.7-1 bar that extend about 3,000 km deep. Saturn's bands are fewer and broader, and its equatorial jet reaches about 450-500 m/s at depth (about 270-375 m/s at haze level). The old picture of zones as cold upwelling and belts as warm downwelling holds at the cloud tops but reverses below about 5-10 bar (the "jovicline"). This implies stacked, Ferrel-like cells. Colour changes play out over weeks to decades: SEB fades every 3-15 years, revivals take about 100 days, NTB outbreaks come about every 5 years, and Saturn's hemispheres change colour with season.

### Cited Findings
**Jupiter geometry and winds**
- There are about a dozen zonal bands:
  - The Equatorial Zone spans about 7°S-7°N.
  - The NEB and SEB extend to about 18°N/S.
  - Banding continues to about 50°, and polar regions start at about 40-48°.
  - Zones are light (NH3 ice) and colder; belts are dark and warmer.
  - Source: [Wikipedia, Atmosphere of Jupiter](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Jets exceed 100 m/s at 0.7-1 bar. The strongest eastward jet, at about 23°N, reaches about 150 m/s. — [Wikipedia, Atmosphere of Jupiter](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- The 23.5°N jet carried plumes at 22.2-23.0°N (PG) moving at about 155-175 m/s, faster than the jet peak (Oct 2016). — [Sánchez-Lavega et al. 2017, GRL](https://ui.adsabs.harvard.edu/abs/2017GeoRL..44.4679S/abstract)
- Galileo probe: winds increase below the clouds and stay roughly constant to at least 22 bar. Above the clouds they decay over 2-3 scale heights. — [Wikipedia, Atmosphere of Jupiter](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- From Juno gravity, the jet streams extend to about 3,000-3,200 km depth. — [JPL, Oct 2021](https://www.jpl.nasa.gov/news/nasas-juno-science-results-offer-first-3d-view-of-jupiter-atmosphere/); [Weizmann](https://wis-wander.weizmann.ac.il/space-physics/jupiter%E2%80%99s-great-red-spot-measured-depth-first-time)
- JWST (2023, Hueso et al., *Nature Astronomy*):
  - There is a narrow, fast equatorial jet in the lower stratosphere, about 40 km above the clouds (NIRCam filters sense about 25-50 km above the cloud tops).
  - It implies strong vertical wind shear.
  - In strong methane-band filters, tropospheric clouds without haze above them appear dark, and hazes show fine structure.
  - Sources: [UC Berkeley news](https://news.berkeley.edu/2023/10/19/webb-telescope-discovers-intense-jet-stream-in-jupiters-atmosphere/); [NASA](https://science.nasa.gov/missions/webb/nasas-webb-discovers-new-feature-in-jupiters-atmosphere/); [Nature Astronomy](https://www.nature.com/articles/s41550-023-02099-2)

**Up and down motions: the reversal**
- Cloud-top paradigm: zones are cold and NH3-cloudy, belts warm. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Juno MWR (Fletcher et al. 2021): microwave belt/zone contrast persists to about 5 bar and reverses deeper than 10 bar. Two explanations are offered: stacked opposing circulation cells (sinking in belts at shallow depth, rising in belts deeper down), or mushball precipitation. — [Eos](https://eos.org/research-spotlights/a-transition-zone-below-jupiters-cloud); [arXiv 2110.14620](https://arxiv.org/abs/2110.14620v1)
- Duer et al. 2021 (*Science*, ammonia plus gravity) found Ferrel-like cells: "Jupiter has eight", each at least 30× larger than Earth's. The JPL wording is ambiguous on per-hemisphere vs total. Wikipedia describes 8 cells per hemisphere at 20-60° N/S, extending from about 1 bar to about 240 bar. — [JPL Oct 2021](https://www.jpl.nasa.gov/news/nasas-juno-science-results-offer-first-3d-view-of-jupiter-atmosphere/); [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- In deep models, the multiple Ferrel-like cells rise in belts and sink in zones. It remains open whether mixing can deplete NH3 to tens of bar. — [arXiv 2509.02759](https://arxiv.org/pdf/2509.02759) (from a search excerpt)

**Colour and band-state changes (Jupiter)**
- The SEB fades (whitens) every 3-15 years; the last full fade was in May 2010. A white spot appears weeks to months after a fade and starts the revival. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- The 2009-2010 fade was the fifth since 1973. The whitening was rising cloud opacity between May 2008 and July 2010 (VLT/VISIR). — [Fletcher et al., arXiv 1701.00957](https://arxiv.org/pdf/1701.00957)
- The revival began 9 Nov 2010 and consisted of convective eruptions triggered over about 100 days, possibly powered by latent heat. — [NTRS 20150007003](https://ntrs.nasa.gov/citations/20150007003); [Fletcher & Orton, arXiv 1701.00965](https://arxiv.org/pdf/1701.00965); [Rogers 2017, JBAA](https://britastro.org/wp-content/uploads/2017/08/Rogers-2017_SEB-Fade_JBAA-127-3.pdf)
- NTB/24°N outbreaks:
  - Plumes erupt about every 5 years (2016 and 2020).
  - The wakes merge into a new reddish/orange belt at 22.8-26.7°N within about 1-2 months (Oct-Nov 2016).
  - The plumes are modelled as moist convection from the water cloud.
  - Sources: [Sánchez-Lavega et al. 2017](https://ui.adsabs.harvard.edu/abs/2017GeoRL..44.4679S/abstract); [Eos](https://eos.org/research-spotlights/huge-storms-disrupted-jupiters-fastest-jet-stream-in-2016); [2020 outbreak, arXiv 2106.07809](https://ar5iv.labs.arxiv.org/html/2106.07809)
- Per Wikipedia (secondary): major 23°N storm series recur every 15-17 years, the last in March-June 2007, with storms moving at 170 m/s. NEB "revival" timescale is about 25 years. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)

**Saturn**
- Peak equatorial winds were about 500 m/s (Voyager), among the fastest of any planet. — [Wikipedia, Atmosphere of Saturn](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn)
- The equatorial jet's apparent speed depends on altitude:
  - Voyager: about 470 m/s.
  - Cassini: about 375 m/s.
  - At 60 mbar: rose from 270 m/s (2004) to 290 m/s (2008).
  - Stratosphere (1-5 mbar): intensified by about 60 m/s from 2005 to 2008.
  - Cassini VIMS (deeper level): over 450 m/s.
  - A 2015 equatorial storm: about 450 m/s.
  - Whether the jet truly slowed is unresolved.
  - Sources: [Choi et al., arXiv 1301.6124](https://arxiv.org/pdf/1301.6124); [AGU 2015 abstract](https://ui.adsabs.harvard.edu/abs/2015AGUFM.P41B2059S); [Caltech record](https://authors.library.caltech.edu/28358)
- Seasons: the northern hemisphere appeared bright blue in 2007 (winter), attributed to Rayleigh scattering in clearer air. Ring-plane crossings occur about every 15 years, and Saturn's year is 29.45 years. — [Wikipedia, Atmosphere of Saturn](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn)
- The hexagon changed from mostly blue to golden between 2012 and 2016, hypothesised to be haze forming as the pole entered sunlight. — [Wikipedia, Saturn's hexagon](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- "String of pearls": cloud clearings into deeper layers at northern latitudes (no numbers). — [Wikipedia, Atmosphere of Saturn](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn)

### Inferences
- **Zones** should be drawn with a higher, brighter, whiter top (thin NH3 veil present, colder). **Belts** should have a lower or less reflective main deck, more exposed chromophore or darker particles, and more 5-µm "holes". Below about 5-10 bar, the gas properties flip: a belt column is NH3-rich and moist at depth. This supports placing deep convective towers preferentially in belts (lightning is observed mostly in belts and at high latitudes; see section 3).
- **Timescales for animation:**
  - jets are fixed over decades;
  - band colour states change over years (an SEB fade takes about 1-2 years; a revival about 100 days);
  - NTB plume outbreaks wrap their latitude in weeks, and a new belt colour emerges within about 2 months;
  - Saturn's hemisphere colour follows its about 29.5-year season (blue winter hemisphere, golden-tan summer hemisphere).
- **Saturn's blander look** (a mechanism inference, from layer depths and haze reports): Saturn is colder with lower gravity, so condensation levels sit at 2-3× higher pressure. Its larger scale height spreads the same haze over a thicker column. Cloud contrast is therefore viewed through more haze, so belts and zones look muted and tan/yellow, except in the winter hemisphere, where reduced haze shows Rayleigh blue.

### Gaps
- NEB expansion events (e.g. 2015-2017, 2021-2023) were not covered by the sources retrieved.
- No full tabulated jet profile (latitude vs speed) was fetched. Juno/Hubble/OPAL profiles (Tollefson et al. 2017) would supply it.
- The JWST stratospheric jet's speed was not confirmed from a fetched source. Press summaries differ, so no number is given here.
- Saturn's band count and widths were not sourced numerically.

## 3. Storms and vortices: sizes, depths, lifetimes, lightning

### Takeaway
Jupiter's vortices are wide but shallow (the GRS is about 16,000 km across but only about 300-500 km deep). Anticyclones dominate above 2,000 km. Small storms live for days, ovals for years, and the GRS for at least about 160-360 years, now shrinking toward a stable, rounder shape with a 90-day oscillation. The poles hold crystal-like cyclone clusters (8 + 1 north, 5 + 1 south) that have been stable since 2016. Saturn has one Great White Spot roughly every Saturn year (about 28-30 years). The 2010 storm wrapped the planet in about 55 days and lived for months. Saturn's north pole has a hexagonal jet at about 77°N PG with sides of about 14,500 km, stationary since 1980-81, around an eye of about 2,000 km.

### Cited Findings
**Great Red Spot**
- Basic properties:
  - At about 22°S.
  - First described by Cassini in 1665; minimum lifetime about 350 years. Continuity since 1665 is debated; NASA's 2024 release says it has been tracked for over 150 years.
  - Rotation period about 6 days.
  - Peak edge winds about 120 m/s.
  - Cloud tops about 8 km above surroundings.
  - Its central region is 3-4 K warmer at 200-500 mbar.
  - Colour ranges from brick-red to pale salmon or white. Darkest periods: 1961-66, 1968-75, 1989-90, 1992-93.
  - Sources: [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter); [NASA 2024](https://science.nasa.gov/missions/hubble/nasas-hubble-watches-jupiters-great-red-spot-behave-like-a-stress-ball/)
- Size history:
  - About 40,000 km long a century before 2004; E-W historical range 24,000-40,000 km by N-S 12,000-14,000 km.
  - 20,950 km (13,020 mi) long axis in 1995.
  - About 16,500 km (10,250 mi) by about 12,900 km (8,000 mi) in 2014.
  - Shrinking about 930 km/yr (580 mi/yr) along the major axis around 2012-2014 and turning circular.
  - In 2015 the shrinking slowed (about 240 km smaller than 2014).
  - Sources: [JPL/Hubble 2014](https://www.jpl.nasa.gov/news/jupiters-great-red-spot-is-smaller-than-ever-measured); [NPR 2015](https://www.npr.org/sections/thetwo-way/2015/10/14/448632960/new-hubble-images-show-jupiters-great-red-spot-is-still-shrinking)
- Depth:
  - Gravity (Parisi et al. 2021, *Science*; July 2019 flyby): contained within the upper 500 km; 300 ± 100 km (1σ) in the preprint.
  - MWR (Bolton et al. 2021): at least 240 km. JPL phrases it as roots "over 350 km".
  - Surrounding jets reach about 3,000 km.
  - Some smaller vortices extend about 100 km below the cloud tops, deeper than expected.
  - Cyclones are warm and light on top and cold and dense at the bottom; anticyclones are the reverse.
  - Sources: [ADS](https://ui.adsabs.harvard.edu/abs/2021Sci...374..964P/abstract); [Parisi preprint](https://iris.uniroma1.it/retrieve/f453040e-d1dd-4ba5-9fe4-ef5c77782900/Parisi_Preprint_the-dept_2022.pdf); [JPL Oct 2021](https://www.jpl.nasa.gov/news/nasas-juno-science-results-offer-first-3d-view-of-jupiter-atmosphere/)
- 2024 (Simon et al., *PSJ*, Hubble, 8 dates Dec 2023-Mar 2024):
  - A 90-day oscillation in longitudinal drift, with none in latitude.
  - Size and shape oscillate on the same period; the GRS is wider when drifting slower.
  - The core is brighter in UV when largest; the red collar's colour changes out of phase.
  - Cause unknown; the GRS is expected to stabilise once it shrinks inside its latitude band ("currently over-filling" it).
  - Sources: [NASA](https://science.nasa.gov/missions/hubble/nasas-hubble-watches-jupiters-great-red-spot-behave-like-a-stress-ball/); [DPS56 slides](https://aas.org/sites/default/files/2024-10/DPS56_Wed_AmySimon.pdf)

**Ovals, anticyclones, cyclones**
- Oval BA history:
  - White ovals FA, BC and DE formed in 1938-40 from a jet instability.
  - BC and DE merged in 1998 to form BE; BE and FA merged in March 2000 to form Oval BA.
  - BA began reddening in August 2005 (reported February 2006) and lost its red colour in late 2018.
  - Winds were 618 km/h (about 172 m/s) in 2007; size was about Earth's diameter in 2008.
  - Closest pass with the GRS was 4 July 2006.
  - Source: [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Anticyclone statistics:
  - Periphery winds about 100 m/s.
  - Average lifetime 1-3 years for diameters of 1,000-6,000 km.
  - Anticyclones are over 90% of vortices larger than 2,000 km.
  - No vortices within 10° of the equator.
  - Vortices thicker than about 500 km are unstable, and large anticyclones extend only tens of km above the clouds.
  - Brown barges are small, dark, irregular cyclones (no numbers given).
  - Source: [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)

**Convective storms (Jupiter)**
- Bright clumps are about 1,000 km across, with average lifetimes of 3-4 days; the strongest last months. Vertical extent is about 100 km, from 5-7 bar up to 0.2-0.5 bar. Moist convection triggers between about 5 and 0.5 bar. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- 2016 24°N outbreak: bright plumes at all wavelengths, UV to near-IR, moving at 155-175 m/s. They were reproduced with heat pulses or mass sources at the water-cloud level. ALMA suggests condensation started well above the NH3 deck. — [Sánchez-Lavega et al. 2017](https://ui.adsabs.harvard.edu/abs/2017GeoRL..44.4679S/abstract); [ALMA, arXiv 1907.11820](https://arxiv.org/pdf/1907.11820)

**Polar cyclones (Jupiter, Juno JIRAM/JunoCam)**
- North: 8 circumpolar cyclones around a central one, radii 4,000-4,600 km. South: 5 around a central one (a 6th was briefly present), radii 5,600-7,000 km. They sit at about 84° latitude. Circumpolar cyclones are about the size of their polar cyclone. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter); [Adriani et al. 2022, JGR](https://ui.adsabs.harvard.edu/abs/2022JGRE..12707241M)
- Motion:
  - Cyclones oscillate about equilibrium positions with periods of a few months to about 1 year and amplitudes of about 400 km.
  - Similar intrinsic frequencies; perturbations pass from one cyclone to its neighbour.
  - The northern group drifts 1°-2.5° west per 53-day orbit.
  - Southern maximum winds are 80-90 m/s.
  - "Extremely long stability" in clouds and winds over 5 years (39 orbits).
  - Sources: [Mura et al. 2021, GRL](https://ui.adsabs.harvard.edu/abs/2021GeoRL..4894235M); [Adriani et al. 2022](https://ui.adsabs.harvard.edu/abs/2022JGRE..12707241M); [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- April 2025: cyclones cluster near the pole and slow as they interact, "bouncing" like springs. The north polar stratospheric cap is about 11 °C cooler than its surroundings. — [JPL, Apr 2025](https://www.jpl.nasa.gov/news/nasas-juno-mission-gets-under-jupiters-and-ios-surface/)
- The stability mechanism and depth remain open; a 2025 study uses β-drift to constrain depth. — [arXiv 2502.12789](https://arxiv.org/html/2502.12789v2)

**Lightning (Jupiter)**
- Brown et al. 2018: Juno MWR detected 377 sferics at 600 MHz in the first 8 orbits, mostly near the poles and nearly absent at the equator. — [ADS](https://ui.adsabs.harvard.edu/abs/2018Natur.558...87B)
- Kolmašová et al. 2018: over 1,600 Juno Waves detections, up to 4 strokes per second, rates similar to Earth's thunderstorms. A flash-rate estimate of about 1-30 flashes km^-2 yr^-1 was reported (from a search excerpt). — [ADS](https://ui.adsabs.harvard.edu/abs/2018NatAs...2..544K/abstract); [Nature Astronomy](https://www.nature.com/articles/s41550-018-0483-3)
- Shallow lightning comes from more than 25 km above the water clouds (see section 1). — [JPL](https://www.jpl.nasa.gov/news/shallow-lightning-and-mushballs-reveal-ammonia-to-nasas-juno-scientists/)
- Flash locations noted at 51°N, 56°S and 14°S. Energy per flash: Wikipedia is internally inconsistent ("hundreds of times" vs "a few times" Earth's). — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Transient luminous events (Giles et al. 2020, Juno UVS): 11 flashes, each in a single spin, lasting about 1.4-1.6 ms, dominated by H2 Lyman-band emission. They originate about 260 km above 1 bar, about 300 km above the water-cloud lightning layer. Interpreted as sprites or elves, likely blue or pink in colour. — [ADS](https://ui.adsabs.harvard.edu/abs/2020JGRE..12506659G); [JPL](https://www.jpl.nasa.gov/news/juno-data-indicates-sprites-or-elves-frolic-in-jupiters-atmosphere/)

**Saturn: Great White Spots and storm alley**
- GWS dates: 1876 (equatorial), 1903 (36.7°N), 1933 (equatorial), 1960 (52.5°N), 1990 (equatorial, 24 Sep to about Nov, wrapped the planet), and 2010 (northern mid-latitude).
  - The mean interval is about 28.5 years (Kidger: high-latitude about 27 years, equatorial about 30 years).
  - None has been seen in the south.
  - Heads grow to over 10,000 km within days.
  - The 1990 and 2010 tops rose 40-50 km above the surrounding clouds.
  - Source: [Wikipedia, Great White Spot](https://en.wikipedia.org/wiki/Great_White_Spot)
- 2010-2011 storm:
  - First seen 5 Dec 2010 at about 37.7°N PG (Wikipedia gives 32.4°N, likely PC). It was early in the season (Ls about 16°, vs 106-170° for earlier events), and the first observed by an orbiter.
  - It began as a compact bright spot. Its tail spread east and wrapped the planet in about 55 days.
  - The head took a blunt, aerodynamic shape against the westward jet, with edge winds of about 160 m/s.
  - It is attributed to water-driven moist convection from about 200 km deep.
  - It produced a large stratospheric thermal and chemical disturbance, the first ever detected from a GWS.
  - Sources: [Sánchez-Lavega et al. 2011, Nature](https://www.nature.com/articles/nature10203.pdf); [HAL copy](https://hal.sorbonne-universite.fr/hal-00639431/document); [Sky & Telescope](https://skyandtelescope.org/sky-and-telescope-magazine/saturns-raging-superstorm/); [Cambridge, *Saturn in the 21st Century*](https://www.cambridge.org/core/books/saturn-in-the-21st-century/great-saturn-storm-of-20102011/17327E1C2FB7A251B30282FF256FF370)
- After formation, the head shrank and moved west into a new anticyclone in June 2011 (Sayanagi et al. 2013). The visible storm subsided by 2012. A stratospheric heat and ethylene "belch" came from two merging hot spots. — [Caltech record](https://authors.library.caltech.edu/37894); [Wikipedia](https://en.wikipedia.org/wiki/Great_White_Spot)
- GWS lightning ran at about 10 SEDs per second, vs a few per second for ordinary storms. — [Wikipedia](https://en.wikipedia.org/wiki/Great_White_Spot)
- Storm alley at 35°S:
  - The January 2006 storm peaked at one SED every 2 s, recurring with the 10.66-hour rotation.
  - Typical storms make 10^3-10^4 flashes per rotation; GWSs make about 10× more.
  - One 35°S storm lasted 7.5 months and produced about 277,000 SEDs in 439 episodes.
  - Flash energy is about 10^9 J per the review; Wikipedia's 10^12-10^13 J conflicts.
  - Sources: [Porco/Dyudina et al. 2007](https://authors.library.caltech.edu/36536); [Lightning review, arXiv 1606.03285](https://arxiv.org/pdf/1606.03285); [Fischer et al.](https://authors.library.caltech.edu/92446); [Wikipedia SED](https://en.wikipedia.org/wiki/Saturn_Electrostatic_Discharges)

**Saturn: hexagon and polar vortices**
- Hexagon geometry and motion:
  - Vertices at 74.7°N PC (77.4°N PG); sides about 14,500 km, longer than Earth's diameter.
  - The eastward jet is about 100 m/s; Wikipedia gives about 89 m/s.
  - Vertex speed relative to System III was -0.036 m/s in 2008-2014, vs 0.8-1.1 m/s in Voyager data. The period is 10 h 39 min 23.01 s.
  - Interpreted as a vertically trapped Rossby wave on the polar jet that persists through the seasons.
  - Sources: [EPSC 2014-291 (Sánchez-Lavega et al.)](https://meetingorganizer.copernicus.org/EPSC2014/EPSC2014-291.pdf); [modelling paper, arXiv 2402.06371](https://web3.arxiv.org/pdf/2402.06371); [Wikipedia](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- It was discovered in Voyager 1980-81 data, reported by Godfrey in 1988. The hexagonal boundary extends about 300 km above the cloud tops into the stratosphere (*Nature Communications* 2018). — [PMC6120878](https://pmc.ncbi.nlm.nih.gov/articles/PMC6120878); [Wikipedia](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- Laboratory rotating tanks form polygons with 3-8 sides, with 6 the most common. There is no hexagon at the south pole. — [Wikipedia](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- North polar cyclone (Cassini 2012-13): eye about 2,000 km across; clouds at the eye edge move at 150 m/s; winds over 135 m/s at depth (VIMS 2009). It is fixed at the pole and similar to the southern vortex. — [JPL 2013](https://www.jpl.nasa.gov/news/nasa-probe-gets-close-up-views-of-large-hurricane-on-saturn/); [USGS/VIMS](https://pubs.usgs.gov/publication/70037278)
- South polar storm: Earth-sized, with winds of 550 km/h. The warm vortex reaches -122 °C, vs -185 °C typical. — [Wikipedia, Atmosphere of Saturn](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn)
- **Unverified (Wikipedia only):** a south-polar "decagon" wave centred near 63°S, with ten sides of about 17,000 km. Its date is given inconsistently as "formed around 2023" and "first reported in September 2026". — [Wikipedia, Atmosphere of Saturn](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn); [Wikipedia, hexagon](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- JWST 2025 (Stallard et al., GRL):
  - In the ionosphere about 1,100 km up there are dark "beads" inside the auroral halos, drifting over hours.
  - About 500 km lower, in the stratosphere, there is a lopsided star with 4 of 6 expected arms, apparently aligned with the hexagon's corners.
  - Sources: [Northumbria](https://www.northumbria.ac.uk/about-us/news-events/news/jwst-saturn/); [Space.com](https://www.space.com/astronomy/james-webb-space-telescope/jwst-finds-dark-beads-and-wonky-star-patterns-in-saturns-sky-these-features-were-completely-unexpected)

### Inferences
- Timescales for a storm system (compiled from the above):
  - convective clump: about 3-4 days (to months);
  - SEB revival: about 100 days;
  - NTB plume outbreak: about 1-2 months to a new belt;
  - GRS oscillation: 90 days;
  - GRS rotation: about 6 days;
  - Jupiter anticyclones of 1,000-6,000 km: 1-3 years;
  - Oval BA colour episodes: about 13 years;
  - polar cyclone oscillations: months to about 1 year;
  - GRS: centuries;
  - Saturn GWS: about 55 days to wrap the planet and months of activity, recurring about every 28-30 years;
  - hexagon: at least 45 years and essentially stationary.
- Aspect ratio: the GRS's width-to-depth ratio is about 16,000 km to about 300-500 km, i.e. 30-50:1, and its visible top is only about 8 km above the deck. In a volumetric render, vortices should be shallow domes and lenses, not towers. Only moist-convective plumes (about 100 km tall; GWS tops 40-50 km above the deck) should stand up.
- Lightning should cluster in belts and at high latitudes, not at the equator (Jupiter). On Saturn it should come in episodic single-storm bursts at 35°S or with a GWS, at 10^3-10^4 flashes per rotation and up to about 10 per second in a GWS.
- Saturn's polar stack: a hexagonal jet with sides of about 14,500 km at about 75-77°, enclosing a polar cyclone with an eye of about 2,000 km. The hexagon's colour is season-dependent (blue in polar night, gold after about 4 years of sunlight). At the south pole there is a cyclone but no hexagon.

### Gaps
- No primary source was fetched for brown barge sizes, or for current (2017-2026) GRS dimensions after 2015. Simon et al. 2018 reported the GRS "growing taller" as it shrinks, but this could not be fetched.
- Growth rates of Jupiter convective plumes in hours were not found. Neither were the GWS head's total energy and exact lifetime (Sayanagi 2013 says about 200 days; unverified here).
- No information on sprites or elves on Saturn.
- The polar cyclones' depth is still open.

## 4. Appearance: true colour, albedo, phase, close-up, rings, aurora, and the view from inside

### Takeaway
Jupiter reflects about half of the sunlight that hits it (Bond albedo 0.503, 2018 revision; geometric albedo about 0.49-0.54). Its true colours are cream zones and brown/orange belts, with a red GRS whose redness changes over decades. Saturn is a paler, more uniform butterscotch, with Rayleigh-blue winter hemispheres. Many published images are colour-enhanced. Inside the atmosphere, the main 1-2 bar deck is a strongly scattering, mostly non-absorbing cloud, and sunlight does reach the deep atmosphere and comes back out. The region under the main deck is therefore an overcast twilight, not black. The colour of that light comes from the chromophore (blue-absorbing) and Rayleigh scattering in H2.

### Cited Findings
- Albedo:
  - Jupiter's Bond albedo is 0.503 ± 0.012 from Cassini (Li et al. 2018), up from the old 0.343 ± 0.032 (Pioneer/Voyager).
  - Jupiter's geometric albedo in the TESS band is 0.489 ± 0.003, with a phase integral of about 1.03.
  - Saturn: Bond 0.342 and visual geometric 0.499 (Wikipedia table; not from Li et al.).
  - Sources: [Li et al. 2018, Nat. Commun.](https://pmc.ncbi.nlm.nih.gov/articles/PMC6137063); [TESS, arXiv 2106.02610](https://arxiv.org/pdf/2106.02610); [Wikipedia, Bond albedo](https://en.wikipedia.org/wiki/Bond_albedo)
- Jupiter emits 1.67 ± 0.09 times the power it absorbs; its internal flux is 5.44 ± 0.43 W/m^2. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Colours:
  - Hubble/OPAL describes the GRS as "cherry red" among cream zones and brown and white belts.
  - Historical GRS colours range from brick-red to pale salmon to white.
  - Oval BA was white, red from 2005/06, and lost its red in 2018.
  - Sources: [NASA 2024](https://science.nasa.gov/missions/hubble/nasas-hubble-watches-jupiters-great-red-spot-behave-like-a-stress-ball/); [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)
- Chromophore placement sets the colours. The red/brown absorber is a thin layer: about 0.2 bar over the GRS (high, so the GRS stays red at the limb and in methane bands) and about 0.6-0.7 bar elsewhere. Inside the main deck the particles are about 0.2 µm. — [Braude et al. 2020](https://arxiv.org/abs/1912.00918); [Irwin et al. 2026 preprint](https://arxiv.org/abs/2607.25542)
- Methane-band and near-IR views (JWST/Hubble): high hazes and clouds look bright and deep clear columns look dark. Tropospheric clouds without overlying haze appear dark in strong methane filters. — [UC Berkeley](https://news.berkeley.edu/2023/10/19/webb-telescope-discovers-intense-jet-stream-in-jupiters-atmosphere/)
- Saturn appears pale yellow. Its northern winter hemisphere was bright blue in 2007, and the hexagon turned from blue to gold in 2012-16. — [Wikipedia, Saturn atmosphere](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn); [Wikipedia, hexagon](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- Saturn's ring-plane crossings come about every 15 years, when the rings briefly vanish edge-on. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Saturn)
- Cassini could image the north polar region in visible light only after the August 2009 equinox (2012-13 close-ups). Before January 2009 the hexagon was seen only in thermal IR. — [JPL 2013](https://www.jpl.nasa.gov/news/nasa-probe-gets-close-up-views-of-large-hurricane-on-saturn/); [Wikipedia, hexagon](https://en.wikipedia.org/wiki/Saturn%27s_hexagon)
- Upper-atmosphere phenomena:
  - Jupiter's sprites and elves at about 260 km above 1 bar last about 1.5 ms and are likely blue or pink.
  - Saturn's auroral "beads" are at about 1,100 km.
  - Sources: [JPL](https://www.jpl.nasa.gov/news/juno-data-indicates-sprites-or-elves-frolic-in-jupiters-atmosphere/); [Northumbria](https://www.northumbria.ac.uk/about-us/news-events/news/jwst-saturn/)
- Light inside the clouds:
  - Galileo probe (hot spot, Sun at about 25° elevation): an NH3 cloud of τ ≈ 1.5-2 above a conservatively scattering NH4SH-type cloud base near 1.35 bar, and clear gas from 0.6 to 10 bar.
  - Irwin 2026: the lower (1-2 bar) cloud particles scatter strongly in the visible, "so sunlight reaches the deep atmosphere and is Rayleigh-scattered back".
  - Sources: [Sromovsky et al. 1998](https://ntrs.nasa.gov/citations/19990040424); [PDS NFR doc](https://pds.nasa.gov/data/gp-j-asi-3-entry-v1.0/gp_0001/DOCUMENT/SSRNFR.ASC); [arXiv 2607.25542](https://arxiv.org/abs/2607.25542)

### Inferences
- **The game's "dark brown sky inside the decks" is probably too dark and too uniform.** A conservative scatterer of optical depth τ with forward-scattering particles (asymmetry g of about 0.8 is typical for 10-µm particles) passes a diffuse fraction of roughly 1/(1 + 0.75 τ (1 - g)). That is about 40% at τ = 10 and about 25% at τ = 20. This is a standard two-stream estimate, not a sourced measurement.
- Suggested light under each deck:
  - **Under the thin NH3 veil (about 0.6 bar):** nearly full daylight, slightly diffused, with a white-cream overcast overhead.
  - **Under the main 1-2 bar deck:** a bright-to-dim overcast of perhaps 10-40% of incident light, tinted warm yellow-orange-tan because the chromophore inside it absorbs blue. The clear H2 gas between decks adds a bluish Rayleigh fill at long sightlines. Dark brown applies only where belts' absorbing chromophore is concentrated or the deck is very thick.
  - **Between the main deck and the water deck (2-5 bar):** clear gas, with visibility of tens of km in hot spots (Galileo saw no water cloud to 10 bar). The water deck below appears as a lit floor of convective towers.
  - **Under the water deck (more than about 7 bar):** genuinely dim, falling toward dark with depth. Lightning becomes the main light source at night or under thick storms.
- **Saturn inside:** the same structure 2-3× deeper in pressure, with more overlying haze, so the light is dimmer and more uniformly butterscotch at each deck.
- **From orbit:**
  - Jupiter's limb should brighten in methane bands, where the stratospheric and polar hazes are high, and darken in the visible.
  - The GRS keeps its red to the limb because its chromophore is high (about 0.2 bar).
  - Polar regions above about 45-60° look greyer and hazier; Juno images show more chaotic, filamentary, cyclone-studded poles.
  - Saturn's ring shadows sweep in latitude with season (their absence near ring-plane crossing, every about 15 years, is a sourced anchor). Under the ring shadow the cloud tops cool and haze may differ (unsourced).

### Gaps
- Juno perijove altitudes and JunoCam resolution: no fetched source (commonly quoted as a few thousand km altitude, giving a few km per pixel; unverified here).
- No sourced numbers for brightness vs phase angle (phase curves), limb darkening coefficients, or Saturn's ring-shadow geometry and ring-shine on the cloud tops.
- No sourced auroral emission brightness or colours for Jupiter (H3+ in IR; H2 UV; visible aurora from Juno/Galileo).
- No measured light levels below 1-2 bar as fractions of top-of-atmosphere sunlight. The Galileo NFR full paper would give net solar flux vs pressure, but the abstract could not be retrieved.
- No source on true-colour vs enhanced processing conventions (e.g., the JunoCam vs Hubble OPAL colour-calibration notes).

## 5. What sets band count, jet widths and storm sizes, and how they scale

### Takeaway
Jet spacing tracks the Rhines scale L_β ≈ π(2U/β)^½, with β = 2Ω cos φ / a; it is about 10,000 km on Jupiter and Saturn. Vortex sizes cluster near the Rossby deformation radius L_d = NH/f (about 2,000 km). The number of bands goes roughly as Ω^½ (more for faster rotation, fewer for faster winds). A factor of 4 in rotation changes jet width by about a factor of 2 at constant wind. Compressibility (density scale height) modifies the Rhines length in deep models.

### Cited Findings
- On Jupiter and Saturn the deformation radius and Rhines length are about 2,000 km and about 10,000 km respectively, both much smaller than the planetary radius. Vortices often have sizes near the deformation radius. Prefactor conventions vary (some include 2π). — [Showman et al. review, arXiv 0710.2930](https://arxiv.org/pdf/0710.2930) (attribution per search excerpt)
- The number of bands scales roughly as Ω^½. Fast rotators have many narrow jets and slow rotators few broad ones. At fixed Ω, slower winds give more bands. Hot-Jupiter simulations forced at small scales give only 1-3 broad jets. — [Showman, Cho & Menou 2010, arXiv 0911.3170](https://arxiv.org/pdf/0911.3170)
- In an idealised GCM (Chemke & Kaspi 2015), "for each latitude, through all rotation rates, the jet spacing scales with the Rhines scale." — [Chemke & Kaspi 2015](https://www.weizmann.ac.il/EPS/kaspi/sites/EPS.kaspi/files/publications/Chemke-Kaspi-2015b.pdf)
- Rhines scaling predicts that a factor-of-4 change in rotation at constant wind speed changes jet width by a factor of 2. Simulated sensitivity can be weaker when the forcing scale is fixed. — [Tan & Showman, arXiv 2001.06269](https://arxiv.org/pdf/2001.06269)
- In deep compressible convection, several alternating jets form per hemisphere inside the tangent cylinder. Their widths follow a compressional Rhines length that depends on Ω, the mean inverse density scale height and the jet speed, in relatively good agreement with Jupiter and Saturn cloud tracking. — [Verhoeven & Stellmach, arXiv 1402.3679](https://ar5iv.arxiv.org/html/1402.3679); [arXiv 1404.6940](https://pdf.arxiv.org/pdf/1404.6940)
- The original Rhines derivation assumes an effectively infinite L_d (barotropic). A small L_d can suppress the upscale energy transfer that builds jets. — [search excerpt; Saturn GCM, arXiv 1811.01250](https://arxiv.org/pdf/1811.01250)
- A Saturn GCM found the Rhines scale correlates better with eastward-jet width than with spacing. Saturn's rotation uncertainty matters: a 1% change in rotation rate changes inferred equatorial winds by about 20%. — [arXiv 1811.01250](https://arxiv.org/pdf/1811.01250) (per search excerpt)
- Jupiter's vortex statistics: none within 10° of the equator, and anticyclones over 90% of vortices above 2,000 km. — [Wikipedia](https://en.wikipedia.org/wiki/Atmosphere_of_Jupiter)

### Inferences
These are calculations using standard planetary constants. They are not sourced measurements.
- **β values:**
  - Jupiter (a ≈ 71,500 km, Ω ≈ 1.76×10^-4 s^-1): β = 2Ω cos φ / a ≈ 4.9×10^-12 cos φ m^-1 s^-1.
  - Saturn (a ≈ 60,300 km, Ω ≈ 1.65×10^-4 s^-1): β ≈ 5.5×10^-12 cos φ m^-1 s^-1.
  - The two are nearly equal, so **Saturn's broader bands come mainly from its faster winds** (U is 2-4× larger).
- **Rhines length, L_β = π(2U/β)^½:**
  - Jupiter at 30° with U = 30 m/s gives about 12,000 km.
  - Saturn at 30° with U = 100 m/s gives about 20,000 km.
  - Both are consistent with the about 10,000 km review figure, within the convention spread.
- **Band count over a hemisphere** (meridional arc πa/2 divided by L_β) scales as N ∝ (2Ωa cos φ / U)^½. Doubling the rotation rate or the radius gives about 1.4× more bands; quadrupling the wind speed gives half as many. Equatorial superrotation and the polar breakdown into vortices (beyond about 60-65° on Jupiter, where β is small and L_β exceeds the polar cap) bound the banded zone.
- **Vortex sizes:** L_d = NH/f with f = 2Ω sin φ.
  - Faster rotation means smaller vortices.
  - A warmer or lower-gravity planet has a larger scale height H = RT/(μg), so larger L_d and larger vortices.
  - Stronger stratification N means larger vortices.
  - Jupiter's L_d of about 2,000 km sets white ovals (1,000-6,000 km) and the GRS at several L_d.
  - The GRS's aspect ratio is set by being bounded by adjacent jets. It "over-fills" its band (2024) and is shrinking toward the band width, which supports a rule that large-vortex size is capped by the local jet spacing L_β.
  - Polar cyclones (radii 4,000-7,000 km at 84°) form a crystal where β is small.
- **Mapping to the game:**
  - Band count is about (2Ωa cos φ / U)^½ scaled to Jupiter's dozen bands within ±50°.
  - Oval and storm sizes are about 0.5-3 L_d, where L_d ∝ T/(μ g Ω sin φ) × (N-dependent factor).
  - Cap the largest anticyclone at about one band width.
  - No vortices within about 10° of the equator.
  - Hotter giants have deeper cloud decks (condensation moves to higher pressure as T rises at a given P). A very hot giant would lose the NH3 and NH4SH decks entirely, leaving deeper water or none, and could keep only photochemical haze.

### Gaps
- Latitude-dependent L_d profiles for Jupiter and Saturn were not retrieved (they are typically quoted as about 1,000-3,000 km, varying with latitude). Exact jet counts (e.g. about 15 eastward jets per hemisphere on Jupiter from Juno) were not sourced.
- No sourced scaling laws were found for how cloud-deck pressure shifts with effective temperature for giants of different Teq (Sudarsky-type classes); these belong to an exoplanet-cloud literature not searched here.
- No source was found linking storm-outbreak frequency (GWS every about 30 years, SEB every 3-15 years) to planetary parameters. The about-1-Saturn-year GWS period suggests seasonal forcing combined with a slow build-up of convective inhibition (CAPE storage), but this is unsourced here.
