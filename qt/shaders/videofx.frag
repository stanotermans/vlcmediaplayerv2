// The video filters of v2.x (effects.js filterString: CSS and SVG filters on the picture), in the same order:
// gamma, sharpen, posterize, then brightness, contrast, saturate, hue-rotate, sepia, grayscale, invert; and the film
// grain on top. The CSS formulas are those of the Filter Effects spec.
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float brightness;   // 1 = as is
    float contrast;
    float saturate;
    float hue;          // radians
    float sepia;        // 0…1
    float gray;         // 0 or 1
    float negate;       // 0 or 1
    float posterize;    // 0 or 1
    float gamma;        // 1 = as is
    float sharpen;      // 0…2
    float grain;        // 0…10
    float time;
    vec2 texel;         // one source pixel
    float hdr;          // #154: 1 = PQ (HDR10), 2 = HLG: mapped to an ordinary (SDR) screen first; 0 = as it is
};
layout(binding = 1) uniform sampler2D source;

float rand(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

// #154: HDR to SDR. The picture comes in as BT.2020 R'G'B' still coded with PQ or HLG (Qt applied the BT.2020 matrix
// only). To light (nits), a tone curve that keeps the colours (SDR white at 203 nits, highlights rolled off up to
// about 1000 nits), BT.2020 to BT.709 colours, and the sRGB curve of an ordinary screen.
vec3 pqToNits(vec3 e) {
    const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
    vec3 p = pow(max(e, 0.0), vec3(1.0 / m2));
    return 10000.0 * pow(max(p - c1, 0.0) / (c2 - c3 * p), vec3(1.0 / m1));
}
vec3 hlgToNits(vec3 e) {
    const float a = 0.17883277, b = 0.28466892, c = 0.55991073;
    vec3 lo = e * e / 3.0, hi = (exp((e - c) / a) + b) / 12.0;
    vec3 s = mix(lo, hi, step(0.5, e));   // scene light 0…1
    float y = dot(s, vec3(0.2627, 0.6780, 0.0593));
    return 1000.0 * s * pow(max(y, 1e-6), 0.2);   // (a 1000-nit display, system gamma 1.2)
}
vec3 toSdr(vec3 e, float mode) {
    vec3 n = mode < 1.5 ? pqToNits(e) : hlgToNits(e);
    vec3 l = n / 203.0;                                   // 1 = SDR white
    float y = dot(l, vec3(0.2627, 0.6780, 0.0593)), w = 1000.0 / 203.0;
    float yo = y * (1.0 + y / (w * w)) / (1.0 + y);      // extended Reinhard: whites to 1, highlights rolled off
    l *= y > 0.0 ? yo / y : 0.0;
    l = mat3(1.6605, -0.1246, -0.0182, -0.5876, 1.1329, -0.1006, -0.0728, -0.0083, 1.1187) * l;   // BT.2020 → BT.709
    l = clamp(l, 0.0, 1.0);
    return mix(l * 12.92, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, l));
}

void main() {
    vec4 px = texture(source, qt_TexCoord0);
    vec3 c = px.rgb;
    if (hdr > 0.5) c = toSdr(c, hdr);   // #154
    if (gamma != 1.0) c = pow(c, vec3(1.0 / gamma));
    if (sharpen > 0.0) {
        float k = sharpen / 2.0;
        vec3 n = texture(source, qt_TexCoord0 + vec2(0.0, -texel.y)).rgb + texture(source, qt_TexCoord0 + vec2(0.0, texel.y)).rgb
               + texture(source, qt_TexCoord0 + vec2(-texel.x, 0.0)).rgb + texture(source, qt_TexCoord0 + vec2(texel.x, 0.0)).rgb;
        c = clamp(c * (1.0 + 4.0 * k) - n * k, 0.0, 1.0);
    }
    if (posterize > 0.5) c = min(floor(c * 5.0) / 4.0, vec3(1.0));
    c *= brightness;
    c = (c - 0.5) * contrast + 0.5;
    if (saturate != 1.0) {
        float s = saturate;
        c = mat3(0.213 + 0.787 * s, 0.213 - 0.213 * s, 0.213 - 0.213 * s,
                 0.715 - 0.715 * s, 0.715 + 0.285 * s, 0.715 - 0.715 * s,
                 0.072 - 0.072 * s, 0.072 - 0.072 * s, 0.072 + 0.928 * s) * c;
    }
    if (hue != 0.0) {
        float co = cos(hue), si = sin(hue);
        c = mat3(0.213 + co * 0.787 - si * 0.213, 0.213 - co * 0.213 + si * 0.143, 0.213 - co * 0.213 - si * 0.787,
                 0.715 - co * 0.715 - si * 0.715, 0.715 + co * 0.285 + si * 0.140, 0.715 - co * 0.715 + si * 0.715,
                 0.072 - co * 0.072 + si * 0.928, 0.072 - co * 0.072 - si * 0.283, 0.072 + co * 0.928 + si * 0.072) * c;
    }
    if (sepia > 0.0) {
        float a = 1.0 - sepia;
        c = mat3(0.393 + 0.607 * a, 0.349 - 0.349 * a, 0.272 - 0.272 * a,
                 0.769 - 0.769 * a, 0.686 + 0.314 * a, 0.534 - 0.534 * a,
                 0.189 - 0.189 * a, 0.168 - 0.168 * a, 0.131 + 0.869 * a) * c;
    }
    if (gray > 0.5) c = vec3(dot(c, vec3(0.2126, 0.7152, 0.0722)));
    if (negate > 0.5) c = 1.0 - c;
    if (grain > 0.0) {   // an overlay of moving noise (v2.x: a noise canvas over the picture, opacity grain/10 × 0.35)
        float n = rand(floor(qt_TexCoord0 / texel / 2.0) + vec2(time * 61.0, time * 37.0));
        vec3 o = mix(2.0 * c * n, 1.0 - 2.0 * (1.0 - c) * (1.0 - n), step(0.5, c));
        c = mix(c, o, grain / 10.0 * 0.35);
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0) * px.a * qt_Opacity;
}
