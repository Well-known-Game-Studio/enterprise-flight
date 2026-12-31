// Each bus is a physical site. Negative loss indicates active Borg repair.
if (Blackout > .99) return float3(0.,0.,0.);
if (dot(abs(LossA)+abs(LossB),float3(1.,1.,1.)) < .001) return Radiance*outputK;
float3 hubs[6] = {Hub0,Hub1,Hub2,Hub3,Hub4,Hub5};
float loss[6] = {LossA.x,LossA.y,LossA.z,LossB.x,LossB.y,LossB.z};
float reach[6] = {ReachA.x,ReachA.y,ReachA.z,ReachB.x,ReachB.y,ReachB.z};
float strongest = 0.;
float3 q = 0.;
[unroll] for (int j=0;j<6;j++) {
    float3 delta = (P-hubs[j])*reach[j];
    float influence = loss[j]*(1.-smoothstep(.62,1.,length(delta)));
    if (abs(influence)>abs(strongest)) { strongest=influence; q=delta; }
}
float outage = abs(strongest);
if (outage < .001) return Radiance*outputK;
// Breakers cut whole banks of lamps. Reserve lights occupy only luminous
// fixtures, never the solid hull. Independent phases prevent ship-wide flashes.
float bank = frac(dot(floor(q*float3(14.,14.,24.)),float3(.381,.613,.721)));
float cut = smoothstep(.05,.66,outage);
float pulse = .58+.42*sin(Clock*4.+bank*2.2);
float3 backup = float3(3.8,.36,.026)*pulse*step(.57,bank);
float intensity = max(Radiance.r,max(Radiance.g,Radiance.b));
float lamp = smoothstep(.04,.6,intensity);
// The cube surface includes reflected spill in Radiance. Scale it gently,
// without imposing fixture-sized blocks on the surrounding machinery.
if (BorgSurface) {
    lamp = min(intensity,2.5);
    backup = float3(.45,.047,.004)*(.67+.33*sin(Clock*3.-length(q)*8.));
}
if (strongest<0.) {
    float wave = frac(length(q)*2.7-Clock*.74+(BorgSurface ? 0. : bank*.22));
    float crest = 1.-smoothstep(.06,.33,abs(wave-.5));
    backup = float3(.09,1.,.27)*(.13+crest*(BorgSurface ? 2.1 : 5.));
}

return Radiance*outputK*(1.-cut)+lamp*backup*cut;
