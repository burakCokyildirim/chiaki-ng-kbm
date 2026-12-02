#include "mouselook_calibration.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

static constexpr double REST_S = 0.6;          // stick released between deflections
static constexpr double SETTLE_S = 0.5;        // presses this soon after a new deflection are ignored
static constexpr double PRESS_TIMEOUT_S = 50.0; // no press for this long: this and lower deflections are too slow
static constexpr double OFFER_S = 15.0;
static constexpr size_t MAX_PRESSES = 7;

const std::vector<double> &MouseLookCalibration::Levels()
{
	// Fastest first: lower deflections turn slower and may be too slow to time. Games turn
	// slowly below about half deflection, so the steps are closer together above it.
	static const std::vector<double> levels = { 1.0, 0.9, 0.8, 0.7, 0.6, 0.5 };
	return levels;
}

void MouseLookCalibration::SetKeyNames(const std::string &calibrate, const std::string &cancel)
{
	key_calibrate = calibrate;
	key_cancel = cancel;
}

bool MouseLookCalibration::Driving() const
{
	// Not while the player lines up an object or picks a weapon: they need the mouse for that
	return phase == Phase::Rest || phase == Phase::Spin;
}

bool MouseLookCalibration::Busy() const
{
	return phase != Phase::Idle;
}

std::string MouseLookCalibration::KindName() const
{
	return kind == Kind::Look ? "LOOK" : "AIM";
}

double MouseLookCalibration::LagFromBursts(double burst_rate, double full_rate, double on_s)
{
	if(!(burst_rate > 0.0) || !(full_rate > 0.0))
		return 0.0;
	// A camera that speeds up with time constant t and stops at once turns, per burst of
	// length P, rate * (P - t * (1 - e^(-P/t))). k is that over rate * P.
	const double p = on_s;
	double k = burst_rate / (full_rate * p / (on_s + BURST_OFF_S));
	if(k >= 0.97)
		return 0.0;
	k = std::max(k, 0.02);
	auto fraction = [p](double t) { return 1.0 - t / p * (1.0 - std::exp(-p / t)); };
	double lo = 1e-4, hi = 3.0;
	for(int i = 0; i < 60; i++)
	{
		double mid = 0.5 * (lo + hi);
		if(fraction(mid) > k)
			lo = mid;
		else
			hi = mid;
	}
	return 0.5 * (lo + hi);
}

bool MouseLookCalibration::FitSpeedup(double full_rate, double rate_short, double rate_long, double *lag, double *ramp)
{
	*lag = *ramp = 0.0;
	struct Obs { double on, k; };
	std::vector<Obs> obs;
	const std::pair<double, double> bursts[] = { { SHORT_BURST_S, rate_short }, { LONG_BURST_S, rate_long } };
	for(const auto &b : bursts)
	{
		if(!(b.second > 0.0) || !(full_rate > 0.0))
			continue;
		// Share of what steady full stick would turn in the same time. Below 5% the camera hardly
		// moved, which is no basis for a model.
		double k = b.second / (full_rate * b.first / (b.first + BURST_OFF_S));
		if(k >= 0.05)
			obs.push_back({ b.first, std::min(k, 1.2) });
	}
	if(obs.empty())
		return false;
	bool full = true;
	for(const Obs &o : obs)
		full = full && o.k >= 0.95;
	if(full)
		return true; // turns at full speed at once (or coasts on): nothing to make up for

	auto k_gradual = [](double t, double p) { return 1.0 - t / p * (1.0 - std::exp(-p / t)); };
	auto k_steady = [](double t, double p) { return p <= t ? p / (2.0 * t) : 1.0 - t / (2.0 * p); };
	double err_gradual = 1e9, t_gradual = 0.0, err_steady = 1e9, t_steady = 0.0;
	for(double t = 0.005; t <= MouseLookCurve::MAX_SPEEDUP_S + 1e-9; t += 0.0025)
	{
		double eg = 0.0, es = 0.0;
		for(const Obs &o : obs)
		{
			double a = k_gradual(t, o.on) - o.k, b = k_steady(t, o.on) - o.k;
			eg += a * a;
			es += b * b;
		}
		if(eg < err_gradual)
		{
			err_gradual = eg;
			t_gradual = t;
		}
		if(es < err_steady)
		{
			err_steady = es;
			t_steady = t;
		}
	}
	// With one burst length both fit exactly; the steady model is the safer guess then, as it
	// never assumes the camera is still behind long after the stick went out
	if(obs.size() >= 2 && err_gradual < err_steady)
		*lag = t_gradual;
	else
		*ramp = t_steady;
	// At the end of the range: slower than any camera speed-up, likely missed presses
	if(*lag >= MouseLookCurve::MAX_SPEEDUP_S - 0.01 || *ramp >= MouseLookCurve::MAX_SPEEDUP_S - 0.01)
	{
		*lag = *ramp = 0.0;
		return false;
	}
	return true;
}

