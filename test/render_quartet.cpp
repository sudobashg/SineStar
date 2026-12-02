// Offline tests + demo renders for Quartet.
#include "../src/QuartetCore.hpp"
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace sinestar::quartet;

static void writeWav(const std::string &path, const std::vector<float> &L, int sr) {
	FILE *f = fopen(path.c_str(), "wb");
	uint32_t n = L.size(), dataBytes = n * 4, riff = 36 + dataBytes, sr32 = sr, br = sr * 4, fmtLen = 16;
	uint16_t pcm = 1, ch = 2, ba = 4, bits = 16;
	fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
	fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr32, 4, 1, f);
	fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
	fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
	for (uint32_t i = 0; i < n; i++) {
		int16_t a = (int16_t)clampf(L[i] * 32767.f, -32768.f, 32767.f);
		fwrite(&a, 2, 1, f); fwrite(&a, 2, 1, f);
	}
	fclose(f);
}

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void logicTests() {
	Engine e;
	e.setSampleRate(48000);
	bool g[8] = {};
	float p[8] = {};
	// hold C, E, G (0, 4/12, 7/12) played in order G, C, E
	p[0] = 7 / 12.f; p[1] = 0.f; p[2] = 4 / 12.f;
	g[0] = true; e.notes.update(g, p, false);
	g[1] = true; e.notes.update(g, p, false);
	g[2] = true; e.notes.update(g, p, false);
	CHECK(e.notes.count == 3);
	float seq[64];
	const char *names[] = {"up", "down", "updown", "order"};
	for (int pat = 0; pat < 4; pat++) {
		e.pattern = pat; e.octaves = 2;
		int n = e.buildSequence(seq, 64);
		printf("%-7s:", names[pat]);
		for (int i = 0; i < n; i++) printf(" %.0f", seq[i] * 12);
		printf("\n");
	}
	e.pattern = PAT_UP; e.octaves = 1;
	CHECK(e.buildSequence(seq, 64) == 3 && seq[0] == 0.f);
	// release middle note
	g[1] = false; e.notes.update(g, p, false);
	CHECK(e.notes.count == 2);
	// latch: release all, notes stay; new key starts a new chord
	e.notes.update(g, p, true);
	g[0] = g[2] = false; e.notes.update(g, p, true);
	CHECK(e.notes.count == 2);
	p[3] = 1.f; g[3] = true; e.notes.update(g, p, true);
	CHECK(e.notes.count == 1 && e.notes.notes[0].pitch == 1.f);
	// latch off drops released notes
	g[3] = false; e.notes.update(g, p, true);
	CHECK(e.notes.count == 1);
	e.notes.update(g, p, false);
	CHECK(e.notes.count == 0);

	// Para round-robin: 4 steps land on oscs 0..3
	Engine q; q.setSampleRate(48000); q.voiceMode = 2; q.arpOn = true; q.rateHz = 10;
	bool gg[8] = {true}; float pp[8] = {0.5f};
	for (int i = 0; i < 48000 / 10 * 4 + 10; i++) q.process(gg, pp, false);
	CHECK(q.target[0] == 0.5f && q.target[1] == 0.5f && q.target[2] == 0.5f && q.target[3] == 0.5f);

	// Mixer gates, arp off, 4-note: two keys -> oscs 0 and 1 open, 2 and 3 closed
	{
		Engine m; m.setSampleRate(48000); m.arpOn = false; m.voiceMode = 2;
		bool kg[8] = {}; float kp[8] = {0.f, 0.5f};
		kg[0] = true; m.process(kg, kp, false);
		kg[1] = true;
		for (int i = 0; i < 4800; i++) m.process(kg, kp, false);
		CHECK(m.mixGain[0] > 0.99f && m.mixGain[1] > 0.99f && m.mixGain[2] < 0.01f && m.mixGain[3] < 0.01f);
		CHECK(m.target[0] == 0.f && m.target[1] == 0.5f);
		kg[0] = false; // release first key: osc 0 fades, osc 1 stays
		for (int i = 0; i < 9600; i++) m.process(kg, kp, false);
		CHECK(m.mixGain[0] < 0.01f && m.mixGain[1] > 0.99f);
		kg[0] = true; kp[0] = 0.25f; // new key goes round-robin to the next free oscillator (2)
		for (int i = 0; i < 4800; i++) m.process(kg, kp, false);
		CHECK(m.target[2] == 0.25f && m.mixGain[2] > 0.99f && m.mixGain[1] > 0.99f && m.mixGain[0] < 0.01f);
		// all four busy -> the next key steals round-robin rather than failing
		kg[2] = kg[3] = true; kp[2] = 0.3f; kp[3] = 0.4f;
		for (int i = 0; i < 480; i++) m.process(kg, kp, false);
		kg[4] = true; kp[4] = 0.9f;
		for (int i = 0; i < 480; i++) m.process(kg, kp, false);
		int hits = 0; for (int i = 0; i < 4; i++) hits += m.target[i] == 0.9f;
		CHECK(hits == 1);
		m.paraUnison = true;
		for (int i = 0; i < 9600; i++) m.process(kg, kp, false);
		CHECK(m.mixGain[2] > 0.99f && m.mixGain[3] > 0.99f);
	}
	// 2-note mode: one key -> oscs 0+1, second key -> oscs 2+3
	{
		Engine m; m.setSampleRate(48000); m.arpOn = false; m.voiceMode = 1;
		bool kg[8] = {true}; float kp[8] = {0.1f, 0.7f};
		for (int i = 0; i < 4800; i++) m.process(kg, kp, false);
		CHECK(m.target[0] == 0.1f && m.target[1] == 0.1f && m.mixGain[2] < 0.01f);
		kg[1] = true;
		for (int i = 0; i < 4800; i++) m.process(kg, kp, false);
		CHECK(m.target[2] == 0.7f && m.target[3] == 0.7f && m.mixGain[3] > 0.99f);
	}
	// Arp on, 4-note: only the oscillator playing the current step is open (short release)
	{
		Engine m; m.setSampleRate(48000); m.arpOn = true; m.voiceMode = 2; m.rateHz = 4; m.gateLen = 0.5f; m.mixReleaseSec = 0.005f;
		bool kg[8] = {true, true}; float kp[8] = {0.f, 0.5f};
		for (int i = 0; i < 6000; i++) m.process(kg, kp, false); // mid first step
		CHECK(m.mixGain[0] > 0.99f && m.mixGain[1] < 0.01f);
		for (int i = 0; i < 12000; i++) m.process(kg, kp, false); // mid second step
		CHECK(m.mixGain[1] > 0.99f && m.mixGain[0] < 0.01f);
	}
	printf("logic tests: %s\n", fails ? "FAILED" : "all passed");
}

