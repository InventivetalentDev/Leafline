// M_TreeBark4, Custom node "Knot" (N1 shelter knots, 27 Nov). Source of truth for the node's Code;
// Tools/materials/build_bark4_mcp.py builds M_TreeBark4 as a duplicate of M_TreeBark3 with this node after its "Bark3"
// node: Bark3's colour, Rough, NormalW and AO go in, the knot is drawn over them, and the material outputs come from here.
// Away from every knot (and with KnotCount 0, the material's default) the four values pass through unchanged, so the bark
// is exactly M_TreeBark3's.
//
// Inputs: BaseCol (float3), BaseRough, BaseNormal (float3, world space), BaseAO: Bark3's outputs. WP: world position.
// N: vertex normal (world). KnotTex: the knot data texture (ATreeActor::UpdateKnotMaterial, a transient float texture:
// one column per knot, lowest first; row 0 centre xyz and half width across, row 1 normal xyz and the along / across
// aspect, row 2 the long axis xyz (along the branch) and a 0..1 random). Count: KnotCount (columns). Reach: KnotReach
// (cm; no pixel farther than this from a knot's centre is touched). Cam: MPC_View CamPos.
// Output: base colour; additional outputs Rough, NormalW, AO.
//
// The look: a dark oval hollow (the old wood where a branch was) with a raised, paler callus rim rolled round it, widest
// and palest on its lower lip (a branch collar bulges below the scar), whose underside faces down and catches light from
// below: the lip is what makes a knot stand out when seen from far below along the trunk, where the oval itself is a slit
// (overseer, 27 Nov). The relief is shading only (normal and AO): the walking field has no dent in step 1. u, v are the
// pixel's coordinates in the knot's plane as fractions of the oval (along / (R * aspect), across / R): 1 is the edge of
// the safe zone in the sim (FTreeKnot::Contains). The hollow's outline wobbles inward only, so the drawn hollow always
// lies on or inside that oval; the rim is drawn, not sheltering, and may reach outside it. Below means world down in the
// knot's plane (along the branch toward its base where the knot faces straight up or down).
//
// M_TreeBark5 (step 2, knot dents) uses this same code with "#define KNOT_DENTS 1" put in front by build_bark5_mcp.py:
// two more inputs, DentDepth and DentRim (FTreeParams::KnotDentDepth / KnotDentRim), and one more output, PDO, wired to
// the material's Pixel Depth Offset. The walking field then has a real dent at each knot (FTreeField::DentProfile) while
// the mesh stays as it is (its triangles are far coarser than a knot), so the pixel's depth is pushed back along the view
// ray to where the dented bark lies: an ant sitting in the dent shows in front of the bark, as in a hollow. M_TreeBark4
// compiles without the define and has neither.
//
// Finding the knot: a binary search on height (the columns are sorted by centre z) for the first knot whose centre is
// within Reach below the pixel, then a short scan up while centres are within Reach above it: about ten texel reads per
// bark pixel whatever the knot count. Knots are at least 4 m apart, so a pixel is in at most one. Placement keeps at most
// 8 knots within two reaches of height of each other (ATreeActor::PlaceKnots), and the scan looks at up to 16.

// Tuning (MODE 'code' in build_bark4_mcp.py after editing). Macros, because the local struct below cannot read the
// node function's own locals.
#define K_DEPTH 6.0        // cm, drawn depth of the hollow (relief shading only)
#define K_FLOOR_R 0.4      // the hollow's floor is flat inside this fraction of the oval
#define K_RIM_H 3.0        // cm, height of the callus roll at the top and sides
#define K_RIM_R 1.18       // where the roll peaks (fraction of the oval; the outline wobbles inward, so it sits about 1.1)
#define K_RIM_W 0.22       // its half width (0.17 before 27 Nov evening: wider and paler)
#define K_LIP_H 2.0        // the lower lip: the roll is (1 + K_LIP_H) times as high at the bottom,
#define K_LIP_R 0.45       // its peak K_LIP_R further out,
#define K_LIP_W 1.6        // and (1 + K_LIP_W) times as wide
#define K_RIM_OUT 1.7      // nothing beyond this at the top and sides,
#define K_LIP_OUT 2.45     // nor beyond this at the bottom (KnotReachMul 2.5 in TreeActor.cpp covers it)
#define K_HOLLOW float3(0.020, 0.0145, 0.010) // old wood in the hollow (linear), darker than any fissure (0.040 read weakly in direct sun, 27 Nov)
#define K_CALLUS float3(0.42, 0.37, 0.29)    // the rolled callus: paler, smoother, greyer bark
#define K_CALLUS_MIX 0.7   // how far the roll goes to K_CALLUS at the top and sides,
#define K_LIP_MIX 0.9      // and at the bottom of the lower lip
#define K_LIP_LIFT 0.6     // the lip's downward-facing slope is up to this much brighter (light from below)
#define K_RINGS 0.18       // end-grain rings in the hollow, close up (0.3 made it read as a sawn stump in sun)
#define K_DEBUG_VIEW 0     // 1: red where a knot's reach covers the pixel, green inside the oval, purple on the lower lip

