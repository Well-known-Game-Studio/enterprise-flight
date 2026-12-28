// Object-space panel layout. Basis vectors point along ship axes in mesh space.
// One unit is the primary hull radius, independent of imported mesh scales.
float3 d = (P - PlateOrigin) / max(PlateRadius, 0.001);
float3 q = float3(dot(d,PlateForward), dot(d,PlateSide), dot(d,PlateUp));
float2 xy = q.xy;
float r = length(xy);
float sectors = max(8., 4.*round(PlateSectors*0.25));
float rings = max(2., PlateCourses);
float pixel = max(length(ddx(q)), length(ddy(q)));
float3 normal = abs(cross(ddx(q),ddy(q)));
normal *= rsqrt(max(1.e-18,dot(normal,normal)));
float disc = (1.-smoothstep(.98,1.015,r))*(1.-smoothstep(.24,.35,abs(q.z)));
float face = disc*smoothstep(.30,.83,normal.z)*saturate(PlateRadial);
// Use separate planar and polar evaluations so edges never interpolate UVs.
// Keep the wrap integral and hash opposite sides of the seam consistently.
float2 planar = normal.y > max(normal.x, normal.z) ? q.xz :
                normal.x > normal.z ? q.yz : q.xy;
float turn = atan2(xy.y,xy.x+0.000001)*0.159154943+0.5;
float2 polar = float2(turn*sectors,r*rings);
float response = 0.;
float joint = 0.;
[unroll] for (int passIndex=0; passIndex<2; ++passIndex)
{
    float2 uv = passIndex==0 ? planar*rings*float2(.74,1.24) : polar;
    float weight = passIndex==0 ? (1.-face) : face*smoothstep(.085,.18,r);
    float detail = pixel*(passIndex==0 ? rings*1.24 : max(rings, sectors*.159155/max(.10,r)));
    float visibility = 1.-smoothstep(.25,.80,detail);
    float course = floor(uv.y);
    float v = frac(uv.y);
    uv.x += .5*frac(.5*course)*2.0 + PlateShear*(v-.5);
    float2 cell = floor(uv);
    if (passIndex==1) cell.x -= sectors*floor(cell.x/sectors);
    float2 f = frac(uv);
    float2 key = cell+float2(PlateSeed,PlateSeed*.37);
    float3 h = frac(key.xyx*float3(.1031,.1030,.0973));
    h += dot(h,h.yzx+33.33);
    float noise = frac((h.x+h.y)*h.z);
    float flip = frac(.5*(cell.x+cell.y))>.25 ? 1. : -1.;
    float u = abs(2.*f.x-1.);
    float aa = max(.014,.52*detail);
    float motif;
    if (PlateStyle < .5)
    {
        // Stepped interlocking keys alternate orientation on the next course.
        float t = flip>0. ? v : 1.-v;
        float width = .26+.47*smoothstep(.23-aa,.23+aa,t)
                         -.29*smoothstep(.56-aa,.56+aa,t)
                         +.45*smoothstep(.81-aa,.81+aa,t);
        motif = 1.-smoothstep(width-aa,width+aa,u);
    }
    else if (PlateStyle < 1.5)
    {
        float ridge = abs(v-.20-u*.54);
        motif = 1.-smoothstep(.17-aa,.17+aa,ridge);
    }
    else
    {
        float arc = length(float2(u*.84,v-.83));
        motif = 1.-smoothstep(.69-aa,.69+aa,arc);
    }
    float2 edges = min(f,1.-f);
    float gap = 1.-smoothstep(0.,aa+.012,min(edges.x,edges.y));
    float fine = 1.-smoothstep(.08,.28,detail);
    float mask = weight*visibility;
    response += mask*(.44*flip + .40*(noise-.5) + .81*(motif-.50)*fine);
    joint += mask*gap*fine;
}
// Preserve dark markings and colored optical assemblies.
float lightness = dot(Original.rgb,float3(.2126,.7152,.0722));
float chroma = max(Original.r,max(Original.g,Original.b))-min(Original.r,min(Original.g,Original.b));
float amount = PlateStrength*smoothstep(.055,.28,lightness)*(1.-smoothstep(.13,.32,chroma));
float3 paint = Original.rgb*(1.+amount*(PlateContrast*response - .12*joint+
                PlatePearl*(PlateTint-1.)*response));
float finish = clamp(Rough.r - PlateGloss*response+.06*joint,.12,.94);
return float4(max(paint,0.),lerp(Rough.r,finish,saturate(amount)));
