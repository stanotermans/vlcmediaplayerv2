// #140 (smooth motion, prototype): the motion between the last two frames, one vector per block. A symmetric search:
// for a candidate motion v (from the previous frame to the newest), a patch around p in the previous frame at p − v/2
// is compared with the newest at p + v/2 (in colour), so the vector belongs to the moment halfway, where the in-between
// frames are. Coarse to fine: the first pass searches widely on a small copy (the frames' mipmaps); the next one first
// tries the vectors the coarse pass found here and around (so a good vector spreads into flat areas, where any vector
// matches), then refines the best of them.
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float lod;        // the mipmap level searched (4: 1/16 of the size)
    vec2 step;        // one pixel at that level, in texture coordinates
    vec2 priorStep;   // one block of the coarse pass
    float range;      // candidates −range … range pixels (at that level) around the start
    float usePrior;   // 1: start from the vectors of the coarser pass
    float bias;       // a small preference for short changes (flat areas otherwise pick noise)
};
layout(binding = 1) uniform sampler2D prev;
layout(binding = 2) uniform sampler2D cur;
layout(binding = 3) uniform sampler2D prior;

float cost(vec2 p, vec2 v) {
    vec2 h = v * 0.5;
    float c = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) {
            vec2 q = p + vec2(float(x), float(y)) * step;
            vec3 d = abs(textureLod(prev, q - h, lod).rgb - textureLod(cur, q + h, lod).rgb);
            c += d.r + d.g + d.b;
        }
    return c;
}

void main() {
    vec2 p = qt_TexCoord0;
    vec2 base = vec2(0.0);
    float best = 1e9;
    if (usePrior > 0.5) {   // the coarse vectors here and around
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                vec2 v = textureLod(prior, p + vec2(float(i), float(j)) * priorStep, 0.0).xy;
                float c = cost(p, v) + (i == 0 && j == 0 ? 0.0 : bias * 2.0);
                if (c < best) { best = c; base = v; }
            }
    } else {
        best = cost(p, base);
    }
    vec2 bv = base;
    int R = int(range);
    for (int j = -R; j <= R; ++j)
        for (int i = -R; i <= R; ++i) {
            if (i == 0 && j == 0) continue;
            vec2 v = base + vec2(float(i), float(j)) * step;
            float c = cost(p, v) + bias * length(vec2(float(i), float(j)));
            if (c < best) { best = c; bv = v; }
        }
    fragColor = vec4(bv, best / 75.0, 1.0);
}
