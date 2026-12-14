// Step Tone (working title): a stepped tone generator after Forrest Mims's
// 1980 two-555 circuit, popularly known as the "Atari Punk Console".
// Band-limited, 1 V/oct on the astable, held or edge triggering, polyphonic.
#include "plugin.hpp"
#include "dsp/StepToneCore.hpp"

namespace {

// Width knob: free mode = monostable time; ratio mode = multiple of the period.
const float WIDTH_MIN_MS = 0.05f;
const float WIDTH_RANGE = 4000.f; // 0.05 ms .. 200 ms
const float RATIO_MIN = 0.25f;
const float RATIO_RANGE = 64.f;   // 0.25 .. 16 periods

inline float widthMs(float x) { return WIDTH_MIN_MS * std::pow(WIDTH_RANGE, x); }
inline float widthRatio(float x) { return RATIO_MIN * std::pow(RATIO_RANGE, x); }

} // namespace

struct StepTone : Module {
	enum ParamId {
		PITCH_PARAM,
		WIDTH_PARAM,
		PITCH_CV_PARAM,
		WIDTH_CV_PARAM,
		TRIG_MODE_PARAM,
		TRACK_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		VOCT_INPUT,
		PITCH_CV_INPUT,
		WIDTH_CV_INPUT,
		SYNC_INPUT,
		TRIG_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		SQR_OUTPUT,
		PULSE_OUTPUT,
		XOR_OUTPUT,
		CAP_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		ENUMS(DIVIDE_LIGHT, 4),
		LIGHTS_LEN
	};

	static constexpr int MAX_CH = 16;
	blush::StepToneCore core[MAX_CH];
	dsp::MinBlepGenerator<16, 16, float> blep[MAX_CH][4];
	dsp::SchmittTrigger syncTrigger[MAX_CH];
	dsp::SchmittTrigger extTrigger[MAX_CH];
	float driftA[MAX_CH] = {};
	float driftM[MAX_CH] = {};
	int driftCounter = 0;
	dsp::ClockDivider lightDivider;

	// Drift amount as a fraction of the timing (0 = off)
	float driftAmount = 0.001f;

	struct WidthQuantity : ParamQuantity {
		bool ratioMode() {
			return module && module->params[TRACK_PARAM].getValue() > 0.5f;
		}
		std::string getDisplayValueString() override {
			float x = getValue();
			if (ratioMode())
				return string::f("%.3g", widthRatio(x));
			return string::f("%.3g", widthMs(x));
		}
		std::string getUnit() override {
			return ratioMode() ? " x period" : " ms";
		}
		void setDisplayValueString(std::string s) override {
			float v = std::atof(s.c_str());
			if (v <= 0.f)
				return;
			float x = ratioMode() ? std::log(v / RATIO_MIN) / std::log(RATIO_RANGE)
			                      : std::log(v / WIDTH_MIN_MS) / std::log(WIDTH_RANGE);
			setValue(clamp(x, 0.f, 1.f));
		}
	};

