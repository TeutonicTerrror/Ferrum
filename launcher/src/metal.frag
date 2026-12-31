// Ferrum Client Copyright © 2027 TeutonicTerror (teutonicterror.pages.dev/)
precision highp float;
uniform float phase;
uniform float heat;
uniform vec2 size;
in vec2 place;
out vec4 result;
float hash(vec2 cell) {
    vec3 mixed = fract(vec3(cell.xyx) * 0.1031);
    mixed += dot(mixed, mixed.yzx + 33.33);
    return fract((mixed.x + mixed.y) * mixed.z);
}
float noise(vec2 point) {
    vec2 cell = floor(point);
    vec2 part = fract(point);
    vec2 blend = part * part * part * (part * (part * 6.0 - 15.0) + 10.0);
    float top = mix(hash(cell), hash(cell + vec2(1.0, 0.0)), blend.x);
    float bottom = mix(hash(cell + vec2(0.0, 1.0)), hash(cell + vec2(1.0, 1.0)), blend.x);
    return mix(top, bottom, blend.y);
}
float surface(vec2 point) {
    vec2 bend = vec2(noise(point * 1.1 + vec2(3.0 + phase, 7.0)), noise(point * 1.1 + vec2(9.2, 1.3 - phase)));
    return noise(point * 0.9 + bend * 2.6 + phase * 0.35);
}
vec3 stop(vec3 color, vec3 next, float from, float to, float value) {
    return mix(color, next, smoothstep(from, to, value));
}
vec3 iron(float value) {
    vec3 color = vec3(0.031, 0.035, 0.039);
    color = stop(color, vec3(0.149, 0.157, 0.165), 0.0, 0.22, value);
    color = stop(color, vec3(0.47, 0.482, 0.49), 0.22, 0.4, value);
    color = stop(color, vec3(0.949, 0.949, 0.933), 0.4, 0.5, value);
    color = stop(color, vec3(0.588, 0.596, 0.6), 0.5, 0.56, value);
    color = stop(color, vec3(0.173, 0.18, 0.188), 0.56, 0.7, value);
    color = stop(color, vec3(0.667, 0.588, 0.541), 0.7, 0.85, value);
    return stop(color, vec3(0.98, 0.839, 0.745), 0.85, 1.0, value);
}
vec3 molten(float value) {
    vec3 color = vec3(0.157, 0.047, 0.016);
    color = stop(color, vec3(0.47, 0.11, 0.024), 0.0, 0.25, value);
    color = stop(color, vec3(0.839, 0.259, 0.047), 0.25, 0.42, value);
    color = stop(color, vec3(1.0, 0.886, 0.667), 0.42, 0.52, value);
    color = stop(color, vec3(1.0, 0.549, 0.173), 0.52, 0.6, value);
    color = stop(color, vec3(0.588, 0.141, 0.031), 0.6, 0.8, value);
    return stop(color, vec3(1.0, 0.69, 0.329), 0.8, 1.0, value);
}
void main() {
    vec2 point = place * size / 210.0 + vec2(4.4, 2.1);
    float gap = 0.012;
    float level = surface(point);
    vec2 slope = vec2(surface(point + vec2(gap, 0.0)) - level, surface(point + vec2(0.0, gap)) - level) / gap;
    float steep = sqrt(dot(slope, slope) + 0.55);
    float light = clamp(slope.y / steep * 0.5 + 0.5 + 0.18 * slope.x / steep + 0.07 * sin(level * 22.0) - 0.02, 0.0, 1.0);
    float shown = smoothstep(0.29, 0.68, place.x);
    result = vec4(mix(vec3(0.067, 0.071, 0.075), mix(iron(light), molten(light), heat), shown), 1.0);
}
