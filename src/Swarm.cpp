// Swarm — 4-voice paraphonic supersaw / supersquare oscillator with hard-sync "Shift"
// GPL-3.0-or-later. Part of the Sine Star plugin.

#include "plugin.hpp"
#include "SwarmCore.hpp"

struct Swarm : Module {
	enum ParamId {
		COARSE_PARAM,
		FINE_PARAM,
		WIDTH_PARAM,
		SHAPE_PARAM,
		SPREAD_PARAM,
		SHIFT_PARAM,
		SHAPE_ATT_PARAM,
		SPREAD_ATT_PARAM,
		SHIFT_ATT_PARAM,
		QUANT_PARAM,
		DENSITY_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT1_INPUT,
		VOCT2_INPUT,
		VOCT3_INPUT,
		VOCT4_INPUT,
		SHAPE_INPUT,
		SPREAD_INPUT,
		SHIFT_INPUT,
		INPUTS_LEN
	};
	enum OutputId { LEFT_OUTPUT, RIGHT_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(VOICE_LIGHT, 4), LIGHTS_LEN };

	sinestar::SwarmEngine engine;
	int counter = 0;
	static constexpr int kControlRate = 16; // recompute pitches/gains every 16 samples

	Swarm() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(COARSE_PARAM, -24.f, 24.f, 0.f, "Coarse tune", " st");
		getParamQuantity(COARSE_PARAM)->snapEnabled = true;
		configParam(FINE_PARAM, -1.f, 1.f, 0.f, "Fine tune", " cents", 0.f, 100.f);
		configParam(WIDTH_PARAM, 0.f, 1.f, 1.f, "Width", "%", 0.f, 100.f);
		configParam(SHAPE_PARAM, 0.f, 1.f, 0.f, "Shape", "%", 0.f, 100.f);
		getParamQuantity(SHAPE_PARAM)->description = "Morphs every oscillator from sawtooth to square";
		configParam(SPREAD_PARAM, 0.f, 1.f, 0.5f, "Spread", "%", 0.f, 100.f);
		getParamQuantity(SPREAD_PARAM)->description = "Detunes the 7 oscillators of each voice (JP-8000 style curve)";
		configParam(SHIFT_PARAM, 0.f, 1.f, 0.f, "Shift", " oct", 0.f, 3.f);
		getParamQuantity(SHIFT_PARAM)->description = "Raises the pitch of each hard-synced oscillator above its master";
		configParam(SHAPE_ATT_PARAM, -1.f, 1.f, 0.f, "Shape CV amount", "%", 0.f, 100.f);
		configParam(SPREAD_ATT_PARAM, -1.f, 1.f, 0.f, "Spread CV amount", "%", 0.f, 100.f);
		configParam(SHIFT_ATT_PARAM, -1.f, 1.f, 0.f, "Shift CV amount", "%", 0.f, 100.f);
		configSwitch(QUANT_PARAM, 0.f, 1.f, 0.f, "Quantise", {"Off", "On"});
		configSwitch(DENSITY_PARAM, 0.f, 2.f, 2.f, "Density", {"3 oscillators per voice", "5 oscillators per voice", "7 oscillators per voice"});

		configInput(VOCT1_INPUT, "V/oct 1")->description =
		    "A polyphonic cable here feeds voices 1-4";
		configInput(VOCT2_INPUT, "V/oct 2");
		configInput(VOCT3_INPUT, "V/oct 3");
		configInput(VOCT4_INPUT, "V/oct 4");
		configInput(SHAPE_INPUT, "Shape CV");
		configInput(SPREAD_INPUT, "Spread CV");
		configInput(SHIFT_INPUT, "Shift CV");
		configOutput(LEFT_OUTPUT, "Left");
		configOutput(RIGHT_OUTPUT, "Right");
		configLight(VOICE_LIGHT + 0, "Voice 1 active");
		configLight(VOICE_LIGHT + 1, "Voice 2 active");
		configLight(VOICE_LIGHT + 2, "Voice 3 active");
		configLight(VOICE_LIGHT + 3, "Voice 4 active");

