#ifndef TIMER_H
#define TIMER_H

namespace mssm {

// Goes off once, or again and again:
//
//     Timer spawn = Timer::every(1.5);
//
//     while (g.draw()) {
//         if (spawn.update(g.elapsedSeconds())) {
//             ... another 1.5 seconds have passed ...
//         }
//     }
class Timer
{
    double period;
    double left;
    bool   repeats;

    Timer(double seconds, bool repeats) : period{seconds}, left{seconds}, repeats{repeats} {}
public:
    static Timer after(double seconds); // goes off once
    static Timer every(double seconds);

    // Call this in every frame, with the time since the last one. It returns true in the
    // frame when the timer goes off.
    bool update(double seconds);

    void   restart() { left = period; }
    double secondsLeft() const { return left; }   // until it goes off
    bool   isDone() const { return left <= 0; }   // a timer that repeats is never done
};

} // namespace mssm

#endif // TIMER_H
