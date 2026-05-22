// SimplexNoise1234
// Copyright 2003-2011, Stefan Gustavson
// Public domain software.

#ifndef SIMPLEX_NOISE_1234_H
#define SIMPLEX_NOISE_1234_H

class SimplexNoise1234 {
public:
    static float noise(float x);
    static float noise(float x, float y);
    static float noise(float x, float y, float z);
    static float noise(float x, float y, float z, float w);

private:
    static unsigned char perm[];
    static float grad(int hash, float x);
    static float grad(int hash, float x, float y);
    static float grad(int hash, float x, float y, float z);
    static float grad(int hash, float x, float y, float z, float t);
};

#endif
