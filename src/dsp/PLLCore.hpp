#pragma once
// Phase-locked loop core, after the CD4046: an input squarer, three phase
// comparators, a loop filter and a VCO with a divide-by-N counter in its
// feedback path. Rack-independent so it can be tested offline.
//
// Everything is edge-timed below the sample: input zero crossings are found by
// interpolation, VCO edges are solved from its phase, and the comparator output
// is integrated over the exact sub-sample intervals between edges. So the loop
// doesn't jitter by a sample, and the caller can place band-limited steps at
// the VCO edges (minBLEP).
//
// Comparators (signal A = input, B = VCO divided by N):
//   XOR  (4046 PC1): A xor B. Locks at 90 degrees; needs even duty cycles;
//        will also lock onto harmonics. With no input it idles at the centre.
//   PFD  (4046 PC2): edge-triggered phase-frequency detector with a three-state
//        output. Locks at 0 degrees with no harmonic locking; between pulses it
//        holds the loop filter. With no input it falls to the bottom of the range.
//   RS   (74HC4046 PC3): set by A's rising edge, reset by B's. Locks at 180 degrees.
//
// Loop filter: proportional + integral (a lag-lead filter with an active
// integrator), followed by a one-pole ripple filter. It's set by a natural
// frequency (Rate) and a damping ratio (Resonance is inverse damping: low
// damping overshoots and wobbles). With gain scaling on, the loop's gain is
// divided by N, so the feel doesn't change with the multiplier; off, the loop
// gets slower and wobblier as N rises, as the hardware does.
//
// VCO: linear (the 4046's own, frequency proportional to the control) or
// exponential (1 V/oct). The control is the loop filter output in volts, or an
// external CV; the frequency is held inside the Range around the centre, so the
// loop only captures inputs within it.

#include <algorithm>
#include <cmath>

namespace blush {

struct PLLCore {
	enum Comparator { XOR = 0, PFD, RS };
	enum Output { SQR = 0, DIV, NUM_OUTPUTS };

	struct Params {
		double centreHz = 261.63;   // VCO centre frequency
		double rangeOct = 3.0;      // VCO held within centre / 2^range .. centre * 2^range
		double rateHz = 10.0;       // loop natural frequency
		double damping = 0.7;       // loop damping ratio
		int divide = 1;             // feedback divider, 1..16
		Comparator comparator = PFD;
		bool exponential = false;   // VCO response: 1 V/oct instead of linear
		bool scaleGainWithN = true;
		double hysteresis = 0.05;   // input squarer, volts either side of zero
		bool useExternalB = false;  // compare against an external signal, not VCO / N
		bool useExternalCv = false; // drive the VCO from an external CV, not the loop filter
		double externalCv = 0.0;
	};

	// State
	double phase = 0.0;      // VCO phase, cycles in [0, 1)
	int count = 0;           // VCO cycles counted by the divider, 0..divide-1
	double integ = 0.0;      // loop filter integrator (volts)
	double control = 0.0;    // loop filter output after the ripple filter (volts)
	double freq = 261.63;    // VCO frequency this sample
	double dcState = 0.0, dcPrevIn = 0.0, prevIn = 0.0;
	bool aHigh = false;
	bool extHigh = false;
	double prevExtB = 0.0;
	int pfdState = 0;        // -1 down, 0 off (three-state), +1 up
	bool rsState = false;
	double compMean = 0.0;   // comparator output averaged over the last sample, -1..1

	// Lock detection: compare the periods of A and B from their rising edges.
	double time = 0.0;       // seconds since reset
	double lastA = -1.0, lastB = -1.0, periodA = 0.0, periodB = 0.0;
	bool locked = false;

	void reset() {
		*this = PLLCore();
	}

	// VCO / N is high for the first half of the N-cycle count (an even square for any N).
	static bool divHigh(int count, bool secondHalf, int n) {
		return 2 * count + (secondHalf ? 1 : 0) < n;
	}

