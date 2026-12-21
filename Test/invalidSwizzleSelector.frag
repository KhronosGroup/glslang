#version 450

in vec4 v;
in vec2 v2;
out vec4 o;

void main()
{
    // Valid swizzles.
    o = v.xyzw;
    o = v.abgr;
    o.xy = v2.ts;

    // Every swizzle below is an error, wherever the bad character is.
    float f;
    f = length(v.m);    // ERROR, unknown swizzle selection
    f = length(v.foo);  // ERROR, unknown swizzle selection
    f = length(v.x0);   // ERROR, unknown swizzle selection
    f = length(v.xm);   // ERROR, unknown swizzle selection
    f = length(v.xym);  // ERROR, unknown swizzle selection
    f = length(v.xyzm); // ERROR, unknown swizzle selection
    f = length(v.xmy);  // ERROR, unknown swizzle selection
    f = length(v.mxy);  // ERROR, unknown swizzle selection
    f = length(v.xg);   // ERROR, selectors not from the same set
    f = length(v2.z);   // ERROR, selection out of range
}
