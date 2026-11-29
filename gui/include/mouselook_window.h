// Mouse speed averaged over the last few ticks.
//
// macOS delivers mouse movement in bursts (about once per display frame while the main thread
// is busy), far less often than MouseLookTick() runs. Reading each tick on its own then gives
// one huge value followed by zeros: the stick pulses, its average drops well below what the
// hand does, and it drops further whenever events arrive less often.
#ifndef CHIAKI_GUI_MOUSELOOK_WINDOW_H
#define CHIAKI_GUI_MOUSELOOK_WINDOW_H

#include <algorithm>
#include <deque>

class MouseLookWindow
{
	public:
		static constexpr double LENGTH_MS = 24.0;

		void Reset()
		{
			samples.clear();
			total_ms = 0.0;
		}

		// Movement of the last tick (counts) and its length; returns counts per millisecond
		void Add(int dx, int dy, double dt, double *vx, double *vy)
		{
			samples.push_back({ dx, dy, dt });
			total_ms += dt;
			while(samples.size() > 1 && total_ms - samples.front().dt >= LENGTH_MS)
			{
				total_ms -= samples.front().dt;
				samples.pop_front();
			}
			double sum_x = 0.0, sum_y = 0.0;
			for(const Sample &s : samples)
			{
				sum_x += s.dx;
				sum_y += s.dy;
			}
			double length = std::max(total_ms, LENGTH_MS);
			*vx = sum_x / length;
			*vy = sum_y / length;
		}

	private:
		struct Sample { int dx, dy; double dt; };
		std::deque<Sample> samples;
		double total_ms = 0.0;
};

#endif
