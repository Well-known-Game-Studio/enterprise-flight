// Project in hull space so tiny laminations stay attached during turns and
// origin rebases. PanelScale is 400 / length in cm on all vessel slots.
float3 p = P * (PanelScale / 400.);
float3 a = abs(p);
float depth = max(max(a.x,a.y),a.z);
// Project each triangle along its own dominant normal. The outer face
// alone would drag a single texel down the side of every open trench.
float3 axis = abs(cross(ddx(p)*1000.,ddy(p)*1000.));
float2 uv = axis.x >= max(axis.y,axis.z) ? p.yz : (axis.y >= axis.z ? p.zx : p.xy);
float2 footprint = fwidth(uv);
float pixel = max(footprint.x,footprint.y);
// Follow the actual equipment on this side. Use position, not triangle
// normal, so side walls and the machinery floor share the same source.
float3 feed = a.x >= max(a.y,a.z) ? (p.x < 0. ? Feed0.rgb : Feed1.rgb) :
              a.y >= a.z ? (p.y < 0. ? Feed2.rgb : Feed3.rgb) :
                            (p.z < 0. ? Feed4.rgb : Feed5.rgb);
float3 offset = p-feed;
float fieldA = field.sample3(p*9. + 7.);
float fieldB = field.sample3(p*33. + 31.);
float cavity = 1.-smoothstep(.444,.492,depth);
float tint = .48 + .62*fieldA + .46*fieldB;

// Three broken courses of bus bars, vents and modules at different pitches.
// Fade each layer before its gaps become subpixel.
float signal = 0.;
[unroll] for(int i=0; i<3; ++i)
{
    float pitch = i==0 ? 42. : (i==1 ? 128. : 404.);
    float2 coord = ((i==1) ? uv.yx : uv.xy) * float2(pitch*.58,pitch) + 17.13*i;
    coord.x += floor(coord.y)*.38197;
    float2 id = floor(coord);
    float3 h = frac(id.xyx*float3(.1031,.1030,.0973) + i*.49);
    h += dot(h, h.yzx+33.33);
    float3 key = frac((h.xxy+h.yzz)*h.zyx);
    float2 q = abs(frac(coord)-.5);
    if(key.x > .55) q=q.yx;
    float w = clamp(pixel*pitch,.006,.45);
    float fade = 1.-smoothstep(.08,.62,w);
    float d = max(q.x-.46,q.y-(.17+.28*key.y));
    float panel = 1.-smoothstep(-w,w,d);
    float rim = 1.-smoothstep(.01,.05+w,abs(d+.046));
    float ribs = (1.-smoothstep(.04,.17+w,abs(frac(q.x*7.)-.5))) * (1.-smoothstep(.1,.27,q.y));
    float metal = lerp(.48,.66+.75*key.z,panel) + .37*rim - .45*ribs*step(.48,key.y);
    tint *= lerp(1.,metal,fade);
    float diode = max(q.y-.038,q.x-.18);
    signal += step(.91,key.y) * step(.44,key.z) * (1.-smoothstep(-w,w,diode)) * fade;
}
float3 surface = HullColor.rgb * clamp(tint,.09,2.5) * (1.-.63*cavity);
// Short falloff from the equipment, broken pools in the secondary runs.
// Keep the top edges dark even when a bracket passes over a hot feed.
float source = saturate(1.-dot(offset,offset)*86.);
float charge = field.sample3(offset*15. + 13.);
float pool = smoothstep(.48,.82,charge*.74+fieldB*.26);
float spill = cavity*cavity * (.012 + 3.7*source*source + 2.9*pool*pool);
spill *= (.13+.87*saturate(tint)) * (.42+.86*fieldB);
return float4(surface, spill+signal*(.95+pool*6.5+source*3.)+.009*tint);
