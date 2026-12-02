// Measured mouse look: curve fit, inverse, catch-up and the in-game measuring steps
#include "mouselook_calibration.h"
#include "mouselook_curve.h"

#include <cmath>
#include <cstdio>
#include <functional>

static int failed = 0;
#define CHECK(c) do { if(!(c)) { failed++; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while(0)
#define NEAR(a, b, tol) CHECK(std::fabs((a) - (b)) <= (tol))

// A game camera like the published GTA VI on-foot measurement: about rate = 272 * ((s - 0.06) / 0.94)^3
static double GameRate(double stick)
{
	if(stick <= 0.06)
		return 0.0;
	return 272.0 * std::pow((stick - 0.06) / 0.94, 3.0);
}

static void TestFitAndInverse()
{
	std::vector<MouseLookCurve::Point> pts;
	for(double s : MouseLookCalibration::Levels())
		pts.push_back({ s, GameRate(s) });
	MouseLookCurve c = MouseLookCurve::Fit(pts);
	CHECK(c.Valid());
	NEAR(c.deadzone, 0.06, 0.01);
	NEAR(c.power, 3.0, 0.1);
	NEAR(c.MaxRate(), 272.0, 0.01);
	for(double s = 0.1; s <= 1.0; s += 0.05)
	{
		NEAR(c.Rate(s), GameRate(s), GameRate(s) * 0.05 + 0.05);
		NEAR(c.Stick(c.Rate(s)), s, 0.002);
	}
	CHECK(c.Stick(0.0) == 0.0);
	CHECK(c.Stick(1000.0) == 1.0);

	MouseLookCurve r = MouseLookCurve::Parse(c.Serialize());
	CHECK(r.Valid());
	NEAR(r.deadzone, c.deadzone, 1e-4);
	NEAR(r.Rate(0.63), c.Rate(0.63), 0.01);
	CHECK(!MouseLookCurve::Parse("").Valid());
	CHECK(!MouseLookCurve::Parse("v1;dz=0.1;p=3;0.5:10,0.4:20").Valid());
	CHECK(!MouseLookCurve::Parse("v1;dz=0.1;p=3;0.5:10,0.7:5").Valid());

	// One measurement off by half (a press missed on a long, single turn) is left out
	std::vector<MouseLookCurve::Point> bad = pts;
	for(MouseLookCurve::Point &p : bad)
		if(p.stick == 0.6)
			p.rate /= 2.0;
	MouseLookCurve o = MouseLookCurve::Fit(bad);
	CHECK(o.Valid() && o.points.size() == pts.size() - 1);
	NEAR(o.power, 3.0, 0.15);
	NEAR(o.Rate(0.6), GameRate(0.6), GameRate(0.6) * 0.06);

	// Two usable points, or points that don't speed up, are not enough
	CHECK(!MouseLookCurve::Fit({ { 1.0, 200 }, { 0.7, 80 } }).Valid());
	CHECK(!MouseLookCurve::Fit({ { 1.0, 200 }, { 0.7, 220 }, { 0.5, 230 } }).Valid());
}

