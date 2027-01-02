#include "Oculory.h"
#include "PublicAPI.h"

SKSEPluginInfo(
    .Version = { PLUGIN_VERSION_MAJOR, PLUGIN_VERSION_MINOR, PLUGIN_VERSION_PATCH, 0 },
    .Name = "Oculory",
    .Author = PLUGIN_AUTHOR,
    .SupportEmail = "",
    .StructCompatibility = SKSE::StructCompatibility::Independent,
    .RuntimeCompatibility = SKSE::VersionIndependence::AddressLibrary,
    .MinimumSKSEVersion = { 2, 0, 0, 0 }
)

namespace
{
    std::thread::id g_mainThread;

    void PickHost()
    {
        // 2.0.5: PrismaUI or Magelight UI, as Hosts::UsePrisma decided (the setting, else the page installed)
        Host* host = Hosts::UsePrisma() ? Hosts::CreatePrisma() : Hosts::CreateMagelight();
        if (!host) {
            logger::error("No UI host: this Oculory download needs {} (its page is installed for it)",
                Hosts::UsePrisma() ? "PrismaUI" : "Magelight UI (0.30.1 or later)");
            return;
        }
        if (!host->Create()) {
            logger::error("{}: the chat view could not be created", host->Name());
            delete host;
            return;
        }
        Hosts::Set(host);
        logger::info("Rendering through {}", host->Name());
    }

    void OnMessage(SKSE::MessagingInterface::Message* msg)
    {
        if (!msg) return;
        switch (msg->type) {
        case SKSE::MessagingInterface::kInputLoaded:
            Input::Register();
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            Config::Load();
            Migrate::ToPrisma();   // 2.0.5: with the PrismaUI page, the pictures and avatars taken under Magelight copied beside it
            Input::Register();
            GameCapture::InstallHooks();
            SkyNet::Init();
            WorldChat::Init();
            OcEvents::Init();   // 2.1.4: SkyrimNet events for what people do on Oculory
            SnLink::Init();     // 2.1.4: SkyrimNet detected, its settings page for Oculory followed
            Party::Init();
            Shop::Init();
            Ledger::Init();   // 2.3.0
            Contests::Init();   // 2.5.0
            Offers::Init();   // 2.6.0
            Lexicon::Init();
            Studio::Init();
            Pictures::Init();
            Probe::Init();
            Neural::Init();   // 2.0.8: Oculory's own DLSS NR, started while the game loads to its menu when it is on
            Scenes::Init();   // 2.0.9: OStim's scenes, for the selfies people take in them
            Shorts::Init();   // 2.1.0: SkyTube shorts (Phantasm's live views)
            Music::Init();    // 2.10.0: SkyTube Music (AI Skyrim bard songs & vinyl covers)
            Eyes::HiddenInit();   // 2.5.0: did the game go down in the hidden camera last time?
            Flare::Init();
            FMR::Init();
            FMR::ApplySettings();
            Immersion::Init();
            Immersion::ApplySettings();
            PickHost();
            Menu::Register();
            SelfieStudio::Init();
            GameCapture::StartPolling();
            FMR::StartPolling();
            Immersion::StartPolling();
            break;
        case SKSE::MessagingInterface::kSaveGame:   // 2.1.4: the save's name, for the playthrough's save points
            if (msg->data && msg->dataLen) WorldChat::NoteSaveName(std::string(static_cast<const char*>(msg->data), strnlen(static_cast<const char*>(msg->data), msg->dataLen)), false);
            break;
        case SKSE::MessagingInterface::kPreLoadGame:
            if (msg->data && msg->dataLen) WorldChat::NoteSaveName(std::string(static_cast<const char*>(msg->data), strnlen(static_cast<const char*>(msg->data), msg->dataLen)), true);
            GameCapture::SetWorldReady(false);
            FMR::SetWorldReady(false);
            Immersion::SetWorldReady(false);
            UIState::OnPreLoad();
            Studio::OnPreLoad();
            WorldChat::SetWorldReady(false);
            Pictures::SetWorldReady(false);
            Eyes::SetWorldReady(false);
            Selfies::SetWorldReady(false);
            Shorts::SetWorldReady(false);
            Music::SetWorldReady(false);
            Music::Stop();
            Undress::SetWorldReady(false);
            Slate::SetWorldReady(false);
            ShowPhone::Clear();
            SelfieStudio::SetWorldReady(false);
            CurseShow::SetWorldReady(false);   // 2.4.0
            Chat::Clear();
            break;
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame:
            Probe::OnLoad();
            Scenes::Revert();   // 2.0.9: no scene goes on across a load
            Sandbox::Clear();   // 2.0.9: nor a sandbox session (the slate's own users go with the load)
            ShowPhone::Clear();   // 2.8.5
            GameCapture::SetWorldReady(true);
            FMR::SetWorldReady(true);
            Immersion::SetWorldReady(true);
            WorldChat::SetWorldReady(true);
            Pictures::SetWorldReady(true);
            Eyes::SetWorldReady(true);
            Selfies::SetWorldReady(true);
            Shorts::SetWorldReady(true);
            Music::SetWorldReady(true);
            Undress::SetWorldReady(true);
            Slate::SetWorldReady(true);
            SelfieStudio::SetWorldReady(true);
            CurseShow::SetWorldReady(true);
            SkyNet::Prefill();
            if (SkyNet::Available()) Util::Spawn("SkyrimNet's history read back", []() {   // 2.6.5
                for (int i = 0; i < 60 && PublicIsMemorySystemReady && !PublicIsMemorySystemReady(); ++i) std::this_thread::sleep_for(std::chrono::seconds(1));
                OcEvents::Reread();
            });
            break;
        default:
            break;
        }
    }
}

