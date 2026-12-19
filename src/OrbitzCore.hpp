#pragma once
#include <cmath>
#include <cstdint>

namespace orbitz {
inline double wrap(double x) { return x - std::floor(x); }

// A seeded, smooth 2D field. Quintic interpolation gives adjacent cells
// matching first and second derivatives even at a lattice crossing.
inline double lattice(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x)*0x9e3779b1u + uint32_t(y)*0x85ebca77u + seed*0xc2b2ae3du;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h / 2147483647.5 - 1.;
}
inline double fade(double x) { return x*x*x*(x*(6*x-15)+10); }
inline double field(double x, double y, uint32_t seed) {
    int i = int(std::floor(x)), j = int(std::floor(y));
    double u = fade(x-i), v = fade(y-j);
    return (1-v)*((1-u)*lattice(i,j,seed)+u*lattice(i+1,j,seed))
             + v*((1-u)*lattice(i,j+1,seed)+u*lattice(i+1,j+1,seed));
}

struct Curve {
    int seed = 42;
    double density = 8, detail = .35, smooth = .25;
    double sample(double phase, double drift, int channel = 0) const {
        // Keep the original mono field on channel zero. Reserve separate
        // seed ranges for each channel, including all four detail layers.
        const int channelSeed = seed + channel*65536;
        const double turn = 6.283185307179586;
        double angle = turn*wrap(phase);
        double radius = density/turn;
        double x = radius*std::cos(angle) + .37 + drift;
        double y = radius*std::sin(angle) + .61;
        // Smooth in space so reversing or freezing phase needs no filter state.
        double sum = 0, weight = 1, total = 0;
        for (int k=0; k<4; ++k) {
            double scale = (1<<k)/(1.+smooth);
            sum += weight*field(x*scale,y*scale,channelSeed+k*10001);
            total += weight;
            weight *= detail*.75*(1.-smooth);
            if (weight == 0) break;
        }
        return sum/total;
    }
};
}