bool MouseLookCalibration::Speedup(double *lag, double *ramp) const
{
	return FitSpeedup(full_rate, rate_short, rate_long, lag, ramp);
}

std::string MouseLookCalibration::SpeedupText(double lag, double ramp)
{
	char buf[160];
	if(lag > 0.0)
		std::snprintf(buf, sizeof(buf), "The camera speeds up gradually (about %.2f s); mouse look makes up for it.", lag);
	else if(ramp > 0.0)
		std::snprintf(buf, sizeof(buf), "The camera needs about %.2f s to reach full speed; mouse look makes up for it.", ramp);
	else
		std::snprintf(buf, sizeof(buf), "The camera turns at full speed at once.");
	return buf;
}

void MouseLookCalibration::StartRun(Kind k, double now)
{
	kind = k;
	phase = Phase::Intro;
	phase_start = now;
	level = 0;
	marks.clear();
	stable.clear();
	accelerating = false;
	retried = false;
	full_rate = 0.0;
	rate_short = rate_long = -1.0;
	steps.clear();
	quick = kind == Kind::Look && existing.Valid();
	for(double s : Levels())
	{
		steps.push_back({ s, 0.0 });
		// Bursts right after full stick: they need its rate
		if(kind == Kind::Look && s == 1.0)
		{
			steps.push_back({ 1.0, SHORT_BURST_S });
			steps.push_back({ 1.0, LONG_BURST_S });
			if(quick)
				break;
		}
	}
	UpdateText();
}

std::string MouseLookCalibration::StepName() const
{
	char buf[64];
	const Step &st = steps[level];
	if(st.burst > 0.0)
		std::snprintf(buf, sizeof(buf), "bursts of %.2f s", st.burst);
	else
		std::snprintf(buf, sizeof(buf), "stick %.2f", st.stick);
	return buf;
}

void MouseLookCalibration::StartLevel(double now)
{
	phase = Phase::Rest;
	phase_start = now;
	marks.clear();
	retried = false;
	UpdateText();
}

void MouseLookCalibration::Press(double now)
{
	switch(phase)
	{
		case Phase::Idle:
		case Phase::Message:
			StartRun(Kind::Look, now);
			return;
		case Phase::Intro:
			StartLevel(now);
			return;
		case Phase::Offer:
			StartRun(Kind::Aim, now);
			StartLevel(now);
			return;
		case Phase::Rest:
			return;
		case Phase::Spin:
			if(now - phase_start < SETTLE_S)
				return;
			marks.push_back(now);
			UpdateText();
			if(marks.size() >= 2)
			{
				// Fast turns need four presses, so a game that speeds up can be told apart; a
				// single slow turn is enough
				size_t n = marks.size();
				double span = marks.back() - marks.front();
				if(n >= MAX_PRESSES || (n >= 4 && span >= 3.0) || (n >= 3 && span >= 6.0) || span >= 12.0)
					LevelDone(now);
			}
			return;
	}
}

