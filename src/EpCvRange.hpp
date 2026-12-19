#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace epCv {
inline const std::vector<std::string>& ranges() {
    static const std::vector<std::string> names = {
        "0–10 V", "0–5 V", "0–3 V", "0–2 V", "0–1 V",
        "±10 V", "±5 V", "±3 V", "±2 V", "±1 V"
    };
    return names;
}

inline float voltage(double position, int range) {
    // Order matches the Output range menu: five unipolar ranges, then five bipolar ranges.
    static const float spans[]={10,5,3,2,1,20,10,6,4,2};
    static const bool bipolar[]={false,false,false,false,false,true,true,true,true,true};
    range=std::max(0,std::min(9,range));
    return float(position)*spans[range]-(bipolar[range] ? spans[range]*0.5f : 0.f);
}
}
