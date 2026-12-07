#include "QuantizzCore.hpp"
#include <cassert>
#include <iostream>
using namespace quantizz;
static void near(float a, float b) { assert(std::abs(a - b) < 0.000004f); }
int main() {
    assert(scaleCount == 35);
    const int expectedCounts[] = {7,7,7,7,7,7,7,6,8,8,6,5,5,7,7,7,7,7,7,7,7,8,7,7,5,5,5,5,5,5,9,8,6,8,10};
    for (int s = 0; s < scaleCount; ++s) {
        assert(scales[s].count == expectedCounts[s]); assert(scales[s].notes[0] == 0);
        for (int d = 1; d < scales[s].count; ++d) {
            assert(scales[s].notes[d] > scales[s].notes[d-1]); assert(scales[s].notes[d] < 12);
        }
    }
    // C minor -> F major: degree mapping, not constant transposition.
    const int expected[] = {5, 7, 9, 10, 12, 14, 16};
    for (int d = 0; d < 7; ++d) near(convert(scales[1].notes[d]/12.f, 0, 1, 5, 0), expected[d]/12.f);
    // F major pentatonic -> A minor pentatonic.
    for (int d = 0; d < 5; ++d)
        near(convert((5 + scales[12].notes[d])/12.f, 5, 12, 9, 11), (9 + scales[11].notes[d])/12.f);
    assert(convert(0.234f, 0, 12, 2, 2) == 0.234f); // Mismatched cardinality.
    assert(convert(1.f/12, 0, 1, 5, 0) == 1.f/12); // Off-scale C#.
    assert(convert(0.02f, 0, 1, 5, 0) == 0.02f); // Continuous pitch is not quantized.
    near(convert(0.00005f, 0, 1, 5, 0), 5.f/12 + 0.00005f); // Preserve small input residual.
    near(quantize(0.125f, 0, 0), 2.f/12); // D is closer than E.
    near(quantize(0.25f, 0, 0), 2.f/12); // Exact D/E midpoint rounds down.
    near(quantize(0.99f, 0, 0), 1.f); // Cross octave.
    near(quantize(-0.01f, 0, 0), 0.f);
    near(quantize(-0.125f, 0, 0), -1.f/12);
    long mappings = 0;
    for (int a = 0; a < scaleCount; ++a) for (int b = 0; b < scaleCount; ++b) {
        for (int requested = 0; requested < scaleCount; ++requested) {
            assert(compatible(selectableTarget(requested, b, b, true), b));
            assert(selectableTarget(requested, a, b, false) == requested);
        }
        if (!compatible(a, b)) continue;
        for (int ar = 0; ar < 12; ++ar) for (int br = 0; br < 12; ++br)
            for (int o = -5; o <= 5; ++o) for (int d = 0; d < scales[a].count; ++d) {
                float in = o + (ar + scales[a].notes[d])/12.f;
                float out = convert(in, ar, a, br, b);
                near(out, o + (br + scales[b].notes[d])/12.f);
                near(convert(out, br, b, ar, a), in);
                near(quantize(in, ar, a), in);
                ++mappings;
            }
    }
    // Sweep every root/scale and verify output membership and nearest distance.
    for (int s = 0; s < scaleCount; ++s) for (int r = 0; r < 12; ++r)
        for (int sample = -2400; sample <= 2400; ++sample) {
            float in = sample / 1200.f, out = quantize(in, r, s);
            double note = std::round(double(out)*12 - r);
            int pc = int(std::fmod(note, 12)); if (pc < 0) pc += 12;
            bool member = false;
            for (int d = 0; d < scales[s].count; ++d) member |= scales[s].notes[d] == pc;
            assert(member);
            for (int o = -4; o <= 3; ++o) for (int d = 0; d < scales[s].count; ++d) {
                float candidate = o + (r + scales[s].notes[d])/12.f;
                assert(std::abs(out-in) <= std::abs(candidate-in) + 0.000001f);
            }
        }
    for (float invalid : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()}) {
        assert(quantize(invalid, 0, 0) == 0); assert(convert(invalid, 0, 0, 5, 1) == 0);
    }
    // Scalar shifts span adjacent octaves correctly for every scale/root/degree.
    for (int s = 0; s < scaleCount; ++s) for (int root = 0; root < 12; ++root)
        for (int octave = -3; octave <= 3; ++octave) for (int d = 0; d < scales[s].count; ++d)
            for (int shift = -7; shift <= 7; ++shift) {
                float in = octave + (root + scales[s].notes[d])/12.f;
                float out = transpose(in, root, s, shift);
                near(transpose(out, root, s, -shift), in);
                assert(degreeIndex(out, root, s) >= 0);
                if (shift > 0) assert(out > in);
                if (shift < 0) assert(out < in);
                if (shift == 0) assert(out == in);
                if (shift == scales[s].count) near(out, in + 1.f);
                if (shift == -scales[s].count) near(out, in - 1.f);
                if (shift > 0) near(out, transpose(transpose(in, root, s, shift-1), root, s, 1));
                if (shift < 0) near(out, transpose(transpose(in, root, s, shift+1), root, s, -1));
            }
    near(transpose(0.f, 0, 0, -1), -1.f/12);
    near(transpose(0.f, 0, 11, -7), -17.f/12); // Five-note scale spans more than an octave.
    near(transpose(0.00005f, 0, 0, 1), 2.f/12 + 0.00005f);
    assert(transpose(1.f/12, 0, 0, 1) == 1.f/12); // Off-scale is not snapped.
    assert(transposeSteps(0, 0.49f) == 0);
    assert(transposeSteps(0, 0.5f) == 1);
    assert(transposeSteps(0, -0.5f) == -1);
    assert(transposeSteps(5, 6) == 7);
    assert(transposeSteps(-5, -6) == -7);
    assert(transposeSteps(3, -2) == 1);
    assert(transposeSteps(0, std::numeric_limits<float>::max()) == 7);
    assert(transposeSteps(2, std::numeric_limits<float>::quiet_NaN()) == 2);
    std::cout << "Passed: " << mappings << " degree mappings, inverse mappings, all-scale quantization sweeps and selector constraints.\n";
}
