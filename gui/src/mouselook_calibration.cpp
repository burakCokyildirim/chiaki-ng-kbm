#include "mouselook_calibration.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

static constexpr double REST_S = 0.6;          // stick released between deflections
static constexpr double SETTLE_S = 0.5;        // presses this soon after a new deflection are ignored
static constexpr double PRESS_TIMEOUT_S = 40.0; // no press for this long: this and lower deflections are too slow
static constexpr double OFFER_S = 15.0;
static constexpr size_t MAX_PRESSES = 6;

const std::vector<double> &MouseLookCalibration::Levels()
{
	// Fastest first: lower deflections turn slower and may be too slow to time
	static const std::vector<double> levels = { 1.0, 0.85, 0.7, 0.58, 0.48, 0.4 };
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
	UpdateText();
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
				double span = marks.back() - marks.front();
				if(span >= 6.0 || (marks.size() >= 3 && span >= 3.0) || marks.size() >= MAX_PRESSES)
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
	if(!skipped && d.size() >= 3)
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
	if(speeding)
	{
		accelerating = true;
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
		// Uneven presses: once more at this deflection, from a standstill
		retried = true;
		marks.clear();
		phase = Phase::Rest;
		phase_start = now;
		UpdateText();
		return;
	}
	if(even)
		stable.push_back({ Levels()[level], 360.0 * turns / (marks.back() - marks.front()) });
	NextLevel(now);
}

void MouseLookCalibration::NextLevel(double now)
{
	level++;
	if(level >= Levels().size())
		FinishRun(now);
	else
		StartLevel(now);
}

void MouseLookCalibration::FinishRun(double now)
{
	MouseLookCurve curve = MouseLookCurve::Fit(stable);
	if(!curve.Valid() && accelerating)
	{
		ShowMessage("The game speeds the camera up while the stick is held, so there is no steady speed to measure. Lower its look/aim acceleration setting, then press "
				+ key_calibrate + " to measure again.", now, 12.0);
		return;
	}
	if(!curve.Valid())
	{
		ShowMessage(KindName() + " measuring failed: too few full turns timed. Press " + key_calibrate
				+ " to start again, facing an object you can follow.", now, 10.0);
		return;
	}
	has_result = true;
	result.kind = kind;
	result.curve = curve;
	result.acceleration = accelerating;
	char buf[160];
	std::snprintf(buf, sizeof(buf), "%s measured: up to %.0f°/s.", KindName().c_str(), curve.MaxRate());
	std::string done = buf;
	if(accelerating)
		done += " The game speeds up when the stick is held; lower its acceleration setting for steadier aim.";
	if(kind == Kind::Look)
	{
		phase = Phase::Offer;
		phase_start = now;
		text = done + "  To measure aiming too, equip a weapon and press " + key_calibrate + ".";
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
			text = "Measuring how the game turns (" + KindName() + "). Stand still and put a tall, distinct object at the centre of the screen. Press "
				+ key_calibrate + " to start (" + key_cancel + " turns mouse look off and stops).";
			break;
		case Phase::Rest:
		case Phase::Spin:
			std::snprintf(buf, sizeof(buf), "%s %zu/%zu: ", KindName().c_str(), level + 1, Levels().size());
			text = buf;
			text += "press " + key_calibrate + " each time your object passes the centre";
			if(retried && marks.empty())
				text += " (once more: the presses were uneven)";
			if(phase == Phase::Spin && !marks.empty())
			{
				std::snprintf(buf, sizeof(buf), " (%zu)", marks.size());
				text += buf;
			}
			text += ".";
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
			out.stick = Levels()[level];
			double since = now - (marks.empty() ? phase_start : marks.back());
			if(since >= PRESS_TIMEOUT_S)
			{
				// Too slow to time: lower deflections are slower still
				FinishRun(now);
				out.stick = 0.0;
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
		ShowMessage("Measuring stopped: the stream window lost focus. Press " + key_calibrate + " to start again.", now, 8.0);
}
