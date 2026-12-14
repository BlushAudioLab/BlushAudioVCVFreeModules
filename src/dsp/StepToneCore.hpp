#pragma once
// Stepped tone generator core: an astable 555 driving a monostable 555
// (Forrest Mims's 1980 circuit). Rack-independent so it can be tested offline.
//
// Each timer is a capacitor-voltage state machine. Voltages are normalised to
// Vcc = 1. Threshold-crossing times are solved analytically, so every edge
// lands at its exact sub-sample time and the caller can place a band-limited
// step there (minBLEP).
//
// Astable: charges towards 1 (output high) until it reaches the upper threshold
// vc, then discharges towards 0 (output low) until vc/2.
// Monostable: fires when its trigger is active, charges from 0 towards 1, and
// ends when it reaches vc *and* the trigger is inactive.
//
// Trigger modes:
//   Held (classic): the astable output is wired straight to TRIG, so the
//     trigger is held active for the whole astable low time. A mono that times
//     out inside that window stays high until the window ends. This gives the
//     circuit's plateaux and flat spots.
//   Edge: TRIG is AC-coupled, so only the astable's falling edge triggers and
//     the mono always lasts exactly its RC time.
// In both modes the output period is N * P, with N = floor(Tm / P) + 1.

#include <algorithm>
#include <cmath>

namespace blush {

struct StepToneCore {
	enum Output { SQR = 0, PULSE, XOR, CAP, NUM_OUTPUTS };

	struct Params {
		double period = 1.0 / 261.63; // astable period in seconds
		double duty = 0.52;           // astable high time / period at nominal pin 5
		double monoTime = 0.003;      // monostable RC time in seconds
		bool edgeMode = false;
		double vcA = 2.0 / 3.0;       // pin-5 (control) voltage of each timer
		double vcM = 2.0 / 3.0;
	};

	// State
	double vA = 1.0 / 3.0;
	double vM = 0.0;
	bool outA = true;
	bool outM = false;
	bool extPrev = false;
	int edgesSinceFire = 0;
	int lastN = 1;

	void reset() {
		vA = 1.0 / 3.0;
		vM = 0.0;
		outA = true;
		outM = false;
		extPrev = false;
		edgesSinceFire = 0;
		lastN = 1;
	}

	// Naive output values (before band-limiting), in -1..1 for the step outputs
	// and the raw capacitor voltage (0..1) for CAP.
	float value(int o) const {
		switch (o) {
			case SQR: return outA ? 1.f : -1.f;
			case PULSE: return outM ? 1.f : -1.f;
			case XOR: return (outA != outM) ? 1.f : -1.f;
			default: return (float) vM;
		}
	}

	// Advance one sample of length dt seconds.
	// ext: level of the external trigger input (true = active).
	// sync: restart the astable at the start of this sample.
	// onStep(output, frac, delta): a discontinuity of size delta in an output
	// at fraction frac (0..1] through this sample.
	template <class F>
	void process(double dt, const Params& p, bool ext, bool sync, F&& onStep) {
		const double LN2 = 0.6931471805599453;
		const double LN3 = 1.0986122886681098;
		// Time constants from the nominal (pin 5 = 2/3) timings, so pin-5 changes
		// alter the timing the way they do in the circuit.
		const double tauC = std::max(p.duty * p.period, 1e-9) / LN2;
		const double tauD = std::max((1.0 - p.duty) * p.period, 1e-9) / LN2;
		const double tauM = std::max(p.monoTime, 1e-9) / LN3;
		const double vcA = clampVc(p.vcA);
		const double vcM = clampVc(p.vcM);

		auto snapshot = [&](float* s) {
			s[SQR] = value(SQR);
			s[PULSE] = value(PULSE);
			s[XOR] = value(XOR);
		};
		auto emit = [&](const float* before, double frac) {
			float after[3];
			snapshot(after);
			for (int o = 0; o < 3; o++)
				if (after[o] != before[o])
					onStep(o, frac, after[o] - before[o]);
		};
		auto fireMono = [&]() {
			outM = true;
			vM = 0.0;
			lastN = std::max(edgesSinceFire, 1);
			edgesSinceFire = 0;
		};
		auto endMono = [&](double frac) {
			onStep(CAP, frac, (float) -vM);
			outM = false;
			vM = 0.0;
		};
		auto trigHeld = [&]() { return !outA || ext; };

		// External trigger and sync act at the start of the sample.
		{
			float before[3];
			snapshot(before);
			if (sync) {
				if (!outA) {
					outA = true;
					// Rising astable edge can release a held mono
					if (!p.edgeMode && outM && vM >= vcM && !trigHeld())
						endMono(1e-6);
				}
				vA = vcA * 0.5;
			}
			bool extEdge = ext && !extPrev;
			extPrev = ext;
			if (!outM && (p.edgeMode ? extEdge : trigHeld()))
				fireMono();
			emit(before, 1e-6);
		}

		double t = 0.0;
		for (int iter = 0; iter < 256; iter++) {
			// Time to the next astable threshold crossing
			double tA = outA ? crossTime(vA, 1.0, vcA, tauC)
			                 : crossTime(vA, 0.0, vcA * 0.5, tauD);
			// Time to the mono's threshold, when reaching it ends the pulse
			double tM = INF;
			if (outM && (p.edgeMode || !trigHeld()))
				tM = crossTime(vM, 1.0, vcM, tauM);

			double tn = std::min(tA, tM);
			if (t + tn >= dt) {
				advance(dt - t, tauC, tauD, tauM);
				break;
			}
			advance(tn, tauC, tauD, tauM);
			t += tn;
			double frac = t / dt;

			float before[3];
			snapshot(before);
			if (tA <= tM) {
				if (outA) {
					// Falling astable edge: trigger
					outA = false;
					vA = vcA;
					edgesSinceFire++;
					if (!outM)
						fireMono();
				}
				else {
					// Rising astable edge: releases a held trigger
					outA = true;
					vA = vcA * 0.5;
					if (!p.edgeMode && outM && vM >= vcM && !trigHeld())
						endMono(frac);
				}
			}
			else {
				vM = std::max(vM, vcM);
				endMono(frac);
			}
			emit(before, frac);
		}
	}

private:
	static constexpr double INF = 1e30;

	static double clampVc(double v) { return std::min(std::max(v, 0.1), 0.95); }

	// Time for v0 to reach th while heading exponentially towards target.
	// 0 if th is already passed, INF if it is never reached.
	static double crossTime(double v0, double target, double th, double tau) {
		if (target > v0) {
			if (v0 >= th) return 0.0;
			if (th >= target) return INF;
		}
		else if (target < v0) {
			if (v0 <= th) return 0.0;
			if (th <= target) return INF;
		}
		else {
			return INF;
		}
		return tau * std::log((target - v0) / (target - th));
	}

	void advance(double t, double tauC, double tauD, double tauM) {
		if (t <= 0.0)
			return;
		double target = outA ? 1.0 : 0.0;
		vA = target + (vA - target) * std::exp(-t / (outA ? tauC : tauD));
		if (outM)
			vM = 1.0 + (vM - 1.0) * std::exp(-t / tauM);
	}
};

} // namespace blush
