// Packed UVs identify the fitted sheet and give each leg of its perimeter
// a continuous travel distance. Finished or loaded patches remain cold.
if (UV.x<4. || WeldAge>=2.2) return Lamps;
float id = floor(UV.x);
float2 p = float2(frac(UV.x),UV.y);
float2 edge = min(p,1.-p);
float d = min(edge.x,edge.y);
float path = edge.x<edge.y ? (p.x<.5 ? 4.-p.y : 1.+p.y) : (p.y<.5 ? p.x : 3.-p.x);
float t = WeldAge-frac(id*.617)*.81;
float behind = t*3.45-path;
float core = exp2(-abs(behind)*16.-d*21.);
float tail = step(0.,behind)*exp2(-behind*3.3-d*34.);
float spark = .71+.29*sin(119.*WeldAge+id*9.);
return Lamps+(float3(84.,166.,320.)*core*spark+float3(54.,9.2,.37)*tail)*
    (1.-smoothstep(1.85,2.2,WeldAge));
