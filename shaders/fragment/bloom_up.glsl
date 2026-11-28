// 1.6.4 [Bloom] wide bloom chain, up step: 3x3 tent filter of the next smaller level, blended into this level by the
// blend unit (constant alpha = Scatter). uRes.zw = source texel size, uP.x = filter radius in source texels.
#pragma include "common.glsl"
uniform sampler2D uTex; uniform vec4 uRes; uniform vec4 uP;
vec3 T(vec2 o){ return texture2D(uTex, vUV + o * uRes.zw * uP.x).rgb; }
void main(){
  vec3 c = T(vec2(0.0)) * 4.0;
  c += (T(vec2(-1.0, 0.0)) + T(vec2(1.0, 0.0)) + T(vec2(0.0, -1.0)) + T(vec2(0.0, 1.0))) * 2.0;
  c += T(vec2(-1.0, -1.0)) + T(vec2(1.0, -1.0)) + T(vec2(-1.0, 1.0)) + T(vec2(1.0, 1.0));
  gl_FragColor = vec4(c * 0.0625, 1.0);
}
