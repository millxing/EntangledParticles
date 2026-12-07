#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bounce {
// A wall hit counts as a bounce only if the speed into the wall is at least this.
// A ball near the rim skims the wall in thousands of tiny hops; they do not count.
// This affects the bounce counter only, never the motion.
constexpr double kMinBounceSpeed=0.1;
// Unit semicircle: rim y=0, bottom y=-1. Gravity=1; energy=0
// for a ball released at rest from the rim. No friction or damping.
struct Ball {
    double x=0, y=0, vx=0, vy=0;
    // Counters for display and trigger outputs; they never affect the physics.
    uint32_t impacts=0, drops=0;
    void drop(double normalized) {
        // Avoid the singular, exactly tangent contact at either rim endpoint.
        x=std::max(-0.999999, std::min(0.999999, 2*normalized-1));
        y=vx=vy=0;
        ++drops;
    }
    double position() const { return std::max(0., std::min(1., (x+1)*0.5)); }
    double radiusAt(double t) const {
        double px=x+vx*t, py=y+vy*t-0.5*t*t;
        return px*px+py*py;
    }
    void flight(double t) { x+=vx*t; y+=vy*t-0.5*t*t; vy-=t; }
    void step(double dt) {
        // Small bounded steps; find the ballistic impact, reflect at the normal,
        // then integrate the remainder. No stochastic kicks or energy loss.
        for (int impact=0; impact<16 && dt>1e-12; ++impact) {
            if (radiusAt(dt)<=1.) { flight(dt); return; }
            double lo=0, hi=dt;
            for(int j=0;j<40;++j) {
                double mid=(lo+hi)*0.5;
                if(radiusAt(mid)>1.) hi=mid; else lo=mid;
            }
            flight(lo);
            double r=std::hypot(x,y), nx=x/r, ny=y/r;
            double normal=vx*nx+vy*ny;
            vx-=2*normal*nx; vy-=2*normal*ny;
            if(std::fabs(normal)>=kMinBounceSpeed) ++impacts;
            // Remove only roundoff drift from the known conserved energy.
            double speed=std::hypot(vx,vy);
            if(speed>0) { double correction=std::sqrt(std::max(0.,-2*y))/speed; vx*=correction; vy*=correction; }
            dt-=lo;
        }
    }
};
inline float voltage(double position, int range) {
    // Order matches the Output range menu: five unipolar ranges, then five bipolar ranges.
    static const float spans[]={10,5,3,2,1,20,10,6,4,2};
    static const bool bipolar[]={false,false,false,false,false,true,true,true,true,true};
    range=std::max(0,std::min(9,range));
    return float(position)*spans[range]-(bipolar[range] ? spans[range]*0.5f : 0.f);
}
}
