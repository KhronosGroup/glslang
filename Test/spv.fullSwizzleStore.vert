#version 450

void main()
{
    vec2 v2;
    v2.yx = vec2(1.0, 2.0);

    vec3 v3;
    v3.zxy = vec3(8.0, 9.0, 10.0);

    vec4 v4;
    v4.ywxz = vec4(3.0, 4.0, 5.0, 6.0);
}
