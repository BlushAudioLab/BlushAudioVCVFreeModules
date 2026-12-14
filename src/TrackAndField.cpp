#include "plugin.hpp"

struct TrackAndField : Module {
	enum ParamId {
		MODE_SWITCHA,
		MODE_SWITCHB,
		PARAMS_LEN
	};
	enum InputId {
		SAMPLE_INPUTA,
		TRIGGER_INPUTA,
		SAMPLE_INPUTB,
		TRIGGER_INPUTB,
		INPUTS_LEN
	};
	enum OutputId {
		TF_OUTPUTA,
		TF_OUTPUTB,
		OUTPUTS_LEN
	};
	enum LightId {
		STATUS_LIGHTA,
		STATUS_LIGHTB,
		LIGHTS_LEN
	};

	// Per-instance state (was global, so instances disturbed each other)
	dsp::SchmittTrigger trigger[2];
	float held[2] = {};

	TrackAndField() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		const std::vector<std::string> modes = {"Sample & hold", "Track & hold"};
		configSwitch(MODE_SWITCHA, 0.f, 1.f, 0.f, "Mode A", modes);
		configSwitch(MODE_SWITCHB, 0.f, 1.f, 0.f, "Mode B", modes);
		configInput(SAMPLE_INPUTA, "Sample A (unpatched: internal noise)");
		configInput(TRIGGER_INPUTA, "Trigger A");
		configInput(SAMPLE_INPUTB, "Sample B (unpatched: internal noise)");
		configInput(TRIGGER_INPUTB, "Trigger B");
		configLight(STATUS_LIGHTA, "Status A");
		configLight(STATUS_LIGHTB, "Status B");
		configOutput(TF_OUTPUTA, "Output A");
		configOutput(TF_OUTPUTB, "Output B");
	}

	void processUnit(int u, int mode, int sampleIn, int trigIn, int out, int light) {
		bool sampleConnected = inputs[sampleIn].isConnected();
		// Same trigger for both modes: S&H on the rising edge, T&H while high
		bool rising = trigger[u].process(inputs[trigIn].getVoltage(), 0.f, 1.f);
		bool take = (mode == 0) ? rising : trigger[u].isHigh();

		if (!sampleConnected && !inputs[trigIn].isConnected()) {
			held[u] = 0.f;
		}
		else if (take) {
			// Internal white noise (independent per unit, -5..+5 V) if no sample input
			held[u] = sampleConnected ? inputs[sampleIn].getVoltage()
			                          : random::uniform() * 10.f - 5.f;
		}
		outputs[out].setVoltage(held[u]);
		// Brightness follows the size of the voltage, positive or negative
		lights[light].setBrightness(clamp(std::fabs(held[u]) / 5.f, 0.f, 1.f));
	}

	void process(const ProcessArgs& args) override {
		processUnit(0, (int) params[MODE_SWITCHA].getValue(), SAMPLE_INPUTA, TRIGGER_INPUTA, TF_OUTPUTA, STATUS_LIGHTA);
		processUnit(1, (int) params[MODE_SWITCHB].getValue(), SAMPLE_INPUTB, TRIGGER_INPUTB, TF_OUTPUTB, STATUS_LIGHTB);
	}

	// Keep the held values when the patch is saved and reopened
	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "heldA", json_real(held[0]));
		json_object_set_new(root, "heldB", json_real(held[1]));
		return root;
	}

	void dataFromJson(json_t* root) override {
		if (json_t* a = json_object_get(root, "heldA")) held[0] = json_number_value(a);
		if (json_t* b = json_object_get(root, "heldB")) held[1] = json_number_value(b);
	}
};

struct ModeSwitchA : app::SvgSwitch {
	ModeSwitchA() {
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/NKK_2.svg")));
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/NKK_0.svg")));
	}
};

struct ModeSwitchB : app::SvgSwitch {
	ModeSwitchB() {
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/NKK_2.svg")));
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/NKK_0.svg")));
	}
};

struct TrackAndFieldWidget : ModuleWidget {
	TrackAndFieldWidget(TrackAndField* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/TrackAndField.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		addChild(createParamCentered<ModeSwitchA>(mm2px(Vec(8.89, 64.250)), module, TrackAndField::MODE_SWITCHA));
		addChild(createParamCentered<ModeSwitchB>(mm2px(Vec(22.182, 64.250)), module, TrackAndField::MODE_SWITCHB));

		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(8.89, 27.619)), module, TrackAndField::SAMPLE_INPUTA));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(22.182, 27.619)), module, TrackAndField::TRIGGER_INPUTA));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(8.89, 86.061)), module, TrackAndField::SAMPLE_INPUTB));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(22.182, 86.061)), module, TrackAndField::TRIGGER_INPUTB));

		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(8.89, 45.144)), module, TrackAndField::TF_OUTPUTA));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(8.89, 103.586)), module, TrackAndField::TF_OUTPUTB));

		addChild(createLightCentered<MediumLight<RedLight>>(mm2px(Vec(22.182, 45.144)), module, TrackAndField::STATUS_LIGHTA));
		addChild(createLightCentered<MediumLight<RedLight>>(mm2px(Vec(22.182, 103.586)), module, TrackAndField::STATUS_LIGHTB));
	}
};

Model* modelTrackAndField = createModel<TrackAndField, TrackAndFieldWidget>("TrackAndField");