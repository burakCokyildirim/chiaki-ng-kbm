#include "mouselook_curve.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

static constexpr double MIN_RATE = 0.2; // degrees per second; less is treated as standing still

bool MouseLookCurve::Valid() const
{
	return points.size() >= 2 && power > 0.0 && deadzone >= 0.0 && deadzone < points.front().stick
		&& points.back().rate > 0.0;
}

double MouseLookCurve::MaxRate() const
{
	return points.empty() ? 0.0 : points.back().rate;
}

double MouseLookCurve::MaxStick() const
{
	return points.empty() ? 0.0 : points.back().stick;
}

double MouseLookCurve::Rate(double stick) const
{
	if(!Valid() || stick <= deadzone)
		return 0.0;
	const Point &low = points.front();
	if(stick <= low.stick)
		return low.rate * std::pow((stick - deadzone) / (low.stick - deadzone), power);
	for(size_t i = 1; i < points.size(); i++)
	{
		const Point &a = points[i - 1];
		const Point &b = points[i];
		if(stick <= b.stick)
		{
			double q = std::log(b.rate / a.rate) / std::log((b.stick - deadzone) / (a.stick - deadzone));
			return a.rate * std::pow((stick - deadzone) / (a.stick - deadzone), q);
		}
	}
	return MaxRate();
}

double MouseLookCurve::Stick(double rate) const
{
	if(!Valid() || rate <= 0.0)
		return 0.0;
	const Point &low = points.front();
	if(rate <= low.rate)
		return deadzone + (low.stick - deadzone) * std::pow(rate / low.rate, 1.0 / power);
	for(size_t i = 1; i < points.size(); i++)
	{
		const Point &a = points[i - 1];
		const Point &b = points[i];
		if(rate <= b.rate)
		{
			double q = std::log(b.rate / a.rate) / std::log((b.stick - deadzone) / (a.stick - deadzone));
			return deadzone + (a.stick - deadzone) * std::pow(rate / a.rate, 1.0 / q);
		}
	}
	return MaxStick();
}

std::string MouseLookCurve::Serialize() const
{
	std::ostringstream out;
	char buf[64];
	std::snprintf(buf, sizeof(buf), "v1;dz=%.4f;p=%.4f;", deadzone, power);
	out << buf;
	if(lag > 0.0)
	{
		std::snprintf(buf, sizeof(buf), "lag=%.4f;", lag);
		out << buf;
	}
	else if(ramp > 0.0)
	{
		std::snprintf(buf, sizeof(buf), "ramp=%.4f;", ramp);
		out << buf;
	}
	for(size_t i = 0; i < points.size(); i++)
	{
		std::snprintf(buf, sizeof(buf), "%s%.4f:%.3f", i ? "," : "", points[i].stick, points[i].rate);
		out << buf;
	}
	return out.str();
}

MouseLookCurve MouseLookCurve::Parse(const std::string &text)
{
	MouseLookCurve curve;
	curve.power = 0.0; // invalid unless parsed
	std::istringstream in(text);
	std::string part;
	if(!std::getline(in, part, ';') || part != "v1")
		return curve;
	while(std::getline(in, part, ';'))
	{
		if(part.rfind("dz=", 0) == 0)
			curve.deadzone = std::atof(part.c_str() + 3);
		else if(part.rfind("p=", 0) == 0)
			curve.power = std::atof(part.c_str() + 2);
		else if(part.rfind("lag=", 0) == 0 || part.rfind("ramp=", 0) == 0)
		{
			bool is_lag = part[0] == 'l';
			double v = std::atof(part.c_str() + (is_lag ? 4 : 5));
			v = std::isfinite(v) && v > 0.0 && v <= MAX_SPEEDUP_S ? v : 0.0;
			(is_lag ? curve.lag : curve.ramp) = v;
		}
		else
		{
			std::istringstream pts(part);
			std::string pt;
			while(std::getline(pts, pt, ','))
			{
				Point p;
				if(std::sscanf(pt.c_str(), "%lf:%lf", &p.stick, &p.rate) == 2)
					curve.points.push_back(p);
			}
		}
	}
	// Reject anything a hand edit could have broken
	for(size_t i = 0; i < curve.points.size(); i++)
	{
		const Point &p = curve.points[i];
		bool ordered = i == 0 || (p.stick > curve.points[i - 1].stick && p.rate > curve.points[i - 1].rate);
		if(!(p.stick > 0.0 && p.stick <= 1.0 && p.rate > 0.0 && p.rate < 100000.0) || !ordered)
		{
			curve.points.clear();
			break;
		}
	}
	return curve;
}

