#version 450

// The parser has to read the token after an unbraced 'if' to look for an 'else'.
// When that 'if' ends a loop, the token is outside the loop, and must not find the loop's variables.

in vec4 color;
out vec4 result;

int same = 1;     // same type as the loop variable
vec3 different;   // not the type of the loop variable

void main()
{
    int count = 0;

    for (int same = 0; same < 4; same++)
        if (same > 1)
            count++;
    same = count;

    for (int different = 0; different < 4; different++)
        if (different > 1)
            count++;
    different = color.rgb;

    while (bool same = count > 8)
        if (same)
            count--;
    same += 2;

    for (int same = 0; same < 4; same++)
        for (int different = 0; different < 4; different++)
            if (different > same)
                count++;
            else if (same > 2)
                count--;
    same++;

    result = vec4(different, float(same + count));
}
