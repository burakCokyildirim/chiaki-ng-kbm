// In-game measurement of the camera response for MouseLookCurve. The app turns the right stick
// at a few fixed deflections, fastest first; the player presses the calibration key each time
// a chosen object passes the centre of the screen. Full turns per second give the rate.
// Pure logic: the caller feeds it a monotonic clock in seconds and applies its output.
#ifndef CHIAKI_GUI_MOUSELOOK_CALIBRATION_H
#define CHIAKI_GUI_MOUSELOOK_CALIBRATION_H

#include "mouselook_curve.h"

#include <string>
#include <vector>

class MouseLookCalibration
{
	public:
		enum class Kind { Look, Aim };
		struct Output
		{
			double stick = 0.0;    // right stick x, 0..1 (turns right)
			bool hold_aim = false; // keep L2 pressed
		};
		struct Result
		{
			Kind kind = Kind::Look;
			MouseLookCurve curve;
			bool acceleration = false; // the game sped up while the stick was held
		};

		static const std::vector<double> &Levels();
		// Full-stick bursts of two lengths measure how the camera speeds up from standstill
		static constexpr double SHORT_BURST_S = 0.15;
		static constexpr double LONG_BURST_S = 0.35;
		static constexpr double BURST_OFF_S = 0.15;
		// Gradual speed-up time constant from one burst length (average burst rate vs full stick)
		static double LagFromBursts(double burst_rate, double full_rate, double on_s);
		// Picks the speed-up model that fits both burst lengths: gradual (lag) or steady (ramp).
		// Returns false if nothing usable was measured; true with both 0 if there is no speed-up.
		static bool FitSpeedup(double full_rate, double rate_short, double rate_long, double *lag, double *ramp);

		// A valid look measurement makes the next run a short one: only full stick and bursts,
		// keeping the measured curve and updating its lag
		void SetExisting(const MouseLookCurve &look) { existing = look; }
		size_t StepIndex() const { return level; } // for tests

		void SetKeyNames(const std::string &calibrate, const std::string &cancel);
		bool Driving() const;          // the calibration owns the stick (and the mouse is ignored)
		bool Busy() const;             // driving, or still showing a message
		void Press(double now);        // calibration key pressed
		void Reset();                  // stop at once: nothing kept, no message
		void Interrupt(double now);    // stop, keep nothing, say why
		Output Tick(double now);
		const std::string &Text() const { return text; }
		bool TakeResult(Result *out);  // a finished run, once
		std::vector<std::string> TakeLog(); // what each deflection measured, for the session log

	private:
		enum class Phase { Idle, Intro, Rest, Spin, Offer, Message };
		Phase phase = Phase::Idle;
		Kind kind = Kind::Look;
		double phase_start = 0.0;
		double message_until = 0.0;
		struct Step
		{
			double stick;
			double burst; // seconds of each full-stick burst, 0 for a steady deflection
		};
		std::vector<Step> steps;
		bool quick = false;
		MouseLookCurve existing;
		double full_rate = 0.0;   // measured at full stick in this run
		double rate_short = -1.0; // average rates of the two burst lengths, -1 if not measured
		double rate_long = -1.0;
		size_t level = 0;
		bool retried = false;
		std::vector<double> marks;
		std::vector<MouseLookCurve::Point> stable;
		bool accelerating = false;
		bool has_result = false;
		Result result;
		std::string text;
		std::vector<std::string> log;
		std::string key_calibrate = "N";
		std::string key_cancel = "G";

		void StartRun(Kind k, double now);
		void StartLevel(double now);
		void LevelDone(double now);
		void NextLevel(double now);
		bool Speedup(double *lag, double *ramp) const;
		static std::string SpeedupText(double lag, double ramp);
		void FinishRun(double now);
		void ShowMessage(const std::string &message, double now, double seconds);
		void UpdateText();
		std::string KindName() const;
		std::string StepName() const;
};

#endif
