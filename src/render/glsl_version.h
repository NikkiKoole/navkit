// glsl_version.h - The first line of every NavKit shader, so one shader source serves both
// builds: desktop GL 3.3 (GLSL 330) and the web build's WebGL2 (GLSL ES 3.00, `make web`).
// The two languages match for what our shaders use (in/out, flat, texture(), instancing);
// ES only needs the precision lines. Write shaders as GLSL_VERSION "in vec2 ...;\n" ...
#ifndef GLSL_VERSION_H
#define GLSL_VERSION_H

#if defined(PLATFORM_WEB)
#define GLSL_VERSION "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
#define GLSL_VERSION "#version 330\n"
#endif

#endif
