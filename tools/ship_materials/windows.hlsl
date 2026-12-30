float3 Pp = MeshRelLoc + MeshScale * (AxisX * P.x + AxisY * P.y + AxisZ * P.z);
float3 Nn = normalize(AxisX * N.x + AxisY * N.y + AxisZ * N.z);
float sideHull = 1.0 - smoothstep(0.72, 0.92, abs(Nn.z));            // side-facing plating
float sideRim = 1.0 - smoothstep(0.90, 0.985, abs(Nn.z));            // a saucer rim is a bevel: only the flat plates are excluded
float3 d = Pp - SaucerCenter;
float r = length(d.xy);
float inS = SaucerRadius > 0.0 ? (1.0 - smoothstep(SaucerRadius, SaucerRadius * 1.08, r)) * (1.0 - smoothstep(SaucerThickness * 1.1, SaucerThickness * 1.3, abs(d.z))) : 0.0;
// The engineering hull can sit entirely below z=0. Keep edge fades
// ordered even when the top limit is negative.
float fadeZ = clamp((HullMaxZ-HullMinZ)*.045, 1., 75.);
float inH = (1. - smoothstep(HullMaxY*.9, max(1.,HullMaxY), abs(Pp.y))) *
             (1. - smoothstep(HullMaxZ-fadeZ, HullMaxZ, Pp.z)) *
             smoothstep(HullMinZ,HullMinZ+fadeZ,Pp.z) * step(HullMinX,Pp.x) * step(Pp.x,HullMaxX);
// The player overlay also spans the dorsal machinery and swept struts.
// Limit the engineering projection to broadside plating and keep the
// aft shoulder above the occupied decks clear of both light and glass.
// Generated vessels have separate material slots for structural pieces.
if (BridgeRadius > 0.)
{
    float aft = 1. - step(-.12 * SaucerRadius, Pp.x);
    // Cut between two deck rows so the remaining pane is never sliced.
    float aboveShoulder = step(-3. * Deck, Pp.z);
    inH *= (1. - aft * aboveShoulder) * step(.60, abs(Nn.y)) * step(.30 * HullMaxY, abs(Pp.y));
    inS *= step(.92 * SaucerRadius, r);
}
// Bridge module: a ring of small panes round the superstructure at the saucer's centre (BridgeRadius 0 = none).
float inBr = step(1.0, BridgeRadius) * (1.0 - smoothstep(BridgeRadius, BridgeRadius * 1.06, r)) * step(BridgeMinZ, Pp.z) * step(Pp.z, BridgeMaxZ);
inS *= 1.0 - inBr;
// Annulus zones about the vessel's own axis: RingA/B = (centre z, major radius, half width), RingAH/BH = half
// height. Major 0 is a vertical cylinder (a shaft, a column, a pod cluster); width 0 switches the zone off.
float rr = length(Pp.xy);
float inR1 = RingA.z > 0.0 ? (1.0 - smoothstep(RingA.z, RingA.z * 1.1, abs(rr - RingA.y))) * (1.0 - smoothstep(RingAH, RingAH * 1.1, abs(Pp.z - RingA.x))) : 0.0;
float inR2 = RingB.z > 0.0 ? (1.0 - smoothstep(RingB.z, RingB.z * 1.1, abs(rr - RingB.y))) * (1.0 - smoothstep(RingBH, RingBH * 1.1, abs(Pp.z - RingB.x))) : 0.0;
float inRing = saturate(inR1 + inR2) * (1.0 - saturate(inS + inBr));
float zone = saturate(inS + inH + inBr + inRing);
// Keep-out boxes (pawn space): the deflector housing and dish, and the torpedo bay. A box with Min > Max is off.
float inA = all(Pp > ExcludeAMin) && all(Pp < ExcludeAMax) ? 1.0 : 0.0;
float inB = all(Pp > ExcludeBMin) && all(Pp < ExcludeBMax) ? 1.0 : 0.0;
zone *= (1.0 - inA) * (1.0 - inB);
float side = max(max(sideHull * inH, sideRim * inS), max(sideHull * inBr, sideHull * inRing));
// On the refit overlay, keep the name and registry strips either side
// of the docking ports clear. Use a margin of one full pane at the ends.
if (BridgeRadius > 0. && inS > 0. && abs(d.x) < .425 * SaucerRadius
    && abs(d.y) > .67 * SaucerRadius && abs(d.z) < .82 * Deck)
{
    zone = 0.;
}
// Select the projection before numbering cabins. Blending metres of arc into
// longitudinal positions at the edge of a zone used to produce streaks.
float radial = step(.001, inS + inBr);
float ring = step(.001, inRing);
float2 axis = lerp(d.xy, Pp.xy, ring);
float radius = lerp(lerp(SaucerRadius, BridgeRadius, inBr), max(rr, 1.), ring);
float pitch = max(1., Pitch * lerp(lerp(1., .65, radial), .45, inBr));
float count = max(1., floor(6.2831853 * radius / pitch + .5));
float angle = atan2(axis.y, abs(axis.x)+abs(axis.y) > .001 ? axis.x : .001);
float cu = lerp(Pp.x / pitch, (angle / 6.2831853 + .5) * count, max(radial,ring));
// Bridge glazing has its own narrow band. Deck zero on a ship uses the
// same datum as the deck planes in HullBreach.cpp.
float cz = lerp(Pp.z / max(Deck,1.), (Pp.z - BridgeMinZ) / max(1.,BridgeMaxZ-BridgeMinZ), inBr);
float2 uv = float2(cu,cz);
float2 cell = floor(uv);
float2 offset = frac(uv)-.5;
// Reject the entire opening at a zone boundary, including its reveal.
// Clipping a lit pane by the hull cutoff would leave a narrow bright slit.
float heightAtCentre = (cell.y + .5) * Deck;
float margin = Deck * PaneH;
float complete = step(HullMinZ+margin, heightAtCentre) * step(heightAtCentre,HullMaxZ-margin);
zone *= lerp(complete, 1., max(radial,ring));
float h = frac(sin(dot(cell, float2(12.9898,78.233))) * 43758.5453);
// Each cabin changes shifts at a different time. Interpolate the two
// occupancy decisions over several seconds to avoid simultaneous pops.
float shift = T / max(Period, 15.) + h * 7.;
float epoch = floor(shift);
float key = frac(sin(dot(cell+11.,float2(26.651,61.137))) * 24634.6345);
float threshold = lerp(OnFraction, .85, inBr);
float2 occupied = 1. - step(threshold,frac(key + float2(epoch,epoch+1.) * .381966));
float lit = lerp(occupied.x,occupied.y,smoothstep(.84,1.,frac(shift)));