void MouseLookCalibration::LevelDone(double now)
{
	std::vector<double> d;
	for(size_t i = 1; i < marks.size(); i++)
		d.push_back(marks[i] - marks[i - 1]);
	double shortest = *std::min_element(d.begin(), d.end());
	bool skipped = false; // an interval of two turns or more: a press was missed
	for(double x : d)
		skipped = skipped || x >= shortest * 1.5;

	// The game speeding up while the stick is held shows as turns getting shorter, either
	// steadily or after a slower first turn. Such a deflection has no single rate and is left
	// out of the curve. Both need three intervals: with two, ordinary differences in reaction
	// time look the same.
	bool speeding = false;
	if(!skipped && d.size() >= 3 && !(steps[level].burst > 0.0))
	{
		bool shrinking = d.front() > d.back() * 1.35;
		for(size_t i = 1; i < d.size(); i++)
			shrinking = shrinking && d[i] <= d[i - 1] * 1.02;
		double rest = 0.0, rest_min = 1e9, rest_max = 0.0;
		for(size_t i = 1; i < d.size(); i++)
		{
			rest += d[i];
			rest_min = std::min(rest_min, d[i]);
			rest_max = std::max(rest_max, d[i]);
		}
		rest /= (double)(d.size() - 1);
		bool ramp = d.front() > rest * 1.25 && rest_max <= rest_min * 1.08;
		speeding = shrinking || ramp;
	}
	char line[200];
	std::snprintf(line, sizeof(line), "%s %s, intervals", KindName().c_str(), StepName().c_str());
	std::string detail = line;
	for(double x : d)
	{
		std::snprintf(line, sizeof(line), " %.2f", x);
		detail += line;
	}
	if(speeding)
	{
		accelerating = true;
		log.push_back(detail + " s: speeds up, left out");
		NextLevel(now);
		return;
	}

	bool even = shortest > 0.2;
	double turns = 0.0;
	for(double x : d)
	{
		double n = std::max(1.0, std::round(x / shortest));
		if(std::fabs(x / shortest - n) > 0.25)
			even = false;
		turns += n;
	}
	if(!even && !retried)
	{
		log.push_back(detail + " s: uneven, once more");
		// Uneven presses: once more at this deflection, from a standstill
		retried = true;
		marks.clear();
		phase = Phase::Rest;
		phase_start = now;
		UpdateText();
		return;
	}
	if(even)
	{
		double rate = 360.0 * turns / (marks.back() - marks.front());
		const Step &st = steps[level];
		if(st.burst > 0.0)
		{
			(st.burst == SHORT_BURST_S ? rate_short : rate_long) = rate;
			std::snprintf(line, sizeof(line), " s: %.0f turns, %.1f°/s (%.0f%% of steady full stick)", turns, rate,
					full_rate > 0.0 ? 100.0 * rate / (full_rate * st.burst / (st.burst + BURST_OFF_S)) : 0.0);
		}
		else
		{
			stable.push_back({ st.stick, rate });
			if(st.stick == 1.0)
				full_rate = rate;
			std::snprintf(line, sizeof(line), " s: %.0f turns, %.1f°/s", turns, rate);
		}
		log.push_back(detail + line);
	}
	else
		log.push_back(detail + " s: uneven again, left out");
	NextLevel(now);
}

void MouseLookCalibration::NextLevel(double now)
{
	level++;
	// Bursts need the full-stick rate; without it (full stick sped up or was uneven) skip them
	while(level < steps.size() && steps[level].burst > 0.0 && !(full_rate > 0.0))
		level++;
	if(level >= steps.size())
		FinishRun(now);
	else
		StartLevel(now);
}

void MouseLookCalibration::FinishRun(double now)
{
	if(quick)
	{
		// Short run: keep the measured curve, update how the camera speeds up
		MouseLookCurve curve = existing;
		double lag, ramp;
		std::string done;
		char buf[200];
		if(!Speedup(&lag, &ramp))
			done = "Quick turns couldn't be timed; nothing changed.";
		else
		{
			curve.lag = lag;
			curve.ramp = ramp;
			has_result = true;
			result.kind = kind;
			result.curve = curve;
			result.acceleration = false;
			done = "Quick turns measured. " + SpeedupText(lag, ramp);
		}
		if(full_rate > 0.0 && std::fabs(full_rate / existing.MaxRate() - 1.0) > 0.15)
		{
			std::snprintf(buf, sizeof(buf), "\nThe camera now turns at %.0f°/s instead of %.0f°/s: forget the measurements in\nSettings > Mouse and measure again.", full_rate, existing.MaxRate());
			done += buf;
		}
		ShowMessage(done, now, 10.0);
		return;
	}
	MouseLookCurve curve = MouseLookCurve::Fit(stable);
	double lag = 0.0, ramp = 0.0;
	bool timed = kind == Kind::Look && Speedup(&lag, &ramp);
	curve.lag = lag;
	curve.ramp = ramp;
	if(!curve.Valid() && accelerating)
	{
		ShowMessage("The game speeds the camera up while the stick is held,\nso there is no steady speed to measure. Lower its acceleration\nsetting, then press "
				+ key_calibrate + " to measure again.", now, 12.0);
		return;
	}
	if(!curve.Valid())
	{
		ShowMessage(KindName() + " measuring failed: too few turns timed.\nPress " + key_calibrate
				+ " to start again.", now, 10.0);
		return;
	}
	has_result = true;
	result.kind = kind;
	result.curve = curve;
	result.acceleration = accelerating;
	char buf[200];
	std::snprintf(buf, sizeof(buf), "%s measured: up to %.0f°/s.", KindName().c_str(), curve.MaxRate());
	std::string done = buf;
	if(accelerating)
		done += "\nThe game speeds the camera up when the stick is held; a lower acceleration setting in the game gives steadier aim.";
	if(kind == Kind::Look)
	{
		phase = Phase::Offer;
		phase_start = now;
		if(timed)
			done += "\n" + SpeedupText(lag, ramp);
		text = done + "\nTo measure aiming too: take out a weapon, then press " + key_calibrate + ".";
		return;
	}
	ShowMessage(done + " Saved.", now, 6.0);
}