struct FKnot
{
	// Height of the knot's relief (cm) at oval coordinates uv; duv: the unit down direction in uv. rr: the radius with
	// the outline's wobble taken out (rr >= the sim's radius, so the hollow, which ends at rr 1, stays inside the oval);
	// low: 0 (the top and sides) to 1 (straight below the centre).
	float Height(float2 uv, float seed, float2 duv, out float rr, out float low)
	{
		float r = length(uv);
		float ang = atan2(uv.y, uv.x);
		float wob = 1.0 - 0.05 * (1.0 + sin(3.0 * ang + seed * 6.283)) - 0.035 * (1.0 + sin(5.0 * ang + seed * 17.0));
		rr = r / wob;
		low = pow(saturate(dot(uv / max(r, 1e-4), duv)), 1.5);
		float bowl = -K_DEPTH * (1.0 - smoothstep(K_FLOOR_R, 1.0, rr));
		float x = (rr - (K_RIM_R + K_LIP_R * low)) / (K_RIM_W * (1.0 + K_LIP_W * low));
		float rim = K_RIM_H * (1.0 + K_LIP_H * low) * exp(-x * x);
		return bowl + rim;
	}
};
FKnot KK;

#define KROW(i, r) Texture2DSampleLevel(KnotTex, KnotTexSampler, float2(((float)(i) + 0.5) / W, ((float)(r) + 0.5) / 3.0), 0)

