// Offline tests for StepToneCore. Build and run with `make -C tests`.
#include "../src/dsp/StepToneCore.hpp"
#include <cmath>
#include <cstdio>
#include <vector>

using blush::StepToneCore;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Edges {
	std::vector<double> rise[3], fall[3];
	int capDumps = 0;
};

// Run the core for `seconds` and record every edge time.
static Edges run(StepToneCore& c, const StepToneCore::Params& p, double sr, double seconds,
                 bool ext = false) {
	Edges e;
	double dt = 1.0 / sr;
	long n = (long) (seconds * sr);
	for (long i = 0; i < n; i++) {
		c.process(dt, p, ext, false, [&](int o, double frac, float d) {
			double t = (i + frac) * dt;
			if (o == StepToneCore::CAP) { e.capDumps++; return; }
			(d > 0 ? e.rise[o] : e.fall[o]).push_back(t);
		});
	}
	return e;
}

static double meanInterval(const std::vector<double>& v, size_t skip = 2) {
	if (v.size() < skip + 2) return 0;
	return (v.back() - v[skip]) / (double) (v.size() - 1 - skip);
}

// Mean high time: each rising edge to the next falling edge.
static double meanHigh(const std::vector<double>& r, const std::vector<double>& f) {
	double sum = 0; int count = 0; size_t j = 0;
	for (size_t i = 2; i < r.size(); i++) {
		while (j < f.size() && f[j] <= r[i]) j++;
		if (j >= f.size()) break;
		sum += f[j] - r[i]; count++;
	}
	return count ? sum / count : 0;
}

static void testAstablePeriod() {
	for (double f : {20.0, 110.0, 261.63, 1000.0, 4186.0}) {
		StepToneCore c;
		StepToneCore::Params p;
		p.period = 1.0 / f;
		p.monoTime = 1e-6;
		Edges e = run(c, p, 48000, 1.0);
		double P = meanInterval(e.fall[StepToneCore::SQR]);
		CHECK(std::fabs(P * f - 1.0) < 1e-6, "astable %g Hz: period error %g", f, P * f - 1.0);
		double high = meanHigh(e.rise[StepToneCore::SQR], e.fall[StepToneCore::SQR]);
		CHECK(std::fabs(high / p.period - p.duty) < 1e-6, "astable %g Hz: duty %g", f, high / p.period);
	}
}

static void testHeldStepping() {
	const double f = 200.0, P = 1.0 / f;
	StepToneCore::Params p;
	p.period = P;
	const double tL = (1.0 - p.duty) * P;
	int flatSpots = 0;
	for (double r = 0.05; r < 5.0; r += 0.0731) {
		StepToneCore c;
		p.monoTime = r * P;
		p.edgeMode = false;
		Edges e = run(c, p, 48000, 0.5);
		int N = (int) std::floor(r) + 1;
		double period = meanInterval(e.rise[StepToneCore::PULSE]);
		CHECK(std::fabs(period / (N * P) - 1.0) < 1e-6, "held r=%.3f: period %g P, want %d", r, period / P, N);
		double rem = std::fmod(r * P, P);
		double wantHigh = (rem >= tL) ? r * P : std::floor(r) * P + tL;
		if (rem < tL) flatSpots++;
		double high = meanHigh(e.rise[StepToneCore::PULSE], e.fall[StepToneCore::PULSE]);
		CHECK(std::fabs(high - wantHigh) < 1e-9, "held r=%.3f: high %g, want %g", r, high / P, wantHigh / P);
		CHECK(c.lastN == N, "held r=%.3f: lastN %d, want %d", r, c.lastN, N);
	}
	CHECK(flatSpots > 0, "held sweep never hit a flat spot");
}

