// #140 (smooth motion, prototype): the vector median of each block and its 8 neighbours (the one closest to all the
// others), so a single wrong vector does not tear the picture
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 step;   // one block, in texture coordinates
};
layout(binding = 1) uniform sampler2D mv;

void main() {
    vec4 v[9];
    int k = 0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            v[k++] = texture(mv, qt_TexCoord0 + vec2(float(x), float(y)) * step);
    float best = 1e9;
    vec4 bv = v[4];
    for (int i = 0; i < 9; ++i) {
        float d = 0.0;
        for (int j = 0; j < 9; ++j) d += length(v[i].xy - v[j].xy);
        if (d < best) { best = d; bv = v[i]; }
    }
    fragColor = bv;
}
