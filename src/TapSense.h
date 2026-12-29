#pragma once

#include <algorithm>
#include <deque>

// A finger over a screen, watched as it moves (2.2.1): when it comes down on it. Phone poses from packs move the fingers
// in their own way, some typing away, some with one tap now and then, and the sounds have to follow what is seen. No game
// types, so tests/live/taps.cpp runs it on its own.
class TapSense
{
public:
    // a_height: how far the fingertip is off the screen now (game units, any constant offset), a_now in seconds.
    // True once for each landing: it came down quickly and has just stopped or turned back.
    bool Step(double a_now, float a_height)
    {
        if (!m_past.empty() && a_now - m_past.back().t > 0.25) m_past.clear();   // it was not watched for a while
        while (!m_past.empty() && a_now - m_past.front().t > kWithin) m_past.pop_front();
        float high = a_height;
        for (const auto& p : m_past) high = std::max(high, p.h);
        const float before = m_past.empty() ? a_height : m_past.back().h;
        m_past.push_back({ a_now, a_height });
        const float fall = before - a_height;
        if (fall > kStill) {   // on its way down
            m_down = m_down || high - a_height >= kPress;
            return false;
        }
        const bool landed = m_down && a_now - m_last >= kApart;
        if (m_down) m_past.clear(), m_past.push_back({ a_now, a_height });   // the next one is measured from here
        m_down = false;
        if (landed) m_last = a_now;
        return landed;
    }

private:
    struct At
    {
        double t;
        float h;
    };
    static constexpr float kPress = 0.22f;    // a tap comes down at least this far (3 mm)...
    static constexpr double kWithin = 0.28;   // ...in this time: slower is a hand drifting
    static constexpr float kStill = 0.012f;   // less than this between two frames: no longer coming down
    static constexpr double kApart = 0.07;
    std::deque<At> m_past;
    bool m_down = false;
    double m_last = -10.0;
};
