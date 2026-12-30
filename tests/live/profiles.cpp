// ProfileCore.h: settings profiles.
#include "ProfileCore.h"

#include <cstdio>
using namespace ProfileCore;
static int g_bad = 0;
static void Check(bool a_ok, const char* a_what) { if (!a_ok) ++g_bad, std::printf("FAIL %s\n", a_what); }
int main()
{
    json now = { { "snSmart", false }, { "snSmartBack", 500 }, { "wcTalkChance", 50.0 }, { "wcRecallOwn", 25 }, { "openKey", 28 }, { "typed", { "hello" } }, { "wcHopFramesSet", true }, { "wcVariant", "" } };
    Check(Ready().size() == 3 && Ready()[0].name == "Smart lookback (default)" && !Ready()[0].own, "the ready made ones");
    for (const auto& p : Ready()) Check(p.set.is_object() && p.set.size() == Ready()[0].set.size(), "all of them hold the same settings");
    auto c = Changes(now, Ready()[0].set);
    Check(c.size() == 3 && c["snSmart"] == true && c["wcTalkChance"] == 20 && !c.contains("snSmartBack"), "only what differs, and only settings there are");
    for (const auto& [k, v] : c.items()) now[k] = v;
    Check(Changes(now, Ready()[0].set).empty(), "used, it changes nothing more");
    now["wcTalkChance"] = 20.0;
    Check(Changes(now, Ready()[0].set).empty(), "20 and 20.0 are one");
    const auto mine = Take(now);
    Check(mine.contains("snSmart") && !mine.contains("openKey") && !mine.contains("typed") && !mine.contains("wcHopFramesSet"), "keys, what was typed and markers are not in a profile");
    Check(Changes(now, { { "openKey", 5 }, { "snSmart", "yes" }, { "none", 1 } }).empty(), "nothing personal, of another kind or unknown");
    Check(Show(true) == "on" && Show(20.0) == "20" && Show(2.5) == "2.5" && Show("") == "none" && Show({ 1, 2 }) == "2 entries", "shown");
    std::vector<Profile> all = Ready();
    all.push_back({ "Mine", "", {}, true });
    Check(Fit("  Mine ", all) == "Mine (2)" && Fit("Other", all) == "Other" && Fit(" \n ", all).empty() && Fit(std::string(39, 'a') + "\xC3\xA4", all).size() == 39, "names");
    std::puts(g_bad ? "profiles: failed" : "profiles: all well");
    return g_bad != 0;
}
