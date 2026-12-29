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
float pearl = 0.;
[unroll] for (int passIndex=0; passIndex<2; ++passIndex)
{
    float2 uv = passIndex==0 ? planar*rings*float2(.74,1.24) : polar;
    float weight = passIndex==0 ? (1.-face) : face*smoothstep(.085,.18,r);
    float detail = pixel*(passIndex==0 ? rings*1.24 : max(rings, sectors*.159155/max(.10,r)));
    float visibility = 1.-smoothstep(.25,.80,detail);
    if (PlateStyle < .5)
    {
        // Vary the course pitch and registration slightly. Perturb the whole
        // coordinate field before splitting it into panels to keep shared edges.
        uv.y += .086*sin(uv.y*1.83+.71) + .029*sin(uv.y*2.37+PlateSeed);
        float row = floor(uv.y);
        float rowKey = frac((row+17.)*.618034+PlateSeed*.113);
        float count = passIndex==1 ? sectors : 1.;
        if (passIndex==1)
        {
            // Fewer wedges inboard. Each course still closes at the seam.
            count = max(8.,4.*round(.25*sectors*lerp(.48,1.,saturate((row+.5)/rings))));
            uv.x = turn*count;
        }
        uv.x += .39*rowKey + PlateShear*(frac(uv.y)-.5);
        uv.x += .048*sin(6.2831853*(passIndex==1 ? turn*7. : uv.x*.27)+row);
        float2 cell = floor(uv);
        if (passIndex==1) cell.x -= count*floor(cell.x/count);
        float2 f = frac(uv);
        float2 key = cell+float2(PlateSeed,PlateSeed*.37)+float2(41.,19.)*passIndex;
        float3 h = frac(key.xyx*float3(.1031,.1030,.0973));
        h += dot(h,h.yzx+33.33);
        float3 pick = frac((h.xxy+h.yzz)*h.zyx);
        float aa = max(.012,.53*detail);
        float fine = 1.-smoothstep(.075,.245,detail);

        // Four related masks share the layout lines. Reserve the strongest
        // central keys for a minority of panels, leaving quiet patches between.
        float t = pick.y>.61 ? 1.-f.y : f.y;
        float form = floor(pick.x*4.);
        float stem = form<1. ? .28f : form<2. ? .44f : form<3. ? .22f : .56f;
        float shoulder = form<1. ? .78f : form<2. ? .68f : form<3. ? .84f : .32f;
        float toe = form<1. ? .46f : form<2. ? .19f : form<3. ? .52f : .73f;
        float width = lerp(stem,shoulder,smoothstep(.24-aa,.24+aa,t));
        width = lerp(width,toe,smoothstep(.56-aa,.56+aa,t));
        width = lerp(width,form<2. ? .86 : stem,smoothstep(.82-aa,.82+aa,t));
        float x = abs(2.*f.x-1.+(pick.z-.5)*.18);
        float primary = .5-smoothstep(width-aa,width+aa,x);
        float coverage = smoothstep(.12,.88,pick.z);
        float signPaint = pick.y<.27 ? -1. : 1.;

        // Offset secondary islands on an unequal grid. The ventral face
        // carries more of these small masks than the top of the saucer.
        float2 tile = floor(f*float2(5.,4.));
        float3 b = frac((tile.xyx+key.yxy*3.17)*float3(.187,.391,.218));
        b += dot(b,b.yzx+19.19);
        float patch = frac((b.x+b.z)*b.y);
        float density = (q.z<0. ? .37 : .19)*(.48+pick.x);
        float islands = step(1.-density,patch)-density;
        float micro = 1.-smoothstep(.035,.115,detail);
        float mask = weight*visibility;
        float panel = (pick.y-.5)*.29 + coverage*signPaint*primary*.94*fine;
        response += mask*(panel+.34*islands*micro);
        pearl += mask*(panel*(pick.x<.24 ? -.74 : 1.)-.44*islands*micro);
        float2 edges = min(f,1.-f);
        joint += mask*.34*(1.-smoothstep(0.,aa+.009,min(edges.x,edges.y)))*fine;
        continue;
    }
    // Warbird plates. Curve the courses along the shells, then vary their
    // pitch and registration per row. Shared edges stay continuous within a row.
    if (PlateStyle > 3.5)
    {
        uv.y += .36*sin(uv.x*.27+PlateSeed*.15) + .09*sin(uv.y*1.7);
        float rank = floor(uv.y);
        float v = frac(uv.y);
        float2 code = frac(float2(rank,rank+PlateSeed)*float2(.1031,.13787));
        code = frac((code+.31)*(code.yx+12.71)*7.5);
        uv.x = uv.x*(.61+.58*code.x)+code.y+PlateShear*(v-.5);
        float2 f = frac(uv);
        float3 h = frac((floor(uv).xyx+PlateSeed)*float3(.1031,.1030,.0973));
        h += dot(h,h.yzx+33.33);
        float2 value = frac((h.xx+h.yz)*h.zy);
        float aa = max(.012,.59*detail);
        float arc = v-.23-.49*abs(2.*f.x-1.)*abs(2.*f.x-1.);
        float lip = 1.-smoothstep(.025,.025+aa,abs(arc));
        float edge = min(min(f.x,1.-f.x),min(v,1.-v));
        float seam = 1.-smoothstep(.006,.006+aa,edge);
        float mask = weight*visibility;
        float fine = 1.-smoothstep(.07,.31,detail);
        response += mask*((value.x-.5)*1.16 + (code.y-.5)*.21 +
            fine*(.27*(step(0.,arc)-.5) + .15*step(.82,value.y)*step(.61,f.x)));
        joint += mask*fine*(.71*seam+.54*lip);
        continue;
    }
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
    if (PlateStyle < 1.5 || PlateStyle > 2.5)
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
                PlatePearl*(PlateTint-1.)*(PlateStyle<.5 ? pearl : response)));
