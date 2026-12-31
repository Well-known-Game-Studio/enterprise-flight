// UV0 carries the panel type on X, and a stable cell index on Y.
// Unmarked engine, equipment and docking emitters keep their authored light.
float2 cell = floor(PanelUV * .5);
float2 q = (PanelUV - 2. * cell - 1.) * 2.;
float2 footprint = fwidth(PanelUV) * 2.;
float aa = clamp(max(footprint.x, footprint.y), .025, .65);
float detail = 1. - smoothstep(.16,.73,aa);
float3 source = GlowColor.rgb * Intensity;
if (cell.x < 1.) return source;
float seed = cell.y + LayoutSeed;
float h = frac(seed*.618034 + .317);
float j = frac(seed*.414214 + .833);
float k = frac(seed*.754878 + .174);
float phase = Clock / max(Cycle,5.) + j;

// Staggered, continuous changes of occupancy. The fade takes several seconds.
float tick = floor(phase);
float chance = saturate(Occupancy + (k-.5)*.18);
float state0 = 1. - step(chance,frac(h+tick*.381966));
float state1 = 1. - step(chance,frac(h+(tick+1.)*.381966));
float occupied = lerp(state0,state1,smoothstep(.93,1.,frac(phase)));
float2 d = abs(q)-.64;
float edge = cell.x > 1.5 ? length(q) : length(max(d,0.))+min(max(d.x,d.y),0.)+.64;
float aperture = 1.-smoothstep(.76-aa,.86+aa,edge);
float inset = 1.-smoothstep(.45,.80,edge);
float trim = 1.-smoothstep(.02,.105,abs(edge-.90));
// A slight cool reflection in the reveal keeps dark windows readable.
float frame = .19 + trim*(.37+.88*saturate(-q.y));
float bar = (1.-smoothstep(.025,.089,abs(q.x+.23-j*.46)))*step(.74,k);
float blind = 1.-smoothstep(.17+.48*h,.22+.48*h,q.y);
float strip = 1.-smoothstep(.04,.15,abs(q.y-.185));
float3 tint = lerp(float3(.89,.96,1.15),float3(1.06,.87,.69),j);
float brightness = (.32+1.27*k*k)*lerp(.71,(.28+.62*inset+.61*strip)*(.21+.79*blind)*(1.-.95*bar),detail);
float3 daylight = source*tint*brightness;
float sheen = 1.-smoothstep(.03,.23,abs(q.y+.17*q.x-.28));
float3 unlit = float3(.17,.39,.62)*(.74+.34*q.y+.95*sheen);
float3 pane = lerp(unlit, daylight, occupied);
float3 close = lerp(float3(.69,.82,1.)*frame, pane, aperture);
return lerp(lerp(unlit,daylight*.8,occupied), close, detail) * saturate(Intensity);