// Simple decaying envelope + one-pole low-pass, only so the demos sound like a patch
struct DemoVoice {
	float env = 0, lp = 0; bool was = false;
	float process(float x, bool gate, float sr, float decay, float cutoff) {
		if (gate && !was) env = 1.f;
		was = gate;
		env *= std::exp(-1.f / (decay * sr));
		float a = 1.f - std::exp(-2.f * 3.14159f * cutoff * (0.3f + 0.7f * env) / sr);
		lp += a * (x - lp);
		return lp * (0.15f + 0.85f * env);
	}
};

template <typename Setup, typename Ctl>
static void render(const std::string &name, float secs, std::vector<float> chord, Setup setup, Ctl ctl,
                   float decay, float cutoff) {
	const int sr = 48000;
	Engine e; e.setSampleRate(sr); setup(e);
	DemoVoice dv;
	int n = int(secs * sr);
	std::vector<float> out(n);
	bool g[8] = {}; float p[8] = {};
	for (size_t i = 0; i < chord.size(); i++) { p[i] = chord[i]; }
	float peak = 0;
	for (int i = 0; i < n; i++) {
		float t = float(i) / n;
		// keys go down one by one over the first 0.3 s, released at the end
		for (size_t k = 0; k < chord.size(); k++) g[k] = i > int(k * 0.08f * sr) && t < 0.97f;
		ctl(e, t);
		e.process(g, p, false);
		float y = dv.process(e.mixOut, e.gateOut, sr, decay, cutoff);
		float fade = std::min(1.f, (n - i) / (0.02f * sr));
		out[i] = y * 0.9f * fade;
		peak = std::max(peak, std::fabs(out[i]));
	}
	printf("%-30s peak %.2f\n", name.c_str(), peak);
	writeWav("out/" + name + ".wav", out, sr);
}

int main() {
	logicTests();
	std::vector<float> cm7 = {-1.f, -1 + 3 / 12.f, -1 + 7 / 12.f, -1 + 10 / 12.f}; // Cm7 around C3

	// 1: paraphonic arp, a little sync, octave spread — the "Matriarch para" sound
	render("Q1_para_arp_sync", 12, cm7,
	       [](Engine &e) {
		       e.voiceMode = 2; e.arpOn = true; e.pattern = PAT_UP; e.octaves = 2; e.rateHz = 7.f; e.gateLen = 0.6f;
		       e.octave[0] = 0; e.octave[1] = 1; e.octave[2] = 0; e.octave[3] = -1;
		       e.square[1] = true; e.square[3] = true; e.mixReleaseSec = 0.08f;
		       e.sync[1] = true; e.sync[3] = true; e.tune[1] = 3.f; e.tune[3] = 5.f;
	       },
	       [](Engine &e, float t) { e.tune[1] = 2.f + 6.f * t; }, 0.9f, 2500.f);

	// 2: unison arp with osc 2 synced and swept — classic sync lead
	render("Q2_unison_arp_sync_sweep", 10, cm7,
	       [](Engine &e) {
		       e.voiceMode = 0; e.arpOn = true; e.pattern = PAT_UPDOWN; e.octaves = 3; e.rateHz = 9.f; e.gateLen = 0.5f;
		       e.octave[2] = -1; e.tune[3] = 0.07f; e.square[2] = true;
		       e.sync[1] = true; e.level[0] = 0.5f;
	       },
	       [](Engine &e, float t) { e.tune[1] = 7.f * (0.5f - 0.5f * std::cos(t * 6.283f * 2)); }, 0.25f, 4000.f);

	// 3: para, random pattern, glide — evolving pad-arp
	render("Q3_para_random_glide", 12, cm7,
	       [](Engine &e) {
		       e.voiceMode = 2; e.arpOn = true; e.pattern = PAT_RANDOM; e.octaves = 3; e.rateHz = 5.f; e.gateLen = 0.9f;
		       e.glideSec = 0.12f; e.mixReleaseSec = 0.6f; e.octave[1] = 1; e.octave[3] = -1; e.tune[2] = 0.1f;
		       e.sync[2] = true; e.tune[2] = 4.f;
	       },
	       [](Engine &, float) {}, 1.6f, 1800.f);

	// CPU: everything on
	Engine e; e.setSampleRate(48000); e.sync[1] = e.sync[2] = e.sync[3] = true; e.tune[1] = 5; e.tune[2] = 9; e.tune[3] = 14;
	bool g[8] = {true, true, true, true}; float p[8] = {0, 0.25f, 0.58f, 1.f};
	volatile float sink = 0;
	auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < 480000; i++) { e.process(g, p, false); sink += e.mixOut; }
	double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	printf("CPU: 10 s audio in %.3f s (%.2f%% of one x86 core)\n", s, s * 10);
	return fails;
}
