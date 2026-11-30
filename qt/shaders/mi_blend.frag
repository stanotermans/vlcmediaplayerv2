// #140 (smooth motion, prototype): the in-between frame at moment t (0: the previous frame, 1: the newest). Each pixel
// comes from where the motion says it was in the previous frame and where it goes in the newest, mixed by t. Where the
// two disagree (something appears or disappears, or the vector is wrong) it falls back to a plain mix of the frames,
// which looks like a little motion blur instead of a tear. At a scene change (the frames match badly nearly everywhere:
// the average of the coarse search's costs, its smallest mipmap) there is nothing in between: the old picture until
// halfway, then the new one.
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float t;
    float thresh;   // how far the two may differ (0…√3) before the plain mix takes over
    float show;     // testing: 1 = the vectors as colours, 2 = the average cost (×4) as grey
    float cutLimit; // the average cost above which it is a scene change
};
layout(binding = 1) uniform sampler2D prev;
layout(binding = 2) uniform sampler2D cur;
layout(binding = 3) uniform sampler2D mv;
layout(binding = 4) uniform sampler2D costs;

void main() {
    vec2 p = qt_TexCoord0;
    vec2 v = texture(mv, p).xy;
    vec4 a = textureLod(prev, p - t * v, 0.0);
    vec4 b = textureLod(cur, p + (1.0 - t) * v, 0.0);
    vec4 m = mix(a, b, t);
    vec4 plain = mix(textureLod(prev, p, 0.0), textureLod(cur, p, 0.0), t);
    float err = length(a.rgb - b.rgb);
    vec4 c = mix(m, plain, smoothstep(thresh, thresh * 2.5, err));
    float avg = textureLod(costs, vec2(0.5), 16.0).b;
    if (avg > cutLimit) c = t < 0.5 ? textureLod(prev, p, 0.0) : textureLod(cur, p, 0.0);
    if (show > 1.5) c = vec4(vec3(avg * 4.0), 1.0);
    else if (show > 0.5) c = vec4(0.5 + v.x * 20.0, 0.5 + v.y * 20.0, 0.5, 1.0);
    fragColor = vec4(c.rgb, 1.0) * qt_Opacity;
}
