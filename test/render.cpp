// Offline render harness: writes demo WAVs and times the engine.
#include "../src/SwarmCore.hpp"
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace sinestar;

static void writeWav(const std::string &path, const std::vector<float> &L, const std::vector<float> &R, int sr) {
	FILE *f = fopen(path.c_str(), "wb");
	uint32_t n = L.size(), dataBytes = n * 4, riff = 36 + dataBytes, sr32 = sr, br = sr * 4, fmtLen = 16;
	uint16_t pcm = 1, ch = 2, ba = 4, bits = 16;
	fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
	fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr32, 4, 1, f);
	fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f);
	fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
	for (uint32_t i = 0; i < n; i++) {
		int16_t a = (int16_t)std::clamp(L[i] * 32767.f, -32768.f, 32767.f);
		int16_t b = (int16_t)std::clamp(R[i] * 32767.f, -32768.f, 32767.f);
		fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f);
	}
	fclose(f);
}

struct Ctl { float shape, spread, shift, width; int density; };
template <typename F>
static void render(const std::string &name, float seconds, F ctlAt, std::vector<float> notesV, int sr = 48000) {
	SwarmEngine e;
	e.setSampleRate(sr);
	int n = int(seconds * sr);
	std::vector<float> L(n), R(n);
	float freqs[4]; bool on[4];
	for (int v = 0; v < 4; v++) {
		on[v] = v < (int)notesV.size();
		freqs[v] = on[v] ? 261.6256f * std::exp2(notesV[v]) : 0.f;
	}
	for (int i = 0; i < n; i++) {
		if (i % 16 == 0) {
			Ctl c = ctlAt(float(i) / n);
			e.setControls(freqs, on, c.shape, c.spread, c.shift, c.width, c.density);
		}
		float l, r;
		e.process(l, r);
		// fade in/out 20 ms
		float env = std::min({1.f, i / (0.02f * sr), (n - i) / (0.02f * sr)});
		L[i] = l * env; R[i] = r * env;
	}
	float peak = 0, rms = 0;
	for (int i = 0; i < n; i++) { peak = std::max(peak, std::fabs(L[i])); rms += L[i] * L[i]; }
	printf("%-28s peak %.2f rms %.3f\n", name.c_str(), peak, std::sqrt(rms / n));
	writeWav("out/" + name + ".wav", L, R, sr);
}

int main() {
	// C minor 9-ish chord, voices at C3 Eb3 G3 D4 (in V/oct relative to C4)
	std::vector<float> chord = {-1.f, -1.f + 3 / 12.f, -1.f + 7 / 12.f, 2 / 12.f};
	render("01_chord_supersaw", 5, [](float) { return Ctl{0.f, 0.55f, 0.f, 1.f, 2}; }, chord);
	render("02_spread_sweep", 6, [](float t) { return Ctl{0.f, t, 0.f, 1.f, 2}; }, chord);
	render("03_shape_sweep", 6, [](float t) { return Ctl{t, 0.5f, 0.f, 1.f, 2}; }, chord);
	render("04_shift_sweep", 6, [](float t) { return Ctl{0.2f, 0.35f, t, 1.f, 2}; }, chord);
	render("05_single_voice_bass", 4, [](float t) { return Ctl{0.3f, 0.4f, 0.25f * (0.5f - 0.5f * std::cos(t * 12.566f)), 0.7f, 2}; }, {-2.f});
	// Aliasing check: single bright note, no spread, mono
	render("06_alias_test_saw_C7", 2, [](float) { return Ctl{0.f, 0.f, 0.f, 0.f, 0}; }, {3.f});
	render("07_alias_test_sync_C6", 2, [](float) { return Ctl{0.f, 0.f, 0.6f, 0.f, 0}; }, {2.f});

	// CPU timing: 4 voices x 7 oscs, 10 s of audio
	SwarmEngine e; e.setSampleRate(48000);
	float fr[4] = {130.8f, 155.6f, 196.f, 293.7f}; bool on[4] = {true, true, true, true};
	volatile float sink = 0;
	auto t0 = std::chrono::steady_clock::now();
	int N = 48000 * 10;
	for (int i = 0; i < N; i++) {
		if (i % 16 == 0) e.setControls(fr, on, 0.4f, 0.5f, 0.3f, 1.f, 2);
		float l, r; e.process(l, r); sink += l + r;
	}
	double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	printf("CPU: 10 s of audio (4 voices x 7 osc) in %.3f s => %.2f%% of one x86 core\n", secs, secs * 10);
}
