"""Regenerate the combat materials with UnrealEditor-Cmd -run=pythonscript -script=<this file>."""
from pathlib import Path
import unreal as ue

ROOT = "/Game/Slonk/Materials"
assets, graph, prop = ue.EditorAssetLibrary, ue.MaterialEditingLibrary, ue.MaterialProperty

# Sample continuous object-space noise. No lat/long seam, texture dependency or per-frame random draws.
NOISE = """
struct Turbulence {
    float sample3(float3 pos) {
        float3 i = floor(pos);
        float3 f = frac(pos);
        f = f*f*(3.-2.*f);
        float4 p = dot(i,float3(1.,57.,113.)) + float4(0.,1.,57.,58.);
        float4 a = frac(p*.1031), b = frac((p+113.)*.1031);
        a *= a+33.33; b *= b+33.33;
        float4 h = lerp(frac(a*(a+a)),frac(b*(b+b)),f.z);
        float2 rowPair = lerp(h.xz,h.yw,f.x);
        return lerp(rowPair.x,rowPair.y,f.y);
    }
    float cloud(float3 pos) {
        return .56*sample3(pos)+.28*sample3(pos.yzx*2.18+7.)+.16*sample3(pos.zxy*5.13+23.);
    }
};
Turbulence field;
"""

# One directional contact and two dispersing wave fronts per active slot.
SHIELD = """
float3 n = normalize(P);
float3 light = 0.;
float halo = 0.;
float width = max(ImpactRadius,1.);
float age[4] = {TimeA,TimeB,TimeC,TimeD};
float3 place[4] = {PointA,PointB,PointC,PointD};
float strength[4] = {PowerA,PowerB,PowerC,PowerD};
float textureK = field.cloud(8.*n);
[unroll] for (int j=0;j<4;j++) {
    float t = (Clock-age[j])/max(.01,ImpactDuration);
    if (t<0. || t>=1. || strength[j]<=0.) continue;
    float d = length(50.*n-place[j])/width;
    halo = max(halo,sqrt(strength[j])*smoothstep(0.,.12,t)*(1.-t)*(1.-t));
    float grain = textureK-.5;
    float ripple = d*(1.+.18*grain) - (1.38*t-.39*t*t);
    float band = exp2(-abs(ripple)*(62.-36.*t));
    float wake = exp2(-abs(ripple+.14)*23.)*(.45+grain);
    float veil = exp2(-3.2*d*d-3.*t)*(1.-smoothstep(.06,.43,ripple));
    float pin = exp2(-d*d*66.-t*14.);
    float striae = .5+.5*cos(124.*ripple+grain*9.);
    light += sqrt(strength[j])*(1.-t)*(1.-t)*
        (ShieldColor*(.22*band+.12*wake+.17*veil*(.70+grain+.23*striae))+
         float3(.76,.91,1.)*(.63*pin+.034*band*striae));
}
float edge = pow(1.-saturate(abs(dot(normalize(Normal),View))),2.7);
return Intensity*(light+halo*ShieldColor*edge*(.011+.009*textureK));
"""

FIRE = """
float3 n = normalize(P);
float t = saturate(Age);
float limb = saturate(abs(dot(normalize(Normal),View)));
float3 flow = n*(2.65+1.3*t)+frac(Seed*.137)*31.;
float warp = field.cloud(flow+.64*t);
float gas = field.cloud(flow*2.18+1.85*warp-float3(.3,-1.,.84)*t);
float fleck = field.sample3(flow*15.+gas*2.);
float plume = .58*warp+.35*gas+.07*fleck;
float shape = plume+.36*limb-.43*t;
float envelope = smoothstep(.24,.54,shape)*smoothstep(.02,.45,limb);
float heat = saturate((shape-.38)*2.);
float3 fuel = lerp(float3(.19,.012,.002),Color*float3(1.,.57,.18),heat);
fuel = lerp(fuel,float3(1.,.91,.66),smoothstep(.72,1.,heat));
return fuel*Intensity*envelope*(.06+heat*heat)*pow(1.-t,1.45);
"""