static void testEdgeMode() {
	const double P = 1.0 / 150.0;
	for (double r = 0.05; r < 5.0; r += 0.0731) {
		StepToneCore c;
		StepToneCore::Params p;
		p.period = P;
		p.monoTime = r * P;
		p.edgeMode = true;
		Edges e = run(c, p, 48000, 0.5);
		int N = (int) std::floor(r) + 1;
		double period = meanInterval(e.rise[StepToneCore::PULSE]);
		CHECK(std::fabs(period / (N * P) - 1.0) < 1e-6, "edge r=%.3f: period %g P, want %d", r, period / P, N);
		double high = meanHigh(e.rise[StepToneCore::PULSE], e.fall[StepToneCore::PULSE]);
		CHECK(std::fabs(high - r * P) < 1e-9, "edge r=%.3f: high %g, want %g", r, high / P, r);
	}
}

// Many edges in one sample: must not hang, and the period must stay exact.
static void testHighFrequency() {
	StepToneCore c;
	StepToneCore::Params p;
	p.period = 1.0 / 30000.0;
	p.monoTime = 2.5 * p.period;
	Edges e = run(c, p, 44100, 0.2);
	double P = meanInterval(e.fall[StepToneCore::SQR]);
	CHECK(std::fabs(P / p.period - 1.0) < 1e-6, "30 kHz astable: period error %g", P / p.period - 1.0);
	double period = meanInterval(e.rise[StepToneCore::PULSE]);
	CHECK(std::fabs(period / (3 * p.period) - 1.0) < 1e-6, "30 kHz: pulse not at f/3");
}

// Steps must keep the naive output and the summed deltas consistent.
static void testStepConsistency() {
	StepToneCore c;
	StepToneCore::Params p;
	p.period = 1.0 / 440.0;
	p.monoTime = 1.7 * p.period;
	float level[3];
	for (int o = 0; o < 3; o++) level[o] = c.value(o);
	float cap = (float) c.vM;
	bool ok = true;
	for (int i = 0; i < 48000; i++) {
		float capPrev = cap;
		c.process(1.0 / 48000, p, false, i % 997 == 0, [&](int o, double frac, float d) {
			if (frac <= 0 || frac > 1) ok = false;
			if (o < 3) level[o] += d;
		});
		for (int o = 0; o < 3; o++)
			if (level[o] != c.value(o)) ok = false;
		(void) capPrev;
		cap = (float) c.vM;
	}
	CHECK(ok, "step deltas do not track the naive outputs");
}

// Sync restarts the astable: SQR goes high at the sync sample.
static void testSync() {
	StepToneCore c;
	StepToneCore::Params p;
	p.period = 1.0 / 50.0;
	double dt = 1.0 / 48000;
	for (int i = 0; i < 700; i++) c.process(dt, p, false, false, [](int, double, float) {});
	CHECK(!c.outA, "expected astable low before sync");
	c.process(dt, p, false, true, [](int, double, float) {});
	CHECK(c.outA, "sync did not restart the astable high");
	// Next falling edge is a full high time after sync
	int n = 0;
	while (c.outA && n < 48000) { c.process(dt, p, false, false, [](int, double, float) {}); n++; }
	double high = n * dt;
	CHECK(std::fabs(high - p.duty * p.period) < 2 * dt, "after sync high %g, want %g", high, p.duty * p.period);
}

// External trigger, held mode: holding it keeps the mono high.
static void testExternalHold() {
	StepToneCore c;
	StepToneCore::Params p;
	p.period = 10.0; // astable effectively stopped high
	p.monoTime = 0.001;
	double dt = 1.0 / 48000;
	auto none = [](int, double, float) {};
	for (int i = 0; i < 480; i++) c.process(dt, p, true, false, none);
	CHECK(c.outM, "held mode: mono should stay high while ext is held");
	c.process(dt, p, false, false, none);
	CHECK(!c.outM, "held mode: mono should drop when ext releases");
	p.edgeMode = true;
	c.reset();
	c.outA = true;
	for (int i = 0; i < 480; i++) c.process(dt, p, true, false, none);
	CHECK(!c.outM, "edge mode: mono should time out despite held ext");
}

int main() {
	testAstablePeriod();
	testHeldStepping();
	testEdgeMode();
	testHighFrequency();
	testStepConsistency();
	testSync();
	testExternalHold();
	if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
	std::printf("all StepToneCore tests passed\n");
	return 0;
}
