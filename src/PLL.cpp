// PLL (working title): a phase-locked loop after the CD4046, with a feedback
// divider for frequency multiplying, three phase comparators and a resonant
// loop filter. Polyphonic: one loop per channel of the signal input.
#include "plugin.hpp"
#include "dsp/PLLCore.hpp"

namespace {

// Knob laws
inline double rateHz(float x) { return 0.2 * std::pow(1000.0, (double) x); }      // 0.2 .. 200 Hz
inline double dampingRatio(float x) { return 2.0 * std::pow(0.025, (double) x); } // 2 .. 0.05

} // namespace

struct PLL : Module {
	enum ParamId {
		FREQ_PARAM,
		RANGE_PARAM,
		DIVIDE_PARAM,
		RATE_PARAM,
		RES_PARAM,
		COMP_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		FREQ_CV_INPUT,
		RATE_CV_INPUT,
		RES_CV_INPUT,
		DIVIDE_CV_INPUT,
		SIGNAL_INPUT,
		EXT_B_INPUT,
		EXT_CV_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		SQR_OUTPUT,
		DIV_OUTPUT,
		COMP_OUTPUT,
		LOOP_OUTPUT,
		LOCK_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		LOCK_LIGHT,
		LIGHTS_LEN
	};

	static constexpr int MAX_CH = 16;
	blush::PLLCore core[MAX_CH];
	dsp::MinBlepGenerator<16, 16, float> blep[MAX_CH][2];
	dsp::ClockDivider lightDivider;

	bool exponential = false;
	bool scaleGainWithN = true;

	PLL() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(FREQ_PARAM, -4.f, 4.f, 0.f, "VCO centre", " Hz", 2.f, dsp::FREQ_C4);
		configParam(RANGE_PARAM, 0.25f, 5.f, 3.f, "VCO range", " octaves either side");
		configParam(DIVIDE_PARAM, 1.f, 16.f, 1.f, "Multiply (feedback divider)", "x");
		getParamQuantity(DIVIDE_PARAM)->snapEnabled = true;
		configParam(RATE_PARAM, 0.f, 1.f, 0.566f, "Loop rate", " Hz", 1000.f, 0.2f);
		configParam(RES_PARAM, 0.f, 1.f, 0.285f, "Loop resonance", "%", 0.f, 100.f);
		// Switch values run bottom to top: RS, PFD, XOR (XOR at the top, as on the panel)
		configSwitch(COMP_PARAM, 0.f, 2.f, 1.f, "Comparator",
		             {"RS (locks at 180 degrees)", "PFD (locks at 0 degrees)", "XOR (locks at 90 degrees, onto harmonics too)"});
		configInput(FREQ_CV_INPUT, "VCO centre (1V/oct)");
		configInput(RATE_CV_INPUT, "Loop rate (1V/oct)");
		configInput(RES_CV_INPUT, "Loop resonance (10 V = full range)");
		configInput(DIVIDE_CV_INPUT, "Multiply (1.5 steps per volt)");
		configInput(SIGNAL_INPUT, "Signal");
		configInput(EXT_B_INPUT, "Comparator B (replaces VCO / N)");
		configInput(EXT_CV_INPUT, "VCO control (replaces the loop filter)");
		configOutput(SQR_OUTPUT, "VCO square");
		configOutput(DIV_OUTPUT, "VCO / N square");
		configOutput(COMP_OUTPUT, "Comparator");
		configOutput(LOOP_OUTPUT, "Loop filter (VCO control)");
		configOutput(LOCK_OUTPUT, "Lock gate");
		configLight(LOCK_LIGHT, "Lock");
		lightDivider.setDivision(64);
	}

	void onReset() override {
		for (int c = 0; c < MAX_CH; c++)
			core[c].reset();
	}

	void process(const ProcessArgs& args) override {
		const int channels = std::max(1, inputs[SIGNAL_INPUT].getChannels());
		const double dt = args.sampleTime;
		const auto comparator = (blush::PLLCore::Comparator) (2 - clamp((int) std::round(params[COMP_PARAM].getValue()), 0, 2));

		for (int c = 0; c < channels; c++) {
			blush::PLLCore::Params p;
			const float freqOct = clamp(params[FREQ_PARAM].getValue() + inputs[FREQ_CV_INPUT].getPolyVoltage(c), -6.f, 6.f);
			p.centreHz = dsp::FREQ_C4 * std::pow(2.0, (double) freqOct);
			p.rangeOct = params[RANGE_PARAM].getValue();
			p.rateHz = std::min(rateHz(params[RATE_PARAM].getValue()) * std::pow(2.0, (double) inputs[RATE_CV_INPUT].getPolyVoltage(c)), 2000.0);
			p.damping = dampingRatio(clamp(params[RES_PARAM].getValue() + 0.1f * inputs[RES_CV_INPUT].getPolyVoltage(c), 0.f, 1.f));
			p.divide = clamp((int) std::round(params[DIVIDE_PARAM].getValue() + 1.5f * inputs[DIVIDE_CV_INPUT].getPolyVoltage(c)), 1, 16);
			p.comparator = comparator;
			p.exponential = exponential;
			p.scaleGainWithN = scaleGainWithN;
			p.useExternalB = inputs[EXT_B_INPUT].isConnected();
			p.useExternalCv = inputs[EXT_CV_INPUT].isConnected();
			p.externalCv = inputs[EXT_CV_INPUT].getPolyVoltage(c);

			core[c].process(dt, inputs[SIGNAL_INPUT].getPolyVoltage(c), inputs[EXT_B_INPUT].getPolyVoltage(c), p,
				[&](int o, double frac, double delta) {
					const float ph = clamp((float) frac - 1.f, -0.99999f, 0.f);
					blep[c][o].insertDiscontinuity(ph, (float) delta);
				});

			outputs[SQR_OUTPUT].setVoltage(5.f * ((float) core[c].value(blush::PLLCore::SQR, p.divide) + blep[c][0].process()), c);
			outputs[DIV_OUTPUT].setVoltage(5.f * ((float) core[c].value(blush::PLLCore::DIV, p.divide) + blep[c][1].process()), c);
			outputs[COMP_OUTPUT].setVoltage(5.f * (float) core[c].compMean, c);
			outputs[LOOP_OUTPUT].setVoltage(clamp((float) core[c].control, -10.f, 10.f), c);
			outputs[LOCK_OUTPUT].setVoltage(core[c].locked ? 10.f : 0.f, c);
		}
		for (int o = 0; o < OUTPUTS_LEN; o++)
			outputs[o].setChannels(channels);

		if (lightDivider.process())
			lights[LOCK_LIGHT].setBrightness(core[0].locked ? 1.f : 0.f);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "exponential", json_boolean(exponential));
		json_object_set_new(root, "scaleGainWithN", json_boolean(scaleGainWithN));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* e = json_object_get(root, "exponential"))
			exponential = json_boolean_value(e);
		if (json_t* g = json_object_get(root, "scaleGainWithN"))
			scaleGainWithN = json_boolean_value(g);
	}
};

