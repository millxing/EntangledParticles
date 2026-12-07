#include "BounceCore.hpp"
#include <cassert>
#include <iostream>
int main() {
    for(double start : {0.,0.0001,0.1,0.25,0.4999,0.5,0.75,0.9999,1.}) {
        bounce::Ball b; b.drop(start);
        for(int i=0;i<1000000;++i) {
            b.step(0.0005);
            assert(std::isfinite(b.x) && std::isfinite(b.y));
            assert(b.x*b.x+b.y*b.y<=1.00000001);
            assert(b.y<=1e-8);
            assert(std::abs((b.vx*b.vx+b.vy*b.vy)*0.5+b.y)<1e-8);
            if(start==0.5) assert(b.x==0);
        }
    }
    for(int r=0;r<10;++r) {
        const float top[]={10,5,3,2,1,10,5,3,2,1};
        const bool bipolar=r>=5;
        assert(bounce::voltage(1,r)==top[r]);
        assert(bounce::voltage(0,r)==(bipolar ? -top[r] : 0));
        assert(bounce::voltage(0.5,r)==(bipolar ? 0 : top[r]*0.5f));
    }
    {   // Skimming the wall near the rim must not count as thousands of bounces.
        bounce::Ball b; b.drop(1.0);
        for(int i=0;i<200000;++i) b.step(0.0005); // 100 simulated seconds
        assert(b.impacts>5 && b.impacts<300);
        assert(b.drops==1);
    }
    std::cout<<"Long-run containment, zero energy drift, centered drop and ranges passed\n";
}