MouseLookCurve MouseLookCurve::Fit(std::vector<Point> measured)
{
	MouseLookCurve curve;
	curve.power = 0.0;
	std::sort(measured.begin(), measured.end(), [](const Point &a, const Point &b) { return a.stick < b.stick; });
	// Keep a point only if it turns faster than every lower deflection kept so far
	std::vector<Point> pts;
	for(const Point &p : measured)
	{
		if(!(p.stick > 0.0 && p.stick <= 1.0 && p.rate > 0.0))
			continue;
		if(!pts.empty() && (p.stick <= pts.back().stick || p.rate <= pts.back().rate))
			continue;
		pts.push_back(p);
	}
	if(pts.size() < 3)
		return curve;

	// rate = a * (stick - deadzone)^power: least squares in log space for each candidate deadzone
	double best_err = 1e300, best_dz = 0.0, best_p = 1.0;
	for(double dz = 0.0; dz < pts.front().stick - 0.02; dz += 0.0025)
	{
		double sx = 0, sy = 0, sxx = 0, sxy = 0;
		for(const Point &p : pts)
		{
			double x = std::log(p.stick - dz), y = std::log(p.rate);
			sx += x; sy += y; sxx += x * x; sxy += x * y;
		}
		double n = (double)pts.size();
		double den = n * sxx - sx * sx;
		if(den <= 0)
			continue;
		double slope = (n * sxy - sx * sy) / den;
		double icept = (sy - slope * sx) / n;
		double err = 0;
		for(const Point &p : pts)
		{
			double d = std::log(p.rate) - (icept + slope * std::log(p.stick - dz));
			err += d * d;
		}
		if(slope > 0.8 && slope < 5.0 && err < best_err)
		{
			best_err = err;
			best_dz = dz;
			best_p = slope;
		}
	}
	if(best_err == 1e300)
		return curve;
	if(pts.size() >= 4)
	{
		// One point far off the fitted curve (factor 1.6): most likely a missed press. Fit without it.
		double a = 0.0;
		for(const Point &p : pts)
			a += std::log(p.rate) - best_p * std::log(p.stick - best_dz);
		a /= pts.size();
		size_t worst = 0;
		double worst_err = 0.0;
		for(size_t i = 0; i < pts.size(); i++)
		{
			double e = std::fabs(std::log(pts[i].rate) - (a + best_p * std::log(pts[i].stick - best_dz)));
			if(e > worst_err)
			{
				worst_err = e;
				worst = i;
			}
		}
		if(worst_err > std::log(1.6))
		{
			std::vector<Point> rest = pts;
			rest.erase(rest.begin() + (long)worst);
			MouseLookCurve refit = Fit(rest);
			if(refit.Valid())
				return refit;
		}
	}
	curve.deadzone = best_dz;
	curve.power = best_p;
	curve.points = pts;
	return curve;
}

double MouseLookTranslator::Axis(const MouseLookCurve &curve, double scale, bool catch_up, double lag, double ramp,
		double want, double dt_s, AxisState *st)
{
	if(!std::isfinite(want))
		want = 0.0;
	if(!std::isfinite(st->err) || !std::isfinite(st->speed))
		*st = AxisState();
	double max = curve.MaxRate() * scale;
	st->err += want * dt_s;
	double rate = st->err / dt_s; // what would finish the remaining angle in this tick
	if(std::fabs(rate) < MIN_RATE)
	{
		// Too slow for one tick: keep the angle until it adds up, so slow aiming isn't lost.
		// The stick is released, so the camera stops.
		st->speed = 0.0;
		return 0.0;
	}
	rate = std::clamp(rate, -max, max);
	// The camera speeds up gradually (time constant `lag`) or steadily (full speed after `ramp`
	// seconds) and slows down at once. Counting what it really turned keeps the stick out until
	// the whole angle is done.
	double speed = st->speed;
	if(rate * speed < 0.0)
		speed = 0.0; // turning the other way starts from standstill
	if(std::fabs(rate) <= std::fabs(speed))
		speed = rate;
	else if(lag > 0.0)
		speed += (rate - speed) * (1.0 - std::exp(-dt_s / lag));
	else if(ramp > 0.0)
		speed += std::copysign(std::min(max / ramp * dt_s, std::fabs(rate - speed)), rate);
	else
		speed = rate;
	st->speed = speed;
	st->err -= speed * dt_s;
	// Catch-up keeps up to a second of full-speed turning; without it, whatever the camera
	// couldn't turn in this tick is dropped
	double cap = std::max(90.0, max);
	st->err = catch_up ? std::clamp(st->err, -cap, cap) : 0.0;
	double stick = curve.Stick(std::fabs(rate) / scale);
	return rate > 0 ? stick : -stick;
}

void MouseLookTranslator::Translate(const MouseLookCurve &curve, double vertical_ratio, bool catch_up, double lag, double ramp,
		double want_x, double want_y, double dt_ms, double *stick_x, double *stick_y)
{
	double dt_s = std::max(dt_ms, 0.5) / 1000.0;
	auto sane = [](double v) { return std::isfinite(v) && v > 0.0 ? std::min(v, MouseLookCurve::MAX_SPEEDUP_S) : 0.0; };
	lag = sane(lag);
	ramp = lag > 0.0 ? 0.0 : sane(ramp);
	*stick_x = Axis(curve, 1.0, catch_up, lag, ramp, want_x, dt_s, &x);
	*stick_y = Axis(curve, std::max(vertical_ratio, 0.05), catch_up, lag, ramp, want_y, dt_s, &y);
}
