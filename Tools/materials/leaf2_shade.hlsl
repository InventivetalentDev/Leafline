// M_Leaf2, Custom node "Leaf2" (L1, 28 Nov; docs/briefs/leaf-material-2.md). Source of truth for the node's Code; the main
// session builds it with build_leaf2_mcp.py (never edit the code only in the editor).
// M_Leaf2 is a duplicate of M_Leaf: blade shape, veins, opacity mask, richness paleness, spent brown, backlight
// (subsurface colour), wind sway and cutaway all stay. This node sits between M_Leaf's finished base colour and the Base
// Color output, and also drives Normal (M_Leaf leaves Normal unconnected: a flat card).
//
// Inputs:
//   Base  float3  the expression M_Leaf wires to Base Color (finished colour: richness and brown already applied)
//   UV    float2  TextureCoordinate 0: U 0 at the stalk .. 1 at the tip, V 0..1 across, 0.5 on the midrib
//   VC    float3  VertexColor RGB: R 1 live / 0 spent, G a per-leaf value (leaf index % 97) / 97, B height / 300 m
//   VA    float   VertexColor A: richness 0 (1x) .. 1 (3x)
//   WP    float3  Absolute World Position (cm)
//   TS    float   TwoSidedSign: +1 on the front face (the leaf's normal side, which leans upward: the upper face), -1 behind
// Output: float3 base colour. Additional output "NormalTS" (float3): tangent-space normal for the Normal pin
// (the leaf mesh carries tangent X = along the leaf, Z = the leaf normal; tangent Y points to decreasing V).
//
// Tuning (all here; MODE='code' in build_leaf2_mcp.py replaces the Code after an edit):
const float UPPER_DARK  = 0.74;  // upper face value scale (underside 1: it stays the pale backlit green). 0.80 first; 0.74 after the shots (Codex: aim 0.45-0.47 lightness from above)
const float UPPER_SAT   = 1.10;  // upper face saturation (1 = as M_Leaf). 1.25 first: it pushed the yellow-green toward lime
const float UPPER_HUE   = -10.0; // upper face hue rotation in degrees (negative: toward yellow-olive; the target's darks are olive, not lime)
const float TONE_HUE    = 0.55;  // per-leaf hue spread between a cooler and a warmer green (0 = none)
const float TONE_VAL    = 0.24;  // per-leaf value spread (+-12%); the warmer leaves are the darker ones (olive), the cooler the lighter
const float RICH_KEEP   = 0.6;   // rich leaves vary this much less (1 - RICH_KEEP * richness), so their paleness reads
const float STALK_DARK  = 0.72;  // colour scale at the stalk end, easing to 1 by STALK_LEN
const float STALK_LEN   = 0.22;
const float STALK_DARK_BACK = 0.95; // the same on the underside, milder: at 0.72 the backlit leaves seen from the nest lost 2% (round 2)
const float RICH_PALE   = 0.30;  // rich leaves' upper face blends this far toward a pale young green, so the darker upper face does not hide their paleness (0.15 in round 3 read only on a few blades)
const float3 RICH_COLOR = float3(0.40, 0.60, 0.16); // a lighter cousin of M_Leaf's rich colour (0.32, 0.56, 0.11)
const float MIDRIB_LIGHT= 0.0;   // pale midrib line on the upper face; 0: M_Leaf already draws one (seen in the 28 Nov shots; 0.35 only brightened it)
const float CREASE      = 0.44;  // tilt of each half about the midrib (0.44 ~ 24 degrees): two planes, not one card. 0.35 first
const float CREASE_SOFT = 0.17;  // V distance from the midrib over which the tilt eases in (a soft crease; 0.5 is the edge). 0.07 first: read as a narrow centre feature
const float CREASE_SIGN = 1.0;   // +1: halves rise toward the edges (a valley); -1: a ridge. Both read as two planes.
const float ARCH        = 0.12;  // lengthwise tilt: the tip half bends down a little
const float CREASE_BACK = 0.3;   // crease and arch on the underside, as a share of the upper face's: a tilted normal there took 1.8% off backlit leaves at evening (rounds 2 and 3)

float front = TS > 0.0 ? 1.0 : 0.0;
float live = VC.r;
float rich = saturate(VA);
float d = abs(UV.y - 0.5);
float s = UV.y >= 0.5 ? 1.0 : -1.0;

// Tone per leaf (G), with a slow drift across the crown so whole boughs lean warmer or cooler. Spent (brown) leaves
// keep their brown; rich leaves vary less.
float h  = frac(VC.g * 7.37 + 0.13);
float h2 = frac(VC.g * 3.11 + 0.71);
float drift = 0.5 + 0.5 * sin(WP.x * 0.00041 + WP.y * 0.00053 + WP.z * 0.00029);
float amt = (1.0 - RICH_KEEP * rich) * live;
float3 cool = float3(0.92, 1.00, 1.10);
float3 warm = float3(1.06, 1.03, 0.80);
float3 tint = lerp(cool, warm, saturate(0.65 * h + 0.35 * drift));
float3 c = Base * lerp(float3(1.0, 1.0, 1.0), tint, TONE_HUE * amt) * (1.0 + TONE_VAL * amt * (0.5 - lerp(h, h2, 0.3)) * 2.0);

// Upper face: darker and more saturated. The underside, seen against the sky from below, is left as it was.
float lum = dot(c, float3(0.299, 0.587, 0.114));
float3 upper = max(lerp(float3(lum, lum, lum), c, UPPER_SAT), 0.0) * UPPER_DARK;
// Hue rotation about the grey axis (Rodrigues), negative toward yellow.
float ha = radians(UPPER_HUE);
float3 kg = float3(0.57735, 0.57735, 0.57735);
upper = max(upper * cos(ha) + cross(kg, upper) * sin(ha) + kg * dot(kg, upper) * (1.0 - cos(ha)), 0.0);
upper = lerp(upper, RICH_COLOR, RICH_PALE * rich * live);
c = lerp(c, upper, front);

// Midrib: a thin pale line on the upper face, narrowing to the tip.
float w = 0.014 * (1.15 - UV.x);
float rib = 1.0 - smoothstep(0.5 * w, w, d);
c = lerp(c, c * 1.4 + 0.015, MIDRIB_LIGHT * rib * front);

// Darker toward the stalk (both faces; milder underneath).
c *= lerp(lerp(STALK_DARK_BACK, STALK_DARK, front), 1.0, smoothstep(0.0, STALK_LEN, UV.x));

// Normal: each half tilted about the midrib (soft crease) and a slight lengthwise arch. Two-sided materials flip the
// normal for the back face, so the underside gets the mirrored crease.
float shape = lerp(CREASE_BACK, 1.0, front);
float tilt = CREASE_SIGN * CREASE * s * smoothstep(0.0, CREASE_SOFT, d) * shape;
NormalTS = normalize(float3(-ARCH * (UV.x - 0.5) * shape, tilt, 1.0));
return c;
