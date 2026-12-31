// DriveSpan.xy are the two coil half lengths. This branch is present only
// on the luminous fittings, and is disabled on ships without authored axes.
[unroll] for(int k=0;k<2;k++) {
    float halfLen = DriveSpan[k];
    if (halfLen > 0. && loss[k] > .001) {
        float3 rel = P-hubs[k];
        float x = rel.x/halfLen;
        float radial = length(rel.yz)*DriveSpan.z;
        if (abs(x)<1.055 && radial<1.) {
            float cell = floor(14.*(x+1.));
            float seed = frac(sin(cell*13.17+17.*k)*311.71);
            float phase = Clock*.57 + k*.41;
            float crest = abs(frac(phase+.44*x)-.5);
            float wave = 1.-smoothstep(.014,.082,crest);
            float spark = smoothstep(.71,.99,sin(Clock*19.+seed*29.));
            float fault = smoothstep(.015,.75,loss[k]);
            float bankOn = smoothstep(loss[k]-.11,loss[k]+.09,.06+.87*seed);
            float restart = wave*(.18+.82*spark)*smoothstep(.19,.76,seed);
            float3 arc = float3(.22,.57,1.)*restart*4.8;
            float3 pilot = float3(.46,.052,.004)*step(.78,seed);
            float3 stable = Radiance*outputK;
            float3 failing = stable*bankOn + (pilot+arc)*saturate(max(Radiance.r,max(Radiance.g,Radiance.b)));
            return lerp(stable,failing,fault);
        }
    }
}
