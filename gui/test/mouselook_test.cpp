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
	t.Translate(c, 0.5, true, 0.0, 0.0, -50.0, 20.0, 4.0, &sx, &sy);
	NEAR(-GameRate(-sx), -50.0, 1.0);
	NEAR(GameRate(sy) * 0.5, 20.0, 1.0);

	// Standing still
	t.Translate(c, 0.5, true, 0.0, 0.0, 0.0, 0.0, 4.0, &sx, &sy);
	CHECK(sx == 0.0 && sy == 0.0);

	// A 90° flick within 40 ms (2250°/s) can't be turned at once: full stick until the angle is done
	double turned = 0.0;
	for(int i = 0; i < 10; i++)
	{
		t.Translate(c, 0.5, true, 0.0, 0.0, 2250.0, 0.0, 4.0, &sx, &sy);
		turned += GameRate(sx) * 0.004;
	}
	int ticks = 0;
	while(ticks < 1000)
	{
		t.Translate(c, 0.5, true, 0.0, 0.0, 0.0, 0.0, 4.0, &sx, &sy);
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
		t.Translate(c, 0.5, true, 0.0, 0.0, 0.05, 0.0, 4.0, &sx, &sy);
		turned += GameRate(sx) * 0.004;
	}
	NEAR(turned, 0.5, 0.02);
	t.Translate(c, 0.5, true, 0.0, 0.0, NAN, NAN, 4.0, &sx, &sy);
	CHECK(std::isfinite(sx) && std::isfinite(sy));

	// Without catch-up the excess is dropped
	t.Reset();
	turned = 0.0;
	for(int i = 0; i < 10; i++)
	{
		t.Translate(c, 0.5, false, 0.0, 0.0, 2250.0, 0.0, 4.0, &sx, &sy);
		turned += GameRate(sx) * 0.004;
	}
	t.Translate(c, 0.5, false, 0.0, 0.0, 0.0, 0.0, 4.0, &sx, &sy);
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
	size_t last_step = (size_t)-1;
	for(int step = 0; step < 200000 && cal.Driving() && !*got; step++)
	{
		MouseLookCalibration::Output out = cal.Tick(now);
		if(out.stick != last_stick)
		{
			last_stick = out.stick;
			stick_since = now;
		}
		if(cal.StepIndex() != last_step)
		{
			last_step = cal.StepIndex();
			// The object is somewhere on the circle when a step starts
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

// A camera that speeds up towards the stick's rate with time constant `tau` and stops at once
// ramp > 0: speeds up steadily, reaching full-stick speed after `ramp` seconds instead.
// dead > 0: doesn't move at all until the stick has been out that long.
struct LaggedGame
{
	double tau, ramp, dead, speed = 0.0, angle = 0.0, out_for = 0.0;
	explicit LaggedGame(double t, double r = 0.0, double d = 0.0) : tau(t), ramp(r), dead(d) {}
	void Step(double stick, double dt)
	{
		out_for = stick != 0.0 ? out_for + dt : 0.0;
		double target = stick >= 0 ? GameRate(stick) : -GameRate(-stick);
		if(out_for < dead)
			target = 0.0;
		if(target * speed < 0.0)
			speed = 0.0;
		if(std::fabs(target) <= std::fabs(speed))
			speed = target;
		else if(tau > 0)
			speed += (target - speed) * (1.0 - std::exp(-dt / tau));
		else if(ramp > 0)
			speed += std::copysign(std::min(GameRate(1.0) / ramp * dt, std::fabs(target - speed)), target);
		else
			speed = target;
		angle += speed * dt;
	}
};

// Plays a whole measuring run against a game; returns whether a result came
static bool MeasureGame(MouseLookCalibration &cal, LaggedGame &game, double &now, MouseLookCalibration::Result *res)
{
	cal.Press(now);
	cal.Press(now);
	size_t last_step = (size_t)-1;
	double next = 0.0, pending = -1.0;
	for(int i = 0; i < 600000 && cal.Driving(); i++)
	{
		MouseLookCalibration::Output o = cal.Tick(now);
		if(cal.StepIndex() != last_step)
		{
			last_step = cal.StepIndex();
			next = game.angle + 150.0;
		}
		game.Step(o.stick, 0.004);
		now += 0.004;
		if(game.angle >= next)
		{
			next += 360.0;
			pending = now + 0.2;
		}
		if(pending >= 0 && now >= pending)
		{
			pending = -1.0;
			cal.Press(now);
		}
		if(cal.TakeResult(res))
			return true;
	}
	return cal.TakeResult(res);
}

static void TestLag()
{
	// The burst formula inverts
	for(double tau : { 0.03, 0.1, 0.2, 0.4 })
	{
		double p = MouseLookCalibration::SHORT_BURST_S, q = MouseLookCalibration::BURST_OFF_S;
		double per_burst = 272.0 * (p - tau * (1.0 - std::exp(-p / tau)));
		NEAR(MouseLookCalibration::LagFromBursts(per_burst / (p + q), 272.0, p), tau, 0.002);
	}
	CHECK(MouseLookCalibration::LagFromBursts(136.0, 272.0, 0.15) == 0.0); // no loss: no lag

	// Both burst lengths pick the model that produced them
	{
		const double q = MouseLookCalibration::BURST_OFF_S;
		const double ps = MouseLookCalibration::SHORT_BURST_S, pl = MouseLookCalibration::LONG_BURST_S;
		auto gradual = [&](double t, double p) { return 272.0 * (p - t * (1.0 - std::exp(-p / t))) / (p + q); };
		auto steady = [&](double t, double p) { return 272.0 * (p <= t ? p * p / (2 * t) : p - t / 2) / (p + q); };
		double lag, ramp;
		CHECK(MouseLookCalibration::FitSpeedup(272.0, gradual(0.12, ps), gradual(0.12, pl), &lag, &ramp));
		NEAR(lag, 0.12, 0.01);
		CHECK(ramp == 0.0);
		CHECK(MouseLookCalibration::FitSpeedup(272.0, steady(0.3, ps), steady(0.3, pl), &lag, &ramp));
		NEAR(ramp, 0.3, 0.01);
		CHECK(lag == 0.0);
		// Full speed at once, or coasting on after the stick: nothing to make up for
		CHECK(MouseLookCalibration::FitSpeedup(272.0, 136.0, 190.4, &lag, &ramp) && lag == 0.0 && ramp == 0.0);
		CHECK(MouseLookCalibration::FitSpeedup(272.0, 150.0, 200.0, &lag, &ramp) && lag == 0.0 && ramp == 0.0);
		// Hardly moved, or nothing timed: not measured
		CHECK(!MouseLookCalibration::FitSpeedup(272.0, 2.0, -1.0, &lag, &ramp));
		CHECK(!MouseLookCalibration::FitSpeedup(272.0, -1.0, -1.0, &lag, &ramp));
	}

	// Measuring a game that speeds up slowly finds its time constant and the steady curve
	MouseLookCalibration cal;
	double now = 500.0;
	LaggedGame game(0.2);
	cal.Press(now);
	cal.Press(now);
	size_t last_step = (size_t)-1;
	double next = 0.0, pending = -1.0;
	MouseLookCalibration::Result res;
	bool got = false;
	for(int i = 0; i < 400000 && cal.Driving() && !got; i++)
	{
		MouseLookCalibration::Output o = cal.Tick(now);
		if(cal.StepIndex() != last_step)
		{
			last_step = cal.StepIndex();
			next = game.angle + 150.0;
		}
		game.Step(o.stick, 0.004);
		now += 0.004;
		if(game.angle >= next)
		{
			next += 360.0;
			pending = now + 0.2;
		}
		if(pending >= 0 && now >= pending)
		{
			pending = -1.0;
			cal.Press(now);
		}
		got = cal.TakeResult(&res);
	}
	CHECK(got);
	NEAR(res.curve.lag, 0.2, 0.05);
	NEAR(res.curve.MaxRate(), 272.0, 272.0 * 0.04);
	MouseLookCurve back = MouseLookCurve::Parse(res.curve.Serialize());
	NEAR(back.lag, res.curve.lag, 1e-3);

	// With the lag known, a quick 120° flick (0.2 s) ends at 120°; without it, well short
	for(double used_lag : { res.curve.lag, 0.0 })
	{
		MouseLookTranslator t;
		LaggedGame g(0.2);
		double sx, sy;
		for(int i = 0; i < 50; i++)
		{
			t.Translate(res.curve, 0.5, true, used_lag, 0.0, 600.0, 0.0, 4.0, &sx, &sy);
			g.Step(sx, 0.004);
		}
		for(int i = 0; i < 500; i++)
		{
			t.Translate(res.curve, 0.5, true, used_lag, 0.0, 0.0, 0.0, 4.0, &sx, &sy);
			g.Step(sx, 0.004);
		}
		if(used_lag > 0.0)
			NEAR(g.angle, 120.0, 6.0);
		else
			CHECK(g.angle < 110.0);
	}

	// A camera that speeds up steadily (0.4 s to full speed) is recognised as such, and a quick
	// flick then also ends where it should
	{
		MouseLookCalibration steady_cal;
		LaggedGame steady_game(0.0, 0.4);
		MouseLookCalibration::Result sr;
		CHECK(MeasureGame(steady_cal, steady_game, now, &sr));
		CHECK(sr.curve.lag == 0.0);
		NEAR(sr.curve.ramp, 0.4, 0.06);
		for(double flick : { 60.0, 120.0 })
		{
			MouseLookTranslator t;
			LaggedGame g(0.0, 0.4);
			double sx, sy;
			for(int i = 0; i < 50; i++)
			{
				t.Translate(sr.curve, 0.5, true, sr.curve.lag, sr.curve.ramp, flick / 0.2, 0.0, 4.0, &sx, &sy);
				g.Step(sx, 0.004);
			}
			for(int i = 0; i < 600; i++)
			{
				t.Translate(sr.curve, 0.5, true, sr.curve.lag, sr.curve.ramp, 0.0, 0.0, 4.0, &sx, &sy);
				g.Step(sx, 0.004);
			}
			NEAR(g.angle, flick, flick * 0.08);
		}
	}

	// Bursts too short to move a camera that waits 0.4 s: they time out, the steady steps still count
	{
		MouseLookCalibration slow_cal;
		LaggedGame slow_game(0.0, 0.0, 0.4);
		MouseLookCalibration::Result sr;
		CHECK(MeasureGame(slow_cal, slow_game, now, &sr));
		CHECK(sr.curve.Valid() && sr.curve.points.size() >= 4);
		CHECK(sr.curve.lag == 0.0 && sr.curve.ramp == 0.0);
	}

	// A steady slow turn reaches the wanted speed, without overshooting
	{
		MouseLookTranslator t;
		LaggedGame g(0.2);
		double sx, sy;
		for(int i = 0; i < 500; i++) // 2 s at 30°/s
		{
			t.Translate(res.curve, 0.5, true, res.curve.lag, 0.0, 30.0, 0.0, 4.0, &sx, &sy);
			g.Step(sx, 0.004);
		}
		NEAR(g.angle, 60.0, 3.0);
		NEAR(g.speed, 30.0, 3.0);
	}

	// With a look measurement, the next run only times full stick and bursts, and keeps the curve
	MouseLookCalibration quick;
	quick.SetExisting(res.curve);
	LaggedGame g2(0.1);
	quick.Press(now);
	quick.Press(now);
	last_step = (size_t)-1;
	pending = -1.0;
	got = false;
	MouseLookCalibration::Result r2;
	for(int i = 0; i < 400000 && quick.Driving() && !got; i++)
	{
		MouseLookCalibration::Output o = quick.Tick(now);
		if(quick.StepIndex() != last_step)
		{
			last_step = quick.StepIndex();
			next = g2.angle + 150.0;
		}
		g2.Step(o.stick, 0.004);
		now += 0.004;
		if(g2.angle >= next)
		{
			next += 360.0;
			pending = now + 0.2;
		}
		if(pending >= 0 && now >= pending)
		{
			pending = -1.0;
			quick.Press(now);
		}
		got = quick.TakeResult(&r2);
	}
	CHECK(got && r2.kind == MouseLookCalibration::Kind::Look);
	NEAR(r2.curve.lag, 0.1, 0.04);
	CHECK(r2.curve.points.size() == res.curve.points.size());
	NEAR(r2.curve.MaxRate(), res.curve.MaxRate(), 1e-9);
	CHECK(!quick.Driving() && quick.Text().find("Quick turns measured") != std::string::npos);
}

int main()
{
	TestFitAndInverse();
	TestTranslator();
	TestCalibration();
	TestLag();
	std::printf("%s\n", failed ? "FAILED" : "all ok");
	return failed ? 1 : 0;
}