RING = """
float2 p = UV*2.-1.;
float r = length(p);
float t = saturate(Age);
float w = field.cloud(float3(p*6.,t));
float delta = r-(.08+.86*(1.-(1.-t)*(1.-t)))+.036*(w-.5);
float echo = exp2(-abs(delta+.041)*52.);
float front = exp2(-abs(delta)*(184.-95.*t));
// Sparse jets advance independently of the slower, diffuse pressure front.
float angle = atan2(p.y,p.x)*.15915494+.5;
float arc = angle*53.;
float key = frac((floor(arc)+Seed)*.1031);
key *= key+33.33;
float speed = frac(key*(key+key));
float ray = abs(frac(arc)-.5)*6.28318/53.;
float travel = (.11+1.5*t)*(.24+.92*speed);
float trail = exp2(-abs(r-travel)*(38.+44.*speed));
float streak = trail*exp2(-ray*r*810.)*smoothstep(.23,.41,speed);
float fade = smoothstep(0.,.055,t)*pow(1.-t,2.1)*(1.-smoothstep(.88,.98,r));
return fade*(Color*(front*1.25+echo*.25)*smoothstep(.18,.76,w)+float3(1.,.61,.24)*streak*8.);
"""

SCAR = """
// UE decal U follows local Z. The cut and the aperture run along local Y.
float2 p = UV.yx*2.-1.;
if (Cut > 0.) {
    // Capsule in projector-local units. Cut is the half-length in width units.
    float x = p.x*(1.+Cut);
    float3 sampleP = float3(x*2.8,p.y*4.,Seed);
    float f = field.cloud(sampleP);
    float grit = field.sample3(sampleP*6.);
    float y = p.y+.32*(f-.5)+.074*(grit-.5);
    float d = length(float2(max(0.,abs(x)-Cut),y));
    float groove = 1.-smoothstep(.09,.19,d);
    float lip = exp2(-55.*abs(d-.184-.047*f));
    float ash = field.cloud(float3(x*1.8,p.y*19.,Seed));
    float carbon = 1.-smoothstep(.18,.28+.4*f+.29*ash,d);
    float wash = smoothstep(.015,.26,Coverage);
    float3 glow = float3(1.,.17,.013)*Heat*(.76*lip+.17*groove)*(.18+grit*f*2.7);
    return float4((glow+float3(.32,.19,.085)*lip)*wash,saturate(groove+lip+carbon*(.46+.61*grit))*wash);
}

// The projector leaves room outside the torn metal for downrange ejecta.
float2 axis = length(Drift.xy) > .001 ? normalize(Drift.xy) : float2(1.,0.);
float2 uv = float2(dot(p,axis),dot(p,float2(-axis.y,axis.x)));
float3 q = float3(p*5.6,Seed);
float base = field.cloud(q);
float rough = field.cloud(q*3.7+base);
float grit = field.sample3(q*11.3);
float2 core = p*float2(1.,lerp(2.14,1.23,Blast));
float edge = length(core)+.31*(base-.5)+.19*(rough-.5)+.08*(grit-.5);
float lip = exp2(-abs(edge-.29)*39.);
float inner = 1.-smoothstep(.18,.34,edge);
float dirt = 1.-smoothstep(.18,.67,edge);
// Narrow streaks separate as they leave the wound. Preserve a shorter back-spray.
float reach = lerp(.66,1.03,saturate(length(Drift.xy)*1.55));
float crosswind = uv.y/(.37+abs(uv.x))+.11*(base-.5);
float trails = field.cloud(float3(uv.x*3.,crosswind*17.,Seed));
float ash = smoothstep(.34,.72,trails+.32*(rough-.5));
float plume = (1.-smoothstep(.08,.57,abs(crosswind)))*(1.-smoothstep(.19,reach,uv.x))*smoothstep(-.53,-.13,uv.x);
float soot = dirt*(.28+.86*rough)+plume*(.17+ash*1.42);
float opacity = saturate(inner+soot+lip*.63+.24*(grit-.5)*soot)*(1.-smoothstep(.83,.99,length(p)));
float3 ember = float3(1.,.17,.016)*Heat*(lip+inner*.17+.18*ash*plume)*(.15+rough*1.4);
float3 scaleColor = lerp(float3(.12,.16,.21),float3(.38,.19,.065),rough);
return float4(ember+scaleColor*(lip+.22*grit),opacity*smoothstep(.01,.24,Coverage));
"""