struct PLLWidget : ModuleWidget {
	PLLWidget(PLL* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/PLL.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Positions in mm; keep in step with tools/make_pll_panel.py
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(14.0, 30.0)), module, PLL::FREQ_PARAM));
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(35.56, 30.0)), module, PLL::RANGE_PARAM));
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(57.12, 30.0)), module, PLL::DIVIDE_PARAM));
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(14.0, 55.0)), module, PLL::RATE_PARAM));
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(35.56, 55.0)), module, PLL::RES_PARAM));
		addParam(createParamCentered<CKSSThree>(mm2px(Vec(57.12, 55.0)), module, PLL::COMP_PARAM));

		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(10.0, 74.0)), module, PLL::FREQ_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(27.0, 74.0)), module, PLL::RATE_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(44.1, 74.0)), module, PLL::RES_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(61.12, 74.0)), module, PLL::DIVIDE_CV_INPUT));

		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(10.0, 92.0)), module, PLL::SIGNAL_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(27.0, 92.0)), module, PLL::EXT_B_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(44.1, 92.0)), module, PLL::EXT_CV_INPUT));
		addChild(createLightCentered<LargeLight<GreenLight>>(mm2px(Vec(61.12, 92.0)), module, PLL::LOCK_LIGHT));

		const float outX[] = {9.0f, 22.28f, 35.56f, 48.84f, 62.12f};
		for (int i = 0; i < 5; i++)
			addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(outX[i], 110.5)), module, i));
	}

	void appendContextMenu(Menu* menu) override {
		PLL* module = getModule<PLL>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("VCO response", {"Linear (4046)", "Exponential (1V/oct)"},
			[=]() { return module->exponential ? 1 : 0; },
			[=](int i) { module->exponential = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Loop gain with Multiply", {"Scaled (same feel at every N)", "Raw (slower and wobblier as N rises)"},
			[=]() { return module->scaleGainWithN ? 0 : 1; },
			[=](int i) { module->scaleGainWithN = i == 0; }));
	}
};

Model* modelPLL = createModel<PLL, PLLWidget>("PLL");
