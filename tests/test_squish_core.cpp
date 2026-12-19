// Tests of the Squish DSP engine (SquishCore.hpp). Run with: make test

#include "SquishCore.hpp"
#include <cstdio>
#include <cmath>

static int failures = 0;
#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static bool closeTo(float a, float b, float eps = 1e-3f) {
	return std::fabs(a - b) <= eps;
}

static const float RATE = 48000.f;
static const float TWO_PI_TEST = 6.28318530718f;

int main() {
	// 1. Static gain reduction curves: hard knee and C1-continuous soft knee.
	{
		// Hard knee 4:1: below threshold = 0 dB; +12 dB over = -9 dB GR.
		CHECK(closeTo(squish::gainReductionDb(-20.f, -6.f, squish::RATIO_4, squish::KNEE_HARD), 0.f));
		CHECK(closeTo(squish::gainReductionDb(-6.f, -6.f, squish::RATIO_4, squish::KNEE_HARD), 0.f));
		CHECK(closeTo(squish::gainReductionDb(6.f, -6.f, squish::RATIO_4, squish::KNEE_HARD), -9.f));
		// Hard knee 8:1: +16 dB over = -14 dB GR.
		CHECK(closeTo(squish::gainReductionDb(10.f, -6.f, squish::RATIO_8, squish::KNEE_HARD), -14.f));
		// Hard knee Limiter: +10 dB over = -10 dB GR (output stays at threshold).
		CHECK(closeTo(squish::gainReductionDb(4.f, -6.f, squish::RATIO_LIMIT, squish::KNEE_HARD), -10.f));
		CHECK(closeTo(squish::transferOutDb(4.f, -6.f, squish::RATIO_LIMIT, squish::KNEE_HARD), -6.f));

		// Soft knee (12 dB width): 0 dB at -W/2, matches hard knee at +W/2, monotonic in between.
		CHECK(closeTo(squish::gainReductionDb(-12.f, -6.f, squish::RATIO_4, squish::KNEE_SOFT), 0.f));
		CHECK(closeTo(squish::gainReductionDb(0.f, -6.f, squish::RATIO_4, squish::KNEE_SOFT), -4.5f));
		float prevGr = 0.f;
		for (int i = -120; i <= 120; ++i) {
			float level = -6.f + i * 0.1f;
			float gr = squish::gainReductionDb(level, -6.f, squish::RATIO_4, squish::KNEE_SOFT);
			CHECK(gr <= prevGr + 1e-5f);
			prevGr = gr;
		}
	}

	// 2. Steady-state compression accuracy on a 1 kHz sine wave (0 dB = 10 V full scale; +12 dB in -> +3 dB out at 4:1).
	{
		auto measureSineOutDb = [](float peakVolts, float& outGrDb) {
			squish::Engine eng;
			eng.setSampleRate(RATE);
			squish::Settings s;
			s.threshDb = -18.f;
			s.ratioId = squish::RATIO_4;
			s.kneeId = squish::KNEE_HARD;
			s.makeupDb = 0.f;
			s.mix = 1.f;

			float outSumSq = 0.f;
			int count = 0;
			for (int i = 0; i < (int) (0.3f * RATE); ++i) {
				float x = peakVolts * std::sin(squish::TWO_PI * 1000.f * i / RATE);
				float y = 0.f;
				eng.processFrame(&x, &x, &y, 1, s);
				if (i >= (int) (0.2f * RATE)) {
					outSumSq += y * y;
					count++;
				}
			}
			outGrDb = eng.grDb[0];
			float outPeakEquiv = std::sqrt(2.f * outSumSq / count);
			return squish::gainToDb(outPeakEquiv / squish::REF_VOLTS);
		};

		float grLow = 0.f, grHigh = 0.f;
		// 2.5 V peak (-12 dB) -> +6 dB over -18 dB threshold; 10 V peak (0 dB) -> +12 dB hotter.
		float outLowDb = measureSineOutDb(2.5f, grLow);
		float outHighDb = measureSineOutDb(10.f, grHigh);
		// Exact 4:1 ratio: +12 dB input increase produces +3 dB output increase and -9 dB additional GR.
		CHECK(closeTo(outHighDb - outLowDb, 3.f, 0.15f));
		CHECK(closeTo(grHigh - grLow, -9.f, 0.15f));
		// Standard 5 V peak Eurorack sine sits near -6 dB (GR near -9 dB at -18 dB threshold).
		float grNom = 0.f;
		measureSineOutDb(5.f, grNom);
		CHECK(closeTo(grNom, -9.f, 0.6f));
	}

	// 3. Low-frequency ripple cleanliness on 80 Hz bass tone with Quick attack.
	{
		squish::Engine eng;
		eng.setSampleRate(RATE);
		squish::Settings s;
		s.threshDb = -18.f;
		s.ratioId = squish::RATIO_4;
		s.kneeId = squish::KNEE_SOFT;
		s.attackId = squish::ATTACK_QUICK;
		s.releaseId = squish::RELEASE_QUICK;

		float minGr = 0.f, maxGr = -100.f;
		for (int i = 0; i < (int) (0.4f * RATE); ++i) {
			float x = 5.f * std::sin(squish::TWO_PI * 80.f * i / RATE);
			float y = 0.f;
			eng.processFrame(&x, &x, &y, 1, s);
			if (i >= (int) (0.25f * RATE)) {
				if (eng.grDb[0] < minGr) minGr = eng.grDb[0];
				if (eng.grDb[0] > maxGr) maxGr = eng.grDb[0];
			}
		}
		// Peak-to-peak GR ripple on an 80 Hz bass sine should stay small (< 1.5 dB).
		CHECK((maxGr - minGr) < 1.5f);
	}

	// 4. Attack and release timing: Quick is measurably faster than Slow.
	{
		auto measureAttack = [](int attackId) {
			squish::Engine eng;
			eng.setSampleRate(RATE);
			squish::Settings s;
			s.threshDb = -18.f;
			s.ratioId = squish::RATIO_4;
			s.kneeId = squish::KNEE_HARD;
			s.attackId = attackId;
			s.releaseId = squish::RELEASE_QUICK;

			float x = 5.f;  // -6 dB DC step (+12 dB over -> target -9 dB GR)
			float y = 0.f;
			for (int i = 0; i < (int) (0.005f * RATE); ++i)
				eng.processFrame(&x, &x, &y, 1, s);
			return eng.grDb[0];  // more negative = faster attack
		};
		float grQuick = measureAttack(squish::ATTACK_QUICK);
		float grSlow = measureAttack(squish::ATTACK_SLOW);
		CHECK(grQuick < grSlow - 2.f);

		auto measureRelease = [](int releaseId) {
			squish::Engine eng;
			eng.setSampleRate(RATE);
			squish::Settings s;
			s.threshDb = -18.f;
			s.ratioId = squish::RATIO_4;
			s.kneeId = squish::KNEE_HARD;
			s.attackId = squish::ATTACK_QUICK;
			s.releaseId = releaseId;

			float x = 5.f, y = 0.f;
			for (int i = 0; i < (int) (0.1f * RATE); ++i)
				eng.processFrame(&x, &x, &y, 1, s);
			x = 0.f;
			for (int i = 0; i < (int) (0.06f * RATE); ++i)
				eng.processFrame(&x, &x, &y, 1, s);
			return eng.grDb[0];  // closer to 0 = faster release
		};
		float relQuick = measureRelease(squish::RELEASE_QUICK);
		float relSlow = measureRelease(squish::RELEASE_SLOW);
		CHECK(relQuick > relSlow + 2.f);
	}

	// 5. Makeup sits BEFORE Mix: at Mix = 0%, output equals dry even with +24 dB makeup.
	{
		squish::Engine eng;
		eng.setSampleRate(RATE);
		squish::Settings s;
		s.threshDb = -18.f;
		s.makeupDb = 24.f;
		s.mix = 0.f;
		float x = 3.f, y = 0.f;
		for (int i = 0; i < (int) (0.05f * RATE); ++i)
			eng.processFrame(&x, &x, &y, 1, s);
		CHECK(closeTo(y, 3.f, 1e-4f));
	}

	// 6. Clickless bypass: fades to exact dry passthrough (bypassing compression AND makeup).
	{
		squish::Engine eng;
		eng.setSampleRate(RATE);
		squish::Settings s;
		s.threshDb = -18.f;
		s.makeupDb = 18.f;
		s.mix = 1.f;
		s.bypassed = false;
		float x = 4.f, y = 0.f;
		for (int i = 0; i < (int) (0.05f * RATE); ++i)
			eng.processFrame(&x, &x, &y, 1, s);
		float activeOut = y;
		CHECK(std::fabs(activeOut - x) > 1.f);

		s.bypassed = true;
		// First sample after bypass toggles should not jump abruptly (smooth 10 ms fade).
		eng.processFrame(&x, &x, &y, 1, s);
		CHECK(std::fabs(y - activeOut) < 0.25f);
		for (int i = 0; i < (int) (0.02f * RATE); ++i)
			eng.processFrame(&x, &x, &y, 1, s);
		CHECK(closeTo(y, 4.f, 1e-4f));
	}

	// 7. Polyphony linking modes (Auto, Independent, Stereo Pairs, All).
	{
		auto runLink = [](int linkId, int channels) {
			squish::Engine eng;
			eng.setSampleRate(RATE);
			squish::Settings s;
			s.threshDb = -18.f;
			s.ratioId = squish::RATIO_4;
			s.kneeId = squish::KNEE_HARD;
			s.linkId = linkId;

			float in[4] = {5.f, 0.2f, 0.2f, 0.2f};
			float out[4] = {0.f, 0.f, 0.f, 0.f};
			for (int i = 0; i < (int) (0.1f * RATE); ++i)
				eng.processFrame(in, in, out, channels, s);
			return eng;
		};

		// Auto with 2 channels: RMS-averaged pair (5 V & 0.2 V -> ~3.54 V = -9 dB -> +9 dB over -18 -> ~-6.75 dB GR).
		squish::Engine auto2 = runLink(squish::LINK_AUTO, 2);
		CHECK(closeTo(auto2.grDb[0], -6.75f, 0.2f));
		CHECK(closeTo(auto2.grDb[1], auto2.grDb[0], 1e-4f));

		// Auto with 4 channels: independent per channel.
		squish::Engine auto4 = runLink(squish::LINK_AUTO, 4);
		CHECK(auto4.grDb[0] < -8.f);
		CHECK(closeTo(auto4.grDb[1], 0.f, 1e-4f));
		CHECK(closeTo(auto4.grDb[2], 0.f, 1e-4f));

		// Independent with 2 channels: ch 1 unaffected.
		squish::Engine ind2 = runLink(squish::LINK_INDEPENDENT, 2);
		CHECK(ind2.grDb[0] < -8.f);
		CHECK(closeTo(ind2.grDb[1], 0.f, 1e-4f));

		// Stereo pairs with 4 channels: (0,1) linked, (2,3) unaffected.
		squish::Engine pairs4 = runLink(squish::LINK_STEREO_PAIRS, 4);
		CHECK(closeTo(pairs4.grDb[1], pairs4.grDb[0], 1e-4f));
		CHECK(closeTo(pairs4.grDb[2], 0.f, 1e-4f));
		CHECK(closeTo(pairs4.grDb[3], 0.f, 1e-4f));

		// All linked with 4 channels: all 4 share average RMS GR.
		squish::Engine all4 = runLink(squish::LINK_ALL, 4);
		CHECK(all4.grDb[0] < -4.f);
		for (int c = 1; c < 4; ++c)
			CHECK(closeTo(all4.grDb[c], all4.grDb[0], 1e-4f));
	}

	// 8. Sidechain 80 Hz HPF reduces sub-bass pumping while passing 1 kHz.
	{
		auto runTone = [](float freqHz, bool scHpf) {
			squish::Engine eng;
			eng.setSampleRate(RATE);
			squish::Settings s;
			s.threshDb = -18.f;
			s.ratioId = squish::RATIO_4;
			s.kneeId = squish::KNEE_HARD;
			s.scHpf = scHpf;
			float y = 0.f;
			for (int i = 0; i < (int) (0.3f * RATE); ++i) {
				float x = 5.f * std::sin(squish::TWO_PI * freqHz * i / RATE);
				eng.processFrame(&x, &x, &y, 1, s);
			}
			return eng.grDb[0];
		};
		float subNoHpf = runTone(20.f, false);
		float subHpf = runTone(20.f, true);
		float hiNoHpf = runTone(1000.f, false);
		float hiHpf = runTone(1000.f, true);
		CHECK(subNoHpf < -5.f);
		CHECK(subHpf > subNoHpf + 4.f);  // HPF strongly reduces 20 Hz compression
		CHECK(closeTo(hiHpf, hiNoHpf, 0.25f));  // 1 kHz virtually unchanged
	}

	// 9. NaN / Inf resilience and reset().
	{
		squish::Engine eng;
		eng.setSampleRate(RATE);
		squish::Settings s;
		float bad = NAN, out = 0.f;
		eng.processFrame(&bad, &bad, &out, 1, s);
		CHECK(std::isfinite(out));
		bad = INFINITY;
		eng.processFrame(&bad, &bad, &out, 1, s);
		CHECK(std::isfinite(out));
		eng.reset();
		CHECK(closeTo(eng.grDb[0], 0.f));
	}

	// 10. Output soft limit: identity to 8 V, tanh bend, never above 10 V.
	{
		for (float x = -8.f; x <= 8.f; x += 0.01f)
			CHECK(squish::softLimitVolts(x) == x);
		CHECK(squish::softLimitVolts(8.f) == 8.f);
		CHECK(squish::softLimitVolts(-8.f) == -8.f);
		CHECK(squish::softLimitVolts(0.f) == 0.f);
		bool bounded = true, odd = true, monotonic = true, below = true;
		float prev = squish::softLimitVolts(-1000.f);
		for (float x = -1000.f; x <= 1000.f; x += 0.05f) {
			float y = squish::softLimitVolts(x);
			if (!(std::fabs(y) <= 10.f))
				bounded = false;
			if (squish::softLimitVolts(-x) != -y)
				odd = false;
			if (y < prev)
				monotonic = false;
			if (std::fabs(x) <= 20.f && std::fabs(x) > 8.f && !(std::fabs(y) < 10.f))
				below = false;
			prev = y;
		}
		CHECK(bounded);
		CHECK(odd);
		CHECK(monotonic);
		CHECK(below);
		CHECK(std::fabs(squish::softLimitVolts(1e30f)) <= 10.f);
		CHECK(std::fabs(squish::softLimitVolts(-1e30f)) <= 10.f);
		// Continuous at 8 V (no step, no slope kink: slope is 1 on both sides).
		float eps = 1e-3f;
		CHECK(closeTo(squish::softLimitVolts(8.f + eps), 8.f + eps, 1e-5f));
		CHECK(closeTo(squish::softLimitVolts(8.f - eps), 8.f - eps, 1e-6f));
		CHECK(squish::softLimitVolts(8.01f) > 8.f);
		CHECK(squish::softLimitVolts(9.f) < 9.f);
		// Same value as the Growl curve in volts: 8 + 2 * tanh((x - 8) / 2).
		CHECK(closeTo(squish::softLimitVolts(12.f), 8.f + 2.f * std::tanh(2.f), 1e-5f));
		CHECK(closeTo(squish::softLimitVolts(-12.f), -(8.f + 2.f * std::tanh(2.f)), 1e-5f));

		// Engine: +24 dB makeup on a hot input stays within 10 V (Soft), exceeds it (Off), bypass is exact.
		for (int mode = 0; mode < 3; ++mode) {
			squish::Engine eng;
			eng.setSampleRate(RATE);
			squish::Settings s;
			s.threshDb = 0.f;
			s.makeupDb = 24.f;
			s.outputLimitId = mode == 1 ? squish::OUTPUT_LIMIT_OFF : squish::OUTPUT_LIMIT_SOFT;
			s.bypassed = mode == 2;
			float peak = 0.f;
			bool same = true;
			for (int i = 0; i < 4800; ++i) {
				float in = 9.f * std::sin(TWO_PI_TEST * 100.f * i / RATE);
				float out = 0.f;
				eng.processFrame(&in, &in, &out, 1, s);
				peak = std::max(peak, std::fabs(out));
				if (out != in)
					same = false;
			}
			if (mode == 0)
				CHECK(peak <= 10.f && peak > 9.f);
			if (mode == 1)
				CHECK(peak > 50.f);
			if (mode == 2)
				CHECK(same);
		}
	}

	if (failures == 0)
		std::printf("Squish core: all tests pass\n");
	return failures == 0 ? 0 : 1;
}
