#pragma once
#include <cstdint>

// Message from Bounce to the Bounce View expander, one per audio sample.
// Bounce writes it; the expander reads it. Positions are in bowl units:
// x runs -1 (left rim) to 1 (right rim), y runs -1 (bottom) to 0 (rim).
struct BounceLink {
    int channels=1;
    int range=0;
    double x[16]={}, y[16]={};
    uint32_t impacts[16]={}, drops[16]={};
};
