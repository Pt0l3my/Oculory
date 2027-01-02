#include "Oculory.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>

// 2.8.8: Optional integration with OGaze (Nexus #196580, v3.5.2+) via its SKSE Messaging API v2.
// Zero hard dependency: when OGaze is absent nothing is called and Oculory's native eye-first gaze works standalone.
// When OGaze is present:
//  - Reports every arm held by Oculory (SetHandHeld: 0 = left, 1 = right) so OGaze disables shoulder twist on that arm.
//  - Queries OGaze's HandsBusy / Ignored state in Scenes.cpp so scene phone holds respect OGaze's hand/animation tags.
//  - Yields native eye-modifier writes whenever OGaze is actively holding gaze for an actor.

namespace
{
    namespace OGazeAPI
    {
        constexpr std::uint32_t kVersion = 2;
        constexpr std::uint32_t kMessageInterface = 0x4F475A41;   // 'OGZA'

        struct Interface
        {
            std::uint32_t version;
            bool (*GetLockPoint)(RE::Actor**, std::int32_t*, RE::NiPoint3*);
            std::int32_t (*GetScenePartners)(RE::Actor**, std::int32_t);
            bool (*HandsBusy)(RE::Actor*);
            bool (*Ignored)(RE::Actor*);
            void (*SetHandHeld)(RE::Actor*, std::int32_t, bool);
            bool (*AddFrameCallback)(void (*)(float));
            bool (*HoldGaze)(RE::Actor*, bool);
        };
    }

    std::atomic<const OGazeAPI::Interface*> g_api{ nullptr };
    std::atomic<void (*)(float)> g_eyeCb{ nullptr };
    std::atomic<bool> g_eyeCbRegistered{ false };
    std::mutex g_mx;
    // Per-actor held hand bitmask (bit 0 = left, bit 1 = right) so SetHandHeld is called only on transitions
    std::map<RE::FormID, std::uint8_t> g_hands;
    std::map<RE::FormID, bool> g_heldGaze;

    void TryBindEyeCallback(const OGazeAPI::Interface* a_iface)
    {
        if (!a_iface || !a_iface->AddFrameCallback) return;
        auto* cb = g_eyeCb.load(std::memory_order_acquire);
        if (!cb) return;
        if (!g_eyeCbRegistered.exchange(true)) {
            const bool ok = a_iface->AddFrameCallback(cb);
            logger::info("OGazeLink: post-OGaze eye frame callback {}", ok ? "registered" : "declined");
        }
    }

    void OnOGazeMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (!a_msg || a_msg->type != OGazeAPI::kMessageInterface || !a_msg->data || a_msg->dataLen < sizeof(OGazeAPI::Interface)) return;
        const auto* iface = static_cast<const OGazeAPI::Interface*>(a_msg->data);
        if (!iface || iface->version < OGazeAPI::kVersion) return;
        g_api.store(iface, std::memory_order_release);
        logger::info("OGazeLink: connected to OGaze API v{}", iface->version);
        TryBindEyeCallback(iface);
    }
}

namespace OGazeLink
{
    void Init()
    {
        if (auto* messaging = SKSE::GetMessagingInterface()) {
            messaging->RegisterListener("OGaze", OnOGazeMessage);
        }
    }

    bool Available() { return g_api.load(std::memory_order_acquire) != nullptr; }

    void SetHandHeld(RE::Actor* a_actor, bool a_right, bool a_held)
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        if (!api || !api->SetHandHeld || !a_actor) return;
        const auto fid = a_actor->GetFormID();
        const std::uint8_t bit = a_right ? 2u : 1u;
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            auto& mask = g_hands[fid];
            const bool was = (mask & bit) != 0;
            if (was != a_held) {
                if (a_held) mask |= bit;
                else mask &= static_cast<std::uint8_t>(~bit);
                if (mask == 0) g_hands.erase(fid);
                changed = true;
            }
        }
        if (changed) api->SetHandHeld(a_actor, a_right ? 1 : 0, a_held);
    }

    void ReleaseHands(RE::Actor* a_actor)
    {
        if (!a_actor) return;
        SetHandHeld(a_actor, false, false);
        SetHandHeld(a_actor, true, false);
    }

    bool HandsBusy(RE::Actor* a_actor)
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        if (!api || !api->HandsBusy || !a_actor) return false;
        return api->HandsBusy(a_actor);
    }

    bool Ignored(RE::Actor* a_actor)
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        if (!api || !api->Ignored || !a_actor) return false;
        return api->Ignored(a_actor);
    }

    void HoldPlayerGaze(RE::Actor* a_actor, bool a_on)
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        if (!api || !api->HoldGaze || !a_actor) return;
        const auto fid = a_actor->GetFormID();
        bool changed = false;
        {
            std::scoped_lock lock(g_mx);
            const bool was = g_heldGaze.contains(fid) && g_heldGaze[fid];
            if (was != a_on) {
                if (a_on) g_heldGaze[fid] = true;
                else g_heldGaze.erase(fid);
                changed = true;
            }
        }
        if (changed) api->HoldGaze(a_actor, a_on);
    }

    bool IsDriving(RE::Actor* a_actor)
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        if (!api || !a_actor) return false;
        const auto fid = a_actor->GetFormID();
        {
            std::scoped_lock lock(g_mx);
            if (g_heldGaze.contains(fid) && g_heldGaze[fid]) return true;
        }
        if (Scenes::In(a_actor) && !(api->Ignored && api->Ignored(a_actor))) return true;
        return false;
    }

    void RegisterEyeCallback(void (*a_cb)(float))
    {
        g_eyeCb.store(a_cb, std::memory_order_release);
        TryBindEyeCallback(g_api.load(std::memory_order_acquire));
    }

    void Clear()
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        std::map<RE::FormID, std::uint8_t> hands;
        std::map<RE::FormID, bool> gazes;
        {
            std::scoped_lock lock(g_mx);
            hands.swap(g_hands);
            gazes.swap(g_heldGaze);
        }
        if (!api) return;
        if (api->SetHandHeld) {
            for (const auto& [fid, mask] : hands) {
                if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid)) {
                    if (mask & 1u) api->SetHandHeld(a, 0, false);
                    if (mask & 2u) api->SetHandHeld(a, 1, false);
                }
            }
        }
        if (api->HoldGaze) {
            for (const auto& [fid, on] : gazes) {
                if (on) {
                    if (auto* a = RE::TESForm::LookupByID<RE::Actor>(fid)) api->HoldGaze(a, false);
                }
            }
        }
    }

    std::string Status()
    {
        const auto* api = g_api.load(std::memory_order_acquire);
        return api ? std::format("Connected (OGaze API v{}): held arms & scene hands synced.", api->version)
                   : "OGaze not installed (using Oculory's native eye-first gaze).";
    }
}