# The cutaway supplies ship-space coordinates in deck pitches. Keep the
# same floor datum through all four layers, even under a rotated burn.
WELL = """
float3 viewDir = normalize(Eye);
float2 slope = -float2(dot(viewDir,Across.xyz),dot(viewDir,Rise.xyz))/max(.45,-viewDir.x);
// Aperture RG is the position in the tear, independent of the deck UV.
// Erode all four layers around the same off-centre path through the hull.
float2 local = (Aperture.rg-.5)*3.;
float2 center = float2(frac(Seed*.43),frac(Seed*.79))*.32-.16;
float erosion = field.cloud(float3(local*3.6,Seed*.21));
float radial = length(local-center)+.52*(erosion-.5);
float2 back = UV+2.35*slope;
float flare = field.cloud(float3(back*1.44,Seed));
float cables = exp2(-44.*abs(frac(back.x*3.4+flare)-.5));
float3 interior = float3(.019,.027,.046)+float3(1.,.16,.013)*
    (.08+.65*cables+Collapse*2.2*smoothstep(.54,.83,flare))*flare;
[unroll] for(int i=4;i>=1;--i) {
    float z = (i-1)*.56+.042;
    float2 q = UV+z*slope;
    float bay = field.sample3(float3(floor(q.y),Seed*.17,i));
    // Warp the wall divisions independently on each deck. Floor planes
    // stay fixed while neighbouring rooms can span several frame bays.
    float along = q.x*(.75+.15*i+.7*bay)+.29*i+bay;
    along += .61*field.sample3(float3(along*.85,floor(q.y),Seed+i));
    float2 row = float2(along,q.y);
    float2 tile = frac(row);
    float cell = field.sample3(float3(floor(row),Seed+i));
    float buckling = field.sample3(float3(q*float2(4.2,2.3),Seed+i));
    float grit = field.sample3(float3(q*22.,Seed+i));
    float shear = field.sample3(float3(q*float2(1.61,1.27),Seed*.493+.16*i));
    float intact = smoothstep(.26,.45,shear+.21*(grit-.5)+.44*(buckling-.5));
    float y = abs(tile.y-.5);
    float x = abs(tile.x-.5);
    float wall = smoothstep(.44-.037*i,.52-.037*i,cell)*intact;
    float beam = smoothstep(.412,.436,y);
    float post = smoothstep(.431,.48,x)*step(.37,cell);
    float brace = (1.-smoothstep(.016,.033,abs(tile.x-lerp(tile.y,1.-tile.y,step(.5,cell)))))*
        step(.18,cell)*step(cell,.41);
    float rib = max(beam,post)*smoothstep(.18,.39,shear+.18*(grit-.5));
    // Drop contiguous sections of floor and intervening bulkheads.
    float front = .83*Collapse-.145-.087*(i-1);
    float keep = smoothstep(front-.046,front+.046,radial+.19*(buckling-.5)+.12*(cell-.5));
    float metal = max(max(wall,brace),rib)*keep;
    float flange = exp2(-78.*abs(y-.445))*beam;
    float panel = 1.-smoothstep(.44,.49,max(x,y));
    float hatch = (1.-smoothstep(.22,.264,x))*(1.-smoothstep(.25,.286,y));
    float3 steel = float3(.5,.62,.72)*(.26+.72*cell)*(.21+.7*panel+1.58*flange);
    float lamps = exp2(-abs(tile.y-.931)*61.)*(1.-smoothstep(.14,.38,x));
    float3 lamp = lerp(float3(.53,.84,1.),float3(1.,.15,.012),step(.68,cell));
    float3 fitting = float3(0.,0.,0.);
    if (cell>.78) {
        // Bunched copper service conduits.
        float pipe = abs(frac(tile.x*5.+.08*tile.y)-.5);
        steel = lerp(steel,float3(.73,.39,.22)*(.24+exp2(-13.*pipe)),panel);
        fitting = float3(1.7,.41,.08)*step(.85,tile.x)*step(.77,tile.y);
    } else if (cell>.53) {
        // Equipment cabinets with interrupted strips of status lamps.
        float rack = exp2(-19.*abs(frac(tile.y*6.)-.5));
        steel *= .35+.76*rack;
        fitting = lamp*(rack*3.6)*step(.55,grit)*step(.35,tile.x)*step(tile.x,.83);
    } else {
        steel *= 1.-.90*hatch;
    }
    float edge = 4.*intact*(1.-intact)*wall;
    float3 fixture = (fitting+lamp*lamps*9.*step(.32,cell))*smoothstep(.2,.46,buckling);
    float3 layer = steel*(.32+.76*buckling+.42*grit)+fixture+edge*float3(.68,.42,.24);
    layer += float3(1.,.18,.021)*(1.-keep)*Collapse*3.7;
    interior = lerp(interior,layer*(1.23-.245*i),metal);
}
return interior;
"""

