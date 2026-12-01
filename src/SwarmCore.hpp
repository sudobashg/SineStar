// SwarmCore.hpp — Supersaw swarm oscillator engine (no VCV Rack dependencies)
//
// 4 voices x up to 7 detuned oscillators per voice.
// Each oscillator is a hard-sync pair:
//   master  : runs at the (detuned) note frequency, silent, only resets the slave
//   slave   : runs at master * shiftRatio, audible, morphs saw -> square
// Band-limiting: PolyBLEP residuals on every discontinuity (natural wraps,
// the square's half-cycle flip, and sync resets), using one sample of latency
// so residuals can be applied either side of the event.
//
// GPL-3.0-or-later. Part of the Sine Star plugin.

#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace sinestar {

static constexpr int kVoices = 4;

// C++11-friendly clamp (VCV Rack plugins build with -std=c++11)
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static constexpr int kOscPerVoice = 7;

// Relative detune offsets of the 7 oscillators (JP-8000 analysis, A. Szabo 2010)
static constexpr float kDetuneOffsets[kOscPerVoice] = {
	-0.11002313f, -0.06288439f, -0.01952356f, 0.f, 0.01991221f, 0.06216538f, 0.10745242f};

// Stereo position of each oscillator (-1 = left, +1 = right). Alternating so that
// neighbouring detunes land on opposite sides, giving a wide but balanced image.
static constexpr float kPanPositions[kOscPerVoice] = {-1.f, 0.6667f, -0.3333f, 0.f, 0.3333f, -0.6667f, 1.f};

// Which oscillators are active at each density setting (3, 5, 7 oscillators)
static constexpr uint8_t kDensityMask[3] = {
	0b0101010, // 3: osc 1,3,5
	0b1011101, // 5: osc 0,2,3,4,6
	0b1111111, // 7: all
};

// Non-linear detune curve from the same analysis: maps spread knob (0..1) to detune amount
inline float detuneCurve(float x) {
	const double c[] = {0.0030115596, 0.6717417634, -24.1878824391, 404.2703938388, -3425.0836591318,
	                    17019.9518580080, -53046.9642751875, 106649.6679158292, -138150.6761080548,
	                    111363.4808729368, -50818.8652045924, 10028.7312891634};
	double y = 0.0, xp = 1.0;
	for (double k : c) {
		y += k * xp;
		xp *= x;
	}
	return (float)std::max(0.0, y);
}

// Small fast PRNG for initial phases
struct XorShift32 {
	uint32_t s = 0x9E3779B9u;
	float next01() {
		s ^= s << 13;
		s ^= s >> 17;
		s ^= s << 5;
		return (s >> 8) * (1.f / 16777216.f);
	}
};

struct SyncOsc {
	float pm = 0.f;        // master phase 0..1
	float ps = 0.f;        // slave phase 0..1
	float prevNaive = 0.f; // naive value of the previous sample (1-sample delay)
	float corrPrev = 0.f;  // BLEP correction accumulated for the delayed sample
	float corrNow = 0.f;   // BLEP correction for the current sample (becomes corrPrev)

	// Value of the saw->square morph at phase p (m: 0 = saw, 1 = square)
	static inline float value(float p, float m) {
		float saw = 2.f * p - 1.f;
		// Square polarity chosen so its fundamental adds to the saw's rather than cancelling
		float sq = p < 0.5f ? -1.f : 1.f;
		return saw + m * (sq - saw);
	}

	// Register a step of height h occurring at fraction u (0..1) through the current sample interval
	inline void addStep(float u, float h) {
		float tau = 1.f - u; // samples since the event, measured at the current sample
		corrPrev += h * 0.5f * tau * tau;
		float a = 1.f - tau;
		corrNow -= h * 0.5f * a * a;
	}

	// Advance the slave from interval position u0 to u1, handling the 0.5 flip and the wrap
	inline void advanceSlave(float u0, float u1, float dts, float m) {
		float s0 = ps;
		float s1 = s0 + dts * (u1 - u0);
		if (s0 < 0.5f && s1 >= 0.5f)
			addStep(u0 + (0.5f - s0) / dts, 2.f * m);
		if (s1 >= 1.f) {
			addStep(u0 + (1.f - s0) / dts, -2.f);
			s1 -= 1.f;
		}
		ps = s1;
	}

	// One sample. dtm: master increment, dts: slave increment (both < 0.5), m: morph
	inline float process(float dtm, float dts, float m) {
		corrNow = 0.f;
		pm += dtm;
		if (pm >= 1.f) {
			pm -= 1.f;
			float uSync = 1.f - pm / dtm;
			advanceSlave(0.f, uSync, dts, m);
			float h = value(0.f, m) - value(ps, m);
			addStep(uSync, h);
			ps = 0.f;
			advanceSlave(uSync, 1.f, dts, m);
		}
		else {
			advanceSlave(0.f, 1.f, dts, m);
		}
		float out = prevNaive + corrPrev;
		prevNaive = value(ps, m);
		corrPrev = corrNow;
		return out;
	}
};

