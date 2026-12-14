#include "plugin.hpp"

struct Logician : Module {
	enum ParamId {
		MODE_SWITCH1,
		MODE_SWITCH2,
		PARAMS_LEN
	};
	enum InputId {
		INPUT1A_INPUT,
		INPUT1B_INPUT,
		INPUT2A_INPUT,
		INPUT2B_INPUT,
		INPUTS_LEN
	};
	enum OutputId {
		OUTPUT1_OUTPUT,
		OUTPUT2_OUTPUT,
		INVOUTPUT1_OUTPUT,
		INVOUTPUT2_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId {
		OUTPUT1HIGHGREEN_LIGHT,
		OUTPUT1HIGHRED_LIGHT,
		OUTPUT2HIGHGREEN_LIGHT,
		OUTPUT2HIGHRED_LIGHT,
		AND_LIGHT1_LIGHT,
		OR_LIGHT1_LIGHT,
		XOR_LIGHT1_LIGHT,
		NOT_LIGHT1_LIGHT,
		AND_LIGHT2_LIGHT,
		OR_LIGHT2_LIGHT,
		XOR_LIGHT2_LIGHT,
		NOT_LIGHT2_LIGHT,
		LIGHTS_LEN
	};

	// Gate input switching at 5 V: high at 5 V or more (so 0/5 V gates count),
	// low again at 4.9 V or less. 4.99 allows for float rounding of a 5 V gate.
	struct GateIn {
		bool high = false;
		bool process(float v) {
			if (high) {
				if (v <= 4.9f)
					high = false;
			}
			else if (v >= 4.99f) {
				high = true;
			}
			return high;
		}
	};
	GateIn gateIn[INPUTS_LEN];

	Logician() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		const std::vector<std::string> modes = {"AND / NAND", "OR / NOR", "XOR / XNOR"};
		configSwitch(MODE_SWITCH1, 0.f, 2.f, 0.f, "Mode 1", modes);
		configSwitch(MODE_SWITCH2, 0.f, 2.f, 0.f, "Mode 2", modes);
		configInput(INPUT1A_INPUT, "Input 1A");
		configInput(INPUT1B_INPUT, "Input 1B (unpatched: NOT/THRU)");
		configInput(INPUT2A_INPUT, "Input 2A");
		configInput(INPUT2B_INPUT, "Input 2B (unpatched: NOT/THRU)");
		configOutput(OUTPUT1_OUTPUT, "Output 1");
		configOutput(OUTPUT2_OUTPUT, "Output 2");
		configOutput(INVOUTPUT1_OUTPUT, "Output 1 inverted");
		configOutput(INVOUTPUT2_OUTPUT, "Output 2 inverted");
		configLight(OUTPUT1HIGHGREEN_LIGHT, "Output 1");
		configLight(OUTPUT2HIGHGREEN_LIGHT, "Output 2");
		configLight(AND_LIGHT1_LIGHT, "AND/NAND 1");
		configLight(OR_LIGHT1_LIGHT, "OR/NOR 1");
		configLight(XOR_LIGHT1_LIGHT, "XOR/XNOR 1");
		configLight(NOT_LIGHT1_LIGHT, "NOT/THRU 1");
		configLight(AND_LIGHT2_LIGHT, "AND/NAND 2");
		configLight(OR_LIGHT2_LIGHT, "OR/NOR 2");
		configLight(XOR_LIGHT2_LIGHT, "XOR/XNOR 2");
		configLight(NOT_LIGHT2_LIGHT, "NOT/THRU 2");
	}

	// One gate unit. A unpatched: everything off and both outputs 0 V.
	// B unpatched: NOT (output = not A, inverted output = A).
	void processUnit(int mode, int inA, int inB, int out, int invOut, int outLight, int modeLight0) {
		bool a = gateIn[inA].process(inputs[inA].getVoltage());
		bool b = gateIn[inB].process(inputs[inB].getVoltage());
		bool aConnected = inputs[inA].isConnected();
		bool bConnected = inputs[inB].isConnected();

		int activeLight = -1; // 0 AND, 1 OR, 2 XOR, 3 NOT
		if (!aConnected) {
			outputs[out].setVoltage(0.f);
			outputs[invOut].setVoltage(0.f);
			lights[outLight + 0].setBrightness(0.f);
			lights[outLight + 1].setBrightness(0.f);
		}
		else {
			bool result;
			if (!bConnected) {
				result = !a;
				activeLight = 3;
			}
			else {
				switch (mode) {
					default:
					case 0: result = a && b; break;
					case 1: result = a || b; break;
					case 2: result = a != b; break;
				}
				activeLight = mode;
			}
			outputs[out].setVoltage(result ? 10.f : 0.f);
			outputs[invOut].setVoltage(result ? 0.f : 10.f);
			lights[outLight + 0].setBrightness(result ? 1.f : 0.f);
			lights[outLight + 1].setBrightness(result ? 0.f : 1.f);
		}
		for (int i = 0; i < 4; i++)
			lights[modeLight0 + i].setBrightness(i == activeLight ? 1.f : 0.f);
	}

