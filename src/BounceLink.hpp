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

// Message from Bounce View back to Bounce, one per audio sample.
// Bounce View writes it; Bounce reads it.
struct BounceViewLink {
    float smooth=0.f; // 0 to 1
};