static void TestTranslator()
{
	std::vector<MouseLookCurve::Point> pts;
	for(double s : MouseLookCalibration::Levels())
		pts.push_back({ s, GameRate(s) });
	MouseLookCurve c = MouseLookCurve::Fit(pts);
	MouseLookTranslator t;
	double sx, sy;

	// Steady 50°/s to the left and 20°/s down (vertical turns at half speed)
	t.Translate(c, 0.5, true, -50.0, 20.0, 4.0, &sx, &sy);
	NEAR(-GameRate(-sx), -50.0, 1.0);
	NEAR(GameRate(sy) * 0.5, 20.0, 1.0);

	// Standing still
	t.Translate(c, 0.5, true, 0.0, 0.0, 4.0, &sx, &sy);
	CHECK(sx == 0.0 && sy == 0.0);

	// A 90° flick within 40 ms (2250°/s) can't be turned at once: full stick until the angle is done
	double turned = 0.0;
	for(int i = 0; i < 10; i++)
	{
		t.Translate(c, 0.5, true, 2250.0, 0.0, 4.0, &sx, &sy);
		turned += GameRate(sx) * 0.004;
	}
	int ticks = 0;
	while(ticks < 1000)
	{
		t.Translate(c, 0.5, true, 0.0, 0.0, 4.0, &sx, &sy);
		if(sx == 0.0)
			break;
		turned += GameRate(sx) * 0.004;
		ticks++;
	}
	NEAR(turned, 90.0, 1.5);
	CHECK(ticks > 50 && ticks < 120);

	// Very slow movement (0.05°/s for 10 s) is turned, in small steps, not dropped
	t.Reset();
	turned = 0.0;
	for(int i = 0; i < 2500; i++)
	{
		t.Translate(c, 0.5, true, 0.05, 0.0, 4.0, &sx, &sy);
		turned += GameRate(sx) * 0.004;
	}
	NEAR(turned, 0.5, 0.02);
	t.Translate(c, 0.5, true, NAN, NAN, 4.0, &sx, &sy);
	CHECK(std::isfinite(sx) && std::isfinite(sy));

	// Without catch-up the excess is dropped
	t.Reset();
	turned = 0.0;
	for(int i = 0; i < 10; i++)
	{
		t.Translate(c, 0.5, false, 2250.0, 0.0, 4.0, &sx, &sy);
		turned += GameRate(sx) * 0.004;
	}
	t.Translate(c, 0.5, false, 0.0, 0.0, 4.0, &sx, &sy);
	CHECK(sx == 0.0);
	NEAR(turned, 272.0 * 0.04, 0.5);
}

// Plays the game and the player: presses at each crossing, with a fixed reaction delay.
// rate(stick, seconds since the stick was set) lets a test add acceleration.
static MouseLookCalibration::Result Measure(MouseLookCalibration &cal, double &now,
		std::function<double(double, double)> rate, bool *got, double reaction = 0.18,
		int skip_crossing = -1, double jitter = 0.0)
{
	cal.Press(now); // intro
	cal.Press(now); // start
	double angle = 0.0, last_stick = -1.0, stick_since = now, next_cross = 360.0;
	MouseLookCalibration::Result res;
	*got = false;
	double pending = -1.0;
	int crossings = 0;
	for(int step = 0; step < 200000 && cal.Driving() && !*got; step++)
	{
		MouseLookCalibration::Output out = cal.Tick(now);
		if(out.stick != last_stick)
		{
			last_stick = out.stick;
			stick_since = now;
			// The object is somewhere on the circle when turning starts
			next_cross = angle + 120.0;
		}
		angle += rate(out.stick, now - stick_since) * 0.004;
		now += 0.004;
		if(angle >= next_cross)
		{
			next_cross += 360.0;
			// Reaction time varies a little from press to press
			crossings++;
			double r = reaction + jitter * std::sin(crossings * 12.9898);
			if(crossings != skip_crossing)
				pending = now + r;
		}
		if(pending >= 0 && now >= pending)
		{
			pending = -1.0;
			cal.Press(now);
		}
		if(cal.TakeResult(&res))
			*got = true;
	}
	return res;
}

