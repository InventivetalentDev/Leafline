// M_Ant3 (the idle ant, P7, 28 Nov). Source of truth for ONE Custom node, "AntIdle". M_Ant3 is a DUPLICATE of M_Ant2 (its
// look node AntLook and the gait chain stay as they are); this node's offset is added to whatever fed M_Ant2's World
// Position Offset. Built by Tools/materials/build_ant3_mcp.py. The pose numbers come from AAntPawn (FAntIdleTuning,
// AAntPawn::UpdateIdle); Tools/blender/make_ant.py holds a Python copy of this node (idle_offset, which reads the
// constants below from this file) and renders the poses with ANT_CHECK_DIR set.
//
// Wiring (Code = the lines between BEGIN and END)
//   Inputs   LP = Pre-Skinned Local Position (the mesh vertex in cm, as for M_Bird's flap), UV0 = TexCoord[0],
//            UV1 = TexCoord[1], IdleAntL, IdleAntR, IdleHead, IdleLeg = vector parameters (their RGB output, float3;
//            default (0,0,0)).
//   Output   float3: an offset in MESH (local) space, cm.
//            AntIdle -> TransformVector (Local Space -> World Space) -> Add.B; Add.A = what fed M_Ant2's World Position
//            Offset (the gait); Add -> World Position Offset.
//   All four parameters at (0,0,0) give exactly zero (the node returns before any maths), so M_Ant3 with defaults looks
//   and moves like M_Ant2.
//
// Parameters (radians; set every frame from C++ while the ant idles, zero otherwise)
//   IdleAntL, IdleAntR  the left (mesh -Y) and right (+Y) antenna: x yaw outward (+ away from the midline), y pitch down
//                       at the antenna's base (+ tips the antenna down), z flex at the elbow (+ bends the outer part down)
//   IdleHead            x yaw (+ toward mesh +Y, the ant's right, like FRotator yaw), y pitch down (+ nose down). The head,
//                       the antennae and the mandibles turn about HEAD_PIVOT; the neck follows smoothly (NECK_X0..X1).
//   IdleLeg             x groom amount of the left foreleg (0 rest .. 1 raised to the antenna), y the right foreleg,
//                       z stroke (-1..1): the raised leg slides along the antenna.
//
// Mesh data (Art/Blender/README.md "Ant mesh"; SM_Ant2 and SM_Ant3 differ only in the length of the antennae beyond the
// elbow, so the pivots below hold for both):
//   UV1.x part id: 0 body, 0.2 head, 0.4 antennae, 0.6 mandibles, 0.8 legs. UV0.y leg distance, seen as 1 - V (hip 0 ..
//   foot 1 as authored). The side is the sign of LP.y (the ant's left is mesh -Y). Front legs are the legs with LP.x above
//   FRONT_X (front hip ball from 1.38 cm, middle legs up to 1.23 cm), so UV2 is not needed.
// Coordinates: mesh cm, +X forward, +Z up, feet at Z = 0. Constants are for the RIGHT side (+Y); the left side is mirrored.
// The foreleg's groom pose is three rotations (hip, knee, ankle: axis and angle at amount 1, scaled by the amount) chained
// from the hip, so the joints stay together at any amount; make_ant.py solve_groom() prints new values from a pose given
// as segment directions.