namespace Util
{
    bool OnMainThread() { return std::this_thread::get_id() == g_mainThread; }

    void RunOnGameThread(std::function<void()> fn)
    {
        if (OnMainThread()) {
            Safely("A game-thread task", fn);
            return;
        }
        Task("A game-thread task", std::move(fn));
    }

    std::string JStr(const json& j, const char* key, std::string fallback)
    {
        if (!j.is_object()) return fallback;
        const auto it = j.find(key);
        return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
    }

    bool JBool(const json& j, const char* key, bool fallback)
    {
        if (!j.is_object()) return fallback;
        const auto it = j.find(key);
        return it != j.end() && it->is_boolean() ? it->get<bool>() : fallback;
    }

    std::string Trim(std::string_view s)
    {
        const auto ws = " \t\r\n"sv;
        const auto b = s.find_first_not_of(ws);
        if (b == std::string_view::npos) return {};
        const auto e = s.find_last_not_of(ws);
        return std::string(s.substr(b, e - b + 1));
    }

    namespace
    {
        bool ValidUtf8(std::string_view s)
        {
            for (std::size_t i = 0; i < s.size();) {
                const auto c = static_cast<unsigned char>(s[i]);
                std::size_t n = 0;
                if (c < 0x80) n = 0;
                else if (c >= 0xC2 && c <= 0xDF) n = 1;
                else if (c >= 0xE0 && c <= 0xEF) n = 2;
                else if (c >= 0xF0 && c <= 0xF4) n = 3;
                else return false;
                if (n && i + n >= s.size()) return false;
                for (std::size_t k = 1; k <= n; ++k) {
                    if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
                }
                i += n + 1;
            }
            return true;
        }

        void PutUtf8(std::string& a_out, std::uint32_t a_cp)
        {
            if (a_cp < 0x80) {
                a_out += static_cast<char>(a_cp);
            } else if (a_cp < 0x800) {
                a_out += static_cast<char>(0xC0 | (a_cp >> 6));
                a_out += static_cast<char>(0x80 | (a_cp & 0x3F));
            } else {
                a_out += static_cast<char>(0xE0 | (a_cp >> 12));
                a_out += static_cast<char>(0x80 | ((a_cp >> 6) & 0x3F));
                a_out += static_cast<char>(0x80 | (a_cp & 0x3F));
            }
        }
    }