# Only plate tops have UVs in the packed sheet range. Each separate sheet
# receives its own heat stain, brushed grain, scuffs and worn perimeter.
WEAR = """
if (UV.x < 4.) return Tint.rgb;
float id = floor(UV.x);
float2 st = float2(frac(UV.x),UV.y);
float2 edge = min(st,1.-st);
float seam = min(edge.x,edge.y);
float soot = field.cloud(float3(st*3.4,id));
float grain = field.sample3(float3(st*float2(9.,94.),id));
float chips = field.sample3(float3(st*57.,id));
float rubbed = (1.-smoothstep(.002,.023,seam))*smoothstep(.25,.68,chips+.19*grain);
float shadow = exp2(-10.*seam)*(.36+.64*soot);
float heat = smoothstep(.39,.77,soot+shadow*.27);
float scratch = smoothstep(.81,.96,grain)*smoothstep(.36,.66,chips);
float3 oxide = lerp(float3(.048,.059,.084),float3(.23,.113,.059),smoothstep(.43,.75,soot));
float3 paint = Tint.rgb*(.74+.27*grain+.37*chips);
paint = lerp(paint,oxide,.61*heat);
paint *= 1.-.83*shadow;
return lerp(paint,float3(.71,.67,.58),saturate(.81*rubbed+.55*scratch));
"""


# Integrate a finite plume inside a single proxy box. Material-local advection
# keeps the jet anchored during acceleration, rotation and world rebasing.
VENT = """
float3 o = float3(P.yz,-P.x)*.02+float3(0.,0.,1.);
float3 d = normalize(float3(-Eye.yz,Eye.x));
float3 dirSign = 2.*step(0.,d)-1.;
float3 exitPlane = float3(0.,0.,1.) + dirSign;
float3 distance3 = (exitPlane-o)*dirSign/max(abs(d),.0001);
float stride = min(distance3.x,min(distance3.y,distance3.z)) / 16.;
float sum = 0.;
float gate = smoothstep(.08,.44,Age)*(1.-smoothstep(1.25,5.3,Age));
[unroll] for(int i=0;i<16;i++){
    float3 q = o + d*stride*(float(i)+.5);
    float h = saturate(.5*q.z);
    float2 axis = q.xy - float2(-.21,.14) - float2(.38,-.22)*h;
    float3 wind = float3(q.xy*5.1, (q.z-1.95*Age)*2.9+Seed);
    float noiseK = field.sample3(wind);
    float swirl = field.sample3(wind*2.29+noiseK*1.65);
    float2 shift = (float2(noiseK,swirl)-.5)*(.12+.31*h);
    float w = .059+.31*h;
    float r = length(axis+shift)/w;
    float second = length(q.xy - float2(.13,-.07) - float2(-.39,-.34)*h + shift*.63)/(.036+.15*h);
    float fade = (1.-smoothstep(.42,.95,h))*smoothstep(0.,.053,h);
    float life = saturate((Age*.94-h)*8.)*(1.-smoothstep(.78,.985,max(abs(q.x),abs(q.y))));
    float density = exp2(-r*r*1.65)+.63*exp2(-second*second*1.86);
    sum += density * (.12+1.6*swirl*noiseK)*fade*life/(.12+h);
}
return float3(.46,.75,1.)*gate*sum*stride*18.0;
"""

# Ribbon UV.y runs across the arc. UV.x carries an independent phase per strand.
ARC = """
float branch = floor(UV.x);
float along = frac(UV.x);
float t = Age + branch*.39 + frac(Seed*.271)*.31;
float beat = floor(t*3.3);
float a = frac(t*3.3);
float jitter = field.sample3(float3(beat,branch,Seed));
float pulse = (1.-smoothstep(.13,.36,a))*(.1+step(.32,jitter));
float power = smoothstep(.18,.51,Age)*(1.-smoothstep(2.15,5.3,Age));
float gap = abs(UV.y+.22*sin(47.*along+beat*9.));
float core = exp2(-gap*18.);
float halo = exp2(-gap*4.1);
return power*pulse*(core*float3(24.,39.,52.)+halo*float3(1.75,4.25,10.2));
"""


