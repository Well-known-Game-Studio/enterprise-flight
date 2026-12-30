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
float reservoir = smoothstep(.32,.84,fieldA*.69+fieldB*.31);
float spill = cavity*cavity * (.022+reservoir*reservoir*5.4) * (.16+.84*saturate(tint));
return float4(surface, spill+signal*(1.65+reservoir*7.5)+.015*tint);
