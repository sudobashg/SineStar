// Quartet — 4-oscillator paraphonic arpeggiator voice, after the Moog Matriarch
// GPL-3.0-or-later. Part of the Sine Star plugin.

#include "plugin.hpp"
#include "QuartetCore.hpp"

namespace qt = sinestar::quartet;

struct Quartet : Module {
	enum ParamId {
		ENUMS(OCT_PARAM, 4),
		ENUMS(TUNE_PARAM, 4),
		ENUMS(WAVE_PARAM, 4),
		ENUMS(LEVEL_PARAM, 4),
		ENUMS(SYNC_PARAM, 3), // osc 2, 3, 4
		RATE_PARAM,
		OCTAVES_PARAM,
		PATTERN_PARAM,
		GATE_PARAM,
		ARP_PARAM,
		LATCH_PARAM,
		MODE_PARAM,
		GLIDE_PARAM,
		PARAUNI_PARAM,
		MIXREL_PARAM,
		PARAMS_LEN
	};
	enum InputId { VOCT_A_INPUT, GATE_A_INPUT, VOCT_B_INPUT, GATE_B_INPUT, CLOCK_INPUT, INPUTS_LEN };
	enum OutputId { ENUMS(OSC_OUTPUT, 4), PITCH_OUTPUT, GATE_OUTPUT, MIX_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(OSC_LIGHT, 4), STEP_LIGHT, LIGHTS_LEN };

	qt::Engine engine;
	dsp::ClockDivider paramDivider;

	Quartet() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		static const char *oscNames[4] = {"Osc 1", "Osc 2", "Osc 3", "Osc 4"};
		for (int i = 0; i < 4; i++) {
			std::string n = oscNames[i];
			configSwitch(OCT_PARAM + i, -2.f, 2.f, 0.f, n + " octave", {"32'", "16'", "8'", "4'", "2'"});
			configParam(TUNE_PARAM + i, -7.f, 7.f, 0.f, n + " tune", " st");
			configSwitch(WAVE_PARAM + i, 0.f, 1.f, 0.f, n + " wave", {"Saw", "Square"});
			configParam(LEVEL_PARAM + i, 0.f, 1.f, 0.8f, n + " level", "%", 0.f, 100.f);
			configOutput(OSC_OUTPUT + i, n + " out");
			configLight(OSC_LIGHT + i, n + " note");
		}
		configSwitch(SYNC_PARAM + 0, 0.f, 1.f, 0.f, "Osc 2 sync to osc 1", {"Off", "On"});
		configSwitch(SYNC_PARAM + 1, 0.f, 1.f, 0.f, "Osc 3 sync to osc 2", {"Off", "On"});
		configSwitch(SYNC_PARAM + 2, 0.f, 1.f, 0.f, "Osc 4 sync to osc 3", {"Off", "On"});

		configParam(RATE_PARAM, -2.f, 4.5f, 2.f, "Arp rate", " Hz", 2.f, 1.f);
		configSwitch(OCTAVES_PARAM, 1.f, 4.f, 1.f, "Arp octaves", {"1", "2", "3", "4"});
		configSwitch(PATTERN_PARAM, 0.f, 4.f, 0.f, "Arp pattern", {"Up", "Down", "Up-down", "As played", "Random"});
		configParam(GATE_PARAM, 0.05f, 0.95f, 0.5f, "Arp gate length", "%", 0.f, 100.f);
		configSwitch(ARP_PARAM, 0.f, 1.f, 1.f, "Arp", {"Off", "On"});
		configSwitch(LATCH_PARAM, 0.f, 1.f, 0.f, "Latch", {"Off", "On"});
		configSwitch(MODE_PARAM, 0.f, 2.f, 2.f, "Voice mode", {"Mono (all 4 per note)", "2-note (1+2 / 3+4)", "4-note (1 per note)"});
		configSwitch(PARAUNI_PARAM, 0.f, 1.f, 0.f, "Para unison", {"Off: unused oscillators muted", "On: all oscillators always heard"});
		configParam(MIXREL_PARAM, 0.f, 1.f, 0.4f, "Mix gate release", " ms", 500.f, 2.f);
		getParamQuantity(MIXREL_PARAM)->description = "How fast an oscillator fades from the mix when its note ends (2 ms to 1 s)";
		configParam(GLIDE_PARAM, 0.f, 1.f, 0.f, "Glide", "%", 0.f, 100.f);
		getParamQuantity(GLIDE_PARAM)->description = "Portamento on each oscillator; scaled so the top of the knob is 2 s";

