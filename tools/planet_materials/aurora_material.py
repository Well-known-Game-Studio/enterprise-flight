"""Builds M_PlanetAurora, a world's auroral ovals seen from space (APlanetBody's AuroraMesh: a sphere at the top of the
layer they glow in, drawn from outside). Unlit and additive.

Each pixel of the shell marches its ray through the layer, from the top down to its bottom (or out through the top
again at the limb), adding the glow of the ovals where it passes (Aurora.h has the physics):
  - the ovals lie round each magnetic pole, from the dipole's centre (Off, an ice giant's set off the planet's), at the
    colatitudes of OvA (day side x, night side y) and half-widths OvA z (day) and OvB x (night), laid out by magnetic
    local time (the
    ovals stand still under the sun as the world turns beneath them): further from the pole and wider toward midnight;
  - a diffuse band, and inside it two thin discrete arcs that fold along the oval and rays combed through them, moved
    by the phases PhA, PhB and PhC (APlanetBody works them out in doubles from the game's clock and sends them wrapped, so
    they never lose precision however long the game runs);
  - a substorm (OvB z its strength, Age how far through its spread, 0..1) brightens the night side round midnight and
    spreads east and west as it ages;
  - by height: nitrogen's lower edge (Low), the main line over it (Main: oxygen's green on an Earth) and the top's
    (High: oxygen's red), the layer's bottom and top Bot and Top (from the centre, cm);
  - only on the night side (Sun, the direction to the star): by day it is lost against the sunlit world;
  - under a storm off the star (Storm, 0 to 1) the arcs come and go along the oval, and the band between them fills with
    more arcs and a glow in patches, redder toward the equator (SlonkAuroraStormSeen in unreal/Shaders/Aurora.ush).
OvB y is the brightness (APlanetBody: the ovals' brightness now times the scene's sunlit-cloud radiance and a gain).

Parameters: AuroraRadius (the planet's, cm), AuroraBottom, AuroraTop (cm from the centre), AuroraAxis, AuroraOffset (cm,
world), SunDirection, AuroraOvalA, AuroraOvalB, AuroraSubstormAge, AuroraPhaseA, AuroraPhaseB, AuroraPhaseC, AuroraLow, AuroraMain, AuroraHigh, AuroraStorm.

Run with the editor open and no play session:  python tools/planet_materials/aurora_material.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ue_mcp"))
from uemat import *

NAME = "M_PlanetAurora"
INCLUDES = ["/Slonk/Aurora.ush"]

CODE = r"""
// In the planet's radii from its centre: the entry point on the shell, the camera, the layer.
float3 p = P / Rad;
float3 cam = C / Rad;
float3 d = normalize(p - cam);
float rb = Bot / Rad, rt = Top / Rad;
float b = dot(p, d);
float c0 = dot(p, p) - rt * rt;
float disc0 = b * b - c0;
float tOut = -b + sqrt(max(disc0, 0.0));
float c1 = dot(p, p) - rb * rb;
float disc1 = b * b - c1;
// A ray that meets the ground (the sphere of radius 1) ends at the layer's bottom. One that only dips under the bottom
// and rises again (a limb ray passing between the ground and the layer) goes on through the layer's far half, its
// stretch under the bottom giving nothing (stopped there, the limb's glow halved at the bottom's height in a hard line).
bool ground = b < 0.0 && b * b - (dot(p, p) - 1.0) > 0.0;
float tIn = (ground && disc1 > 0.0) ? (-b - sqrt(disc1)) : 1.0e9;
float tEnd = min(tOut, tIn);
if (tEnd <= 0.0) { return float3(0.0, 0.0, 0.0); }

float3 ax = normalize(Axis);
float3 sun = normalize(Sun);
// Magnetic local time: the angle round the axis from midnight (the side away from the star).
float3 e1 = -sun - ax * dot(-sun, ax);
e1 = dot(e1, e1) > 1.0e-6 ? normalize(e1) : normalize(cross(ax, float3(0.31, 0.52, 0.79)));
float3 e2 = cross(ax, e1);
float3 off = Off / Rad;