	void process(const ProcessArgs& args) override {
		processUnit((int) params[MODE_SWITCH1].getValue(), INPUT1A_INPUT, INPUT1B_INPUT,
		            OUTPUT1_OUTPUT, INVOUTPUT1_OUTPUT, OUTPUT1HIGHGREEN_LIGHT, AND_LIGHT1_LIGHT);
		processUnit((int) params[MODE_SWITCH2].getValue(), INPUT2A_INPUT, INPUT2B_INPUT,
		            OUTPUT2_OUTPUT, INVOUTPUT2_OUTPUT, OUTPUT2HIGHGREEN_LIGHT, AND_LIGHT2_LIGHT);
	}
};

struct ModeSwitch1 : app::SvgSwitch {
	ModeSwitch1() {
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/modebutton.svg")));
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/modebutton.svg")));
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/modebutton.svg")));
	}
};

struct ModeSwitch2 : app::SvgSwitch {
	ModeSwitch2() {
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/modebutton2.svg")));
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/modebutton2.svg")));
		addFrame(APP->window->loadSvg(asset::plugin(pluginInstance, "res/modebutton2.svg")));
	}
};


struct LogicianWidget : ModuleWidget {
	LogicianWidget(Logician* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Logician.svg")));

		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewBlack>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewBlack>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		
		addChild(createParamCentered<ModeSwitch1>(mm2px(Vec(8.89, 48.5)), module, Logician::MODE_SWITCH1));
		addChild(createParamCentered<ModeSwitch2>(mm2px(Vec(22.182, 48.5)), module, Logician::MODE_SWITCH2));

		addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(6.89, 57.029)), module, Logician::AND_LIGHT1_LIGHT));
		addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(6.89, 63.001)), module, Logician::OR_LIGHT1_LIGHT));
		addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(6.89, 68.973)), module, Logician::XOR_LIGHT1_LIGHT));
		addChild(createLightCentered<SmallLight<RedLight>>(mm2px(Vec(6.89, 74.945)), module, Logician::NOT_LIGHT1_LIGHT));

		addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(24.182, 57.029)), module, Logician::AND_LIGHT2_LIGHT));
		addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(24.182, 63.001)), module, Logician::OR_LIGHT2_LIGHT));
		addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(24.182, 68.973)), module, Logician::XOR_LIGHT2_LIGHT));
		addChild(createLightCentered<SmallLight<RedLight>>(mm2px(Vec(24.182, 74.945)), module, Logician::NOT_LIGHT2_LIGHT));

		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(8.89, 19.269)), module, Logician::INPUT1A_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(22.182, 19.269)), module, Logician::INPUT1B_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(8.89, 90.178)), module, Logician::INPUT2A_INPUT));
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(22.182, 90.178)), module, Logician::INPUT2B_INPUT));

		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(8.89, 36.794)), module, Logician::OUTPUT1_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(22.182, 36.794)), module, Logician::INVOUTPUT1_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(8.89, 107.703)), module, Logician::OUTPUT2_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(22.182, 107.703)), module, Logician::INVOUTPUT2_OUTPUT));

		addChild(createLightCentered<SmallLight<GreenRedLight>>(mm2px(Vec(15.536, 36.794)), module, Logician::OUTPUT1HIGHGREEN_LIGHT));
		addChild(createLightCentered<SmallLight<GreenRedLight>>(mm2px(Vec(15.536, 107.703)), module, Logician::OUTPUT2HIGHGREEN_LIGHT));
	}
};

Model* modelLogician = createModel<Logician, LogicianWidget>("Logician");