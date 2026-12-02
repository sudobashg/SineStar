// QuartetCore.hpp — 4-oscillator paraphonic arp voice (no VCV Rack dependencies)
//
// Inspired by the Moog Matriarch's oscillator + arpeggiator section:
//  - 4 saw/square oscillators, each with octave, tune and level
//  - Hard sync chain: osc 2 <- osc 1, osc 3 <- osc 2, osc 4 <- osc 3 (switchable).
//    Any reset of an oscillator (natural wrap or its own sync reset) is passed down the chain.
//  - Voice modes as on the Matriarch: Mono (all 4 oscillators per note), 2-note (1+2 / 3+4)
//    and 4-note (one oscillator per note), new notes going round-robin to the next free oscillator
//  - Per-oscillator mixer gates (Matriarch-style): an oscillator is only heard in the mix while it
//    has a note. Muted oscillators keep running, so they still drive sync. 'Para unison' disables
//    the gates so all four always sound.
//  - Arpeggiator: up / down / up-down / as played / random, 1-4 octaves, latch,
//    internal rate or external clock, gate length
//  - Glide on each oscillator's pitch
// Band-limiting: PolyBLEP on every discontinuity, 1 sample of latency.
//
// GPL-3.0-or-later. Part of the Sine Star plugin.

#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace sinestar {

namespace quartet {

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// ---------------------------------------------------------------------------
// Oscillator with external sync events
// ---------------------------------------------------------------------------
struct ChainOsc {
	static constexpr int kMaxEvents = 8;
	float ps = 0.f;
	float prevNaive = 0.f, corrPrev = 0.f, corrNow = 0.f;
	float m = 0.f; // 0 = saw, 1 = square
	// Reset times (0..1 through this sample) this oscillator experienced; consumed by the next oscillator
	float ev[kMaxEvents];
	int nEv = 0;