struct DCBlock {
	float x1 = 0.f, y1 = 0.f;
	inline float process(float x, float r) {
		float y = x - x1 + r * y1;
		x1 = x;
		y1 = y;
		return y;
	}
};

// Gentle soft clip that is transparent below ~0.6 and saturates towards +-1
inline float softClip(float x) {
	x = clampf(x, -3.f, 3.f);
	return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

struct SwarmEngine {
	SyncOsc osc[kVoices][kOscPerVoice];
	DCBlock dcL, dcR;
	XorShift32 rng;
	float sampleRate = 48000.f;

	// Control-rate state (set via setControls, applied per sample)
	float dtm[kVoices][kOscPerVoice] = {};
	float dts[kVoices][kOscPerVoice] = {};
	float gainL[kOscPerVoice] = {}, gainR[kOscPerVoice] = {};
	float morph = 0.f;
	bool voiceOn[kVoices] = {};
	uint8_t mask = 0x7F;
	float dcR_coef = 0.999f;

	SwarmEngine() { randomisePhases(); }

	void randomisePhases() {
		for (auto &v : osc)
			for (auto &o : v) {
				o.pm = rng.next01();
				o.ps = o.pm;
			}
	}

	void setSampleRate(float sr) {
		sampleRate = sr;
		dcR_coef = 1.f - 2.f * 3.14159265f * 8.f / sr; // ~8 Hz DC blocker
	}

	// freqHz[v]: note frequency per voice. active[v]: voice enabled.
	// shape 0..1 (saw..square), spread 0..1, shift 0..1 (0..+3 octaves of sync),
	// width 0..1 (mono..full stereo), density 0,1,2 (3/5/7 oscillators)
	void setControls(const float *freqHz, const bool *active, float shape, float spread, float shift,
	                 float width, int density) {
		morph = clampf(shape, 0.f, 1.f);
		mask = kDensityMask[std::min(std::max(density, 0), 2)];
		spread = clampf(spread, 0.f, 1.f);
		float detune = detuneCurve(spread);
		float shiftRatio = std::exp2(3.f * clampf(shift, 0.f, 1.f));

		// Level balance between centre and side oscillators (JP-8000 "mix" curve, driven by spread)
		float gc = -0.55366f * spread + 0.99785f;
		float gs = -0.73764f * spread * spread + 1.2841f * spread + 0.044372f;
		int n = 0;
		float pow2 = 0.f;
		for (int i = 0; i < kOscPerVoice; i++) {
			if (!(mask >> i & 1))
				continue;
			float g = (i == 3) ? gc : gs;
			pow2 += g * g;
			n++;
		}
		// Normalise roughly by RMS of the incoherent sum so spread doesn't change loudness much
		float norm = 1.f / std::sqrt(std::max(pow2, 1e-6f));

		width = clampf(width, 0.f, 1.f);
		for (int i = 0; i < kOscPerVoice; i++) {
			float g = ((mask >> i & 1) ? ((i == 3) ? gc : gs) : 0.f) * norm;
			float p = kPanPositions[i] * width; // -1..1
			float a = (p + 1.f) * 0.25f * 3.14159265f;
			gainL[i] = g * std::cos(a);
			gainR[i] = g * std::sin(a);
		}

		const float maxDt = 0.45f;
		for (int v = 0; v < kVoices; v++) {
			voiceOn[v] = active[v];
			for (int i = 0; i < kOscPerVoice; i++) {
				float f = freqHz[v] * (1.f + kDetuneOffsets[i] * detune);
				float m = clampf(f / sampleRate, 1e-6f, maxDt);
				dtm[v][i] = m;
				dts[v][i] = std::min(m * shiftRatio, maxDt);
			}
		}
	}

	inline void process(float &outL, float &outR) {
		float l = 0.f, r = 0.f;
		const float m = morph;
		for (int v = 0; v < kVoices; v++) {
			if (!voiceOn[v])
				continue;
			for (int i = 0; i < kOscPerVoice; i++) {
				if (!(mask >> i & 1))
					continue;
				float s = osc[v][i].process(dtm[v][i], dts[v][i], m);
				l += s * gainL[i];
				r += s * gainR[i];
			}
		}
		// Each voice now sits around +-1 RMS-ish; scale and gently limit
		l = softClip(dcL.process(l, dcR_coef) * 0.45f);
		r = softClip(dcR.process(r, dcR_coef) * 0.45f);
		outL = l;
		outR = r;
	}
};

} // namespace sinestar