	// One sample. `in` is the signal input (volts), `extB` the external feedback
	// input (volts, used if p.useExternalB). onStep(output, frac, delta) reports a
	// step of `delta` in SQR or DIV at fraction frac (0..1] through the sample.
	template <typename OnStep>
	void process(double dt, double in, double extB, const Params& p, OnStep onStep) {
		const int n = std::max(1, std::min(16, p.divide));
		if (count >= n)
			count %= n;

		// Input: DC block (about 5 Hz), then a Schmitt squarer with the crossing
		// time interpolated between samples.
		const double dcCoeff = std::exp(-2.0 * M_PI * 5.0 * dt);
		const double x = in - dcPrevIn + dcCoeff * dcState;
		dcPrevIn = in;
		dcState = x;

		struct Event { double t; int kind; };
		enum { A_UP, A_DOWN, EXT_UP, EXT_DOWN, VCO_UP, VCO_DOWN };
		Event ev[6];
		int ne = 0;
		const double h = p.hysteresis;
		if (!aHigh && x > h)
			ev[ne++] = {crossing(prevIn, x, h), A_UP};
		else if (aHigh && x < -h)
			ev[ne++] = {crossing(prevIn, x, -h), A_DOWN};
		prevIn = x;

		bool extNow = extHigh;
		if (!extHigh && extB > h)
			{ extNow = true; ev[ne++] = {crossing(prevExtB, extB, h), EXT_UP}; }
		else if (extHigh && extB < -h)
			{ extNow = false; ev[ne++] = {crossing(prevExtB, extB, -h), EXT_DOWN}; }
		prevExtB = extB;

		// VCO edges this sample (at most one of each, as freq < 0.45 fs)
		const double d = freq * dt;
		const double phase0 = phase;
		if (phase0 < 0.5 && phase0 + d >= 0.5) ev[ne++] = {(0.5 - phase0) / d, VCO_DOWN};
		if (phase0 + d >= 1.0) ev[ne++] = {(1.0 - phase0) / d, VCO_UP};
		std::sort(ev, ev + ne, [](const Event& a, const Event& b) { return a.t < b.t; });

		// Walk the events, integrating the comparator output between them.
		bool secondHalf = phase0 >= 0.5;
		bool divNow = divHigh(count, secondHalf, n);
		auto bState = [&] { return p.useExternalB ? extHigh : divNow; };
		double acc = 0.0, tPrev = 0.0;
		for (int i = 0; i < ne; i++) {
			const double t = std::min(1.0, std::max(0.0, ev[i].t));
			acc += comparatorOut(p.comparator, aHigh, bState()) * (t - tPrev);
			tPrev = t;
			const double at = time + t * dt;
			const bool bWas = bState();
			switch (ev[i].kind) {
				case A_UP: edgeA(true, at); break;
				case A_DOWN: edgeA(false, at); break;
				case EXT_UP: extHigh = true; break;
				case EXT_DOWN: extHigh = false; break;
				case VCO_DOWN:
					onStep(SQR, t, -2.0);
					secondHalf = true;
					break;
				case VCO_UP:
					onStep(SQR, t, 2.0);
					secondHalf = false;
					count = (count + 1) % n;
					break;
			}
			const bool divWas = divNow;
			divNow = divHigh(count, secondHalf, n);
			if (divNow != divWas)
				onStep(DIV, t, divNow ? 2.0 : -2.0);
			const bool bIs = bState();
			if (bIs != bWas)
				edgeB(bIs, at);
		}
		acc += comparatorOut(p.comparator, aHigh, bState()) * (1.0 - tPrev);
		compMean = acc;
		extHigh = extNow;
		phase = phase0 + d;
		if (phase >= 1.0)
			phase -= 1.0;
		time += dt;

		// Loop filter. K is the loop gain from the filter output (volts) to the
		// rate of change of B's phase (cycles per second): comparator gain times
		// VCO gain, divided by N.
		const double kd = p.comparator == XOR ? 4.0 : (p.comparator == PFD ? 1.0 : 2.0);
		const double fLo = p.centreHz / std::exp2(p.rangeOct), fHi = p.centreHz * std::exp2(p.rangeOct);
		const double kv = p.exponential ? freq * M_LN2 : p.centreHz;
		const double nGain = p.scaleGainWithN ? (double) n : 1.0;
		const double k = std::max(1e-9, kd * kv / nGain);
		const double wn = 2.0 * M_PI * p.rateHz;
		const double kp = 2.0 * p.damping * wn / (2.0 * M_PI * k);
		const double ki = wn * wn / (2.0 * M_PI * k);
		const double vMax = p.exponential ? p.rangeOct : (fHi / p.centreHz - 1.0);
		const double vMin = p.exponential ? -p.rangeOct : (fLo / p.centreHz - 1.0);
		integ = std::min(vMax, std::max(vMin, integ + ki * compMean * dt));
		const double v = kp * compMean + integ;
		const double ripple = 1.0 - std::exp(-2.0 * M_PI * 8.0 * p.rateHz * dt);
		control += ripple * (v - control);

		// VCO frequency for the next sample
		const double cv = p.useExternalCv ? p.externalCv : control;
		const double f = p.exponential ? p.centreHz * std::exp2(cv) : p.centreHz * (1.0 + cv);
		freq = std::min(std::min(fHi, std::max(fLo, f)), 0.45 / dt);

		// Lock: both edges arriving, and A and B at the same frequency (2 % in, 4 % out)
		const bool aAlive = lastA >= 0.0 && time - lastA < std::max(0.1, 4.0 * periodA);
		const bool bAlive = lastB >= 0.0 && time - lastB < std::max(0.1, 4.0 * periodB);
		if (!aAlive || !bAlive || periodA <= 0.0 || periodB <= 0.0)
			locked = false;
		else {
			const double err = std::fabs(std::log(periodB / periodA));
			locked = locked ? err < 0.04 : err < 0.02;
		}
	}

	// Output levels now (+-1), for the caller's naive signal under the steps.
	double value(int output, int divide) const {
		if (output == SQR)
			return phase < 0.5 ? 1.0 : -1.0;
		const int n = std::max(1, std::min(16, divide));
		return divHigh(count % n, phase >= 0.5, n) ? 1.0 : -1.0;
	}

private:
	double comparatorOut(Comparator c, bool a, bool b) const {
		switch (c) {
			case XOR: return (a != b) ? 1.0 : -1.0;
			case PFD: return (double) pfdState;
			default: return rsState ? 1.0 : -1.0;
		}
	}

	void edgeA(bool rising, double t) {
		aHigh = rising;
		if (!rising)
			return;
		if (pfdState < 1) pfdState++;
		rsState = true;
		if (lastA >= 0.0) periodA = periodA > 0.0 ? 0.7 * periodA + 0.3 * (t - lastA) : t - lastA;
		lastA = t;
	}

	void edgeB(bool rising, double t) {
		if (!rising)
			return;
		if (pfdState > -1) pfdState--;
		rsState = false;
		if (lastB >= 0.0) periodB = periodB > 0.0 ? 0.7 * periodB + 0.3 * (t - lastB) : t - lastB;
		lastB = t;
	}

	static double crossing(double a, double b, double level) {
		const double den = b - a;
		return std::fabs(den) < 1e-12 ? 1.0 : std::min(1.0, std::max(0.0, (level - a) / den));
	}
};

} // namespace blush
