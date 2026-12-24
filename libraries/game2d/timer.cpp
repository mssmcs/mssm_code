#include "timer.h"

#include <cmath>
#include <stdexcept>

namespace mssm {

Timer Timer::after(double seconds)
{
    return Timer{seconds, false};
}

Timer Timer::every(double seconds)
{
    if (!(seconds > 0)) {
        throw std::runtime_error("The seconds for Timer::every must be more than 0");
    }
    return Timer{seconds, true};
}

bool Timer::update(double seconds)
{
    if (isDone()) {
        return false; // it went off before
    }
    left -= seconds;
    if (left > 0) {
        return false;
    }
    if (repeats) {
        // Keep the time it went over, so that it doesn't fall behind. After a very long
        // frame, it goes off only once.
        left = period + std::fmod(left, period);
    }
    else {
        left = 0;
    }
    return true;
}

} // namespace mssm
