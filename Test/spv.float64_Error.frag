#version 450

#extension GL_EXT_shader_explicit_arithmetic_types_float64: require

// Derivatives and interpolation functions are defined for 32-bit (and, with
// extensions, 16-bit) floating-point types only.

void main()
{
}

in flat f64vec3 if64v;

void builtinFragProcFuncs()
{
    f64vec3 f64v;

    // Derivative
    f64v.x  = dFdx(if64v.x);
    f64v.y  = dFdy(if64v.y);
    f64v.xy = dFdxFine(if64v.xy);
    f64v.xy = dFdyFine(if64v.xy);
    f64v    = dFdxCoarse(if64v);
    f64v    = dFdyCoarse(if64v);

    f64v.x  = fwidth(if64v.x);
    f64v.xy = fwidthFine(if64v.xy);
    f64v    = fwidthCoarse(if64v);

    // Interpolation
    f64v.x  = interpolateAtCentroid(if64v.x);
    f64v.xy = interpolateAtSample(if64v.xy, 1);
    f64v    = interpolateAtOffset(if64v, f64vec2(0.5f));
}

// The same with the core double types, which need no extension.
flat in dvec2 idv;

void coreDoubleFuncs()
{
    dvec2 dv = dFdx(idv) + dFdy(idv) + fwidth(idv);
    dv += interpolateAtCentroid(idv);
}
