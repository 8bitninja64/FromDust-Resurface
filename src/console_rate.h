// fromdust - ReXGlue Recompiled Project
//
// Says on which frames something that the console did every frame, 30 times per second, is due.
#pragma once

class ConsoleRate {
  public:
    // frame: seconds since the last call.
    bool Due(double frame) {
        constexpr double kStep = 1.0 / 30.0;
        // A frame about as long as a step always steps, and a slow game never catches up with extra
        // steps (the console slows down too).
        if (frame > 0.9 * kStep) {
            owed_ = 0;
            return true;
        }
        // Half a frame early counts as on time, so the steps stay evenly spaced when the frame rate
        // is a multiple of 30.
        owed_ += frame;
        if (owed_ < kStep - 0.5 * frame) return false;
        owed_ -= kStep;
        return true;
    }

    // The next calls count from now, as after a frame that was due.
    void Restart() { owed_ = 0; }

  private:
    double owed_ = 0;
};