		configInput(VOCT_A_INPUT, "V/oct A");
		configInput(GATE_A_INPUT, "Gate A");
		configInput(VOCT_B_INPUT, "V/oct B");
		configInput(GATE_B_INPUT, "Gate B");
		configInput(CLOCK_INPUT, "Clock");
		getInputInfo(VOCT_A_INPUT)->description = "Polyphonic: notes 1-4 (e.g. from MIDI to CV)";
		getInputInfo(VOCT_B_INPUT)->description = "Polyphonic: notes 5-8";
		configOutput(PITCH_OUTPUT, "Pitch");
		configOutput(GATE_OUTPUT, "Gate");
		configOutput(MIX_OUTPUT, "Mix");
		configLight(STEP_LIGHT, "Arp step");

		paramDivider.setDivision(32);
		engine.setSampleRate(48000.f);
	}

	void onSampleRateChange(const SampleRateChangeEvent &e) override { engine.setSampleRate(e.sampleRate); }

	// 0..1 knob -> 2 ms .. 1 s, exponential
	static float mixReleaseSec(float k) { return 0.002f * std::pow(500.f, k); }

	void readParams() {
		for (int i = 0; i < 4; i++) {
			engine.octave[i] = std::round(params[OCT_PARAM + i].getValue());
			engine.tune[i] = params[TUNE_PARAM + i].getValue();
			engine.square[i] = params[WAVE_PARAM + i].getValue() > 0.5f;
			engine.level[i] = params[LEVEL_PARAM + i].getValue();
		}
		for (int i = 0; i < 3; i++)
			engine.sync[i + 1] = params[SYNC_PARAM + i].getValue() > 0.5f;
		engine.rateHz = std::pow(2.f, params[RATE_PARAM].getValue());
		engine.octaves = (int)std::round(params[OCTAVES_PARAM].getValue());
		engine.pattern = (int)std::round(params[PATTERN_PARAM].getValue());
		engine.gateLen = params[GATE_PARAM].getValue();
		engine.arpOn = params[ARP_PARAM].getValue() > 0.5f;
		engine.latch = params[LATCH_PARAM].getValue() > 0.5f;
		engine.voiceMode = (int)std::round(params[MODE_PARAM].getValue());
		engine.paraUnison = params[PARAUNI_PARAM].getValue() > 0.5f;
		engine.mixReleaseSec = mixReleaseSec(params[MIXREL_PARAM].getValue());
		float g = params[GLIDE_PARAM].getValue();
		engine.glideSec = 2.f * g * g;
		engine.extClockConnected = inputs[CLOCK_INPUT].isConnected();
	}

	// Gather up to 4 notes from a V/oct + gate pair (mono or polyphonic cables)
	void readPair(int voctIn, int gateIn, bool *gate, float *pitch) {
		int ch = std::max(inputs[gateIn].getChannels(), inputs[voctIn].getChannels());
		for (int c = 0; c < 4; c++) {
			bool on = c < ch && inputs[gateIn].isConnected() && inputs[gateIn].getPolyVoltage(c) >= 1.f;
			gate[c] = on;
			pitch[c] = inputs[voctIn].getPolyVoltage(c);
		}
	}

	void process(const ProcessArgs &args) override {
		if (paramDivider.process())
			readParams();

		bool gate[8];
		float pitch[8];
		readPair(VOCT_A_INPUT, GATE_A_INPUT, gate, pitch);
		readPair(VOCT_B_INPUT, GATE_B_INPUT, gate + 4, pitch + 4);
		bool clk = inputs[CLOCK_INPUT].getVoltage() >= 1.f;

		engine.process(gate, pitch, clk);

		for (int i = 0; i < 4; i++) {
			outputs[OSC_OUTPUT + i].setVoltage(engine.oscOut[i] * 5.f);
			lights[OSC_LIGHT + i].setBrightness(engine.oscFlash[i]);
		}
		outputs[MIX_OUTPUT].setVoltage(engine.mixOut * 10.f);
		outputs[GATE_OUTPUT].setVoltage(engine.gateOut ? 10.f : 0.f);
		outputs[PITCH_OUTPUT].setVoltage(engine.pitchOut);
		lights[STEP_LIGHT].setBrightness(engine.stepFlash);
	}
};