    // 2.0.4: also while a SKSE Menu Framework window or the journal (MCM, the pause menu) is open, paused or not. Oculory's
    // own box or browser pausing the game (Pause the game while typing) is not a halt: answers to you keep coming.
    bool GameHalted()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::JournalMenu::MENU_NAME)) return true;
        if (Menu::WindowOpen()) return true;
        return ui->GameIsPaused() && !UIState::IsOpen() && !Browser::IsOpen();
    }

    std::string Utf8Prefix(const std::string& a_text, std::size_t a_bytes)
    {
        if (a_text.size() <= a_bytes) return a_text;
        std::size_t end = a_bytes;
        while (end > 0 && (static_cast<unsigned char>(a_text[end]) & 0xC0) == 0x80) --end;   // back to a sign's first byte
        return a_text.substr(0, end);
    }

    bool SoundFromFile(RE::BSSoundHandle& a_handle, const std::string& a_path)
    {
        auto* audio = RE::BSAudioManager::GetSingleton();
        if (!audio) return false;
        for (const char* prefix : { "", "Data\\" }) {   // data-relative first; the old form only if the engine refuses it
            RE::BSResource::ID id;
            id.GenerateFromPath((std::string(prefix) + a_path).c_str());
            a_handle = RE::BSSoundHandle{};
            audio->GetSoundHandleByFile(a_handle, id, 0x1A, 128);
            if (a_handle.IsValid()) return true;
        }
        return false;
    }

    // The game's 3D output model nearest to a talking voice's reach (about 1400 units), fading with distance; looked for
    // once among the loaded output models (SOPM records), as a SOUN record would name one. A sound made from a file has
    // no output model and the engine plays it flat, at the listener (2.1.1: "all played on my character's head").
    // HRTF (placed left and right, before and behind) first; any model that fades with distance after that.
    const RE::BSISoundOutputModel* SpatialModel()
    {
        static const RE::BSISoundOutputModel* s_model = nullptr;
        static bool s_looked = false;
        if (s_looked) return s_model;
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) return nullptr;
        s_looked = true;
        const RE::BGSSoundOutput* best = nullptr;
        float bestScore = 1.0e9f;
        int seen = 0;
        for (auto* m : data->GetFormArray<RE::BGSSoundOutput>()) {
            if (!m) continue;
            ++seen;
            if (!m->attenuation || !m->data.flags.any(RE::BGSSoundOutput::Data::Flag::kAttenuatesWithDistance)) continue;
            const float maxD = m->attenuation->data.maxDistance;
            if (maxD < 400.0f || maxD > 6000.0f) continue;
            float score = std::abs(maxD - 1400.0f);
            if (m->type.get() != RE::BGSSoundOutput::Type::kUsesHRTF) score += 100000.0f;   // only if no HRTF one
            if (score < bestScore) bestScore = score, best = m;
        }
        if (best) {
            s_model = best;
            logger::info("Sounds: placed in the world through output model {:08X} ({}, heard up to {:.0f} units, full to {:.0f}; {} model(s) looked at)",
                best->GetFormID(), best->type.get() == RE::BGSSoundOutput::Type::kUsesHRTF ? "HRTF" : "speaker output", best->attenuation->data.maxDistance,
                best->attenuation->data.minDistance, seen);
        } else {
            logger::warn("Sounds: none of {} output model(s) fades with distance; device sounds are made quieter with distance by hand", seen);
        }
        return s_model;
    }

    float SpatialReach()
    {
        if (const auto* m = SpatialModel(); m) {
            if (const auto* a = static_cast<const RE::BGSSoundOutput*>(m)->attenuation) return a->data.maxDistance;
        }
        return 1400.0f;
    }

    bool Spatial(RE::BSSoundHandle& a_handle, RE::NiAVObject* a_node)
    {
        if (!a_handle.IsValid() || !a_node) return false;
        const auto* model = SpatialModel();
        if (model) a_handle.SetOutputModel(model);
        a_handle.SetPosition(a_node->world.translate);
        a_handle.SetObjectToFollow(a_node);
        return model != nullptr;
    }

    const char* Unavailable(RE::Actor* a_actor)
    {
        if (!a_actor) return nullptr;
        if (a_actor->IsDead()) return "dead";
        if (const auto* st = a_actor->AsActorState()) {
            using L = RE::ACTOR_LIFE_STATE;
            switch (st->GetLifeState()) {
            case L::kDying:
            case L::kDead:
            case L::kRecycle: return "dead";
            case L::kUnconcious: return "unconscious";
            case L::kRestrained:
                if (!Scenes::In(a_actor)) return "held captive";
                if (!Scenes::MayHold(a_actor)) return "busy with someone";   // 2.6.1: OStim holds everybody in a scene so
                break;
            case L::kEssentialDown:
            case L::kBleedout: return "down and bleeding out";
            default: break;
            }
            using S = RE::SIT_SLEEP_STATE;
            const auto sit = st->GetSitSleepState();
            if (sit == S::kWantToSleep || sit == S::kWaitingForSleepAnim || sit == S::kIsSleeping || sit == S::kWantToWake) return "asleep";
        }
        if (a_actor->IsInKillMove()) return "in a kill move";
        if (auto* av = a_actor->AsActorValueOwner(); av && av->GetActorValue(RE::ActorValue::kParalysis) > 0.0f) return "paralysed";
        const bool loaded = a_actor->Is3DLoaded();
        // far off, the game keeps no sit or sleep state, only the package: a sleep package is a night in bed
        if (!loaded) {
            if (const auto* pkg = a_actor->GetCurrentPackage(); pkg && pkg->procedureType.get() == RE::PACKAGE_PROCEDURE_TYPE::kSleep) return "asleep";
        }
        if (loaded && a_actor->IsInCombat()) return "in a fight";
        return nullptr;
    }

    const char* UnavailableBase(RE::FormID a_base)
    {
        auto* npc = a_base ? RE::TESForm::LookupByID<RE::TESNPC>(a_base) : nullptr;
        if (!npc || !npc->IsUnique()) return nullptr;
        return Unavailable(npc->GetUniqueActor());
    }

    bool Gone(const RE::Actor* a_actor)
    {
        return !a_actor || a_actor->IsDeleted() || a_actor->IsDisabled() || Studio::IsCopy(a_actor->GetFormID());
    }

    std::string GameText(std::string_view s)
    {
        if (ValidUtf8(s)) return std::string(s);
        // Windows-1252: 0x80-0x9F are punctuation (curly quotes, dashes, the euro sign...), the rest is Latin-1.
        static constexpr std::uint16_t k80[32] = { 0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6,
            0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD, 0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013,
            0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178 };
        std::string out;
        out.reserve(s.size() + 8);
        for (const char ch : s) {
            const auto c = static_cast<unsigned char>(ch);
            PutUtf8(out, c < 0x80 ? c : c < 0xA0 ? k80[c - 0x80] : c);
        }
        return out;
    }

    std::string Lower(std::string_view s)
    {
        std::string out(s);
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    std::string PlayerName()
    {
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (const char* n = player->GetDisplayFullName(); n && *n) return GameText(n);
        }
        return "You";
    }

    float DistanceToPlayer(RE::TESObjectREFR* ref)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player || !ref) return std::numeric_limits<float>::max();
        return player->GetPosition().GetDistance(ref->GetPosition());
    }

    RE::BSTSmartPointer<RE::BSScript::Object> BoundScript(RE::TESForm* form, const char* script)
    {
        RE::BSTSmartPointer<RE::BSScript::Object> out;
        if (!form) return out;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
        if (!policy) return out;
        const auto handle = policy->GetHandleForObject(form->GetFormType(), form);
        if (handle == policy->EmptyHandle()) return out;
        vm->FindBoundObject(handle, script, out);
        return out;
    }
}