// Nothing to march where the whole path lies far from both ovals or in daylight (three points along it).
float reach = OvA.y + 4.0 * OvB.x + 0.05;
float closeBy = 0.0, dark0 = 0.0;
for (int k = 0; k < 3; ++k)
{
    float3 x = p + d * (tEnd * (0.5 * k));
    float3 m = normalize(x - off);
    closeBy = max(closeBy, step(acos(min(abs(dot(m, ax)), 1.0)), reach));
    dark0 = max(dark0, step(dot(normalize(x), sun), 0.15));
}
if (closeBy * dark0 <= 0.0) { return float3(0.0, 0.0, 0.0); }

const int N = 24;
float jit = frac(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453);
float dt = tEnd / N;
float3 acc = float3(0.0, 0.0, 0.0);
for (int i = 0; i < N; ++i)
{
    float3 x = p + d * ((i + jit) * dt);
    float r = length(x);
    float3 n = x / r;
    float hn = saturate((r - rb) / max(rt - rb, 1.0e-6));
    float3 m = normalize(x - off);
    float cz = dot(m, ax);
    float colat = acos(min(abs(cz), 1.0));
    float sgn = cz >= 0.0 ? 1.0 : -1.0;
    float mlt = atan2(dot(m, e2), dot(m, e1));
    float night = 0.5 + 0.5 * cos(mlt);
    float cen = lerp(OvA.x, OvA.y, night);
    float w = max(lerp(OvA.z, OvB.x, night), 1.0e-4);
    // Folds along the oval, wandering with the clock (each hemisphere its own). The folds and the thin arcs keep an
    // Earth's scale (a few degrees, arcs tens of km thick) however wide the oval a hard wind spreads.
    float wf = min(w, 0.07);
    float fold = wf * (0.55 * sin(3.0 * mlt + PhA.x + sgn) + 0.3 * sin(7.0 * mlt + PhA.y - 2.0 * sgn) + 0.15 * sin(13.0 * mlt + PhA.z));
    float dc = (colat - cen - 0.4 * fold) / w;
    float band = exp(-dc * dc);
    float a1 = (colat - cen - fold - wf * 0.3 * sin(5.0 * mlt + PhB.x)) / (wf * 0.16);
    float a2 = (colat - cen + w * 0.5 - 0.7 * fold - wf * 0.25 * sin(9.0 * mlt + PhB.y + sgn)) / (wf * 0.12);
    // A wide oval's third arc toward the equator.
    float a3 = (colat - cen - w * 0.6 - 0.5 * fold - wf * 0.2 * sin(7.0 * mlt + PhA.y + sgn)) / (wf * 0.14);
    float arcs = exp(-a1 * a1) + 0.7 * exp(-a2 * a2) + 0.55 * smoothstep(0.07, 0.15, w) * exp(-a3 * a3);
    // Rays combed through the arcs, drifting along them: fine, so from above they read as the arcs' grain.
    float rays = 0.5 + 0.5 * sin(140.0 * mlt + 5.0 * sin(11.0 * mlt + PhB.z) + PhC);
    // The substorm: a bright bulge at midnight, spreading east and west as it ages.
    float spread = 0.35 + 2.0 * Age;
    float bulge = OvB.z * exp(-mlt * mlt / (spread * spread)) * (1.0 - 0.5 * Age);
    // (The diffuse band faint beside the arcs: a wide oval's would otherwise wash the whole night side.)
    float lit = (0.55 + 0.45 * night) * (1.0 + 2.5 * bulge);
    float shape = 0.2 * band * (0.07 / max(w, 0.07)) + arcs * (0.65 + 0.35 * rays);
    float2 own = float2(shape, shape);
    [branch]
    if (Storm > 0.0)
    {
        lit = SlonkAuroraLit(lit, 0.8, colat, SlonkAuroraBroken(Storm));
        float3 st = SlonkAuroraStormSeen(Storm, colat, cen, w, wf, fold, mlt, sgn, PhA, PhB, PhC);
        own = 0.2 * band * (0.07 / max(w, 0.07)) + st.x + st.yz;
    }
    // Night side only: lost in daylight (the layer stays sunlit a little past the ground's terminator).
    float dark = smoothstep(0.12, -0.12, dot(n, sun));
    // By height: nitrogen's edge at the bottom (brighter in a substorm), the main line over it, the top's above.
    float g = smoothstep(0.0, 0.05, hn) * exp(-max(hn - 0.05, 0.0) / 0.16);
    float hi = 0.35 * smoothstep(0.2, 0.45, hn) * exp(-max(hn - 0.45, 0.0) / 0.35);
    float lo = exp(-pow((hn - 0.015) / 0.03, 2.0)) * (0.2 + 1.2 * OvB.z);
    // (Nothing glows under the layer's bottom, where a limb ray passes on its way through.)
    acc += (Main * (g * own.x) + High * (hi * own.y) + Low * (lo * own.x)) * (lit * dark * step(rb, r));
}
// OvB.y scales it: a vertical look through the whole layer at shape 1 gives about a fifth of it (the main line's height
// profile integrates to 0.19), a slanting one more, the limb's path most.
return acc * (dt / max(rt - rb, 1.0e-6)) * OvB.y;
"""

INPUTS = ["P", "C", "Rad", "Bot", "Top", "Axis", "Off", "Sun", "OvA", "OvB", "Age", "PhA", "PhB", "PhC", "Low", "Main", "High", "Storm"]


def build():
    wipe(NAME)
    g = G(NAME, {"ShadingModel": "MSM_Unlit", "BlendMode": "BLEND_Additive", "TranslucencyPass": "MTP_BeforeDOF", "TwoSided": False})
    e = g.custom(CODE, INPUTS, "CMOT_Float3", "aurora", includes=INCLUDES)
    obj = g.node("ObjectPositionWS")
    # Offsets from the planet's centre (the subtraction in the graph keeps the world's large coordinates exact).
    g.c(g.sub(g.node("WorldPosition"), obj), e, "P")
    g.c(g.sub(g.node("CameraPositionWS"), obj), e, "C")
    for name, v, pin in (("AuroraRadius", 6.371e8, "Rad"), ("AuroraBottom", 6.461e8, "Bot"), ("AuroraTop", 6.771e8, "Top")):
        g.c(g.scalar(name, v), e, pin)
    for name, rgb, pin in (("AuroraAxis", (0.0, 0.0, 1.0), "Axis"), ("AuroraOffset", (0.0, 0.0, 0.0), "Off"), ("SunDirection", (1.0, 0.0, 0.0), "Sun"),
                           ("AuroraLow", (0.75, 0.3, 1.0), "Low"), ("AuroraMain", (0.3, 1.0, 0.45), "Main"), ("AuroraHigh", (1.0, 0.2, 0.15), "High")):
        g.c(mask(g, g.vec(name, rgb), r=True, gg=True, b=True), e, pin)
    # (Vectors go in as float3s and the odd ones out as scalars: a vector parameter's float4 output is not reliably
    # reachable over the MCP.)
    for name, rgb, pin in (("AuroraOvalA", (0.24, 0.39, 0.026), "OvA"), ("AuroraOvalB", (0.064, 0.0, 0.0), "OvB"),
                           ("AuroraPhaseA", (0.0, 1.0, 2.0), "PhA"), ("AuroraPhaseB", (3.0, 0.5, 1.5), "PhB")):
        g.c(mask(g, g.vec(name, rgb), r=True, gg=True, b=True), e, pin)
    for name, v, pin in (("AuroraSubstormAge", 1.0, "Age"), ("AuroraPhaseC", 2.5, "PhC"), ("AuroraStorm", 0.0, "Storm")):
        g.c(g.scalar(name, v), e, pin)
    g.out(e, "MP_EmissiveColor")
    g.finish()


if __name__ == "__main__":
    build()