struct QuartetWidget : ModuleWidget {
	QuartetWidget(Quartet *module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Quartet.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Oscillator columns (cyan section)
		const float ox[4] = {12.f, 29.f, 46.f, 63.f};
		for (int i = 0; i < 4; i++) {
			addChild(createLightCentered<SmallLight<BlueLight>>(mm2px(Vec(ox[i] + 5.5f, 22.f)), module, Quartet::OSC_LIGHT + i));
			addParam(createParamCentered<RoundBlackSnapKnob>(mm2px(Vec(ox[i], 32.f)), module, Quartet::OCT_PARAM + i));
			addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(ox[i], 48.f)), module, Quartet::TUNE_PARAM + i));
			addParam(createParamCentered<CKSS>(mm2px(Vec(ox[i], 62.f)), module, Quartet::WAVE_PARAM + i));
			if (i > 0)
				addParam(createParamCentered<CKSS>(mm2px(Vec(ox[i], 75.f)), module, Quartet::SYNC_PARAM + i - 1));
			addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(ox[i], 89.f)), module, Quartet::LEVEL_PARAM + i));
		}

		// Arp section (yellow)
		const float a1 = 83.f, a2 = 100.f;
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(a1, 32.f)), module, Quartet::RATE_PARAM));
		addChild(createLightCentered<SmallLight<YellowLight>>(mm2px(Vec(a1 + 5.5f, 25.f)), module, Quartet::STEP_LIGHT));
		addParam(createParamCentered<RoundBlackSnapKnob>(mm2px(Vec(a2, 32.f)), module, Quartet::OCTAVES_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(mm2px(Vec(a1, 48.f)), module, Quartet::PATTERN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(a2, 48.f)), module, Quartet::GATE_PARAM));
		addParam(createParamCentered<CKSS>(mm2px(Vec(a1, 62.f)), module, Quartet::ARP_PARAM));
		addParam(createParamCentered<CKSS>(mm2px(Vec(a2, 62.f)), module, Quartet::LATCH_PARAM));
		addParam(createParamCentered<CKSSThree>(mm2px(Vec(a1, 75.f)), module, Quartet::MODE_PARAM));
		addParam(createParamCentered<CKSS>(mm2px(Vec(a2, 75.f)), module, Quartet::PARAUNI_PARAM));
		addParam(createParamCentered<Trimpot>(mm2px(Vec(ox[0], 75.f)), module, Quartet::MIXREL_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(a2, 89.f)), module, Quartet::GLIDE_PARAM));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(a1, 89.f)), module, Quartet::CLOCK_INPUT));

		// Jacks
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(ox[0], 104.f)), module, Quartet::VOCT_A_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(ox[1], 104.f)), module, Quartet::GATE_A_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(ox[2], 104.f)), module, Quartet::VOCT_B_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(ox[3], 104.f)), module, Quartet::GATE_B_INPUT));
		for (int i = 0; i < 4; i++)
			addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(ox[i], 117.f)), module, Quartet::OSC_OUTPUT + i));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(a1, 104.f)), module, Quartet::GATE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(a2, 104.f)), module, Quartet::PITCH_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(91.5f, 117.f)), module, Quartet::MIX_OUTPUT));
	}
};

Model *modelQuartet = createModel<Quartet, QuartetWidget>("Quartet");
