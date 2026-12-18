#pragma once
#include <rack.hpp>


using namespace rack;

// Declare the Plugin, defined in plugin.cpp
extern Plugin* pluginInstance;

// Declare each Model, defined in each module source file
// extern Model* modelMyModule;
extern Model* modelBuffMult;
extern Model* modelBuffMix;
extern Model* modelLogician;
extern Model* modelTrackAndField;
extern Model* modelAPC555;
extern Model* modelPLL;

// Cream-cap knobs (artwork from tools/make_apc555_panel.py), shared by the newer panels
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
