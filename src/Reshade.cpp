// SNC:RESHADE ReShade (2.0.0): depth of field off for the frames an NPC's picture is read from.
//
// A depth-of-field effect focuses on the screen's centre over several frames, so the frames Oculory reads right after
// the camera moves to an NPC's lens can come out of focus. When ReShade with add-on support is loaded, Oculory
// registers as an add-on (at SKSE's plugin load, before the game makes its window, so ReShade's effect runtime is
// announced to it) and, while a picture is taken (Snap.cpp's hop), switches off the techniques whose names say they are
// depth of field (DOF, DepthOfField, Bokeh), then switches back on exactly those it switched off. Everything else of
// the preset stays in the picture. wcReshadeMode: "dof" (that, the default), "all" (every effect off for those frames,
// the picture as the game draws it) or "off". Without ReShade, or with a build that takes no add-ons, nothing happens here and
// the "Frames before the picture" setting is the way to let a focus settle.

#include "Oculory.h"

#include "reshade/reshade.hpp"

// What ReShade's add-on list shows for Oculory.
extern "C" __declspec(dllexport) const char* NAME = "Oculory";
extern "C" __declspec(dllexport) const char* DESCRIPTION = "Switches depth of field off for the frames Oculory reads NPCs' pictures from.";

namespace Reshade
{
    namespace
    {
        std::atomic<reshade::api::effect_runtime*> g_runtime{ nullptr };
        bool g_found = false, g_registered = false;
        std::mutex g_mx;
        std::vector<std::uint64_t> g_off;   // the techniques switched off, by handle
        bool g_allOff = false;              // every effect switched off (wcReshadeMode "all")

        void OnInit(reshade::api::effect_runtime* a_rt) { g_runtime = a_rt; }
        void OnDestroy(reshade::api::effect_runtime* a_rt)
        {
            if (g_runtime.load() == a_rt) g_runtime = nullptr;
            std::scoped_lock lock(g_mx);
            g_off.clear();
            g_allOff = false;
        }
        bool IsDof(const char* a_name)
        {
            std::string n = a_name ? a_name : "";
            std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return n.find("dof") != std::string::npos || n.find("depthoffield") != std::string::npos || n.find("depth_of_field") != std::string::npos ||
                   n.find("bokeh") != std::string::npos;
        }
    }

    void Init()
    {
        HMODULE self = nullptr;
        ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&Init), &self);
        g_found = reshade::internal::get_reshade_module_handle() != nullptr;
        if (!g_found) {
            logger::info("ReShade: not found");
            return;
        }
        if (!reshade::register_addon(self)) {
            logger::info("ReShade: found, but it took no add-on (a build with add-on support, 6.0 or later, is needed to keep depth of field out of pictures)");
            return;
        }
        g_registered = true;
        // reshade::register_event, without its static_cast of a function pointer (a conversion MSVC allows, others not)
        using RegisterEvent = void (*)(reshade::addon_event, void*);
        const auto reg = reinterpret_cast<RegisterEvent>(::GetProcAddress(reshade::internal::get_reshade_module_handle(), "ReShadeRegisterEvent"));
        if (reg) {
            reg(reshade::addon_event::init_effect_runtime, reinterpret_cast<void*>(&OnInit));
            reg(reshade::addon_event::destroy_effect_runtime, reinterpret_cast<void*>(&OnDestroy));
        }
        logger::info("ReShade: Oculory is registered as an add-on (depth of field off while pictures are read)");
    }

    // Render or game thread: off now (a_all: every effect, else depth of field only); how many were switched off.
    int DofOff(bool a_all)
    {
        auto* rt = g_runtime.load();
        if (!rt) return 0;
        std::scoped_lock lock(g_mx);
        if (g_allOff) return 1;
        if (a_all) {
            if (!rt->get_effects_state()) return 0;
            rt->set_effects_state(false);
            g_allOff = true;
            logger::debug("ReShade: its effects off for a picture");
            return 1;
        }
        if (!g_off.empty()) return static_cast<int>(g_off.size());   // already off
        rt->enumerate_techniques(nullptr, [](reshade::api::effect_runtime* a_rt, reshade::api::effect_technique a_t) {
            char name[256] = "";
            size_t size = sizeof(name);
            a_rt->get_technique_name(a_t, name, &size);
            if (IsDof(name) && a_rt->get_technique_state(a_t)) {
                a_rt->set_technique_state(a_t, false);
                g_off.push_back(a_t.handle);
            }
        });
        if (!g_off.empty()) logger::debug("ReShade: {} depth-of-field technique(s) off for a picture", g_off.size());
        return static_cast<int>(g_off.size());
    }

    void DofRestore()
    {
        auto* rt = g_runtime.load();
        std::scoped_lock lock(g_mx);
        if (rt) {
            for (const auto h : g_off) rt->set_technique_state(reshade::api::effect_technique{ h }, true);
            if (g_allOff) rt->set_effects_state(true);
        }
        g_off.clear();
        g_allOff = false;
    }

    std::string Status()
    {
        if (!g_found) return "ReShade: not found.";
        if (!g_registered) return "ReShade: found, but it takes no add-ons (the build with add-on support is needed).";
        return g_runtime.load() ? "ReShade: Oculory is one of its add-ons; ready." : "ReShade: Oculory is one of its add-ons (its effects have not started yet).";
    }
}
