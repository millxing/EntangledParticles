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
// Smoothing time constant in seconds for a knob value in [0, 1].
// 0 = off (0 s); exponential curve from ~60 ms at 10% and ~0.53 s at 50% to 2.5 s at 100%.
inline double smoothingTime(float amount) {
    if(!std::isfinite(amount) || amount<=0.f) return 0.;
    double clamped=std::min(1.,double(amount));
    return 0.2*(std::pow(13.5,clamped)-1.);
}

// Precomputed coefficients for bounce::Smoother; updated only when smooth or sampleTime changes.
struct SmoothingCoeffs {
    bool active=false;
    double a1=0., a2=0., a3=0.;
    double statAlpha=0., alignAlpha=0., gainRiseAlpha=0., gainFallAlpha=0.;

    void update(float amount, double sampleTime) {
        double tau=smoothingTime(amount);
        if(tau<=sampleTime*0.25 || sampleTime<=0.) {
            active=false;
            return;
        }
        active=true;
        // 2-pole Butterworth TPT state-variable filter (Q = 1/sqrt(2), k = sqrt(2)).
        const double kPi=3.14159265358979323846;
        const double k=1.4142135623730951;
        double g=std::tan(std::min(0.49*kPi,0.5*sampleTime/tau));
        a1=1./(1.+g*(g+k));
        a2=g*a1;
        a3=g*a2;
        double statTau=std::max(1.5,2.0*tau);
        statAlpha=-std::expm1(-sampleTime/statTau);
        alignAlpha=-std::expm1(-sampleTime/(1.5*tau));
        gainRiseAlpha=-std::expm1(-sampleTime/std::max(0.8,1.5*tau));
        gainFallAlpha=-std::expm1(-sampleTime/std::max(0.3,0.5*tau));
    }
};

// 2-pole Butterworth low-pass filter with matched-spread makeup gain and smooth edge limiting.
// Preserves CV variability as smoothing increases, while returning raw untouched when off.
struct Smoother {
    double ic1=0., ic2=0.;
    double meanRaw=0., meanLp=0.;
    double varRaw=0., varRawAligned=0., varLp=0.;
    double avgLag=0.;
    double gain=1.;
    bool initialized=false;

    void reset() {
        ic1=ic2=meanRaw=meanLp=varRaw=varRawAligned=varLp=avgLag=0.;
        gain=1.;
        initialized=false;
    }

    static double softLimit(double v, double margin) {
        if(margin<=1e-9) return std::max(0.,std::min(1.,v));
        double hi=1.-margin;
        if(v>hi) return hi+margin*std::tanh((v-hi)/margin);
        if(v<margin) return margin-margin*std::tanh((margin-v)/margin);
        return v;
    }

    double process(double raw, const SmoothingCoeffs& c) {
        if(!initialized || !c.active) {
            ic1=0.; ic2=raw;
            meanRaw=raw; meanLp=raw;
            varRaw=0.; varRawAligned=0.; varLp=0.;
            avgLag=0.;
            gain=1.;
            initialized=true;
            return raw;
        }
        // 2-pole Butterworth TPT SVF low-pass output.
        double v3=raw-ic2;
        double v1=c.a1*ic1+c.a2*v3;
        double v2=ic2+c.a2*ic1+c.a3*v3;
        ic1=2.*v1-ic1;
        ic2=2.*v2-ic2;
        double lp=v2;

        // Running mean and variance of raw and filtered signals.
        double dr=raw-meanRaw;
        meanRaw+=dr*c.statAlpha;
        varRaw+=(dr*(raw-meanRaw)-varRaw)*c.statAlpha;
        varRawAligned+=(varRaw-varRawAligned)*c.alignAlpha;

        double dl=lp-meanLp;
        meanLp+=dl*c.statAlpha;
        varLp+=(dl*(lp-meanLp)-varLp)*c.statAlpha;

        // Signed lag between raw and filtered means: ~0 on oscillations, large on step jumps.
        avgLag+=((meanRaw-meanLp)-avgLag)*c.alignAlpha;

        const double eps=2e-5;
        const double maxGain=20.;
        double targetGain=1.;
        if(varRawAligned>eps) {
            double denom=varLp+3.*avgLag*avgLag+eps;
            targetGain=std::sqrt((varRawAligned+eps)/denom);
            targetGain=std::max(1.,std::min(maxGain,targetGain));
        }
        double gainAlpha=(targetGain>gain) ? c.gainRiseAlpha : c.gainFallAlpha;
        gain+=(targetGain-gain)*gainAlpha;

        double out=meanLp+(lp-meanLp)*gain;
        double margin=0.08*std::min(1.,(gain-1.)/0.5);
        return softLimit(out,margin);
    }
};
}