# A white-hot core fading through blue filaments. A second material puts the
# double front in the plane of the ship, so its inclination changes with view.
CONTAINMENT = """
float t = saturate(Age);
float3 n = normalize(P);
float rim = abs(dot(normalize(Normal),View));
float3 coord = n*3.3+float3(Seed,.8*t,1.6*t);
float a = field.cloud(coord);
float b = field.cloud(coord*2.65+3.*a-t*1.4);
float c = field.sample3(coord*17.+b*2.);
float spark = pow(saturate(1.-abs(a+.41*b-.71)*8.),3.);
float gas = .55*a+.34*b+.11*c;
float front = smoothstep(.16,.70,rim)*smoothstep(.21,.54,gas+.29*rim-.48*t);
float heat = saturate((gas-.35)*2.2+.63*rim-1.35*t);
float3 edge = lerp(float3(.24,.036,.85),Color,saturate(.31+b));
float3 hot = lerp(edge,float3(.91,1.,1.),heat*heat);
float pulse = exp2(-t*16.)+.41*exp2(-abs(t-.19)*39.);
return Intensity*front*pow(1.-t,1.8)*hot*(.036+spark*.24+pulse*1.65);
"""

SUBSPACE = """
float2 p = UV*2.-1.;
float r = length(p);
float t = saturate(Age);
float front = .04+.91*(1.-pow(1.-t,2.3));
float3 dir = float3(p/max(.001,r),Seed);
float noise = field.cloud(dir*8.+float3(0.,0.,t*2.));
float filament = field.sample3(dir*93.+t);
float offset = r-front+.022*(noise-.5);
float wake = offset+.018+.079*t;
float arcs = exp2(-abs(offset)*242.)*(.2+1.7*noise) + exp2(-abs(wake)*155.)*noise;
float mist = exp2(-abs(offset+.032)*24.)*(.15+.86*filament);
float rays = exp2(-abs(offset)*13.)*pow(saturate(filament),9.);
float3 edge = lerp(float3(.08,.24,1.),float3(.55,1.,1.),noise);
return (1.-smoothstep(.92,.99,r))*pow(1.-t,1.47)*smoothstep(.0,.06,t)*
    (edge*(arcs*27.+rays*40.)+float3(.36,.12,1.)*mist*3.1);
"""


def structural_damage():
    build("M_Containment", CONTAINMENT, dict(P="LocalPosition",Normal="PixelNormalWS",View="CameraVectorWS",
                                             Seed=1.,Age=0.,Intensity=24.,Color=[.085,.42,1.]))
    build("M_SubspaceFront", SUBSPACE, dict(UV="TextureCoordinate",Age=0.,Seed=1.))
    wounds()


def wounds():
    build("M_HullScar", SCAR, dict(UV="TextureCoordinate",Seed=1.,Blast=1.,Heat=0.,Coverage=1.,Cut=0.,Drift=[0.,0.,0.]),True)
    cutaway()


def cutaway():
    build("M_BreachWell", WELL, dict(UV="TextureCoordinate", Eye="LocalEye",
                                     Across=[0.,1.,0.], Rise=[0.,0.,1.], Seed=1.,
                                     Aperture="VertexColor", Collapse=0.))


def breaches():
    structural_damage()
    build("M_BreachVent", VENT, dict(P="LocalPosition",Eye="LocalEye",Age=6.,Seed=1.))
    build("M_BreachArc", ARC, dict(UV="TextureCoordinate",Age=6.,Seed=1.))


