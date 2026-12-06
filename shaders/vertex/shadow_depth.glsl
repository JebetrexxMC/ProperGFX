#version 300 es
// TyFMCGFX 1.4.3 deferred shadows - CASTER pass (vertex).
// The world meshes the game drew this frame (captured from rqDrawIndexed: buffers + ObjMatrix) are drawn again from the sun
// into a depth texture, once per cascade (near / far). Same technique as libZyZyGFX64's caster replay.
layout(location = 0) in vec3 Position;
layout(location = 1) in vec2 TexCoord0;
uniform highp mat4 uLightVP;     // world -> light clip of this cascade
uniform highp mat4 uObj;         // the draw's ObjMatrix (as the game set it)
uniform highp float uUvScale;    // 1/512 for the game's short texture coordinates, else 1
out highp vec2 vUV;
// 1.6.18: the game's tree / plant / flag shader sways with the wind (common/ps_wind.h); the caster repeats the same sway, so the
//   shadow of the leaves moves with the leaves. uWind: 0 none, 1 tree leaves, 2 rigid trunk, 3 grass / plants, 4 flags / cables.
uniform highp vec4 uWindA; uniform highp vec4 uWindB; uniform highp float uWind;
void main(){
  vUV = TexCoord0 * uUvScale;
  highp vec4 wp = uObj * vec4(Position, 1.0);
  if (uWind > 0.5) {
    highp float t = uWindA.x; highp float ph = dot(uObj[3].xy, vec2(0.071, 0.113));
    highp float sw = sin(t * 0.9 + ph) * 0.55 + sin(t * 1.7 + ph * 1.3) * 0.3;
    highp float lean = 0.35 + 0.45 * uWindA.w;
    highp float fl = sin(t * 6.3 + dot(Position, vec3(2.1, 1.7, 2.9))) * 0.6 + sin(t * 9.7 + dot(Position.yx, vec2(3.3, 2.2))) * 0.4;
    highp float bend; highp float flex; highp float h = clamp(Position.z * 0.08, 0.0, 1.0);
    if (uWind < 1.5) { bend = h * h * 0.35; flex = smoothstep(0.45, 2.2, length(Position.xy)) * clamp(Position.z * 0.3, 0.0, 1.0); }
    else if (uWind < 2.5) { bend = h * h * 0.22; flex = 0.0; }
    else if (uWind < 3.5) { bend = pow(clamp(Position.z * 0.6, 0.0, 1.0), 1.5); flex = bend * 0.6; }
    else { highp float r = clamp(length(Position.xy) * 0.4, 0.0, 1.0); bend = r * 0.5; flex = r * 1.3; }
    highp vec2 d = (uWindB.xy * (lean + sw) + vec2(-uWindB.y, uWindB.x) * sw * 0.3) * bend * uWindA.y;
    wp.xyz += vec3(d, 0.0) + vec3(uWindB.xy * 0.6 + vec2(-uWindB.y, uWindB.x) * 0.4, 0.5) * (fl * flex * uWindA.y * uWindA.z);
  }
  gl_Position = uLightVP * wp;
}
