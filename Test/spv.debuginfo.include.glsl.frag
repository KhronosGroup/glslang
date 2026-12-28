#version 450

#extension GL_GOOGLE_include_directive : require
#include "spv.debuginfo.include.glsl.h"

vec4 mainFileFunction(vec4 v) {
	return -v;
}

void main() {
	Struct s;
	s.headerStructItem = headerFunction(mainFileFunction(headerUboItem));
	headerOut = s.headerStructItem;
}

// DO NOT allow this file's line count to exceed the line count of spv.debuginfo.include.glsl.h or the test will no longer test what it's supposed to