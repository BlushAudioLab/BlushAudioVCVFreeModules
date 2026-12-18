// Offline tests of the PLL core (src/dsp/PLLCore.hpp): make -C tests
#include "../src/dsp/PLLCore.hpp"

#include <cmath>
#include <cstdio>
#include <functional>

using blush::PLLCore;

static int failures = 0;

static void check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "pass" : "FAIL", what);
	if (!ok)
		failures++;
}

struct Result {
	double vcoHz = 0.0;     // VCO frequency at the end
	bool locked = false;
	double lockTime = -1.0; // first time the lock gate went high and stayed high
	double maxHz = 0.0;     // highest VCO frequency after `from`
	bool finite = true;
};

// Runs `seconds` of input(t) through a loop. Returns where the VCO ended up.
static Result run(PLLCore& pll, const PLLCore::Params& p, double sr, double seconds,
                  const std::function<double(double)>& input, double from = 0.0) {
	Result r;
	const double dt = 1.0 / sr;
	const long n = (long) (seconds * sr);
	for (long i = 0; i < n; i++) {
		const double t = i * dt;
		pll.process(dt, input(t), 0.0, p, [](int, double, double) {});
		if (pll.locked && r.lockTime < 0.0)
			r.lockTime = t;
		if (!pll.locked)
			r.lockTime = -1.0;
		if (t >= from)
			r.maxHz = std::max(r.maxHz, pll.freq);
		r.finite = r.finite && std::isfinite(pll.freq) && std::isfinite(pll.control);
	}
	r.vcoHz = pll.periodB > 0.0 ? 1.0 / pll.periodB * std::max(1, p.divide) : pll.freq; // averaged over edges
	r.locked = pll.locked;
	return r;
}

static std::function<double(double)> sine(double hz, double amp = 5.0) {
	return [=](double t) { return amp * std::sin(2.0 * M_PI * hz * t); };
}

