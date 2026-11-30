// #140 (smooth motion): a vector for every 4 × 4 pixels instead of every 8 × 8 block. Each spot tries the vector of its
// own block, of the four blocks around it, and no motion at all (still things: subtitles, logos), compared on a small
// patch around it halfway between the frames, and keeps the best. So the edge of something moving, leaves that move
// on their own and a still title over a moving picture each get the right vector instead of their block's.
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 block;   // one block of the vectors, in texture coordinates
    vec2 tap;     // the distance between the patch's pixels
    float lod;    // the copy the patch is read from
    float bias;   // a small preference for its own block's vector
    float pr;     // the patch: (2·pr + 1)² pixels
};
layout(binding = 1) uniform sampler2D prev;
layout(binding = 2) uniform sampler2D cur;
layout(binding = 3) uniform sampler2D mv;

float cost(vec2 p, vec2 v) {
    vec2 h = v * 0.5;
    float c = 0.0;
    int P = int(pr);
    for (int y = -P; y <= P; ++y)
        for (int x = -P; x <= P; ++x) {
            vec2 q = p + vec2(float(x), float(y)) * tap;
            vec3 d = abs(textureLod(prev, q - h, lod).rgb - textureLod(cur, q + h, lod).rgb);
            c += d.r + d.g + d.b;
        }
    return c;
}

void main() {
    vec2 p = qt_TexCoord0;
    vec2 centre = (floor(p / block) + 0.5) * block;   // (the middle of its block: the vector there, not a mix)
    vec2 best = textureLod(mv, centre, 0.0).xy;
    float bc = cost(p, best) - bias;
    vec2 cand[5];
    cand[0] = textureLod(mv, centre + vec2(block.x, 0.0), 0.0).xy;
    cand[1] = textureLod(mv, centre - vec2(block.x, 0.0), 0.0).xy;
    cand[2] = textureLod(mv, centre + vec2(0.0, block.y), 0.0).xy;
    cand[3] = textureLod(mv, centre - vec2(0.0, block.y), 0.0).xy;
    cand[4] = vec2(0.0);
    for (int i = 0; i < 5; ++i) {
        float c = cost(p, cand[i]);
        if (c < bc) { bc = c; best = cand[i]; }
    }
    fragColor = vec4(best, bc / (3.0 * (2.0 * pr + 1.0) * (2.0 * pr + 1.0)), 1.0);
}
