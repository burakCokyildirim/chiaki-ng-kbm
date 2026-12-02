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
		void Reset() { debt_x = debt_y = 0.0; }
		// want_*: wanted turn in degrees per second; vertical_ratio: vertical turn speed of the game
		// relative to horizontal at the same deflection. Writes sticks in -1..1.
		void Translate(const MouseLookCurve &curve, double vertical_ratio, bool catch_up,
				double want_x, double want_y, double dt_ms, double *stick_x, double *stick_y);

	private:
		double debt_x = 0.0;
		double debt_y = 0.0;
		static double Axis(const MouseLookCurve &curve, double scale, bool catch_up,
				double want, double dt_s, double *debt);
};

#endif
