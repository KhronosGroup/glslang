#version 320 es

// gl_ClipDistance and gl_CullDistance are added to the gl_PerVertex blocks by
// GL_EXT_clip_cull_distance, which this shader does not enable. Relaxed errors
// accept them with a warning.

layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;

void main()
{
    for (int i = 0; i < 3; ++i) {
        gl_Position = gl_in[i].gl_Position;
        gl_ClipDistance[0] = gl_in[i].gl_ClipDistance[0];
        gl_CullDistance[1] = gl_in[i].gl_CullDistance[1];
        EmitVertex();
    }

    EndPrimitive();
}
