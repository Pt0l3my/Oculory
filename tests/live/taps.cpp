// TapSense.h on its own: how many landings it hears in a finger's movement.
// g++ -std=c++20 -Isrc tests/live/taps.cpp -o taps && ./taps
#include "TapSense.h"

#include <cmath>
#include <functional>
#include <iostream>

int main()
{
    int bad = 0;
    const auto count = [&](const char* a_what, double a_fps, double a_secs, int a_from, int a_to, const std::function<double(double)>& a_height) {
        TapSense s;
        int n = 0;
        for (int i = 0; i < a_secs * a_fps; ++i) n += s.Step(i / a_fps, static_cast<float>(a_height(i / a_fps)));
        if (n < a_from || n > a_to) ++bad, std::cout << "WRONG: " << a_what << " at " << a_fps << " fps: " << n << " (" << a_from << " to " << a_to << ")\n";
    };
    // one press at a_t: down in 0.08 s, held a moment, up again
    const auto press = [](double t, double a_t, double a_deep) {
        const double k = t < a_t ? 0 : t < a_t + 0.08 ? (t - a_t) / 0.08 : t < a_t + 0.14 ? 1 : t < a_t + 0.26 ? 1 - (t - a_t - 0.14) / 0.12 : 0;
        return -a_deep * k * k * (3 - 2 * k);
    };
    for (const double fps : { 30.0, 60.0, 144.0 }) {
        count("one tap in three seconds", fps, 3, 1, 1, [&](double t) { return press(t, 1.0, 0.5); });
        count("a light tap", fps, 3, 1, 1, [&](double t) { return press(t, 1.0, 0.3); });
        count("typing, four a second", fps, 5, 19, 20, [&](double t) { return press(std::fmod(t, 0.25) + (t < 0.01 ? 0.01 : 0), 0.0, 0.45); });
        count("a still hand", fps, 5, 0, 0, [](double) { return 0.4; });
        count("breathing", fps, 10, 0, 0, [](double t) { return 0.35 * std::sin(t * 1.9); });
        count("a tremble", fps, 5, 0, 0, [](double t) { return 0.02 * std::sin(t * 40); });
        count("a tap while breathing", fps, 6, 1, 1, [&](double t) { return 0.2 * std::sin(t * 1.9) + press(t, 3.0, 0.5); });
        count("a hand laid down slowly", fps, 4, 0, 0, [](double t) { return -std::min(1.0, t / 2.5); });
    }
    std::cout << (bad ? "" : "all right\n");
    return bad ? 1 : 0;
}