// Rounded port, recessed reveal, shaded header and sill. Fade fine details
// before the frame falls below one pixel. Avoid a derivative seam at atan2.
float2 aa = max(.001, min(.49, fwidth(uv)));
float2 size = max(.001, .5 * float2(PaneW * lerp(.79,1.22,h), PaneH));
size.y *= lerp(1.35,1.,step(.28,PaneH));
float2 local = offset / size;
float2 q = abs(local) - .64;
float dist = length(max(q,0.)) + min(max(q.x,q.y),0.) - .36;
float filterWidth = clamp(.48*max(aa.x/size.x,aa.y/size.y),.02,1.5);
float glass = 1. - smoothstep(-filterWidth,filterWidth,dist);
float detail = 1. - smoothstep(.14,.65,filterWidth);
float bevel = 1.-smoothstep(.03,.22,abs(dist-.09));
float reveal = smoothstep(-.40,-.02,dist);
float divider = (1.-smoothstep(.025,.10,abs(local.x)))*step(.62,h);
float lamp = smoothstep(.16,.49,local.y)*(1.-smoothstep(.58,.76,local.y));
float cabin = (.42 + .29*local.y + .55*lamp) * (1.-.83*reveal) * (1.-.93*divider);
float pane = glass * lerp(.57,max(.065,cabin),detail);
float aperture = side * zone;
float bright = (.46 + .92*key) * (pane + detail * bevel * (.028 + .068*saturate(-local.y)));
// Keep a reflection on the sill when the cabin goes dark.
float dim = .002 * detail * glass * saturate(-local.y);
return float4(aperture * lerp(dim,bright,lit), aperture * glass * lit, h, 0.);
