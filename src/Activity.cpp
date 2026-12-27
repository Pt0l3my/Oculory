// Oculory_activity.log (2.0.4): what each NPC did with Oculory, one line each, beside the SKSE logs. New each session.
// Selfies and photos (the pose, where the device was, the outcome and the picture's file), eye pictures, World posts and
// whispers (the post's number and text), reactions (to which post), the slate taken out to read or write (and how
// long), party and faction lines, Flare purchases. Meant for following one NPC (search the file for their name) and for
// finding poses that go wrong. logActivity off writes nothing.

#include "Oculory.h"

#include <fstream>

namespace Activity
{
    namespace
    {
        std::mutex g_mx;
        std::ofstream g_out;
        bool g_tried = false, g_full = false;
        std::uintmax_t g_bytes = 0;
        constexpr std::uintmax_t kMax = 32ull << 20;   // 32 MB a session at most

        std::string OneLine(std::string a_s)
        {
            for (auto& c : a_s) {
                if (c == '\n' || c == '\r' || c == '\t') c = ' ';
            }
            if (a_s.size() > 600) a_s = a_s.substr(0, 600) + "...";
            return a_s;
        }
    }

    bool On()
    {
        const auto v = Config::Get("logActivity");
        return !v.is_boolean() || v.get<bool>();
    }

    std::string FileName() { return "Oculory_activity.log"; }

    void Note(const std::string& a_who, const std::string& a_what)
    {
        if (a_what.empty() || !On()) return;
        const auto now = std::chrono::system_clock::now();
        const auto t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_s(&tm, &t);
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
        const auto line = std::format("[{:02}:{:02}:{:02}.{:03}] {}: {}\n", tm.tm_hour, tm.tm_min, tm.tm_sec, ms,
            a_who.empty() ? std::string("(the Network)") : OneLine(a_who), OneLine(a_what));
        std::scoped_lock lock(g_mx);
        if (!g_tried) {
            g_tried = true;
            if (const auto dir = SKSE::log::log_directory()) {
                g_out.open(*dir / FileName(), std::ios::binary | std::ios::trunc);
                if (g_out) {
                    g_out << std::format("Oculory {}.{}.{} activity log: what each NPC did, one line each (search for a name)\n",
                        PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH);
                }
            }
        }
        if (!g_out || g_full) return;
        g_out << line;
        g_out.flush();
        g_bytes += line.size();
        if (g_bytes > kMax) {
            g_out << "... 32 MB written: nothing more this session\n";
            g_out.flush();
            g_full = true;
        }
    }
}
