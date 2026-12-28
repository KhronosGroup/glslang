#version 460

out vec4 o;

uniform texture2D tex;
uniform texture2D texs[2];
uniform sampler smp;

struct TexSampler {
    texture2D t;
    sampler s;
};
uniform TexSampler ts;

flat in int i;

// These arguments are built from parameters, and must not be replaced by a new variable
vec4 fromParams(texture2D t, sampler s) {
    return texture(sampler2D(t, s), vec2(0));
}

vec4 fromParamArray(texture2D t[2], sampler s, int index) {
    return texture(sampler2D(t[index], s), vec2(0));
}

vec4 fromIndexedParam(texture2D t[2], sampler s, int index) {
    return fromParams(t[index], s);
}

vec4 fromParamStruct(TexSampler p) {
    return texture(sampler2D(p.t, p.s), vec2(0));
}

vec4 fromParamAndUniform(texture2D t) {
    return texture(sampler2D(t, smp), vec2(0));
}

void main() {
    o = fromParams(tex, smp) + fromParamArray(texs, smp, i) + fromIndexedParam(texs, smp, i) + fromParamStruct(ts) + fromParamAndUniform(tex);
}