	StepTone() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(PITCH_PARAM, -6.f, 4.f, -1.f, "Pitch", " Hz", 2.f, dsp::FREQ_C4);
		configParam<WidthQuantity>(WIDTH_PARAM, 0.f, 1.f, 0.5f, "Width");
		configParam(PITCH_CV_PARAM, -1.f, 1.f, 0.f, "Pitch CV amount", "%", 0.f, 100.f);
		configParam(WIDTH_CV_PARAM, -1.f, 1.f, 0.f, "Width CV amount", "%", 0.f, 100.f);
		configSwitch(TRIG_MODE_PARAM, 0.f, 1.f, 1.f, "Trigger", {"Edge", "Held (classic)"});
		configSwitch(TRACK_PARAM, 0.f, 1.f, 0.f, "Width tracking", {"Free (time)", "Ratio (follows pitch)"});
		configInput(VOCT_INPUT, "1V/octave pitch");
		configInput(PITCH_CV_INPUT, "Pitch CV");
		configInput(WIDTH_CV_INPUT, "Width CV");
		configInput(SYNC_INPUT, "Sync (restarts the oscillator)");
		configInput(TRIG_INPUT, "Trigger (fires the pulse)");
		configOutput(SQR_OUTPUT, "Oscillator square");
		configOutput(PULSE_OUTPUT, "Stepped pulse");
		configOutput(XOR_OUTPUT, "Square XOR pulse");
		configOutput(CAP_OUTPUT, "Pulse capacitor voltage");
		configLight(DIVIDE_LIGHT + 0, "Divide by 1");
		configLight(DIVIDE_LIGHT + 1, "Divide by 2");
		configLight(DIVIDE_LIGHT + 2, "Divide by 3");
		configLight(DIVIDE_LIGHT + 3, "Divide by 4 or more");
		lightDivider.setDivision(64);
	}

	void onReset() override {
		for (int c = 0; c < MAX_CH; c++)
			core[c].reset();
	}

	void process(const ProcessArgs& args) override {
		int channels = 1;
		for (int i = 0; i < INPUTS_LEN; i++)
			channels = std::max(channels, inputs[i].getChannels());

		const float pitchKnob = params[PITCH_PARAM].getValue();
		const float widthKnob = params[WIDTH_PARAM].getValue();
		const float pitchAmt = params[PITCH_CV_PARAM].getValue();
		const float widthAmt = params[WIDTH_CV_PARAM].getValue();
		const bool edgeMode = params[TRIG_MODE_PARAM].getValue() < 0.5f;
		const bool ratioMode = params[TRACK_PARAM].getValue() > 0.5f;
		const double dt = args.sampleTime;
		const float maxFreq = std::min(20000.f, 0.45f * args.sampleRate);

		// Slow random walk on the timing components ("analogue" drift)
		if (++driftCounter >= 64) {
			driftCounter = 0;
			float blockTime = 64.f * args.sampleTime;
			float k = 0.5f * blockTime;
			float s = 0.3f * std::sqrt(blockTime);
			for (int c = 0; c < channels; c++) {
				driftA[c] = clamp(driftA[c] - k * driftA[c] + s * random::normal(), -1.f, 1.f);
				driftM[c] = clamp(driftM[c] - k * driftM[c] + s * random::normal(), -1.f, 1.f);
			}
		}

		for (int c = 0; c < channels; c++) {
			float pitch = pitchKnob + inputs[VOCT_INPUT].getPolyVoltage(c)
			              + pitchAmt * inputs[PITCH_CV_INPUT].getPolyVoltage(c);
			float freq = clamp(dsp::FREQ_C4 * dsp::exp2_taylor5(clamp(pitch, -10.f, 10.f)), 0.05f, maxFreq);
			float x = clamp(widthKnob + 0.1f * widthAmt * inputs[WIDTH_CV_INPUT].getPolyVoltage(c), 0.f, 1.f);

			blush::StepToneCore::Params p;
			p.period = (1.0 / freq) * (1.0 + driftAmount * driftA[c]);
			double mono = ratioMode ? widthRatio(x) / freq : widthMs(x) * 1e-3;
			p.monoTime = std::max(mono * (1.0 + driftAmount * driftM[c]), 10e-6);
			p.edgeMode = edgeMode;

			bool sync = syncTrigger[c].process(inputs[SYNC_INPUT].getPolyVoltage(c), 0.1f, 1.f);
			extTrigger[c].process(inputs[TRIG_INPUT].getPolyVoltage(c), 0.1f, 1.f);
			bool ext = extTrigger[c].isHigh();

			core[c].process(dt, p, ext, sync, [&](int o, double frac, float delta) {
				float ph = clamp((float) frac - 1.f, -0.99999f, 0.f);
				blep[c][o].insertDiscontinuity(ph, delta);
			});

			outputs[SQR_OUTPUT].setVoltage(5.f * (core[c].value(0) + blep[c][0].process()), c);
			outputs[PULSE_OUTPUT].setVoltage(5.f * (core[c].value(1) + blep[c][1].process()), c);
			outputs[XOR_OUTPUT].setVoltage(5.f * (core[c].value(2) + blep[c][2].process()), c);
			outputs[CAP_OUTPUT].setVoltage(10.f * (core[c].value(3) + blep[c][3].process()) - 5.f, c);
		}
		for (int o = 0; o < OUTPUTS_LEN; o++)
			outputs[o].setChannels(channels);

		if (lightDivider.process()) {
			int n = core[0].lastN;
			for (int i = 0; i < 4; i++)
				lights[DIVIDE_LIGHT + i].setBrightness((i == std::min(n, 4) - 1) ? 1.f : 0.f);
		}
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "driftAmount", json_real(driftAmount));
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* d = json_object_get(root, "driftAmount");
		if (d)
			driftAmount = json_number_value(d);
	}
};