	inline float value(float p) const {
		float saw = 2.f * p - 1.f;
		float sq = p < 0.5f ? -1.f : 1.f;
		return saw + m * (sq - saw);
	}
	inline void addStep(float u, float h) {
		float tau = 1.f - u;
		corrPrev += h * 0.5f * tau * tau;
		float a = 1.f - tau;
		corrNow -= h * 0.5f * a * a;
	}
	inline void pushEv(float u) {
		if (nEv < kMaxEvents)
			ev[nEv++] = u;
	}
	inline void advance(float u0, float u1, float dt) {
		float s0 = ps;
		float s1 = s0 + dt * (u1 - u0);
		if (s0 < 0.5f && s1 >= 0.5f)
			addStep(u0 + (0.5f - s0) / dt, 2.f * m);
		if (s1 >= 1.f) {
			float u = u0 + (1.f - s0) / dt;
			addStep(u, -2.f);
			pushEv(u);
			s1 -= 1.f;
		}
		ps = s1;
	}
	// dt < 0.5. syncEv: sorted reset times from the oscillator above (or nullptr)
	inline float process(float dt, const float *syncEv, int nSync) {
		corrNow = 0.f;
		nEv = 0;
		float u0 = 0.f;
		for (int i = 0; i < nSync; i++) {
			float r = syncEv[i];
			advance(u0, r, dt);
			addStep(r, value(0.f) - value(ps));
			ps = 0.f;
			pushEv(r);
			u0 = r;
		}
		advance(u0, 1.f, dt);
		float out = prevNaive + corrPrev;
		prevNaive = value(ps);
		corrPrev = corrNow;
		return out;
	}
};

struct DCBlocker {
	float x1 = 0.f, y1 = 0.f;
	inline float process(float x, float r) {
		float y = x - x1 + r * y1;
		x1 = x;
		y1 = y;
		return y;
	}
};

inline float softClip(float x) {
	x = clampf(x, -3.f, 3.f);
	return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

// ---------------------------------------------------------------------------
// Held-note tracking (up to 8 input slots, e.g. two 4-voice poly cables)
// ---------------------------------------------------------------------------
struct NoteTracker {
	static constexpr int kSlots = 8;
	static constexpr int kMaxNotes = 16;
	struct Note {
		float pitch;
		uint32_t order;
		int slot; // input slot holding it, or -1 if released but latched
	};
	Note notes[kMaxNotes];
	int count = 0;
	uint32_t counter = 0;
	bool gateWas[kSlots] = {};
	bool noteOnEvent = false; // a note-on happened during the last update()
	float lastOnPitch = 0.f;
	uint32_t lastOnOrder = 0;

	bool holds(uint32_t order) const {
		for (int i = 0; i < count; i++)
			if (notes[i].order == order)
				return true;
		return false;
	}

	void clear() { count = 0; }

	void removeAt(int i) {
		for (int j = i; j < count - 1; j++)
			notes[j] = notes[j + 1];
		count--;
	}

	void update(const bool *gate, const float *pitch, bool latch) {
		noteOnEvent = false;
		bool anyBefore = false;
		for (int s = 0; s < kSlots; s++)
			anyBefore |= gateWas[s];

		for (int s = 0; s < kSlots; s++) {
			if (gate[s] && !gateWas[s]) {
				// Latch: the first key after a full release starts a new chord
				if (latch && !anyBefore && !noteOnEvent)
					clear();
				if (count == kMaxNotes)
					removeAt(0);
				lastOnOrder = counter;
				notes[count++] = {pitch[s], counter++, s};
				noteOnEvent = true;
				lastOnPitch = pitch[s];
			}
			else if (gate[s] && gateWas[s]) {
				for (int i = 0; i < count; i++)
					if (notes[i].slot == s)
						notes[i].pitch = pitch[s];
			}
			else if (!gate[s] && gateWas[s]) {
				for (int i = count - 1; i >= 0; i--) {
					if (notes[i].slot != s)
						continue;
					if (latch)
						notes[i].slot = -1;
					else
						removeAt(i);
				}
			}
			gateWas[s] = gate[s];
		}
		if (!latch) {
			for (int i = count - 1; i >= 0; i--)
				if (notes[i].slot < 0)
					removeAt(i);
		}
	}
};

enum Pattern { PAT_UP, PAT_DOWN, PAT_UPDOWN, PAT_ORDER, PAT_RANDOM, PAT_COUNT };

// ---------------------------------------------------------------------------
// The engine
// ---------------------------------------------------------------------------
struct Engine {
	// ---- parameters (set by the host before process) ----
	float octave[4] = {0.f, 0.f, 0.f, 0.f}; // -2..+2 octaves
	float tune[4] = {};                     // semitones
	bool square[4] = {};
	float level[4] = {1.f, 1.f, 1.f, 1.f};
	bool sync[4] = {};          // sync[1..3]: osc i synced to osc i-1
	int voiceMode = 2;          // 0 = mono (unison), 1 = 2-note, 2 = 4-note paraphonic
	bool paraUnison = false;    // true: mixer gates stay open, all oscillators always heard
	float mixReleaseSec = 0.02f; // mixer gate fade-out time
	bool arpOn = true;
	int pattern = PAT_UP;
	int octaves = 1;            // 1..4
	bool latch = false;
	float rateHz = 4.f;         // internal clock rate
	float gateLen = 0.5f;       // fraction of step
	float glideSec = 0.f;       // 0 = off
	bool extClockConnected = false;

	// ---- outputs (read by the host after process) ----
	float oscOut[4] = {};       // +-1 each
	float mixOut = 0.f;         // +-1 (soft-limited)
	bool gateOut = false;
	float pitchOut = 0.f;       // V/oct of the latest note
	float oscFlash[4] = {};     // 1 on note assignment, decays
	float mixGain[4] = {};      // current mixer gate level per oscillator (0..1)
	float stepFlash = 0.f;

	// ---- state ----
	ChainOsc osc[4];
	DCBlocker dc[4], dcMix;
	NoteTracker notes;
	float sampleRate = 48000.f, dcR = 0.999f;
	float target[4] = {}, current[4] = {};
	float dt[4] = {};
	int rr = 0;
	uint32_t owner[4] = {};     // note (by order number) each oscillator is playing, arp off
	bool ownerValid[4] = {};
	int oscGateTimer[4] = {};   // arp on: samples left in each oscillator's step
	int stepIdx = 0;
	float clockPhase = 0.f;
	bool clockWas = false;
	int samplesSinceClock = 0;
	int clockPeriod = 12000;
	int gateTimer = 0;
	int retrigTimer = 0;
	int ctlCounter = 0;
	bool hadNotes = false;
	uint32_t rng = 0x12345678u;

	static constexpr int kCtl = 16;

	Engine() {
		uint32_t s = 0x2545F491u;
		for (auto &o : osc) {
			s ^= s << 13; s ^= s >> 17; s ^= s << 5;
			o.ps = (s >> 8) * (1.f / 16777216.f);
		}
	}

	void setSampleRate(float sr) {
		sampleRate = sr;
		dcR = 1.f - 2.f * 3.14159265f * 8.f / sr;
	}

	uint32_t rand() {
		rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
		return rng;
	}

	// Builds the arpeggio sequence from the held notes. Returns length.
	int buildSequence(float *seq, int maxLen) {
		int n = notes.count;
		if (n == 0)
			return 0;
		float base[NoteTracker::kMaxNotes];
		for (int i = 0; i < n; i++)
			base[i] = notes.notes[i].pitch; // already in played order
		if (pattern != PAT_ORDER)
			std::sort(base, base + n);
		int len = 0;
		for (int o = 0; o < octaves && len < maxLen; o++)
			for (int i = 0; i < n && len < maxLen; i++)
				seq[len++] = base[i] + (float)o;
		if (pattern == PAT_DOWN) {
			std::reverse(seq, seq + len);
		}
		else if (pattern == PAT_UPDOWN && len > 2) {
			int up = len;
			for (int i = up - 2; i >= 1 && len < maxLen; i--)
				seq[len++] = seq[i];
		}
		return len;
	}

	// Oscillators making up voice group g in the current mode, as a bit mask
	int groupMask(int g) const {
		if (voiceMode == 0)
			return 0xF;
		if (voiceMode == 1)
			return g == 0 ? 0x3 : 0xC;
		return 1 << g;
	}
	int groupCount() const { return voiceMode == 0 ? 1 : (voiceMode == 1 ? 2 : 4); }

	// Sends a note to the next voice group (round-robin, preferring a free one when hasOwner).
	// Returns the mask of oscillators that received it.
	int assign(float pitch, bool hasOwner = false, uint32_t ownerOrder = 0) {
		int n = groupCount();
		if (rr >= n)
			rr = 0;
		int g = rr;
		if (hasOwner) {
			for (int k = 0; k < n; k++) {
				int cand = (rr + k) % n;
				int lead = __builtin_ctz(groupMask(cand));
				if (!ownerValid[lead] || !notes.holds(owner[lead])) {
					g = cand;
					break;
				}
			}
		}
		int mask = groupMask(g);
		for (int i = 0; i < 4; i++) {
			if (!(mask >> i & 1))
				continue;
			target[i] = pitch;
			oscFlash[i] = 1.f;
			owner[i] = ownerOrder;
			ownerValid[i] = hasOwner;
		}
		rr = (g + 1) % n;
		pitchOut = pitch;
		ctlCounter = 0; // recompute oscillator pitches immediately
		return mask;
	}

	void arpStep() {
		float seq[NoteTracker::kMaxNotes * 4 * 2];
		int len = buildSequence(seq, (int)(sizeof(seq) / sizeof(seq[0])));
		if (len == 0)
			return;
		float p;
		if (pattern == PAT_RANDOM) {
			p = seq[rand() % len];
		}
		else {
			if (stepIdx >= len)
				stepIdx %= len;
			p = seq[stepIdx++];
		}
		int mask = assign(p);
		int period = extClockConnected ? clockPeriod : (int)(sampleRate / std::max(rateHz, 0.01f));
		gateTimer = std::max(1, (int)(gateLen * period));
		for (int i = 0; i < 4; i++)
			if (mask >> i & 1)
				oscGateTimer[i] = gateTimer;
		retrigTimer = 0;
		stepFlash = 1.f;
	}

	void updatePitches() {
		float a = 0.f;
		if (glideSec > 0.0005f)
			a = std::exp(-(float)kCtl / (glideSec * sampleRate));
		for (int i = 0; i < 4; i++) {
			current[i] = target[i] + (current[i] - target[i]) * a;
			float p = clampf(current[i] + octave[i] + tune[i] / 12.f, -6.f, 6.f);
			float f = 261.6256f * std::exp2(p);
			dt[i] = clampf(f / sampleRate, 1e-6f, 0.45f);
			osc[i].m = square[i] ? 1.f : 0.f;
		}
	}

	// gate/pitch: kSlots input slots. clockHigh: external clock level (if connected).
	void process(const bool *gate, const float *pitch, bool clockHigh) {
		// ---- notes ----
		notes.update(gate, pitch, latch);
		bool haveNotes = notes.count > 0;
		bool oscOpen[4] = {};

		if (arpOn) {
			bool tick = false;
			if (extClockConnected) {
				samplesSinceClock++;
				if (clockHigh && !clockWas) {
					clockPeriod = std::max(1, samplesSinceClock);
					samplesSinceClock = 0;
					tick = true;
				}
				clockWas = clockHigh;
			}
			else {
				clockPhase += rateHz / sampleRate;
				if (clockPhase >= 1.f) {
					clockPhase -= std::floor(clockPhase);
					tick = true;
				}
			}
			// First note after silence: restart the pattern and play straight away
			if (haveNotes && !hadNotes) {
				stepIdx = 0;
				if (!extClockConnected) {
					clockPhase = 0.f;
					tick = true;
				}
			}
			if (tick && haveNotes)
				arpStep();
			if (gateTimer > 0)
				gateTimer--;
			gateOut = gateTimer > 0;
			for (int i = 0; i < 4; i++) {
				if (oscGateTimer[i] > 0)
					oscGateTimer[i]--;
				oscOpen[i] = oscGateTimer[i] > 0;
			}
		}
		else {
			// Arp off: play the keys directly
			bool mono = voiceMode == 0;
			if (notes.noteOnEvent) {
				if (!mono)
					assign(notes.lastOnPitch, true, notes.lastOnOrder);
				retrigTimer = (int)(0.002f * sampleRate);
			}
			if (mono && haveNotes) {
				float last = notes.notes[notes.count - 1].pitch; // last-note priority
				if (last != target[0])
					assign(last);
			}
			for (int i = 0; i < 4; i++)
				oscOpen[i] = mono ? haveNotes : (ownerValid[i] && notes.holds(owner[i]));
			for (int i = 0; i < 4; i++)
				oscGateTimer[i] = 0;
			if (retrigTimer > 0)
				retrigTimer--;
			gateOut = haveNotes && retrigTimer == 0;
			gateTimer = 0;
		}
		hadNotes = haveNotes;

		// ---- oscillators ----
		if (ctlCounter-- <= 0) {
			ctlCounter = kCtl - 1;
			updatePitches();
		}
		// ---- mixer gates ----
		const float att = 1.f - std::exp(-1.f / (0.002f * sampleRate));
		const float rel = 1.f - std::exp(-1.f / (std::max(mixReleaseSec, 0.001f) * sampleRate));
		for (int i = 0; i < 4; i++) {
			float tgt = (paraUnison || oscOpen[i]) ? 1.f : 0.f;
			mixGain[i] += (tgt - mixGain[i]) * (tgt > mixGain[i] ? att : rel);
		}

		float mix = 0.f;
		for (int i = 0; i < 4; i++) {
			bool s = i > 0 && sync[i];
			float y = osc[i].process(dt[i], s ? osc[i - 1].ev : nullptr, s ? osc[i - 1].nEv : 0);
			y = dc[i].process(y, dcR);
			oscOut[i] = y;
			mix += y * level[i] * mixGain[i];
		}
		mixOut = softClip(dcMix.process(mix, dcR) * 0.4f);

		// ---- lights ----
		const float decay = 1.f - 1.f / (0.08f * sampleRate);
		for (int i = 0; i < 4; i++)
			oscFlash[i] *= decay;
		stepFlash *= decay;
	}
};

} // namespace quartet
} // namespace sinestar
