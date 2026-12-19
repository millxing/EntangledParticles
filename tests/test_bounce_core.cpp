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
    {   // Smoothing curve, 2-pole Butterworth sample-rate independence, constant invariance,
        // and matched-spread makeup gain on a bouncing ball.
        assert(bounce::smoothingTime(0.f)==0.);
        assert(bounce::smoothingTime(-0.5f)==0.);
        assert(bounce::smoothingTime(std::nanf(""))==0.);
        assert(std::abs(bounce::smoothingTime(1.f)-2.5)<1e-9);
        assert(std::abs(bounce::smoothingTime(2.f)-2.5)<1e-9);
        assert(bounce::smoothingTime(0.1f)>0.04 && bounce::smoothingTime(0.25f)>0.15);
        assert(bounce::smoothingTime(0.25f)<bounce::smoothingTime(0.5f));
        assert(bounce::smoothingTime(0.5f)<bounce::smoothingTime(0.75f));

        // Off = exact bypass; constant input stays constant with gain == 1.
        bounce::SmoothingCoeffs off; off.update(0.f,1./48000.);
        assert(!off.active);
        bounce::Smoother sOff;
        assert(sOff.process(0.123456,off)==0.123456);
        assert(sOff.process(0.987654,off)==0.987654);

        bounce::SmoothingCoeffs cConst; cConst.update(0.75f,1./48000.);
        bounce::Smoother sConst;
        for(int i=0;i<48000;++i) {
            double o=sConst.process(0.5,cConst);
            assert(std::abs(o-0.5)<1e-12);
        }
        assert(std::abs(sConst.gain-1.)<1e-12);

        // Sample-rate independence across 44.1 / 48 / 96 kHz on a 1 Hz sine.
        double refOut=0.;
        for(double rate : {44100.,48000.,96000.}) {
            bounce::SmoothingCoeffs c; c.update(0.5f,1./rate);
            bounce::Smoother s;
            int n=int(std::round(2.0*rate));
            double out=0.;
            for(int i=0;i<n;++i) {
                double t=double(i)/rate;
                out=s.process(0.5+0.4*std::sin(2.*3.14159265358979323846*t),c);
                assert(std::isfinite(out) && out>=0. && out<=1.);
            }
            if(rate==44100.) refOut=out;
            else assert(std::abs(out-refOut)<2e-3);
        }

        // Variability compensation keeps strong range on a bouncing ball at SPEED=40, SMOOTH=0.75.
        bounce::Ball ball; ball.drop(0.33);
        bounce::SmoothingCoeffs c; c.update(0.75f,1./48000.);
        bounce::Smoother sx, sy;
        double acc=0., sumRx=0., sumRx2=0., sumOx=0., sumOx2=0.;
        int warmup=12*48000, meas=15*48000;
        for(int i=0;i<warmup+meas;++i) {
            acc+=(1./48000.)*(40.*0.05);
            while(acc>=0.0005) { ball.step(0.0005); acc-=0.0005; }
            double rx=ball.position();
            double ry=std::max(0.,std::min(1.,1.+ball.y));
            double ox=sx.process(rx,c), oy=sy.process(ry,c);
            assert(std::isfinite(ox) && ox>=0. && ox<=1.);
            assert(std::isfinite(oy) && oy>=0. && oy<=1.);
            if(i>=warmup) {
                sumRx+=rx; sumRx2+=rx*rx;
                sumOx+=ox; sumOx2+=ox*ox;
            }
        }
        double stdRaw=std::sqrt(std::max(0.,sumRx2/meas-(sumRx/meas)*(sumRx/meas)));
        double stdOut=std::sqrt(std::max(0.,sumOx2/meas-(sumOx/meas)*(sumOx/meas)));
        assert(sx.gain>2.0 && stdOut>0.65*stdRaw);
    }
    std::cout<<"Long-run containment, zero energy drift, centered drop, ranges and smoothing passed\n";
}
