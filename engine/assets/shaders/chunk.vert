#version 330 core
// Chunk vertices: 12-byte PackedVertex (see render/renderer.h). Base pack shader; packs may
// override it with assets/packs/<pack>/shaders/chunk.vert.
layout(location = 0) in uvec3 aPos;    // 1/16 block units, local to the sub-chunk
layout(location = 1) in uvec4 aInfo;   // u, v (1/16), face | ao<<3 | rot<<5, layer
layout(location = 2) in uvec2 aShade;  // value, mode
layout(location = 3) in uint aLayerHi;  // Cortana 2026-10-15 1628: CA-03 high layer byte (PackedVertex byte 15)
#ifdef LK_MEGADRAW
// Mega-draw variant (GL33; the renderer injects LK_MEGADRAW after the
// version line): per-mesh offset/pulse/trace arrive as instanced
// attributes (locations 4..8, the renderer's bindArenaAttribs layout:
// offset(3) + pulseP0(4) + pulseP1(4) + traceP0(4) + traceP1(4)) and go
// to the fragment stage as flat varyings, the same pattern the Vulkan
// LITHO_MEGA variant uses. Classic path below is untouched.
layout(location = 4) in vec3 aInstOff;
layout(location = 5) in vec4 aInstP0;
layout(location = 6) in vec4 aInstP1;
layout(location = 7) in vec4 aInstT0;
layout(location = 8) in vec4 aInstT1;
flat out vec4 vPulseP0; flat out vec4 vPulseP1; flat out vec4 vTraceP0; flat out vec4 vTraceP1;
#endif
uniform mat4 uVP;
uniform vec3 uOffset;
uniform vec3 uCam;  // shared with chunk.frag (declared in both stages)
out vec3 vWorld; out vec3 vNormal; out float vAO; out vec2 vUV;
flat out int vLayer; flat out int vVal; flat out int vMode; flat out int vRot;
const vec3 N[6] = vec3[6](vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0), vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1));
void main() {
#ifdef LK_MEGADRAW
  vec3 meshOff = aInstOff;
  vPulseP0 = aInstP0; vPulseP1 = aInstP1; vTraceP0 = aInstT0; vTraceP1 = aInstT1;
#else
  vec3 meshOff = uOffset;
#endif
  vWorld = vec3(aPos) / 16.0 + meshOff;
  vNormal = N[aInfo.z & 7u];
  vAO = float((aInfo.z >> 3u) & 3u) / 3.0;
  vRot = int((aInfo.z >> 5u) & 3u);
  vUV = vec2(aInfo.xy) / 16.0;
  vLayer = int(aInfo.w | (aLayerHi << 8u)); vVal = int(aShade.x) | (int((aShade.y >> 6u) & 3u) << 8); vMode = int(aShade.y & 63u);  // 8-bit Trace wires (stage 7): mode bits 6..7 -> vVal bits 8..9 (0 for everything else)
  // Readout drop (JD 2026-11-16): value readouts are meshed one 1/16 step above the model top.
  // Drop their +Y faces 3/64 so they sit 1/64 above it (2 px at 128), the same as the software
  // renderer's transformVertex and world-Y lighting. Modes: 15 = kShadeReadout, 19/20/21 =
  // kShadeDigits/Rep/Rnd, 24 = kShadeReadout3 (2026-12-04). Applied to vWorld before uVP, so position and lighting both move.
  // Must match vk/chunk_vert_body.glsl exactly. Render only: meshes and hashes are unchanged.
  if ((vMode == 15 || vMode == 19 || vMode == 20 || vMode == 21 || vMode == 24) && vNormal.y > 0.5) vWorld.y -= 3.0 / 64.0;
  // 2026-12-12 (JD polish1 item 7): Trace strips (modes 3/4 = kShadeStripTint0/1) are meshed one 1/16 step off their face
  // (vertex positions are whole 1/16 units). Pull them back 0.9/16 along the face normal so they sit 0.1 px (0.00625 block)
  // above the face. Render only: meshes and hashes are unchanged. Must match chunk.vert / vk/chunk_vert_body.glsl / software transformVertex.
  if (vMode == 3 || vMode == 4) vWorld -= vNormal * (0.9 / 16.0);
  gl_Position = uVP * vec4(vWorld, 1.0);
  // 2026-12-12 (JD polish1 item 7): depth bias for the strip (GL NDC z, LEQUAL): a hair toward the camera so the 0.1 px lift never z-fights.
  if (vMode == 3 || vMode == 4) gl_Position.z -= 2.0e-6 * gl_Position.w;
}
