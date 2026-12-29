#version 450

layout(constant_id = 1) const int sc = 3;

layout(location = 0) flat in int selector;
layout(location = 0) out vec4 color;

void main()
{
    color = vec4(0.0);

    switch (selector) {
    case sc:
        color = vec4(1.0);
        break;
    case sc + 1:
        color = vec4(2.0);
        break;
    default:
        break;
    }
}
