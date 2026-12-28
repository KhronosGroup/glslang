#version 440

// gl_CullDistance is added to the gl_PerVertex block by GL_ARB_cull_distance,
// which this shader does not enable. Relaxed errors accept it with a warning.

void main()
{
    gl_Position = vec4(1.0);
    gl_CullDistance[0] = 2.0;
}
