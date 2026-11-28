// 1.6.4 [Bloom] wide bloom chain, down step: 13-tap filter (Jimenez, "Next Generation Post Processing in Call of Duty: Advanced Warfare",
// SIGGRAPH 2014 - published technique, own code). uRes.zw = source texel size, uP.x = 1 on the first step: Karis average against fireflies.
#pragma include "common.glsl"
uniform sampler2D uTex; uniform vec4 uRes; uniform vec4 uP;
vec3 T(vec2 o){ return texture2D(uTex, vUV + o * uRes.zw).rgb; }
float KW(vec3 c){ return 1.0 / (1.0 + max(c.r, max(c.g, c.b))); }
void main(){
  vec3 a = T(vec2(-2.0, 2.0)), b = T(vec2(0.0, 2.0)), c = T(vec2(2.0, 2.0));
  vec3 d = T(vec2(-2.0, 0.0)), e = T(vec2(0.0, 0.0)), f = T(vec2(2.0, 0.0));
  vec3 g = T(vec2(-2.0, -2.0)), h = T(vec2(0.0, -2.0)), i = T(vec2(2.0, -2.0));
  vec3 j = T(vec2(-1.0, 1.0)), k = T(vec2(1.0, 1.0)), l = T(vec2(-1.0, -1.0)), m = T(vec2(1.0, -1.0));
  vec3 q0 = (j + k + l + m) * 0.25, q1 = (a + b + d + e) * 0.25, q2 = (b + c + e + f) * 0.25, q3 = (d + e + g + h) * 0.25, q4 = (e + f + h + i) * 0.25;
  vec3 o;
  if (uP.x > 0.5) {
    float w0 = KW(q0) * 0.5, w1 = KW(q1) * 0.125, w2 = KW(q2) * 0.125, w3 = KW(q3) * 0.125, w4 = KW(q4) * 0.125;
    o = (q0 * w0 + q1 * w1 + q2 * w2 + q3 * w3 + q4 * w4) / (w0 + w1 + w2 + w3 + w4);
  } else o = q0 * 0.5 + (q1 + q2 + q3 + q4) * 0.125;
  gl_FragColor = vec4(o, 1.0);
}