		engine.setSampleRate(48000.f);
	}

	void onSampleRateChange(const SampleRateChangeEvent &e) override { engine.setSampleRate(e.sampleRate); }
	void onReset(const ResetEvent &e) override {
		Module::onReset(e);
		engine.randomisePhases();
	}

	// knob + attenuverter * CV/10V, clamped 0..1
	float modParam(int knob, int att, int in) {
		float v = params[knob].getValue();
		if (inputs[in].isConnected())
			v += params[att].getValue() * inputs[in].getVoltage() * 0.1f;
		return clamp(v, 0.f, 1.f);
	}

	void updateControls() {
		float pitch[4] = {};
		bool active[4] = {};

		// A polyphonic cable into V/oct 1 spreads its channels across the voices
		int polyCh = inputs[VOCT1_INPUT].getChannels();
		if (polyCh > 1) {
			for (int v = 0; v < 4; v++) {
				active[v] = v < polyCh;
				pitch[v] = inputs[VOCT1_INPUT].getVoltage(std::min(v, polyCh - 1));
			}
		}
		else {
			bool any = false;
			for (int v = 0; v < 4; v++) {
				active[v] = inputs[VOCT1_INPUT + v].isConnected();
				pitch[v] = inputs[VOCT1_INPUT + v].getVoltage();
				any |= active[v];
			}
			if (!any)
				active[0] = true; // nothing patched: voice 1 drones at the tuned pitch
		}

		bool quant = params[QUANT_PARAM].getValue() > 0.5f;
		float tune = (params[COARSE_PARAM].getValue() + params[FINE_PARAM].getValue()) / 12.f;
		float freqs[4];
		for (int v = 0; v < 4; v++) {
			float p = pitch[v];
			if (quant)
				p = std::round(p * 12.f) / 12.f;
			p = clamp(p + tune, -6.f, 6.f);
			freqs[v] = dsp::FREQ_C4 * dsp::exp2_taylor5(p);
			lights[VOICE_LIGHT + v].setBrightness(active[v] ? 1.f : 0.f);
		}

		engine.setControls(freqs, active, modParam(SHAPE_PARAM, SHAPE_ATT_PARAM, SHAPE_INPUT),
		                   modParam(SPREAD_PARAM, SPREAD_ATT_PARAM, SPREAD_INPUT),
		                   modParam(SHIFT_PARAM, SHIFT_ATT_PARAM, SHIFT_INPUT), params[WIDTH_PARAM].getValue(),
		                   (int)std::round(params[DENSITY_PARAM].getValue()));
	}

	void process(const ProcessArgs &args) override {
		if (counter-- <= 0) {
			counter = kControlRate - 1;
			updateControls();
		}
		float l, r;
		engine.process(l, r);
		// Engine output is soft-limited to +-1; scale to a typical Eurorack oscillator level
		outputs[LEFT_OUTPUT].setVoltage(l * 8.f);
		outputs[RIGHT_OUTPUT].setVoltage(r * 8.f);
	}
};

struct SwarmWidget : ModuleWidget {
	SwarmWidget(Swarm *module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Swarm.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		const float c1 = 12.7f, c2 = 30.48f, c3 = 48.26f; // three columns on a 12HP panel

		// Tuning row
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(c1, 24.f)), module, Swarm::COARSE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(c2, 24.f)), module, Swarm::FINE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(c3, 24.f)), module, Swarm::WIDTH_PARAM));

		// Main timbre controls
		addParam(createParamCentered<RoundLargeBlackKnob>(mm2px(Vec(c1, 45.f)), module, Swarm::SHAPE_PARAM));
		addParam(createParamCentered<RoundLargeBlackKnob>(mm2px(Vec(c2, 45.f)), module, Swarm::SPREAD_PARAM));
		addParam(createParamCentered<RoundLargeBlackKnob>(mm2px(Vec(c3, 45.f)), module, Swarm::SHIFT_PARAM));

		// CV amount + CV in
		addParam(createParamCentered<Trimpot>(mm2px(Vec(c1, 61.f)), module, Swarm::SHAPE_ATT_PARAM));
		addParam(createParamCentered<Trimpot>(mm2px(Vec(c2, 61.f)), module, Swarm::SPREAD_ATT_PARAM));
		addParam(createParamCentered<Trimpot>(mm2px(Vec(c3, 61.f)), module, Swarm::SHIFT_ATT_PARAM));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(c1, 72.f)), module, Swarm::SHAPE_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(c2, 72.f)), module, Swarm::SPREAD_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(c3, 72.f)), module, Swarm::SHIFT_INPUT));

		// Switches
		addParam(createParamCentered<CKSS>(mm2px(Vec(c1, 86.f)), module, Swarm::QUANT_PARAM));
		addParam(createParamCentered<CKSSThree>(mm2px(Vec(c3, 86.f)), module, Swarm::DENSITY_PARAM));

		// Four V/oct inputs with activity lights
		const float vx[4] = {8.5f, 22.5f, 38.46f, 52.46f};
		for (int i = 0; i < 4; i++) {
			addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(vx[i], 96.f)), module,
			                                                     Swarm::VOICE_LIGHT + i));
			addInput(createInputCentered<PJ301MPort>(mm2px(Vec(vx[i], 103.f)), module, Swarm::VOCT1_INPUT + i));
		}

		// Stereo out
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(22.5f, 117.f)), module, Swarm::LEFT_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(38.46f, 117.f)), module, Swarm::RIGHT_OUTPUT));
	}
};

Model *modelSwarm = createModel<Swarm, SwarmWidget>("Swarm");