int main() {
	const double sr = 48000.0;

	// Each comparator locks onto a 220 Hz sine from a 230 Hz centre (XOR's capture range is
	// only about the loop bandwidth, as on the 4046; PFD's is the whole VCO range)
	const char* names[] = {"XOR", "PFD", "RS"};
	for (int c = 0; c < 3; c++) {
		PLLCore pll;
		PLLCore::Params p;
		p.centreHz = 230.0;
		p.comparator = (PLLCore::Comparator) c;
		const Result r = run(pll, p, sr, 3.0, sine(220.0));
		char what[96];
		std::snprintf(what, sizeof what, "%s locks to 220 Hz (VCO %.2f Hz, lock %s)", names[c], r.vcoHz, r.locked ? "on" : "off");
		check(r.finite && std::fabs(r.vcoHz / 220.0 - 1.0) < 0.005 && r.locked, what);
	}

	// Multiplier: x3 puts the VCO at 660 Hz, with or without gain scaling
	for (bool scale : {true, false}) {
		PLLCore pll;
		PLLCore::Params p;
		p.divide = 3;
		p.centreHz = 500.0;
		p.scaleGainWithN = scale;
		const Result r = run(pll, p, sr, 4.0, sine(220.0));
		char what[96];
		std::snprintf(what, sizeof what, "x3 (%s gain): VCO at 660 Hz (%.2f Hz)", scale ? "scaled" : "raw", r.vcoHz);
		check(std::fabs(r.vcoHz / 660.0 - 1.0) < 0.005 && r.locked, what);
	}

	// Exponential VCO locks too
	{
		PLLCore pll;
		PLLCore::Params p;
		p.exponential = true;
		const Result r = run(pll, p, sr, 3.0, sine(330.0));
		check(std::fabs(r.vcoHz / 330.0 - 1.0) < 0.005 && r.locked, "1 V/oct VCO locks to 330 Hz");
	}

	// Out of range: a 2 kHz input can't be reached with +-1 octave around 261 Hz
	{
		PLLCore pll;
		PLLCore::Params p;
		p.rangeOct = 1.0;
		const Result r = run(pll, p, sr, 2.0, sine(2000.0));
		check(!r.locked && r.vcoHz <= 523.3, "an input outside the range doesn't lock");
	}

	// No input: PFD falls to the bottom of its range, XOR idles near the centre
	{
		PLLCore pll;
		PLLCore::Params p;
		p.comparator = PLLCore::PFD;
		const Result r = run(pll, p, sr, 2.0, [](double) { return 0.0; });
		check(r.finite && !r.locked && r.vcoHz < 261.63 / 7.9, "PFD with no input falls to the bottom of the range");
		PLLCore x;
		p.comparator = PLLCore::XOR;
		const Result rx = run(x, p, sr, 2.0, [](double) { return 0.0; });
		check(std::fabs(rx.vcoHz / 261.63 - 1.0) < 0.05, "XOR with no input idles at the centre");
	}

	// Resonance: low damping overshoots a small jump (220 to 231 Hz); high damping doesn't.
	// (Big jumps saturate the PFD, which slews instead.) Measured as overshoot / jump.
	{
		auto overshoot = [&](double damping) {
			PLLCore pll;
			PLLCore::Params p;
			p.damping = damping;
			p.rateHz = 5.0;
			run(pll, p, sr, 3.0, sine(220.0));
			const Result r = run(pll, p, sr, 3.0, sine(231.0));
			return (r.maxHz - 231.0) / 11.0;
		};
		const double wobbly = overshoot(0.1), damped = overshoot(1.5);
		char what[120];
		std::snprintf(what, sizeof what, "Resonance: low damping overshoots far more (%.0f %% of the jump) than high (%.0f %%)", wobbly * 100.0, damped * 100.0);
		check(wobbly > 0.6 && wobbly > 2.0 * damped, what); // a type-II loop overshoots a little even when damped (its zero)
	}

	// Rate: lock time shrinks as Rate rises, and is the same at 44.1 and 96 kHz
	{
		auto lockTime = [&](double rate, double rateSr) {
			PLLCore pll;
			PLLCore::Params p;
			p.rateHz = rate;
			return run(pll, p, rateSr, 4.0, sine(220.0)).lockTime;
		};
		const double slow = lockTime(2.0, sr), fast = lockTime(20.0, sr);
		char what[120];
		std::snprintf(what, sizeof what, "faster Rate locks sooner (%.3f s vs %.3f s)", fast, slow);
		check(fast > 0.0 && slow > fast, what);
		const double a = lockTime(10.0, 44100.0), b = lockTime(10.0, 96000.0);
		std::snprintf(what, sizeof what, "lock time doesn't depend on the sample rate (%.3f s vs %.3f s)", a, b);
		check(a > 0.0 && b > 0.0 && std::fabs(a - b) < 0.05, what);
	}

	// Failing to lock: a fast loop on a low note mustn't blow up
	{
		PLLCore pll;
		PLLCore::Params p;
		p.rateHz = 200.0;
		p.damping = 0.05;
		p.comparator = PLLCore::XOR;
		const Result r = run(pll, p, sr, 2.0, sine(60.0));
		check(r.finite, "Rate 200 Hz, damping 0.05, 60 Hz input: chaotic but finite");
	}

	// Steps: SQR and DIV report a step at every edge, alternating +2 / -2
	{
		PLLCore pll;
		PLLCore::Params p;
		p.divide = 4;
		int sqr = 0, div = 0;
		double lastSqr = 0.0, lastDiv = 0.0;
		bool alternating = true;
		for (int i = 0; i < 48000; i++)
			pll.process(1.0 / sr, 5.0 * std::sin(2.0 * M_PI * 110.0 * i / sr), 0.0, p, [&](int o, double frac, double delta) {
				alternating = alternating && frac >= 0.0 && frac <= 1.0;
				if (o == PLLCore::SQR) { alternating = alternating && (lastSqr == 0.0 || delta == -lastSqr); lastSqr = delta; sqr++; }
				else { alternating = alternating && (lastDiv == 0.0 || delta == -lastDiv); lastDiv = delta; div++; }
			});
		char what[96];
		std::snprintf(what, sizeof what, "edge steps alternate; DIV has 1/4 of SQR's edges (%d vs %d)", div, sqr);
		check(alternating && std::abs(sqr - 4 * div) <= 4, what);
	}

	return failures == 0 ? 0 : 1;
}
