// M_Ground3, Custom node "GroundPath" (L4, Game Off, 28 Nov; docs/briefs/gameoff-weekend.md L4). Source of truth for the
// node's Code; Tools/materials/build_ground3_mcp.py builds M_Ground3 as a DUPLICATE of M_Ground2 and puts this node between
// GroundFar's three outputs and the material outputs, so with PathCount 0 (or off every path) M_Ground3 is M_Ground2 exactly.
// The game uses M_Ground3 only while the floor's worn paths are on (FForestFloorTuning::bWornPaths, Leaf.FloorL4); off, the
// ground stays M_Ground2 (ATreeActor::SetGroundPaths). Paths are a tint only: no geometry, the walking field is a plane.
//
// Inputs
//   Col        float3  GroundFar's return (Base Colour)
//   Rough      float   GroundFar's Rough output
//   Nrm        float3  GroundFar's Nrm output (tangent space; on the plane tangent space is world space)
//   WP         float3  Absolute World Position (cm)
//   PathCount  scalar parameter, default 0: how many of Path0..Path15 are in use
//   Path0..Path15 vector parameters, default (0,0,0,0): (A.x, A.y, B.x, B.y), world cm
//   PathHalf   scalar parameter, default 90: half width of the bare core (cm)
//   PathEdge   scalar parameter, default 80: width of the fade beyond the core (cm)
//   PathWobble scalar parameter, default 50: how far a path wanders off its straight line (cm)
//   PathWave   scalar parameter, default 700: the wander's wavelength (cm)
//   PathAmount scalar parameter, default 0.8: strength of the bare tone in the core
// Outputs
//   return     float3  Base Colour
//   Rough2     float   -> Roughness
//   Nrm2       float3  -> Normal (tangent space)
//
// The wander is the same formula as Source/AntTreeGame/World/ForestFloor.cpp PathDistance (keep them equal), so the bare
// strip lies where the litter was left out: offset = Wobble * sin(2 pi s / Wave + i * 2.39996) * sin(pi s / L), s along the
// path, i its index. In the core the ground becomes packed bare soil (a warm grey-brown a little lighter than the far
// litter carpet and darker than the near M_Ground, with a fine grain that fades out where a pixel covers it), smoother
// (roughness 0.8) and flat (the far undulation is pressed out). The edge is at least 1.5 pixels wide (no stair steps).
// ---- BEGIN NODE 1 (paste from the next line) ----
struct FGround3
{
	float H1(float2 p)
	{
		float3 p3 = frac(float3(p.x, p.y, p.x) * 0.1031);
		p3 += dot(p3, p3.yzx + 33.33);
		return frac((p3.x + p3.y) * p3.z);
	}
	float VN(float2 x)
	{
		float2 i = floor(x);
		float2 f = x - i;
		float2 u = f * f * (3.0 - 2.0 * f);
		return lerp(lerp(H1(i), H1(i + float2(1, 0)), u.x), lerp(H1(i + float2(0, 1)), H1(i + float2(1, 1)), u.x), u.y);
	}
	float Dist(float2 p, float4 seg, float idx, float wob, float wave)
	{
		float2 a = seg.xy;
		float2 ab = seg.zw - a;
		float l = length(ab);
		if (l < 1.0) return 1e9;
		float2 u = ab / l;
		float2 n = float2(-u.y, u.x);
		float2 d = p - a;
		float s = dot(d, u);
		if (s <= 0.0) return length(d);
		if (s >= l) return length(p - seg.zw);
		float off = wob * sin(6.2831853 * s / max(wave, 1.0) + idx * 2.39996) * sin(3.14159265 * s / l);
		return abs(dot(d, n) - off);
	}
};

FGround3 G3;
int count = (int)clamp(PathCount, 0.0, 16.0);
if (count <= 0)
{
	Rough2 = Rough;
	Nrm2 = Nrm;
	return Col;
}
float2 p = WP.xy;
float4 segs[16] = { Path0, Path1, Path2, Path3, Path4, Path5, Path6, Path7, Path8, Path9, Path10, Path11, Path12, Path13, Path14, Path15 };
float d = 1e9;
for (int i = 0; i < 16; i++)
{
	if (i >= count) break;
	d = min(d, G3.Dist(p, segs[i], (float)i, PathWobble, PathWave));
}
float fw = max(length(fwidth(p)), 0.01);
float edge = max(PathEdge, 1.5 * fw);
float worn = 1.0 - smoothstep(PathHalf, PathHalf + edge, d);
if (worn <= 0.0)
{
	Rough2 = Rough;
	Nrm2 = Nrm;
	return Col;
}
const float3 PACKED = float3(0.056, 0.045, 0.030);   // trodden bare soil
float grain = G3.VN(p / 14.0) * 0.6 + G3.VN(p / 55.0 + 7.7) * 0.4;
float gfade = 1.0 - smoothstep(4.0, 12.0, fw);       // the grain is gone where a pixel covers 4 to 12 cm
float3 bare = PACKED * lerp(1.0, 0.86 + 0.28 * grain, gfade);
float k = saturate(worn * PathAmount);
Rough2 = lerp(Rough, 0.8, k);
Nrm2 = normalize(lerp(Nrm, float3(0.0, 0.0, 1.0), k));
return lerp(Col, bare, k);
// ---- END NODE 1 ----