// ---- BEGIN NODE 1 (paste from the next line) ----
struct FAntIdle
{
	float3 Pitch(float3 v, float a) { float c = cos(a); float s = sin(a); return float3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z); }
	float3 Yaw(float3 v, float a) { float c = cos(a); float s = sin(a); return float3(c * v.x - s * v.y, s * v.x + c * v.y, v.z); }
	float3 AxAng(float3 v, float3 ax, float a) { float c = cos(a); float s = sin(a); return v * c + cross(ax, v) * s + ax * dot(ax, v) * (1.0 - c); }
};
const float3 HEAD_PIVOT = float3(4.0912, 0.0, 4.6078);
const float NECK_X0 = 3.0;
const float NECK_X1 = 4.3;
const float3 ANT_BASE = float3(6.8465, 0.6679, 5.4010);
const float3 ANT_ELBOW = float3(8.1823, 1.3359, 6.9874);
const float SCAPE_LEN = 2.1788;
const float FRONT_X = 1.30;
const float3 LEG_HIP = float3(2.0038, 0.8349, 3.5642);
const float3 LEG_KNEE = float3(3.8407, 3.0058, 5.7350);
const float3 LEG_ANKLE = float3(5.1766, 4.1747, 2.2283);
const float LEG_VK = 0.37278;
const float LEG_VA = 0.78233;
const float3 GROOM_AX_H = float3(-0.3749, 0.7947, -0.4775);
const float GROOM_ANG_H = 0.44154;
const float3 GROOM_AX_K = float3(-0.1928, -0.9757, -0.1044);
const float GROOM_ANG_K = 1.22572;
const float3 GROOM_AX_A = float3(0.7201, 0.6497, 0.2434);
const float GROOM_ANG_A = 1.79759;
const float3 STROKE_AX = float3(-0.1430, 0.7961, 0.5881);
const float STROKE_ANG = 0.15708;

if (dot(abs(IdleAntL) + abs(IdleAntR) + abs(IdleHead) + abs(IdleLeg), float3(1.0, 1.0, 1.0)) <= 0.0) return float3(0.0, 0.0, 0.0);
FAntIdle AI;
int part = (int)round(UV1.x * 5.0);                 // 0 body, 1 head, 2 antennae, 3 mandibles, 4 legs
float sg = LP.y >= 0.0 ? 1.0 : -1.0;
float3 q = float3(LP.x, LP.y * sg, LP.z);            // the right side's frame
if (part == 2)
{
	float3 a = sg > 0.0 ? IdleAntR : IdleAntL;
	if (length(q - ANT_BASE) > SCAPE_LEN) q = ANT_ELBOW + AI.Pitch(q - ANT_ELBOW, a.z);
	q = ANT_BASE + AI.Yaw(AI.Pitch(q - ANT_BASE, a.y), a.x);
}
else if (part == 4 && LP.x > FRONT_X)
{
	float g = sg > 0.0 ? IdleLeg.y : IdleLeg.x;
	if (g > 0.0)
	{
		float d = 1.0 - UV0.y;                          // hip 0 .. foot 1
		float ah = GROOM_ANG_H * g;
		float ak = GROOM_ANG_K * g;
		float aa = GROOM_ANG_A * g;
		float3 k2 = LEG_HIP + AI.AxAng(LEG_KNEE - LEG_HIP, GROOM_AX_H, ah);
		if (d <= LEG_VK + 0.01)
		{
			q = LEG_HIP + AI.AxAng(q - LEG_HIP, GROOM_AX_H, ah);
		}
		else if (d <= LEG_VA + 0.01)
		{
			q = k2 + AI.AxAng(AI.AxAng(q - LEG_KNEE, GROOM_AX_H, ah), GROOM_AX_K, ak);
		}
		else
		{
			float3 a2 = k2 + AI.AxAng(AI.AxAng(LEG_ANKLE - LEG_KNEE, GROOM_AX_H, ah), GROOM_AX_K, ak);
			q = a2 + AI.AxAng(AI.AxAng(AI.AxAng(q - LEG_ANKLE, GROOM_AX_H, ah), GROOM_AX_K, ak), GROOM_AX_A, aa);
		}
		q = LEG_HIP + AI.AxAng(q - LEG_HIP, STROKE_AX, STROKE_ANG * IdleLeg.z * g);
	}
}
float3 p = float3(q.x, q.y * sg, q.z);
float w = (part >= 1 && part <= 3) ? 1.0 : (part == 0 ? smoothstep(NECK_X0, NECK_X1, LP.x) : 0.0);
if (w > 0.0) p = HEAD_PIVOT + AI.Yaw(AI.Pitch(p - HEAD_PIVOT, IdleHead.y * w), IdleHead.x * w);
return p - LP;
// ---- END NODE 1 ----
