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
		void FinishRun(double now);
		void ShowMessage(const std::string &message, double now, double seconds);
		void UpdateText();
		std::string KindName() const;
};

#endif