def build(name, code, inputs, decal=False):
    path = ROOT + "/" + name
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, ROOT, ue.Material, ue.MaterialFactoryNew())
    assert mat, name
    graph.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT if decal else ue.BlendMode.BLEND_ADDITIVE)
    if name == "M_BreachWell":
        mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_OPAQUE)
    if decal:
        mat.set_editor_property("material_domain", ue.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT if decal else ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", name in ("M_Shield","M_Shockwave","M_SubspaceFront","M_BreachArc","M_BreachWell"))

    def node(cls, x, y):
        return graph.create_material_expression(mat, getattr(ue, "MaterialExpression"+cls), x, y)

    fx = node("Custom", -640, 0)
    fx.set_editor_property("code", NOISE + code)
    fx.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT4 if decal else ue.CustomMaterialOutputType.CMOT_FLOAT3)
    pins, sources = [], {}
    for i, (key, spec) in enumerate(inputs.items()):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
        param, val = spec if isinstance(spec, tuple) else (key, spec)
        vector = isinstance(val, list)
        kind = val if isinstance(val,str) else "VectorParameter" if vector else "ScalarParameter"
        if kind == "LocalEye":
            eye = node("CameraVectorWS", -1430, i*175)
            src = node("Transform", -1150, i*175)
            src.set_editor_property("transform_source_type",ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
            src.set_editor_property("transform_type",ue.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
            assert graph.connect_material_expressions(eye,"",src,"")
        else:
            src = node(kind, -1150, i*175)
        if not isinstance(val,str):
            src.set_editor_property("parameter_name", param)
            src.set_editor_property("default_value", ue.LinearColor(*val,1.) if vector else val)
        sources[key] = src
    fx.set_editor_property("inputs", pins)
    for key, src in sources.items():
        assert graph.connect_material_expressions(src, "", fx, key), key
    if decal:
        for alpha,target in [(False,prop.MP_EMISSIVE_COLOR),(True,prop.MP_OPACITY)]:
            mask = node("ComponentMask",-305,175*alpha)
            for channel in "rgba":
                mask.set_editor_property(channel,(channel=="a")==alpha)
            assert graph.connect_material_expressions(fx,"",mask,"")
            assert graph.connect_material_property(mask,"",target)
        char = node("Constant3Vector",-305,425)
        char.set_editor_property("constant",ue.LinearColor(.006,.004,.003,1.))
        assert graph.connect_material_property(char,"",prop.MP_BASE_COLOR)
        rough = node("Constant",-305,610)
        rough.set_editor_property("r",.89)
        assert graph.connect_material_property(rough,"",prop.MP_ROUGHNESS)
    else:
        assert graph.connect_material_property(fx,"",prop.MP_EMISSIVE_COLOR)
        one = node("Constant",-300,420)
        one.set_editor_property("r",1.)
        assert graph.connect_material_property(one,"",prop.MP_OPACITY)
    graph.recompile_material(mat)
    assert assets.save_loaded_asset(mat,False)
    print("Saved combat material",name)


def plating():
    name = "M_BreachMetal"
    path = ROOT + "/" + name
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, ROOT, ue.Material, ue.MaterialFactoryNew())
    graph.delete_all_material_expressions(mat)
    mat.set_editor_property("two_sided", True)
    vertex = graph.create_material_expression(mat, ue.MaterialExpressionVertexColor, -850, 0)
    uv = graph.create_material_expression(mat, ue.MaterialExpressionTextureCoordinate, -850, -180)
    weather = graph.create_material_expression(mat, ue.MaterialExpressionCustom, -455, -180)
    weather.set_editor_property("code", NOISE + WEAR)
    weather.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    pins = []
    for key in ("UV", "Tint"):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    weather.set_editor_property("inputs", pins)
    assert graph.connect_material_expressions(vertex, "", weather, "Tint")
    assert graph.connect_material_expressions(uv, "", weather, "UV")
    assert graph.connect_material_property(weather, "", prop.MP_BASE_COLOR)
    # Alpha carries lamp intensity. Keep the steel lit by the local scene.
    lit = graph.create_material_expression(mat, ue.MaterialExpressionMultiply, -470, 160)
    assert graph.connect_material_expressions(vertex, "", lit, "A")
    assert graph.connect_material_expressions(vertex, "A", lit, "B")
    boost = graph.create_material_expression(mat, ue.MaterialExpressionMultiply, -250, 160)
    boost.set_editor_property("const_b", 7.)
    assert graph.connect_material_expressions(lit, "", boost, "A")
    age = graph.create_material_expression(mat, ue.MaterialExpressionScalarParameter, -650, 480)
    age.set_editor_property("parameter_name", "WeldAge")
    age.set_editor_property("default_value", 3.)
    seam = graph.create_material_expression(mat, ue.MaterialExpressionCustom, -80, 130)
    seam.set_editor_property("code", Path(__file__).with_name("repair_seams.hlsl").read_text())
    seam.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    sources = {"UV": uv, "Lamps": boost, "WeldAge": age}
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    seam.set_editor_property("inputs", pins)
    for key, node in sources.items():
        assert graph.connect_material_expressions(node, "", seam, key)
    assert graph.connect_material_property(seam, "", prop.MP_EMISSIVE_COLOR)
    for y, value, target in [(360, .57, prop.MP_ROUGHNESS), (535, .41, prop.MP_METALLIC)]:
        scalar = graph.create_material_expression(mat, ue.MaterialExpressionConstant, -350, y)
        scalar.set_editor_property("r", value)
        assert graph.connect_material_property(scalar, "", target)
    graph.recompile_material(mat)
    assert assets.save_loaded_asset(mat, False)
    print("Saved combat material", name)


# The same shock can reach engine strips and the windows in the neighbouring
# compartment. Inputs are local to each receiving component, including the
# imported flagship with rotated and scaled mesh axes.
CIRCUITS = """
float outputK = 1.-saturate(Blackout);
float3 Start[4] = {FromA,FromB,FromC,FromD};
float3 End[4] = {ToA,ToB,ToC,ToD};
float4 falloff = Extent;
float4 fault = Fault;
[unroll] for (int i=0;i<4;i++) {
    if (fault[i] > .001) {
        float3 rel = P - Start[i];
        float3 dir = End[i]-Start[i];
        float3 off = rel-dir*saturate(dot(rel,dir)/max(dot(dir,dir),.001));
        float r = length(off)*falloff[i];
        outputK *= 1.-fault[i]*(1.-smoothstep(.73,1.,r));
    }
}
return Radiance*outputK;
"""

# Finite turbulent jets, advection along the local outward normal. Rendered
# through an additive proxy only for fresh deep damage.
PLASMA = """
float3 o = float3(P.yz,-P.x)*.02+float3(0.,0.,1.);
float3 d = normalize(float3(-Eye.yz,Eye.x));
float3 s = step(0.,d)*2.-1.;
float3 paths = (float3(0.,0.,1.)+s-o)*s/max(abs(d),.0001);
float stride = min(paths.x,min(paths.y,paths.z)) / 14.;
float3 fire = 0.;
float slow = field.sample3(float3(Seed,Age*2.6,1.7));
float envelope = smoothstep(.22,.87,Age)*(1.-smoothstep(8.,16.,Age));
[unroll] for(int i=0;i<14;i++) {
    float3 q = o+d*stride*(i+.5);
    float h = .5*q.z;
    float3 stream = float3(q.xy*4.8,Seed+q.z*2.7-Age*4.1);
    float n = field.sample3(stream);
    float f = field.sample3(stream*2.36+1.7*n);
    float2 loc = q.xy-float2(.17,-.09)-h*float2(-.44,.29);
    loc += (float2(n,f)-.5)*(.15+.52*h);
    float width = .129+.14*h+.06*slow;
    float fuel = exp2(-dot(loc,loc)/(width*width)*1.6);
    float cells = saturate((.36*n+.64*f-.24)*2.15);
    float fade = smoothstep(.0,.084,h)*(1.-smoothstep(.16,.63+.34*slow,h));
    float heat = saturate((fuel*cells*1.42-h*.24)*1.14);
    float3 fringe = lerp(float3(1.,.128,.011),float3(.085,.32,1.),Drive);
    float3 centre = lerp(float3(1.,.76,.24),float3(.48,1.,1.),Drive);
    fire += fade*fuel*cells*lerp(fringe,centre,heat*heat)*(.4+3.*heat);
}
return fire*stride*29.*envelope*(.57+slow);
"""


SECTOR_MATERIALS = ("M_Hull", "Plating/M_Hull_Plated", "M_CabinGlass", "M_Glow",
                    "Starfleet/M_NacelleGrille", "M_BorgStructure")


DRIVE_MATERIALS = ("M_Glow", "Starfleet/M_NacelleGrille")


def wire_sectors(mat, fx, path):
    code = Path(__file__).with_name("sector_power.hlsl").read_text()
    code = code.replace("BorgSurface", "true" if path == "M_BorgStructure" else "false")
    keys = ["LossA", "LossB", "ReachA", "ReachB"] + [f"Hub{n}" for n in range(6)] + ["Clock"]
    if path in DRIVE_MATERIALS:
        keys.append("DriveSpan")
        drive = Path(__file__).with_name("drive_fault.hlsl").read_text()
        code = code.replace("float strongest", drive + "\nfloat strongest")
    fx.set_editor_property("code", CIRCUITS.replace("return Radiance*outputK;", code))
    pins = list(fx.get_editor_property("inputs"))
    existing = {str(pin.get_editor_property("input_name")) for pin in pins}
    sources = {}
    for i, key in enumerate(keys):
        if key in existing:
            continue
        cls = ue.MaterialExpressionTime if key == "Clock" else ue.MaterialExpressionVectorParameter
        node = graph.create_material_expression(mat, cls, -680, 3200 + i*154)
        if key != "Clock":
            node.set_editor_property("parameter_name", "Sector"+key)
            node.set_editor_property("default_value", ue.LinearColor(0., 0., 0., 0.))
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
        sources[key] = node
    if not sources:
        return
    fx.set_editor_property("inputs", pins)
    for key, node in sources.items():
        assert graph.connect_material_expressions(node, "", fx, key), key


def circuit_mask(path):
    mat = assets.load_asset(ROOT+"/"+path)
    assert mat, path
    output = prop.MP_EMISSIVE_COLOR
    previous = graph.get_material_property_input_node(mat, output)
    assert previous, path
    if isinstance(previous,ue.MaterialExpressionCustom) and previous.get_editor_property("description")=="Local power loss":
        fx = previous
        fx.set_editor_property("code",CIRCUITS)
    else:
        channel = graph.get_material_property_input_node_output_name(mat,output)
        fx=graph.create_material_expression(mat,ue.MaterialExpressionCustom,-250,1000)
        fx.set_editor_property("description","Local power loss")
        fx.set_editor_property("code",CIRCUITS)
        fx.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
        nodes={"Radiance":previous,"P":graph.create_material_expression(mat,ue.MaterialExpressionLocalPosition,-670,920)}
        for key in ["Extent","Fault","Blackout"]+[side+letter for letter in "ABCD" for side in ("From","To")]:
            scalar = key=="Blackout"
            cls=ue.MaterialExpressionScalarParameter if scalar else ue.MaterialExpressionVectorParameter
            x=graph.create_material_expression(mat,cls,-680,900+len(nodes)*154)
            x.set_editor_property("parameter_name","Damage"+key)
            x.set_editor_property("default_value",0. if scalar else ue.LinearColor(0.,0.,0.,0.))
            if key in ("Extent","Fault"):
                merged=graph.create_material_expression(mat,ue.MaterialExpressionAppendVector,-470,900+len(nodes)*154)
                assert graph.connect_material_expressions(x,"",merged,"A")
                assert graph.connect_material_expressions(x,"A",merged,"B")
                x=merged
            nodes[key]=x
        pins=[]
        for name in nodes:
            pin=ue.CustomInput()
            pin.set_editor_property("input_name",name)
            pins.append(pin)
        fx.set_editor_property("inputs",pins)
        for name,src in nodes.items():
            assert graph.connect_material_expressions(src,channel if name=="Radiance" else "",fx,name),name
        assert graph.connect_material_property(fx,"",output)
    if path in SECTOR_MATERIALS:
        wire_sectors(mat, fx, path)
    graph.recompile_material(mat)
    assert assets.save_loaded_asset(mat,False)
    print("Wired circuits",path)


def sustained_damage():
    build("M_PlasmaFire",PLASMA,dict(P="LocalPosition",Eye="LocalEye",Age=17.,Seed=1.,Drive=0.))
    for name in ["M_Hull","M_Glow","Starfleet/M_NacelleGrille","M_HullWindows","M_Constitution","M_ConstitutionMasked",
                 "Plating/M_Hull_Plated","Plating/M_Constitution_Plated","Plating/M_ConstitutionMasked_Plated"]:
        circuit_mask(name)


def shield():
    params = dict(P="LocalPosition",Clock=0.,Normal="PixelNormalWS",View="CameraVectorWS",
                  ImpactRadius=27.5,ImpactDuration=1.4,
                  ShieldColor=[.35,.65,1.],Intensity=45.)
    for letter in "ABCD":
        params["Point"+letter] = ("Impact"+letter,[0.,0.,0.])
        params["Time"+letter] = ("ImpactTime"+letter,-1000.)
        params["Power"+letter] = ("ImpactStrength"+letter,0.)
    build("M_Shield", SHIELD, params)


def main():
    sustained_damage()
    breaches()
    plating()
    shield()
    build("M_Explosion", FIRE, dict(P="LocalPosition",Normal="PixelNormalWS",View="CameraVectorWS",
                                   Seed=1.,Age=0.,Intensity=30.,Color=[1.,.45,.1]))
    build("M_Shockwave", RING, dict(UV="TextureCoordinate",Age=0.,Seed=1.,Color=[1.,.45,.1]))


if __name__ == "__main__":
    main()