// Off-white panel light, to match the panel artwork
template <typename TBase = GrayModuleLightWidget>
struct TPaperLight : TBase {
	TPaperLight() {
		this->addBaseColor(nvgRGB(0xf2, 0xf1, 0xed));
	}
};

// Cream-cap knobs (artwork from tools/make_steptone_panel.py)
struct BlushKnobLarge : RoundKnob {
	BlushKnobLarge() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/BlushKnobLarge.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/BlushKnobLarge_bg.svg")));
	}
};

struct BlushKnobSmall : RoundKnob {
	BlushKnobSmall() {
		setSvg(Svg::load(asset::plugin(pluginInstance, "res/BlushKnobSmall.svg")));
		bg->setSvg(Svg::load(asset::plugin(pluginInstance, "res/BlushKnobSmall_bg.svg")));
	}
};

struct StepToneWidget : ModuleWidget {
	StepToneWidget(StepTone* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/StepTone.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Positions in mm; keep in step with tools/make_steptone_panel.py
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(13.0, 30.0)), module, StepTone::PITCH_PARAM));
		addParam(createParamCentered<BlushKnobLarge>(mm2px(Vec(37.8, 30.0)), module, StepTone::WIDTH_PARAM));
		addParam(createParamCentered<BlushKnobSmall>(mm2px(Vec(7.5, 47.0)), module, StepTone::PITCH_CV_PARAM));
		addParam(createParamCentered<BlushKnobSmall>(mm2px(Vec(32.3, 47.0)), module, StepTone::WIDTH_CV_PARAM));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(18.5, 47.0)), module, StepTone::PITCH_CV_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(43.3, 47.0)), module, StepTone::WIDTH_CV_INPUT));

		addParam(createParamCentered<CKSS>(mm2px(Vec(13.0, 64.0)), module, StepTone::TRIG_MODE_PARAM));
		addParam(createParamCentered<CKSS>(mm2px(Vec(37.8, 64.0)), module, StepTone::TRACK_PARAM));

		for (int i = 0; i < 4; i++)
			addChild(createLightCentered<SmallLight<TPaperLight<>>>(mm2px(Vec(14.0 + 7.6 * i, 80.0)), module, StepTone::DIVIDE_LIGHT + i));

		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(10.0, 95.0)), module, StepTone::VOCT_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(25.4, 95.0)), module, StepTone::SYNC_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(40.8, 95.0)), module, StepTone::TRIG_INPUT));

		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(7.6, 110.5)), module, StepTone::SQR_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(19.5, 110.5)), module, StepTone::PULSE_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(31.3, 110.5)), module, StepTone::XOR_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(43.2, 110.5)), module, StepTone::CAP_OUTPUT));
	}

	void appendContextMenu(Menu* menu) override {
		StepTone* module = getModule<StepTone>();
		menu->addChild(new MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Analogue drift", {"Off", "Subtle", "Wobbly"},
			[=]() {
				float a = module->driftAmount;
				return a <= 0.f ? 0 : (a < 0.005f ? 1 : 2);
			},
			[=](int i) {
				const float amounts[] = {0.f, 0.001f, 0.01f};
				module->driftAmount = amounts[i];
			}));
	}
};

Model* modelStepTone = createModel<StepTone, StepToneWidget>("StepTone");