namespace
{
    // SNC:SNSEXTRAS-PAGE: SNSextras sends an SKSE message, type 'SXPG' with one bool (true = open), when its page opens
    // and closes. Without SNSextras nothing ever arrives.
    constexpr std::uint32_t kSNSextrasPage = 0x53585047;   // 'SXPG'

    void OnSNSextras(SKSE::MessagingInterface::Message* msg)
    {
        if (!msg || msg->type != kSNSextrasPage || !msg->data || msg->dataLen < sizeof(bool)) return;
        const bool open = *static_cast<const bool*>(msg->data);
        Util::RunOnGameThread([open]() { UIState::SetSNSextrasHidden(open); });
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    SKSE::Init(a_skse);   // logs to My Games\Skyrim Special Edition\SKSE\Oculory.log
    g_mainThread = std::this_thread::get_id();
    logger::info("Oculory {} loading", PLUGIN_VERSION);
    Migrate::Run();   // before anything reads its files: SNChatbox's settings and data, copied once
    SKSE::AllocTrampoline(160);   // the camera's per-frame hook (a call site in PlayerCamera::Update, 1.15.0), the input hook (2.1.4), the finished scene (2.1.8), your view (2.1.9)
    Typing::Install();           // 2.1.4: typing in the game (the input dispatch's call site, checked before it is patched)
    Reshade::Init();   // 2.0.0: before the game makes its window, so ReShade announces its effect runtime to Oculory

    // World chat's lines, recent events, NPCs met and the dead are saved with the game.
    if (auto* serial = SKSE::GetSerializationInterface()) {
        serial->SetUniqueID(0x534E4342);   // 'SNCB', SNChatbox's: kept, so saves made before the rename keep their data
        // 2.6.1: nothing thrown in them reaches SKSE, which stops the game for it
        serial->SetSaveCallback([](SKSE::SerializationInterface* a_i) { Util::Safely("Saving World chat with the game", [&] { WorldChat::OnSave(a_i); }); });
        serial->SetLoadCallback([](SKSE::SerializationInterface* a_i) { Util::Safely("Reading World chat from the save", [&] { WorldChat::OnLoad(a_i); }); });
        serial->SetRevertCallback([](SKSE::SerializationInterface* a_i) { Util::Safely("Clearing World chat before a load", [&] { WorldChat::OnRevert(a_i); }); });
    }

    if (auto* messaging = SKSE::GetMessagingInterface()) {
        messaging->RegisterListener(OnMessage);
        messaging->RegisterListener("SNSextras", OnSNSextras);   // hide while the SNSextras page is open
        OGazeLink::Init();                                       // 2.8.8: optional OGaze v2 API bridge
        OGazeLink::RegisterEyeCallback(Poses::ApplyEyeGaze);     // 2.9.1: re-apply eye-first phone gaze after OGaze's frame pass
    }
    return true;
}