float finish = clamp(Rough.r - PlateGloss*(PlateStyle<.5 ? .71 : 1.)*response+.06*joint,.12,.94);
// Styles 3 and 4 add surface wear. Work in local coordinates
// so the stains travel with the ship. Fade each frequency before it aliases.
if (PlateStyle > 2.5 && PlateStrength > .001)
{
    float weather = 0.;
    [unroll] for (int octave=0; octave<3; ++octave)
    {
        float freq = octave==0 ? 5.f : octave==1 ? 22.f : 86.f;
        float2 pos = planar * float2(.54,1.) * freq + PlateSeed*.23;
        float2 base = floor(pos);
        float2 blend = frac(pos);
        blend = blend*blend*(3.-2.*blend);
        float4 n = dot(base,float2(1.,157.)) + float4(0.,1.,157.,158.);
        n = frac(n*.1031);
        n = frac(n*(n+33.33)*(n+n));
        float2 row = lerp(n.xz,n.yw,blend.x);
        float fade = 1.-smoothstep(.14,.52,pixel*freq);
        weather += (lerp(row.x,row.y,blend.y)-.5)*fade*(octave==0 ? .68 : .42);
    }
    float soot = smoothstep(.55,1.47,-q.x)*smoothstep(.04,.36,weather+.19);
    float wear = saturate(PlateStrength);
    if (PlateStyle > 3.5)
    {
        // Dark deposits follow plate joints. Oxidation breaks up the green
        // in broad patches, strongest aft and on the outboard drives.
        float exposure = saturate(.42+.38*smoothstep(.3,1.5,-q.x)+.27*smoothstep(.7,1.,abs(q.y)));
        float tarnish = smoothstep(.01,.4,weather)*exposure;
        paint *= 1.+wear*(weather*.36-soot*.15-joint*.18+tarnish*float3(.23,-.08,-.19));
        finish = clamp(finish+wear*(.12*tarnish+.08*joint),.15,.94);
    }
    else { paint *= 1.+wear*(weather*.43-soot*float3(.21,.24,.26)-joint*.11); }
    finish = clamp(finish+wear*(.14*weather+.13*soot),.15,.94);
}
return float4(max(paint,0.),lerp(Rough.r,finish,saturate(amount)));