static void TestCalibration()
{
	MouseLookCalibration cal;
	double now = 100.0;
	bool got = false;
	MouseLookCalibration::Result res = Measure(cal, now, [](double s, double) { return GameRate(s); }, &got);
	CHECK(got);
	CHECK(res.kind == MouseLookCalibration::Kind::Look);
	CHECK(res.curve.Valid() && !res.acceleration);
	NEAR(res.curve.MaxRate(), 272.0, 272.0 * 0.03);
	NEAR(res.curve.Rate(0.7), GameRate(0.7), GameRate(0.7) * 0.06);
	// Offered aiming next, with the mouse free to pick a weapon; nothing pressed, so it closes
	CHECK(!cal.Driving() && cal.Busy() && cal.Text().find("weapon") != std::string::npos);
	for(int i = 0; i < 4000; i++) // 16 s: past the 15 s offer, within the 3 s message
	{
		cal.Tick(now);
		now += 0.004;
	}
	CHECK(cal.Text().find("saved") != std::string::npos);
	for(int i = 0; i < 2000; i++)
	{
		cal.Tick(now);
		now += 0.004;
	}
	CHECK(!cal.Busy() && cal.Text().empty());

	// Accepting the offer measures aiming, holding L2, and gives an aim curve
	MouseLookCalibration both;
	res = Measure(both, now, [](double s, double) { return GameRate(s); }, &got);
	CHECK(got && res.kind == MouseLookCalibration::Kind::Look);
	both.Press(now);
	CHECK(both.Driving() && both.Tick(now).hold_aim);
	double angle = 0.0, next = 200.0, pending = -1.0;
	double last = -1.0;
	MouseLookCalibration::Result aim;
	bool got_aim = false;
	for(int i = 0; i < 200000 && both.Driving() && !got_aim; i++)
	{
		MouseLookCalibration::Output o = both.Tick(now);
		if(o.stick != last)
		{
			last = o.stick;
			next = angle + 200.0;
		}
		angle += GameRate(o.stick) * 0.55 * 0.004;
		now += 0.004;
		if(angle >= next)
		{
			next += 360.0;
			pending = now + 0.2;
		}
		if(pending >= 0 && now >= pending)
		{
			pending = -1.0;
			both.Press(now);
		}
		got_aim = both.TakeResult(&aim);
	}
	CHECK(got_aim && aim.kind == MouseLookCalibration::Kind::Aim);
	NEAR(aim.curve.MaxRate(), 272.0 * 0.55, 272.0 * 0.55 * 0.04);
	CHECK(!both.Driving());
	CHECK(!both.TakeLog().empty());

	// A missed press (the third crossing) and uneven reactions still give the right rates
	MouseLookCalibration miss;
	res = Measure(miss, now, [](double s, double) { return GameRate(s); }, &got, 0.2, 3, 0.07);
	CHECK(got && !res.acceleration);
	NEAR(res.curve.MaxRate(), 272.0, 272.0 * 0.05);
	NEAR(res.curve.Rate(0.6), GameRate(0.6), GameRate(0.6) * 0.08);

	// A missed press at the start of a deflection is not mistaken for acceleration
	MouseLookCalibration first;
	res = Measure(first, now, [](double s, double) { return GameRate(s); }, &got, 0.2, 2, 0.0);
	CHECK(got && !res.acceleration);
	NEAR(res.curve.MaxRate(), 272.0, 272.0 * 0.05);

	// A game that speeds up when the stick is held near the edge: those deflections are left out
	MouseLookCalibration acc;
	res = Measure(acc, now, [](double s, double held) {
		double r = GameRate(s);
		return s >= 0.84 ? r * std::min(1.0 + held * 0.4, 2.0) : r;
	}, &got);
	CHECK(got && res.acceleration);
	NEAR(res.curve.MaxStick(), 0.8, 1e-9);

	// A game that speeds up at every deflection: measuring says so, with or without a curve
	MouseLookCalibration all;
	res = Measure(all, now, [](double s, double held) { return GameRate(s) * std::min(1.0 + held * 0.4, 2.0); }, &got);
	CHECK((got && res.acceleration) || all.Text().find("speeds the camera up") != std::string::npos);

	// Cancel in the middle keeps nothing
	MouseLookCalibration c2;
	c2.Press(now);
	c2.Press(now);
	for(int i = 0; i < 500; i++)
	{
		c2.Tick(now);
		now += 0.004;
	}
	CHECK(c2.Driving());
	c2.Reset();
	CHECK(!c2.Driving() && !c2.Busy() && c2.Text().empty());

	// Losing the window while turning stops with a message
	MouseLookCalibration c4;
	c4.Press(now);
	c4.Press(now);
	for(int i = 0; i < 500; i++)
	{
		c4.Tick(now);
		now += 0.004;
	}
	c4.Interrupt(now);
	CHECK(!c4.Driving() && c4.Busy() && c4.Text().find("lost focus") != std::string::npos);
	MouseLookCalibration::Result nothing;
	CHECK(!c4.TakeResult(&nothing));
	MouseLookCalibration::Result none;
	CHECK(!c2.TakeResult(&none));

	// Nobody presses: every deflection times out, measuring fails without a result
	MouseLookCalibration c3;
	c3.Press(now);
	c3.Press(now);
	for(int i = 0; i < 20000 && c3.Driving(); i++)
	{
		c3.Tick(now);
		now += 0.004;
	}
	CHECK(!c3.Driving() && !c3.TakeResult(&none));
}

int main()
{
	TestFitAndInverse();
	TestTranslator();
	TestCalibration();
	std::printf("%s\n", failed ? "FAILED" : "all ok");
	return failed ? 1 : 0;
}