float3 col = BaseCol;
#if defined(KNOT_DENTS)
PDO = 0.0;
#endif
float rough = BaseRough;
float3 nrm = BaseNormal;
float ao = BaseAO;
int count = (int)(Count + 0.5);
[branch] if (count > 0)
{
	float W = (float)count;
	float3 P = WP.xyz;
	float zlo = P.z - Reach, zhi = P.z + Reach;
	int lo = 0, hi = count;
	[loop] for (int it = 0; it < 13 && lo < hi; it++)
	{
		int mid = (lo + hi) / 2;
		if (KROW(mid, 0).z < zlo) lo = mid + 1; else hi = mid;
	}
	int last = min(count, lo + 16);
	[loop] for (int i = lo; i < last; i++)
	{
		float4 c = KROW(i, 0);
		if (c.z > zhi) break;
		float3 d = P - c.xyz;
		if (dot(d, d) > Reach * Reach) continue;
		float4 nr = KROW(i, 1);
		float4 ar = KROW(i, 2);
		float3 kn = nr.xyz;
		float3 ka = ar.xyz;
		float3 ks = cross(kn, ka);
		if (abs(dot(d, kn)) > 60.0) continue; // the far side of the limb
		float R = max(c.w, 1.0);
		float RA = R * max(nr.w, 0.1);
		float seed = ar.w;
		float2 uv = float2(dot(d, ka) / RA, dot(d, ks) / R);
		if (dot(uv, uv) > K_LIP_OUT * K_LIP_OUT) continue;
#if defined(KNOT_DENTS)
		{
			// The field's dent at this point (the same profile as FTreeField::DentProfile, on the sim's oval): positive into
			// the wood. Along the view ray the dented bark lies dent / cos(view, normal) further away (the rim, which rises
			// out of the wood, cannot be drawn nearer: PDO only pushes back).
			float rD = length(uv);
			float dent = 0.0;
			float bD = rD / 1.2;
			if (bD < 1.0) { float tD = 1.0 - bD * bD; dent += DentDepth * tD * tD * tD; }
			float xD = (rD - 1.5) / 0.65;
			if (abs(xD) < 1.0) { float tD = 1.0 - xD * xD; dent -= DentRim * tD * tD * tD; }
			float3 Vw = normalize(Cam.xyz - P);
			PDO = max(dent, 0.0) / max(dot(normalize(N.xyz), Vw), 0.25);
		}
#endif
		// World down in the knot's plane, as a direction in uv (toward the branch base where the knot faces up or down).
		float3 dw = float3(0.0, 0.0, -1.0) + kn * kn.z;
		dw = dot(dw, dw) > 0.06 ? normalize(dw) : -ka;
		float2 duv = normalize(float2(dot(dw, ka) / RA, dot(dw, ks) / R));

		// Relief: the height's gradient by central differences in uv, turned into cm on the bark.
		float rr, rrx, low, lowx;
		float h = KK.Height(uv, seed, duv, rr, low);
		const float e = 0.015;
		float hu = (KK.Height(uv + float2(e, 0.0), seed, duv, rrx, lowx) - KK.Height(uv - float2(e, 0.0), seed, duv, rrx, lowx)) / (2.0 * e);
		float hv = (KK.Height(uv + float2(0.0, e), seed, duv, rrx, lowx) - KK.Height(uv - float2(0.0, e), seed, duv, rrx, lowx)) / (2.0 * e);
		float3 G = ka * (hu / RA) + ks * (hv / R);

		float fp = distance(P, Cam.xyz) * 0.0008; // the bark's own footprint measure (bark3_bark.hlsl)
		float inner = 1.0 - smoothstep(0.82, 1.0, rr);
		float rimEnd0 = lerp(1.42, 2.02, low), rimEnd1 = lerp(K_RIM_OUT, K_LIP_OUT, low);
		float outer = 1.0 - smoothstep(rimEnd0, rimEnd1, rr);
		float rimMask = smoothstep(0.84, 1.0, rr) * outer;
		if (K_DEBUG_VIEW == 1)
		{
			col = dot(uv, uv) < 1.0 ? float3(0.0, 0.6, 0.0) : float3(0.6, 0.0, 0.6 * low * rimMask);
			break;
		}

		// The hollow: old wood, darkest in the middle, with faint end-grain rings close up.
		float ringAmt = 1.0 - smoothstep(0.15, 0.5, fp);
		float rings = sin(rr * 34.0 + seed * 9.0);
		float3 inCol = K_HOLLOW * (0.7 + 0.55 * smoothstep(0.0, 1.0, rr)) * (1.0 + K_RINGS * rings * ringAmt);
		// The callus roll: paler, with fine folds following the rim.
		float folds = 1.0 + 0.08 * sin(rr * 60.0 + seed * 4.0) * ringAmt;
		float3 rimCol = lerp(col, K_CALLUS, lerp(K_CALLUS_MIX, K_LIP_MIX, low)) * folds;
		col = lerp(col, rimCol, rimMask);
		col = lerp(col, inCol, inner);

		// The bark's plates fade on the smooth callus and are gone in the hollow; then the knot's own relief.
		float3 Nv = normalize(N.xyz);
		float3 baseN = normalize(lerp(nrm, Nv, saturate(0.9 * inner + 0.55 * rimMask)));
		nrm = normalize(baseN - G * outer);
		// The lower lip's underside faces down: it catches light from below (and the eye of an ant below it).
		col *= 1.0 + K_LIP_LIFT * low * rimMask * saturate(-3.0 * nrm.z);

		rough = lerp(rough, 0.68, rimMask);
		rough = lerp(rough, 0.93, inner);
		// Dark in the hollow (deepest at the floor's edge, under the wall), a soft crease where the roll meets the bark.
		float cx = (rr - (K_RIM_R + K_LIP_R * low + 1.4 * K_RIM_W * (1.0 + K_LIP_W * low))) / (0.1 * (1.0 + low));
		float crease = exp(-cx * cx);
		ao *= lerp(1.0, lerp(0.38, 0.8, smoothstep(0.2, 1.0, rr)), inner) * (1.0 - 0.18 * crease * outer);
		break;
	}
}
#undef KROW
#undef K_DEPTH
#undef K_FLOOR_R
#undef K_RIM_H
#undef K_RIM_R
#undef K_RIM_W
#undef K_RIM_OUT
#undef K_LIP_H
#undef K_LIP_R
#undef K_LIP_W
#undef K_LIP_OUT
#undef K_LIP_MIX
#undef K_LIP_LIFT
#undef K_HOLLOW
#undef K_CALLUS
#undef K_CALLUS_MIX
#undef K_RINGS
#undef K_DEBUG_VIEW
Rough = rough;
NormalW = nrm;
AO = ao;
return col;
