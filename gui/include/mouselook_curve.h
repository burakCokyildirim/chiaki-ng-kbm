// Measured camera response: how fast a game turns the camera for a given right-stick
// deflection. Mouse look inverts it, so a given mouse distance always turns the camera by
// the same angle, whatever the game's own sensitivity and response curve settings are.
#ifndef CHIAKI_GUI_MOUSELOOK_CURVE_H
#define CHIAKI_GUI_MOUSELOOK_CURVE_H

#include <string>
#include <vector>

struct MouseLookCurve
{
	struct Point
	{
		double stick; // 0..1
		double rate;  // degrees per second
	};

	// Between measured points the rate follows a power law through each pair. Below the lowest
	// point it follows the power law fitted to all points, starting at the fitted deadzone.
	double deadzone = 0.0;
	double power = 1.0;
	std::vector<Point> points; // ascending stick and rate
	// How the camera speeds up from standstill, from short full-stick bursts (at most one is set):
	// lag = time constant of a gradual speed-up, ramp = seconds of a steady speed-up to full
	// speed. Both 0: not measured, or the game turns at full speed at once.
	double lag = 0.0;
	double ramp = 0.0;
	static constexpr double MAX_SPEEDUP_S = 1.0;

	bool Valid() const;
	double MaxRate() const;
	double MaxStick() const;
	double Rate(double stick) const;
	// Stick deflection that gives this rate, at most MaxStick()
	double Stick(double rate) const;

	std::string Serialize() const;
	static MouseLookCurve Parse(const std::string &text);
	// From measurements in any order. Points that don't turn faster than a lower deflection
	// are dropped. Needs three usable points, otherwise the result is not Valid().
	static MouseLookCurve Fit(std::vector<Point> measured);
};

// Mouse speed -> stick deflection per axis through a measured curve. Movement faster than the
// game can turn is kept as a backlog and turned at full speed afterwards (catch-up), so a fast
// flick still ends up at the right angle.
class MouseLookTranslator
{
	public:
		void Reset() { x = y = AxisState(); }
		// want_*: wanted turn in degrees per second; vertical_ratio: vertical turn speed of the game
		// relative to horizontal at the same deflection; lag / ramp: how the camera speeds up
		// (see MouseLookCurve). Writes sticks in -1..1.
		void Translate(const MouseLookCurve &curve, double vertical_ratio, bool catch_up, double lag, double ramp,
				double want_x, double want_y, double dt_ms, double *stick_x, double *stick_y);

	private:
		struct AxisState
		{
			double err = 0.0;   // degrees still to turn
			double speed = 0.0; // what the camera is believed to turn now, degrees per second
		};
		AxisState x, y;
		static double Axis(const MouseLookCurve &curve, double scale, bool catch_up, double lag, double ramp,
				double want, double dt_s, AxisState *st);
};

#endif
