#version 320 es
precision highp float;

layout(location = 0) in highp float highValue;
layout(location = 1) in mediump vec2 mediumValue;
layout(location = 0) out highp vec2 color;

void main()
{
    color = vec2(highValue) * mediumValue;
}