void MouseLookCalibration::ShowMessage(const std::string &message, double now, double seconds)
{
	phase = Phase::Message;
	text = message;
	message_until = now + seconds;
}

bool MouseLookCalibration::TakeResult(Result *out)
{
	if(!has_result)
		return false;
	*out = result;
	has_result = false;
	return true;
}

void MouseLookCalibration::UpdateText()
{
	char buf[64];
	switch(phase)
	{
		case Phase::Intro:
			if(quick)
				text = "Measuring quick turns (your measurement is kept;\nShift+" + key_calibrate + " measures everything again)\nStand still. Put an object at the centre of the screen.\n"
					"Press " + key_calibrate + " to start.  " + key_cancel + " stops.";
			else
				text = "Measuring the camera: " + KindName() + "\nStand still. Put an object at the centre of the screen\n(a compass letter works too).\n"
					"Press " + key_calibrate + " to start.  " + key_cancel + " stops.";
			break;
		case Phase::Rest:
		case Phase::Spin:
			std::snprintf(buf, sizeof(buf), "%s  %zu/%zu", KindName().c_str(), level + 1, steps.size());
			text = buf;
			if(steps[level].burst > 0.0)
				text += ": short bursts";
			if(retried && marks.empty())
				text += "  (once more: uneven presses)";
			text += "\nPress " + key_calibrate + " each time the object passes the centre.";
			if(phase == Phase::Spin && !marks.empty())
			{
				std::snprintf(buf, sizeof(buf), "\nPresses: %zu", marks.size());
				text += buf;
			}
			break;
		default:
			break;
	}
}

MouseLookCalibration::Output MouseLookCalibration::Tick(double now)
{
	Output out;
	switch(phase)
	{
		case Phase::Idle:
			break;
		case Phase::Message:
			if(now >= message_until)
			{
				phase = Phase::Idle;
				text.clear();
			}
			break;
		case Phase::Intro:
			out.hold_aim = kind == Kind::Aim;
			break;
		case Phase::Offer:
			if(now - phase_start >= OFFER_S)
				ShowMessage("Look measurement saved.", now, 3.0);
			break;
		case Phase::Rest:
			out.hold_aim = kind == Kind::Aim;
			if(now - phase_start >= REST_S)
			{
				phase = Phase::Spin;
				phase_start = now;
				UpdateText();
			}
			break;
		case Phase::Spin:
		{
			out.hold_aim = kind == Kind::Aim;
			const Step &st = steps[level];
			if(st.burst > 0.0)
				out.stick = std::fmod(now - phase_start, st.burst + BURST_OFF_S) < st.burst ? 1.0 : 0.0;
			else
				out.stick = st.stick;
			double since = now - (marks.empty() ? phase_start : marks.back());
			if(since >= PRESS_TIMEOUT_S)
			{
				char line[120];
				std::snprintf(line, sizeof(line), "%s %s: no press for %.0f s, stopping here", KindName().c_str(), StepName().c_str(), PRESS_TIMEOUT_S);
				log.push_back(line);
				out.stick = 0.0;
				if(st.burst > 0.0)
					NextLevel(now); // bursts can be too slow while steady deflections still work
				else
					FinishRun(now); // too slow to time: lower deflections are slower still
			}
			break;
		}
	}
	return out;
}

void MouseLookCalibration::Reset()
{
	phase = Phase::Idle;
	text.clear();
	has_result = false;
}

void MouseLookCalibration::Interrupt(double now)
{
	if(Driving())
		ShowMessage("Measuring stopped: the stream window lost focus.\nPress " + key_calibrate + " to start again.", now, 8.0);
}

std::vector<std::string> MouseLookCalibration::TakeLog()
{
	std::vector<std::string> out;
	out.swap(log);
	return out;
}
