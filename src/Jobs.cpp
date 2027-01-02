#include "Oculory.h"
#include "PublicAPI.h"

#ifdef GetObject
#    undef GetObject
#endif

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <unordered_map>

// 2.9.3: Oculory Jobs, Contracts & Skyrim Craft/Service Exchange (http://skyrim.net/jobs):
//  - Employment vacancies & contracts (permanent, temporary/fixed-term, apprenticeship, freelance) posted by Skyrim's
//    guilds, Jarl courts, shops, inns, mills, mines, and the player's own enterprise.
//  - Autonomous NPC job seekers & hiring, plus real daily wage payroll (real player septims 0xF & Economy::Pay).
//  - Self-Employed / Freelance directory (player + NPCs), including paid client requests for self-employed players.
//  - Real Skyrim Craft & Service Directory dynamically scanned from the loaded game (BGSConstructibleObject smithing
//    recipes, AlchemyItem potions/poisons, enchanted gear & soul-gem recharging, real known spells, real trainers,
//    temple healers, and sellswords) — orderable by quantity (1..20) with Collect in person OR Oculory Courier Delivery.

namespace
{
    std::mutex g_mx;
    std::mt19937 g_rng{ std::random_device{}() };

    struct Applicant
    {
        std::string name;   // "" = player
        std::string note;
        int day = 0;
        std::string guarantor;
        std::string extraSkills;
        std::string bgFlag;
        std::string socialOpinion;
    };

    struct InterviewMsg
    {
        std::string who;
        std::string role;   // "panel" | "applicant" | "system"
        std::string text;
    };

    struct InterviewRoom
    {
        std::uint32_t id = 0;
        std::uint32_t vacancyId = 0;
        std::string title;
        std::string employer;
        std::string employerKind;
        std::string employerSlug;
        std::string town;
        std::string contractType;
        int pay = 50;
        std::string applicant;          // "" = player
        std::vector<std::string> panel; // >=2 high-rank officers for guild, >=1 owner/senior for business
        std::string guarantor;
        std::string extraSkills;
        std::string coverLetter;
        json dossier = json::object();
        json bgCheck = json::object();
        json socialAudit = json::object();
        std::vector<InterviewMsg> msgs;
        std::string status = "open";    // "open" | "hired" | "rejected" | "withdrawn"
        int round = 0;
        int openedDay = 0;
        bool busy = false;
    };

    struct EmployeeLife
    {
        std::uint32_t vacancyId = 0;
        std::string npc;
        std::string employer;
        std::string workTown;
        std::string homeTown;
        bool relocated = false;
        std::vector<std::string> family;   // spouse/lovers/family from BGSRelationship
        std::string spouseOrLover;
        std::string assignedTask;
        int hiredDay = 0;
        int lastTaskDay = 0;
        int lastHolidayDay = 0;
        int lastContactDay = 0;
        int familyDrift = 0;
        bool driftNoted = false;
        bool affairNoted = false;
        std::string affairPartner;
    };

    struct Vacancy
    {
        std::uint32_t id = 0;
        std::string title;
        std::string employer;       // business/guild/player enterprise name
        std::string employerSlug;   // guild id OR business slug
        std::string employerKind;   // "guild" | "business" | "player"
        std::string poster;         // NPC name or "" (player)
        std::string town;
        std::string contractType;   // "permanent" | "temporary" | "apprentice" | "freelance"
        int days = 0;               // fixed-term length (0 = permanent)
        int pay = 50;               // daily wage (or flat fee for freelance)
        int bonus = 0;              // completion bonus for temporary/apprentice
        std::string desc;
        std::string skills;
        int postedDay = 0;
        bool open = true;
        bool completed = false;
        std::string filledBy;       // "" = player when !open && playerFilled
        bool playerFilled = false;
        int hiredDay = 0;
        int paidDay = 0;
        std::string severJob;           // 2.9.4: SeverActions Venture_Hire job tag (Miner, Merchant, Blacksmith, ...)
        std::string severArrangement;   // 2.9.4: Employed, Partnership, Vassalage, Sworn
        bool severRetainer = false;     // 2.9.4: registered as a SeverActions Enterprise retainer
        std::vector<Applicant> apps;
    };

    struct CraftOrder
    {
        std::uint32_t id = 0;
        std::string provider;
        std::string business;
        std::string businessSlug;
        std::string serviceType;   // "smithing" | "alchemy" | "enchanting"
        RE::FormID itemForm = 0;
        std::string itemName;
        int qty = 1;
        int unitPrice = 50;
        int courierFee = 15;
        int totalGold = 65;
        std::string delivery;      // "courier" | "collect"
        float orderedHour = 0.0f;
        float readyHour = 0.0f;
        std::string status;        // "crafting" | "ready" | "delivered" | "collected" | "cancelled"
        std::string town;
        std::string notes;
        int severCommId = 0;       // 2.9.4: linked SeverActions CommissionStore ID (when Collect in Person)
    };

    struct SelfEmployed
    {
        std::string owner;         // "" = player
        bool active = false;
        std::string title;
        std::string category;      // smithing, alchemy, enchanting, spell, training, healing, escort, general
        int rate = 120;
        std::string town;
        std::string bio;
        int completedJobs = 0;
        int earnedGold = 0;
    };

    struct ClientRequest
    {
        std::uint32_t id = 0;
        std::string client;
        std::string town;
        std::string title;
        std::string category;
        RE::FormID itemForm = 0;
        std::string itemName;
        int qty = 1;
        int offerGold = 150;
        int postedDay = 0;
        std::string status;        // "open" | "accepted" | "completed" | "declined"
    };

    struct CraftItem
    {
        RE::FormID form = 0;
        std::string name;
        int value = 0;
        std::string tier;          // iron, steel, dwarven, elven, orcish, skyforge, glass, ebony, potion, poison, enchanted
        std::string kind;          // weapon, armor, ammo, potion, poison, enchanted
    };

    struct ServiceOffer
    {
        std::string slug;
        std::string provider;
        std::string business;
        std::string businessSlug;
        std::string town;
        std::string category;      // smithing, alchemy, enchanting, spell, training, healing, escort
        std::string headline;
        std::string detail;
        int basePrice = 50;
        std::string skill;         // for training
        int maxLevel = 0;          // for training
        std::vector<CraftItem> items;   // craftable / orderable items or spells
    };

    std::uint32_t g_nextVacId = 1;
    std::uint32_t g_nextOrderId = 1;
    std::uint32_t g_nextReqId = 1;
    std::uint32_t g_nextInterviewId = 1;
    std::vector<Vacancy> g_vacancies;
    std::vector<CraftOrder> g_orders;
    std::map<std::string, SelfEmployed> g_freelancers;   // key = "" (player) or lower(name)
    std::vector<ClientRequest> g_requests;
    std::vector<InterviewRoom> g_interviews;             // 2.9.9: dedicated panel interview rooms
    std::map<std::uint32_t, std::string> g_coverDrafts;  // vacancyId -> LLM-drafted cover letter
    std::set<std::uint32_t> g_coverPending;              // vacancyIds currently awaiting SkyrimNet LLM draft
    std::vector<EmployeeLife> g_workforce;               // 2.9.9: post-hire NPC tasks, relocation, holidays & family drift

    // Cached real-Skyrim craftables & service providers (rebuilt lazily on game thread)
    bool g_catalogBuilt = false;
    std::vector<ServiceOffer> g_services;
    std::vector<CraftItem> g_smithItems;
    std::vector<CraftItem> g_alchItems;
    std::vector<CraftItem> g_enchItems;

    int g_lastSeedDay = -999;
    int g_lastPayrollDay = -999;
    std::chrono::steady_clock::time_point g_lastTick{};
    std::chrono::steady_clock::time_point g_lastSeverPoll{};

    // 2.9.4: SeverActions 4.9.6+ Enterprise / CommissionStore / Cash-Book Ledger bridge cache
    struct SeverRetainerInfo
    {
        RE::FormID fid = 0;
        std::string name;
        std::string stewardHold;
    };
    struct SeverCommInfo
    {
        int id = 0;
        std::string crafter;
        std::string itemName;
        int count = 1;
        int priceTotal = 0;
        int balanceDue = 0;
        float readyAtDays = 0.0f;
        std::string status;
    };
    std::vector<SeverRetainerInfo> g_severRetainers;
    std::unordered_set<std::string> g_severRetainerNames;
    std::vector<SeverCommInfo> g_severComms;
    std::vector<SeverRetainerInfo> g_severStagingRetainers;
    std::unordered_map<int, SeverCommInfo> g_severStagingComms;
    std::unordered_map<int, int> g_severCommPendingFields;

    void PushBrowser();

    bool SeverActive()
    {
        static const bool hasMod = [] {
            auto* dh = RE::TESDataHandler::GetSingleton();
            return dh && dh->LookupModByName("SeverActions.esp") != nullptr;
        }();
        return hasMod && Config::Get("ecEnterprises") != json(false) && Config::Get("wcJobsSeverBridge") != json(false);
    }

    RE::Actor* FindActorByName(const std::string& a_name)
    {
        if (a_name.empty()) return nullptr;
        if (const auto tr = WorldChat::TraderOf(a_name); tr.ref) {
            if (auto* a = RE::TESForm::LookupByID<RE::Actor>(tr.ref); a && !a->IsDead()) return a;
        }
        const auto low = Util::Lower(a_name);
        if (auto* pl = RE::ProcessLists::GetSingleton()) {
            const auto checkArr = [&](const RE::BSTArray<RE::ActorHandle>& arr) -> RE::Actor* {
                for (const auto& h : arr) {
                    if (auto a = h.get(); a && !a->IsDead()) {
                        const char* n = a->GetDisplayFullName();
                        if (n && *n && Util::Lower(Util::GameText(n)) == low) return a.get();
                    }
                }
                return nullptr;
            };
            if (auto* a = checkArr(pl->highActorHandles)) return a;
            if (auto* a = checkArr(pl->middleHighActorHandles)) return a;
            if (auto* a = checkArr(pl->middleLowActorHandles)) return a;
            if (auto* a = checkArr(pl->lowActorHandles)) return a;
        }
        return nullptr;
    }

    std::string ValidSeverJob(std::string_view a_raw, const std::string& a_title, const std::string& a_skills)
    {
        static constexpr const char* kJobs[] = { "Miner", "Merchant", "Alchemist", "Farmer", "Fence", "Mercenary",
            "Courtesan", "Guard", "Lumberjack", "Custom", "Blacksmith", "Hunter", "Brewer", "Tanner" };
        const auto rl = Util::Lower(a_raw);
        for (const char* j : kJobs) {
            if (rl == Util::Lower(j)) return j;
        }
        const auto ctx = Util::Lower(a_title + " " + a_skills);
        if (ctx.find("smith") != std::string::npos || ctx.find("forge") != std::string::npos || ctx.find("armor") != std::string::npos) return "Blacksmith";
        if (ctx.find("alchem") != std::string::npos || ctx.find("herb") != std::string::npos || ctx.find("potion") != std::string::npos) return "Alchemist";
        if (ctx.find("mine") != std::string::npos || ctx.find("ore") != std::string::npos) return "Miner";
        if (ctx.find("guard") != std::string::npos || ctx.find("patrol") != std::string::npos || ctx.find("watch") != std::string::npos) return "Guard";
        if (ctx.find("merc") != std::string::npos || ctx.find("escort") != std::string::npos || ctx.find("scout") != std::string::npos || ctx.find("sellsword") != std::string::npos) return "Mercenary";
        if (ctx.find("brew") != std::string::npos || ctx.find("tavern") != std::string::npos || ctx.find("mead") != std::string::npos || ctx.find("inn") != std::string::npos) return "Brewer";
        if (ctx.find("lumber") != std::string::npos || ctx.find("mill") != std::string::npos || ctx.find("timber") != std::string::npos) return "Lumberjack";
        if (ctx.find("farm") != std::string::npos || ctx.find("grain") != std::string::npos) return "Farmer";
        if (ctx.find("hunt") != std::string::npos) return "Hunter";
        if (ctx.find("tan") != std::string::npos || ctx.find("leather") != std::string::npos) return "Tanner";
        if (ctx.find("fence") != std::string::npos) return "Fence";
        if (ctx.find("courtesan") != std::string::npos) return "Courtesan";
        if (ctx.find("merch") != std::string::npos || ctx.find("shop") != std::string::npos || ctx.find("clerk") != std::string::npos || ctx.find("trade") != std::string::npos) return "Merchant";
        return "Custom";
    }

    std::string ValidSeverArrangement(std::string_view a_raw, const std::string& a_ctype)
    {
        static constexpr const char* kArrs[] = { "Employed", "Partnership", "Vassalage", "Sworn" };
        const auto rl = Util::Lower(a_raw);
        for (const char* a : kArrs) {
            if (rl == Util::Lower(a)) return a;
        }
        return a_ctype == "freelance" ? "Partnership" : "Employed";
    }

    // Fire-and-forget Cash-Book entry (never call under g_mx)
    void SeverRecordLedger(int a_amount, bool a_isOut, const std::string& a_source, const std::string& a_counterparty, const std::string& a_hold, const std::string& a_reason)
    {
        if (!SeverActive() || a_amount <= 0) return;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;
        RE::Actor* cp = FindActorByName(a_counterparty);
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
        vm->DispatchStaticCall("SeverActionsNativeExt", "Native_Ledger_RecordEvent",
            RE::MakeFunctionArguments(static_cast<std::int32_t>(a_amount), static_cast<bool>(a_isOut), RE::BSFixedString(a_source),
                static_cast<RE::Actor*>(cp), RE::BSFixedString(a_hold.empty() ? "Skyrim" : a_hold),
                RE::BSFixedString(a_reason), static_cast<std::int32_t>(0)),
            none);
    }

    class SeverStewardCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        SeverStewardCb(RE::FormID a_fid, std::string a_name, int a_total) : _fid(a_fid), _name(std::move(a_name)), _total(a_total) {}
        void operator()(RE::BSScript::Variable a_res) override
        {
            std::string hold;
            if (a_res.IsString()) hold = Util::GameText(a_res.GetString());
            bool ready = false;
            {
                std::scoped_lock lock(g_mx);
                g_severStagingRetainers.push_back({ _fid, _name, hold });
                if (static_cast<int>(g_severStagingRetainers.size()) >= _total) {
                    g_severRetainers.clear();
                    g_severRetainerNames.clear();
                    for (const auto& r : g_severStagingRetainers) {
                        if (r.fid && !r.name.empty()) {
                            g_severRetainers.push_back(r);
                            g_severRetainerNames.insert(Util::Lower(r.name));
                        }
                    }
                    g_severStagingRetainers.clear();
                    ready = true;
                }
            }
            if (ready) Util::RunOnGameThread([]() { PushBrowser(); });
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    private:
        RE::FormID _fid;
        std::string _name;
        int _total;
    };

    class SeverRosterCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit SeverRosterCb(int a_total) : _total(a_total) {}
        void operator()(RE::BSScript::Variable a_res) override
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) return;
            if (_total < 0) {
                const int n = a_res.IsInt() ? std::clamp(static_cast<int>(a_res.GetSInt()), 0, 100) : 0;
                {
                    std::scoped_lock lock(g_mx);
                    g_severStagingRetainers.clear();
                    if (!n) { g_severRetainers.clear(); g_severRetainerNames.clear(); }
                }
                for (int i = 0; i < n; ++i) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new SeverRosterCb(n));
                    vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_GetAssigneeAt", RE::MakeFunctionArguments(static_cast<std::int32_t>(i)), cb);
                }
                return;
            }
            RE::Actor* actor = nullptr;
            if (a_res.IsObject()) actor = RE::BSScript::UnpackValue<RE::Actor*>(&a_res);
            if (!actor) {
                std::scoped_lock lock(g_mx);
                g_severStagingRetainers.push_back({ 0, "", "" });
                if (static_cast<int>(g_severStagingRetainers.size()) >= _total) {
                    g_severRetainers.clear();
                    g_severRetainerNames.clear();
                    for (const auto& r : g_severStagingRetainers) {
                        if (r.fid && !r.name.empty()) {
                            g_severRetainers.push_back(r);
                            g_severRetainerNames.insert(Util::Lower(r.name));
                        }
                    }
                    g_severStagingRetainers.clear();
                }
                return;
            }
            const RE::FormID fid = actor->GetFormID();
            const char* raw = actor->GetDisplayFullName();
            const std::string nm = (raw && *raw) ? Util::GameText(raw) : std::string{};
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> scb(new SeverStewardCb(fid, nm, _total));
            vm->DispatchStaticCall("SeverActionsNativeExt2", "Steward_HoldNameOf", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), scb);
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    private:
        int _total;
    };

    class SeverCommFieldCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        SeverCommFieldCb(int a_id, int a_field) : _id(a_id), _field(a_field) {}
        void operator()(RE::BSScript::Variable a_res) override
        {
            bool commit = false;
            {
                std::scoped_lock lock(g_mx);
                auto& c = g_severStagingComms[_id];
                c.id = _id;
                switch (_field) {
                case 0:
                    if (a_res.IsObject()) {
                        if (auto* a = RE::BSScript::UnpackValue<RE::Actor*>(&a_res)) {
                            const char* n = a->GetDisplayFullName();
                            if (n && *n) c.crafter = Util::GameText(n);
                        }
                    }
                    break;
                case 1: if (a_res.IsString()) c.itemName = Util::GameText(a_res.GetString()); break;
                case 2: if (a_res.IsInt()) c.count = std::max(1, static_cast<int>(a_res.GetSInt())); break;
                case 3: if (a_res.IsInt()) c.priceTotal = std::max(0, static_cast<int>(a_res.GetSInt())); break;
                case 4: if (a_res.IsInt()) c.balanceDue = std::max(0, static_cast<int>(a_res.GetSInt())); break;
                case 5: if (a_res.IsFloat()) c.readyAtDays = a_res.GetFloat(); break;
                case 6: if (a_res.IsString()) c.status = Util::GameText(a_res.GetString()); break;
                default: break;
                }
                if (auto it = g_severCommPendingFields.find(_id); it != g_severCommPendingFields.end()) {
                    if (--it->second <= 0) g_severCommPendingFields.erase(it);
                }
                if (g_severCommPendingFields.empty()) {
                    g_severComms.clear();
                    for (const auto& [cid, info] : g_severStagingComms) {
                        if (!info.itemName.empty()) g_severComms.push_back(info);
                    }
                    std::sort(g_severComms.begin(), g_severComms.end(), [](const SeverCommInfo& a, const SeverCommInfo& b) { return a.id > b.id; });
                    g_severStagingComms.clear();
                    commit = true;
                }
            }
            if (commit) Util::RunOnGameThread([]() { PushBrowser(); });
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    private:
        int _id;
        int _field;
    };

    class SeverCommIdsCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        void operator()(RE::BSScript::Variable a_res) override
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) return;
            std::vector<int> ids;
            if (a_res.IsArray()) {
                if (auto arr = a_res.GetArray()) {
                    for (std::uint32_t i = 0; i < arr->size() && i < 40; ++i) {
                        if ((*arr)[i].IsInt()) ids.push_back(static_cast<int>((*arr)[i].GetSInt()));
                    }
                }
            }
            {
                std::scoped_lock lock(g_mx);
                g_severStagingComms.clear();
                g_severCommPendingFields.clear();
                if (ids.empty()) { g_severComms.clear(); return; }
                for (int cid : ids) g_severCommPendingFields[cid] = 7;
            }
            static constexpr const char* kFns[] = {
                "Native_Commission_GetCrafter", "Native_Commission_GetItemName", "Native_Commission_GetItemCount",
                "Native_Commission_GetPriceTotal", "Native_Commission_GetBalanceDue", "Native_Commission_GetReadyAtDays",
                "Native_Commission_GetStatus"
            };
            for (int cid : ids) {
                for (int f = 0; f < 7; ++f) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new SeverCommFieldCb(cid, f));
                    vm->DispatchStaticCall("SeverActionsNativeExt", kFns[f], RE::MakeFunctionArguments(static_cast<std::int32_t>(cid)), cb);
                }
            }
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    };

    void PollSeverBridge()
    {
        if (!SeverActive()) return;
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> rcb(new SeverRosterCb(-1));
        vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_Count", RE::MakeFunctionArguments(), rcb);
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> ccb(new SeverCommIdsCb());
        vm->DispatchStaticCall("SeverActionsNativeExt", "Native_Commission_GetAllIDs", RE::MakeFunctionArguments(), ccb);
    }

    class SeverHireCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        SeverHireCb(std::uint32_t a_vid, std::string a_who, std::string a_job, std::string a_arr)
            : _vid(a_vid), _who(std::move(a_who)), _job(std::move(a_job)), _arr(std::move(a_arr)) {}
        void operator()(RE::BSScript::Variable a_res) override
        {
            const bool ok = a_res.IsBool() && a_res.GetBool();
            if (!ok) return;
            {
                std::scoped_lock lock(g_mx);
                for (auto& v : g_vacancies) {
                    if (v.id == _vid) { v.severRetainer = true; v.severJob = _job; v.severArrangement = _arr; break; }
                }
            }
            Util::RunOnGameThread([who = _who, job = _job, arr = _arr]() {
                Chat::System(std::format("{} registered as a SeverActions Enterprise retainer ({}, {}).", who, job, arr));
                PollSeverBridge();
                PushBrowser();
            });
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    private:
        std::uint32_t _vid;
        std::string _who, _job, _arr;
    };

    class SeverCommAddCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit SeverCommAddCb(std::uint32_t a_oid) : _oid(a_oid) {}
        void operator()(RE::BSScript::Variable a_res) override
        {
            const int cid = a_res.IsInt() ? static_cast<int>(a_res.GetSInt()) : 0;
            if (cid <= 0) return;
            {
                std::scoped_lock lock(g_mx);
                for (auto& o : g_orders) {
                    if (o.id == _oid) { o.severCommId = cid; break; }
                }
            }
            Util::RunOnGameThread([]() { PollSeverBridge(); PushBrowser(); });
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    private:
        std::uint32_t _oid;
    };

    class SeverGoldResultCb : public RE::BSScript::IStackCallbackFunctor
    {
    public:
        explicit SeverGoldResultCb(std::string a_label) : _label(std::move(a_label)) {}
        void operator()(RE::BSScript::Variable a_res) override
        {
            const int amt = a_res.IsInt() ? static_cast<int>(a_res.GetSInt()) : 0;
            Util::RunOnGameThread([label = _label, amt]() {
                Chat::System(amt > 0 ? std::format("{}: collected {} gold.", label, amt) : std::format("{}: vault is currently empty.", label));
                PushBrowser();
            });
        }
        void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
    private:
        std::string _label;
    };

    int Today()
    {
        if (auto* cal = RE::Calendar::GetSingleton()) return static_cast<int>(std::floor(cal->GetDaysPassed()));
        return 0;
    }

    float NowHours()
    {
        if (auto* cal = RE::Calendar::GetSingleton()) return cal->GetHoursPassed();
        return 0.0f;
    }

    std::string Slug(std::string_view a_s)
    {
        std::string out;
        bool dash = false;
        for (unsigned char c : a_s) {
            if (std::isalnum(c)) {
                out.push_back(static_cast<char>(std::tolower(c)));
                dash = false;
            } else if (!out.empty() && !dash) {
                out.push_back('-');
                dash = true;
            }
        }
        while (!out.empty() && out.back() == '-') out.pop_back();
        return out;
    }

    std::string DisplayName(const std::string& a_k)
    {
        return a_k.empty() ? Util::PlayerName() : a_k;
    }

    std::string GoldStr(int a_n)
    {
        const auto s = std::to_string(std::max(0, a_n));
        std::string out;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (i && (s.size() - i) % 3 == 0) out.push_back(',');
            out.push_back(s[i]);
        }
        return out;
    }

    bool Enabled()
    {
        return Config::Get("wcJobs") != json(false);
    }

    bool CraftOrdersEnabled()
    {
        return Enabled() && Config::Get("wcCraftOrders") != json(false);
    }

    std::string SmithTierOf(const std::string& a_name)
    {
        const auto l = Util::Lower(a_name);
        if (l.find("dragon") != std::string::npos || l.find("daedric") != std::string::npos) return "master";
        if (l.find("ebony") != std::string::npos || l.find("stalhrim") != std::string::npos) return "ebony";
        if (l.find("skyforge") != std::string::npos || l.find("glass") != std::string::npos || l.find("nordic") != std::string::npos) return "skyforge";
        if (l.find("orcish") != std::string::npos || l.find("dwarven") != std::string::npos || l.find("elven") != std::string::npos) return "expert";
        if (l.find("steel") != std::string::npos || l.find("imperial") != std::string::npos || l.find("stormcloak") != std::string::npos) return "steel";
        return "iron";
    }

    int TierRank(const std::string& a_tier)
    {
        if (a_tier == "iron") return 1;
        if (a_tier == "steel") return 2;
        if (a_tier == "expert") return 3;
        if (a_tier == "skyforge") return 4;
        if (a_tier == "ebony") return 5;
        return 6;
    }

    int SmithSkillCapFor(const std::string& a_name)
    {
        const auto l = Util::Lower(a_name);
        if (l.find("eorlund") != std::string::npos || l.find("bald") != std::string::npos) return 5;
        if (l.find("balimund") != std::string::npos || l.find("moth") != std::string::npos || l.find("ghorza") != std::string::npos ||
            l.find("glover") != std::string::npos || l.find("oengul") != std::string::npos) return 4;
        if (l.find("adrianne") != std::string::npos || l.find("beirand") != std::string::npos || l.find("gunmar") != std::string::npos) return 3;
        return 2;
    }

    // Build real Skyrim craftable catalogs & service offers from loaded TESDataHandler (game thread).
    void EnsureCatalog()
    {
        if (g_catalogBuilt) return;
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) return;
        g_catalogBuilt = true;

        // 1. Real Smithing recipes from BGSConstructibleObject
        std::set<std::string> seenSmith;
        for (auto* cobj : dh->GetFormArray<RE::BGSConstructibleObject>()) {
            if (!cobj || !cobj->createdItem) continue;
            auto* kw = cobj->benchKeyword;
            const std::string kwId = kw ? Util::Lower(kw->GetFormEditorID()) : std::string{};
            const bool isForge = kwId.find("smithing") != std::string::npos || kwId.find("forge") != std::string::npos || kwId.find("tanning") != std::string::npos;
            if (!isForge || kwId.find("sharpening") != std::string::npos || kwId.find("armor") != std::string::npos) continue;
            auto* obj = cobj->createdItem->As<RE::TESBoundObject>();
            if (!obj || !obj->GetPlayable()) continue;
            const auto ft = obj->GetFormType();
            if (ft != RE::FormType::Weapon && ft != RE::FormType::Armor && ft != RE::FormType::Ammo) continue;
            const char* rawName = obj->GetName();
            if (!rawName || !*rawName) continue;
            const std::string nm = Util::GameText(rawName);
            const int val = obj->GetGoldValue();
            if (nm.empty() || val <= 0 || val > 5000) continue;
            const auto lk = Util::Lower(nm);
            if (lk.find("test") != std::string::npos || lk.find("debug") != std::string::npos || seenSmith.contains(lk)) continue;
            seenSmith.insert(lk);
            std::string kind = ft == RE::FormType::Weapon ? "weapon" : ft == RE::FormType::Armor ? "armor" : "ammo";
            g_smithItems.push_back({ obj->GetFormID(), nm, val, SmithTierOf(nm), kind });
        }
        std::sort(g_smithItems.begin(), g_smithItems.end(), [](const CraftItem& a, const CraftItem& b) {
            const int ra = TierRank(a.tier), rb = TierRank(b.tier);
            if (ra != rb) return ra < rb;
            return a.value < b.value;
        });

        // 2. Real Alchemy potions & poisons from AlchemyItem
        std::set<std::string> seenAlch;
        for (auto* alch : dh->GetFormArray<RE::AlchemyItem>()) {
            if (!alch || !alch->GetPlayable() || alch->IsFood()) continue;
            const char* rawName = alch->GetName();
            if (!rawName || !*rawName) continue;
            const std::string nm = Util::GameText(rawName);
            const int val = alch->GetGoldValue();
            if (nm.empty() || val < 15 || val > 1800) continue;
            const auto lk = Util::Lower(nm);
            if (lk.find("potion") == std::string::npos && lk.find("poison") == std::string::npos &&
                lk.find("draught") == std::string::npos && lk.find("elixir") == std::string::npos &&
                lk.find("philter") == std::string::npos && lk.find("solution") == std::string::npos) continue;
            if (seenAlch.contains(lk)) continue;
            seenAlch.insert(lk);
            g_alchItems.push_back({ alch->GetFormID(), nm, val, alch->IsPoison() ? "poison" : "potion", alch->IsPoison() ? "poison" : "potion" });
        }
        std::sort(g_alchItems.begin(), g_alchItems.end(), [](const CraftItem& a, const CraftItem& b) { return a.value < b.value; });

        // 3. Real Enchanted Weapons & Armor from TESObjectWEAP / TESObjectARMO
        std::set<std::string> seenEnch;
        for (auto* w : dh->GetFormArray<RE::TESObjectWEAP>()) {
            if (!w || !w->GetPlayable() || !w->formEnchanting) continue;
            const char* rawName = w->GetName();
            if (!rawName || !*rawName) continue;
            const std::string nm = Util::GameText(rawName);
            const int val = w->GetGoldValue();
            if (nm.empty() || val < 120 || val > 3200) continue;
            const auto lk = Util::Lower(nm);
            if (lk.find(" of ") == std::string::npos || seenEnch.contains(lk)) continue;
            seenEnch.insert(lk);
            g_enchItems.push_back({ w->GetFormID(), nm, val, "enchanted", "weapon" });
            if (g_enchItems.size() >= 60) break;
        }
        for (auto* a : dh->GetFormArray<RE::TESObjectARMO>()) {
            if (!a || !a->GetPlayable() || !a->formEnchanting) continue;
            const char* rawName = a->GetName();
            if (!rawName || !*rawName) continue;
            const std::string nm = Util::GameText(rawName);
            const int val = a->GetGoldValue();
            if (nm.empty() || val < 120 || val > 3200) continue;
            const auto lk = Util::Lower(nm);
            if (lk.find(" of ") == std::string::npos || seenEnch.contains(lk)) continue;
            seenEnch.insert(lk);
            g_enchItems.push_back({ a->GetFormID(), nm, val, "enchanted", "armor" });
            if (g_enchItems.size() >= 110) break;
        }
        std::sort(g_enchItems.begin(), g_enchItems.end(), [](const CraftItem& a, const CraftItem& b) { return a.value < b.value; });

        // 4. Match real Skyrim businesses & NPCs into the Craft & Service Directory
        const auto firms = Economy::Businesses();
        std::unordered_map<std::string, std::pair<std::string, std::string>> npcFirm;   // lower(name) -> {firmName, town}
        for (const auto& f : firms) {
            const auto fn = Util::JStr(f, "name");
            const auto ft = Util::JStr(f, "town");
            if (f.contains("staff") && f["staff"].is_array()) {
                for (const auto& st : f["staff"]) {
                    const auto sn = Util::Lower(Util::JStr(st, "name"));
                    if (!sn.empty()) npcFirm[sn] = { fn, ft };
                }
            }
        }

        const auto people = WorldChat::People();
        std::set<std::string> seenService;
        auto addUnique = [&](ServiceOffer&& a_s) {
            const std::string key = Util::Lower(a_s.provider) + "|" + a_s.category;
            if (seenService.contains(key)) return;
            seenService.insert(key);
            a_s.slug = Slug(a_s.provider + "-" + a_s.category);
            g_services.push_back(std::move(a_s));
        };

        auto pickSmithCatalog = [&](int a_cap, bool a_skyforge) {
            std::vector<CraftItem> out;
            for (const auto& it : g_smithItems) {
                const int r = TierRank(it.tier);
                if (r > a_cap) continue;
                const auto ln = Util::Lower(it.name);
                if (ln.find("skyforge") != std::string::npos && !a_skyforge) continue;
                out.push_back(it);
                if (out.size() >= 28) break;
            }
            return out;
        };

        auto pickAlchCatalog = [&]() {
            std::vector<CraftItem> out;
            for (const auto& it : g_alchItems) {
                out.push_back(it);
                if (out.size() >= 24) break;
            }
            return out;
        };

        auto pickEnchCatalog = [&]() {
            std::vector<CraftItem> out;
            for (const auto& it : g_enchItems) {
                out.push_back(it);
                if (out.size() >= 20) break;
            }
            return out;
        };

        // Scan WorldChat people + loaded TESNPCs for authentic crafters, trainers, spell tutors, healers & sellswords
        std::unordered_map<std::string, RE::TESNPC*> npcByLower;
        for (auto* npc : dh->GetFormArray<RE::TESNPC>()) {
            if (!npc || !npc->IsUnique()) continue;
            const char* n = npc->GetName();
            if (!n || !*n) continue;
            npcByLower[Util::Lower(Util::GameText(n))] = npc;
        }

        for (const auto& p : people) {
            if (p.value("dead", false)) continue;
            const auto grp = Util::JStr(p, "group");
            if (grp == "divine") continue;
            const auto nm = Util::JStr(p, "name");
            if (nm.empty()) continue;
            const auto lk = Util::Lower(nm);
            const auto role = Util::Lower(Util::JStr(p, "role") + " " + Util::JStr(p, "title"));
            const auto firmIt = npcFirm.find(lk);
            const std::string biz = firmIt != npcFirm.end() ? firmIt->second.first : std::string{};
            const std::string town = firmIt != npcFirm.end() ? firmIt->second.second : std::string{};
            const std::string bizSlug = biz.empty() ? std::string{} : Slug(biz);

            RE::TESNPC* npc = npcByLower.contains(lk) ? npcByLower[lk] : nullptr;
            bool isSmith = role.find("blacksmith") != std::string::npos || role.find("smith") != std::string::npos ||
                           role.find("forge") != std::string::npos || role.find("armorer") != std::string::npos;
            bool isAlch = role.find("alchem") != std::string::npos || role.find("apothecar") != std::string::npos ||
                          role.find("potion") != std::string::npos || role.find("elixir") != std::string::npos;
            bool isEnch = role.find("court wizard") != std::string::npos || role.find("enchant") != std::string::npos ||
                          role.find("arch-mage") != std::string::npos || role.find("wizard") != std::string::npos ||
                          role.find("mage") != std::string::npos;
            bool isHealer = role.find("priest") != std::string::npos || role.find("healer") != std::string::npos ||
                            role.find("restoration") != std::string::npos || role.find("acolyte") != std::string::npos;
            bool isMerc = role.find("mercenary") != std::string::npos || role.find("sellsword") != std::string::npos ||
                          role.find("hireling") != std::string::npos || role.find("sword for hire") != std::string::npos;

            if (npc) {
                for (const auto& fr : npc->factions) {
                    if (!fr.faction) continue;
                    const auto fid = Util::Lower(fr.faction->GetFormEditorID());
                    if (fid.find("blacksmith") != std::string::npos) isSmith = true;
                    if (fid.find("apothecary") != std::string::npos) isAlch = true;
                    if (fid.find("spellfaction") != std::string::npos) isEnch = true;
                    if (fid.find("hireling") != std::string::npos) isMerc = true;
                }
            }

            // Smithing custom orders
            if (isSmith && !g_smithItems.empty()) {
                const int cap = SmithSkillCapFor(nm);
                const bool skyforge = lk.find("eorlund") != std::string::npos;
                ServiceOffer s;
                s.provider = nm;
                s.business = biz.empty() ? (nm + "'s Forge") : biz;
                s.businessSlug = bizSlug;
                s.town = town.empty() ? "Skyrim" : town;
                s.category = "smithing";
                s.headline = skyforge ? "Skyforge Custom Arms & Armor" : "Custom Smithing & Forging Orders";
                s.detail = std::format("Order real weapons, armor, or arrows forged to spec (qty 1–20). Collect at {} or ship via Oculory Courier.", s.business);
                s.basePrice = 35;
                s.items = pickSmithCatalog(cap, skyforge);
                if (!s.items.empty()) addUnique(std::move(s));
            }

            // Alchemy brewing orders
            if (isAlch && !g_alchItems.empty()) {
                ServiceOffer s;
                s.provider = nm;
                s.business = biz.empty() ? (nm + "'s Apothecary") : biz;
                s.businessSlug = bizSlug;
                s.town = town.empty() ? "Skyrim" : town;
                s.category = "alchemy";
                s.headline = "Custom Potion & Poison Brewing";
                s.detail = "Commission freshly brewed potions, draughts, or poisons in bulk (qty 1–20), picked up in person or delivered by courier.";
                s.basePrice = 40;
                s.items = pickAlchCatalog();
                if (!s.items.empty()) addUnique(std::move(s));
            }

            // Enchanting & soul recharging
            if (isEnch && !g_enchItems.empty()) {
                ServiceOffer s;
                s.provider = nm;
                s.business = biz.empty() ? (nm + "'s Study") : biz;
                s.businessSlug = bizSlug;
                s.town = town.empty() ? "Skyrim" : town;
                s.category = "enchanting";
                s.headline = "Arcane Enchanting & Weapon Recharging";
                s.detail = "Commission enchanted arms & apparel or order instant soul-gem weapon recharging through the resonance lattice.";
                s.basePrice = 95;
                s.items = pickEnchCatalog();
                if (!s.items.empty()) addUnique(std::move(s));
            }

            // Spell teaching (real castable spells known by this NPC)
            if (npc && npc->actorEffects && npc->actorEffects->numSpells > 0 && (isEnch || isHealer)) {
                std::vector<CraftItem> spells;
                std::set<std::string> seenSp;
                for (std::uint32_t i = 0; i < npc->actorEffects->numSpells; ++i) {
                    auto* sp = npc->actorEffects->spells[i];
                    if (!sp || sp->GetSpellType() != RE::MagicSystem::SpellType::kSpell) continue;
                    const char* sn = sp->GetName();
                    if (!sn || !*sn) continue;
                    const std::string spName = Util::GameText(sn);
                    const auto sl = Util::Lower(spName);
                    if (spName.empty() || seenSp.contains(sl) || sl.find("test") != std::string::npos) continue;
                    seenSp.insert(sl);
                    const int cost = std::clamp(static_cast<int>(sp->CalculateMagickaCost(nullptr) * 4.5f), 65, 1400);
                    spells.push_back({ sp->GetFormID(), spName, cost, "spell", "spell" });
                    if (spells.size() >= 14) break;
                }
                if (!spells.empty()) {
                    ServiceOffer s;
                    s.provider = nm;
                    s.business = biz;
                    s.businessSlug = bizSlug;
                    s.town = town.empty() ? "Skyrim" : town;
                    s.category = "spell";
                    s.headline = "Private Spell Instruction";
                    s.detail = std::format("Learn real spells known by {} directly via Oculory tuition (counts toward Julianos's daily quests).", nm);
                    s.basePrice = spells.front().value;
                    s.items = std::move(spells);
                    addUnique(std::move(s));
                }
            }

            // Skill training (real Skyrim trainers)
            const auto tr = WorldChat::TraderOf(nm);
            if (!tr.skill.empty() && tr.maxLevel > 0) {
                ServiceOffer s;
                s.provider = nm;
                s.business = biz;
                s.businessSlug = bizSlug;
                s.town = town.empty() ? "Skyrim" : town;
                s.category = "training";
                const std::string tierLbl = tr.maxLevel >= 90 ? "Master" : tr.maxLevel >= 75 ? "Expert" : "Common";
                s.headline = std::format("{} {} Trainer (up to {})", tierLbl, tr.skill, tr.maxLevel);
                s.detail = std::format("Book a real {} training session with {} (opens Skyrim's training menu directly).", tr.skill, nm);
                s.skill = tr.skill;
                s.maxLevel = tr.maxLevel;
                s.basePrice = tr.maxLevel >= 90 ? 500 : tr.maxLevel >= 75 ? 250 : 100;
                addUnique(std::move(s));
            }

            // Temple healing & disease cure
            if (isHealer) {
                ServiceOffer s;
                s.provider = nm;
                s.business = biz.empty() ? "Temple Sanctuary" : biz;
                s.businessSlug = bizSlug;
                s.town = town.empty() ? "Skyrim" : town;
                s.category = "healing";
                s.headline = "Restoration Healing & Cure Disease";
                s.detail = "Immediate restoration of health, stamina, and magicka plus cleansing of all active diseases & blights.";
                s.basePrice = 60;
                addUnique(std::move(s));
            }

            // Sellswords & escort contracts
            if (isMerc) {
                ServiceOffer s;
                s.provider = nm;
                s.business = biz.empty() ? "Independent Sellsword" : biz;
                s.businessSlug = bizSlug;
                s.town = town.empty() ? "Skyrim" : town;
                s.category = "escort";
                s.headline = "Armed Escort & Bodyguard Contract";
                s.detail = "Retain an experienced sellsword for road escort, dungeon delving, or personal protection — can dispatch directly to your location.";
                s.basePrice = 500;
                addUnique(std::move(s));
            }
        }

        // Seed a handful of authentic self-employed NPC freelancer listings if none exist yet
        if (g_freelancers.size() <= 1) {
            int added = 0;
            for (const auto& sv : g_services) {
                if (added >= 10) break;
                const auto k = Util::Lower(sv.provider);
                if (g_freelancers.contains(k)) continue;
                g_freelancers[k] = { sv.provider, true, sv.headline, sv.category, sv.basePrice, sv.town, sv.detail, 2 + static_cast<int>(g_rng() % 9), 200 + static_cast<int>(g_rng() % 1400) };
                ++added;
            }
        }
        logger::info("Jobs: catalog ready ({} smithing recipes, {} alchemy, {} enchanted, {} service providers)",
            g_smithItems.size(), g_alchItems.size(), g_enchItems.size(), g_services.size());
    }

    // Seed realistic open job vacancies from Skyrim's guilds & businesses
    void SeedVacanciesLocked(int a_today)
    {
        int openCount = 0;
        for (const auto& v : g_vacancies) if (v.open && !v.completed) ++openCount;
        if (openCount >= 10) return;

        struct Template
        {
            const char* title;
            const char* contractType;
            int days;
            int pay;
            int bonus;
            const char* skills;
            const char* desc;
        };

        static const Template kGuildRoles[] = {
            { "Hold Watch & Patrol Guard", "temporary", 7, 65, 180, "One-Handed, Block, Heavy Armor", "Walk patrol shifts, escort officials along the main road, and report unrest to the captain." },
            { "Field Scout & Recon Courier", "temporary", 5, 55, 140, "Sneak, Archery, Light Armor", "Survey nearby roads, forts, and bandit sightings; relay dispatches over the resonance lattice." },
            { "Quartermaster Assistant", "permanent", 0, 50, 0, "Speech, Smithing, Logistics", "Maintain armory stores, tally daily supply deliveries, and issue kit to new recruits." },
            { "Guild Contract Operative", "permanent", 0, 85, 0, "Combat or Arcane Discipline", "Stand ready for sanctioned guild assignments, escort duty, and hold defense across Skyrim." },
            { "Apprentice Scribe & Researcher", "apprentice", 10, 35, 220, "Alchemy, Enchanting, Lore", "Assist senior masters with field notes, reagent gathering, and arcane cataloguing." }
        };

        static const Template kBizRoles[] = {
            { "Forge Striker & Apprentice Smith", "apprentice", 7, 45, 160, "Smithing, Heavy Lifting", "Work the bellows, quench steel billets, and help fill custom weapon orders during peak hours." },
            { "Tavern Server & Cellar Hand", "permanent", 0, 40, 0, "Speech, Hospitality", "Pour mead, tidy hearth tables, greet travellers, and keep the peace during busy nights." },
            { "Caravan Guard & Road Escort", "temporary", 5, 75, 200, "Combat, Vigilance", "Ride alongside supply wagons between holds and deter bandits or wild beasts." },
            { "Reagent Gatherer & Herbalist", "freelance", 4, 95, 60, "Alchemy, Wilderness Travel", "Harvest fresh mountain flowers, frost salts, and rare fungi for the apothecary's counter." },
            { "Mine Watchman & Ore Hauler", "temporary", 6, 60, 150, "Endurance, Mining", "Inspect timber shoring, tally ore carts, and guard shipments bound for the smelter." },
            { "Shop Clerk & Stock Runner", "permanent", 0, 48, 0, "Speech, Barter", "Price incoming wares, handle counter deliveries, and keep shelves stocked for local buyers." }
        };

        // Add open guild vacancies
        const auto guilds = Factions::Directory();
        if (guilds.is_array()) {
            for (const auto& g : guilds) {
                if (openCount >= 14) break;
                if (g.value("secret", false) || !g.value("openRecruit", true)) continue;
                const auto gid = Util::JStr(g, "id");
                const auto glabel = Util::JStr(g, "label");
                const auto gleader = Util::JStr(g, "leader");
                if (gid.empty() || glabel.empty()) continue;
                bool dup = false;
                for (const auto& v : g_vacancies) if (v.open && v.employerKind == "guild" && v.employerSlug == gid) { dup = true; break; }
                if (dup) continue;
                const auto& tmpl = kGuildRoles[g_rng() % (sizeof(kGuildRoles) / sizeof(kGuildRoles[0]))];
                Vacancy v;
                v.id = g_nextVacId++;
                v.title = tmpl.title;
                v.employer = glabel;
                v.employerSlug = gid;
                v.employerKind = "guild";
                v.poster = gleader.empty() ? glabel : gleader;
                v.town = "Skyrim";
                v.contractType = tmpl.contractType;
                v.days = tmpl.days;
                v.pay = tmpl.pay + static_cast<int>(g_rng() % 25);
                v.bonus = tmpl.bonus;
                v.skills = tmpl.skills;
                v.desc = tmpl.desc;
                v.postedDay = a_today;
                v.open = true;
                g_vacancies.push_back(std::move(v));
                ++openCount;
            }
        }

        // Add open business vacancies
        const auto firms = Economy::Businesses();
        if (firms.is_array()) {
            std::vector<json> list(firms.begin(), firms.end());
            std::shuffle(list.begin(), list.end(), g_rng);
            for (const auto& f : list) {
                if (openCount >= 16) break;
                const auto fname = Util::JStr(f, "name");
                const auto fkind = Util::JStr(f, "kind");
                if (fname.empty() || fkind == "yours") continue;
                const auto fslug = Slug(fname);
                bool dup = false;
                for (const auto& v : g_vacancies) if (v.open && v.employerSlug == fslug) { dup = true; break; }
                if (dup) continue;
                const auto low = Util::Lower(fname);
                std::size_t idx = 5;
                if (low.find("forge") != std::string::npos || low.find("smith") != std::string::npos || low.find("warmaiden") != std::string::npos) idx = 0;
                else if (low.find("inn") != std::string::npos || low.find("mare") != std::string::npos || low.find("tavern") != std::string::npos || low.find("skeever") != std::string::npos || low.find("hearth") != std::string::npos || low.find("flagon") != std::string::npos) idx = 1;
                else if (low.find("elixir") != std::string::npos || low.find("cauldron") != std::string::npos || low.find("aromatic") != std::string::npos || low.find("alchem") != std::string::npos) idx = 3;
                else if (low.find("mine") != std::string::npos || low.find("vein") != std::string::npos || low.find("mill") != std::string::npos) idx = 4;
                else if ((g_rng() % 3) == 0) idx = 2;
                const auto& tmpl = kBizRoles[idx];
                std::string poster = Util::JStr(f, "owner");
                if (poster.empty() && f.contains("staff") && f["staff"].is_array() && !f["staff"].empty()) {
                    poster = Util::JStr(f["staff"][0], "name");
                }
                Vacancy v;
                v.id = g_nextVacId++;
                v.title = tmpl.title;
                v.employer = fname;
                v.employerSlug = fslug;
                v.employerKind = "business";
                v.poster = poster.empty() ? fname : poster;
                v.town = Util::JStr(f, "town", "Skyrim");
                v.contractType = tmpl.contractType;
                v.days = tmpl.days;
                v.pay = tmpl.pay + static_cast<int>(g_rng() % 20);
                v.bonus = tmpl.bonus;
                v.skills = tmpl.skills;
                v.desc = tmpl.desc;
                v.postedDay = a_today;
                v.open = true;
                g_vacancies.push_back(std::move(v));
                ++openCount;
            }
        }
    }

    json VacancyJson(const Vacancy& v, int a_today)
    {
        json apps = json::array();
        bool playerApplied = false;
        for (const auto& a : v.apps) {
            if (a.name.empty()) playerApplied = true;
            apps.push_back({ { "name", DisplayName(a.name) }, { "you", a.name.empty() }, { "note", a.note }, { "ago", std::max(0, a_today - a.day) } });
        }
        const int elapsed = v.hiredDay > 0 ? std::max(0, a_today - v.hiredDay) : 0;
        const std::string empUrl = v.employerKind == "guild" ? ("http://skyrim.net/skybook/group/" + v.employerSlug)
                                 : v.employerKind == "business" ? ("http://skyrim.net/skybook/business/" + v.employerSlug)
                                 : "http://skyrim.net/skybook/businesses";
        return {
            { "id", v.id },
            { "title", v.title },
            { "employer", v.employer },
            { "employerSlug", v.employerSlug },
            { "employerKind", v.employerKind },
            { "employerUrl", empUrl },
            { "poster", v.poster.empty() ? Util::PlayerName() : v.poster },
            { "yours", v.employerKind == "player" },
            { "town", v.town },
            { "contractType", v.contractType },
            { "days", v.days },
            { "elapsed", elapsed },
            { "pay", v.pay },
            { "bonus", v.bonus },
            { "desc", v.desc },
            { "skills", v.skills },
            { "ago", std::max(0, a_today - v.postedDay) },
            { "open", v.open },
            { "completed", v.completed },
            { "filledBy", v.playerFilled ? Util::PlayerName() : v.filledBy },
            { "playerFilled", v.playerFilled },
            { "playerApplied", playerApplied },
            { "severJob", v.severJob },
            { "severArrangement", v.severArrangement },
            { "severRetainer", v.severRetainer },
            { "apps", apps },
            { "url", std::format("http://skyrim.net/jobs/{}", v.id) }
        };
    }

    json OrderJson(const CraftOrder& o, float a_nowHr)
    {
        const float rem = std::max(0.0f, o.readyHour - a_nowHr);
        return {
            { "id", o.id },
            { "provider", o.provider },
            { "business", o.business },
            { "businessSlug", o.businessSlug },
            { "serviceType", o.serviceType },
            { "itemForm", o.itemForm },
            { "itemName", o.itemName },
            { "qty", o.qty },
            { "unitPrice", o.unitPrice },
            { "courierFee", o.courierFee },
            { "totalGold", o.totalGold },
            { "delivery", o.delivery },
            { "hoursLeft", std::round(rem * 10.0f) / 10.0f },
            { "status", o.status },
            { "town", o.town },
            { "notes", o.notes },
            { "severCommId", o.severCommId }
        };
    }

    json ServiceJson(const ServiceOffer& s)
    {
        json items = json::array();
        for (const auto& it : s.items) {
            items.push_back({ { "form", it.form }, { "name", it.name }, { "value", it.value }, { "tier", it.tier }, { "kind", it.kind } });
        }
        return {
            { "slug", s.slug },
            { "provider", s.provider },
            { "business", s.business },
            { "businessSlug", s.businessSlug },
            { "businessUrl", s.businessSlug.empty() ? "" : ("http://skyrim.net/skybook/business/" + s.businessSlug) },
            { "town", s.town },
            { "category", s.category },
            { "headline", s.headline },
            { "detail", s.detail },
            { "basePrice", s.basePrice },
            { "skill", s.skill },
            { "maxLevel", s.maxLevel },
            { "items", items },
            { "url", "http://skyrim.net/jobs/service/" + s.slug }
        };
    }

    void PushBrowser()
    {
        if (auto* h = Hosts::Get(); h && Browser::Open()) {
            h->CallBrowser("obJobs", Util::Dump(Jobs::Page()));
        }
    }
}

namespace Jobs
{
    // ---- 2.9.9: Semi-Auto Verified Dossier (18 skills, real perks, guarantor), Criminal Background Check, Social Audit & Panel Interviews ----
    struct SkillEntry { const char* name; RE::ActorValue av; };
    static constexpr SkillEntry kAllSkills[18] = {
        { "One-Handed", RE::ActorValue::kOneHanded }, { "Two-Handed", RE::ActorValue::kTwoHanded },
        { "Archery", RE::ActorValue::kArchery }, { "Block", RE::ActorValue::kBlock },
        { "Smithing", RE::ActorValue::kSmithing }, { "Heavy Armor", RE::ActorValue::kHeavyArmor },
        { "Light Armor", RE::ActorValue::kLightArmor }, { "Pickpocket", RE::ActorValue::kPickpocket },
        { "Lockpicking", RE::ActorValue::kLockpicking }, { "Sneak", RE::ActorValue::kSneak },
        { "Alchemy", RE::ActorValue::kAlchemy }, { "Speech", RE::ActorValue::kSpeech },
        { "Alteration", RE::ActorValue::kAlteration }, { "Conjuration", RE::ActorValue::kConjuration },
        { "Destruction", RE::ActorValue::kDestruction }, { "Illusion", RE::ActorValue::kIllusion },
        { "Restoration", RE::ActorValue::kRestoration }, { "Enchanting", RE::ActorValue::kEnchanting }
    };

    bool IsUnderworldEmployer(const std::string& a_slug, const std::string& a_name)
    {
        const auto s = Util::Lower(a_slug + " " + a_name);
        return s.find("thieves") != std::string::npos || s.find("brotherhood") != std::string::npos ||
               s.find("volkihar") != std::string::npos || s.find("flagon") != std::string::npos ||
               s.find("fence") != std::string::npos;
    }

    json BuildDossier(const std::string& a_who)
    {
        const bool isPlayer = a_who.empty() || Util::Lower(a_who) == Util::Lower(Util::PlayerName());
        RE::Actor* actor = isPlayer ? static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()) : FindActorByName(a_who);
        json skillsArr = json::array();
        std::vector<std::pair<int, std::string>> rankedSkills;
        for (const auto& sk : kAllSkills) {
            int val = 15;
            if (actor) {
                if (auto* avo = actor->AsActorValueOwner()) val = std::clamp(static_cast<int>(std::lround(avo->GetActorValue(sk.av))), 1, 100);
            }
            skillsArr.push_back({ { "name", sk.name }, { "level", val } });
            rankedSkills.emplace_back(val, sk.name);
        }
        std::sort(rankedSkills.begin(), rankedSkills.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::string topSummary;
        for (std::size_t i = 0; i < rankedSkills.size() && i < 5; ++i) {
            if (i) topSummary += ", ";
            topSummary += std::format("{} {}", rankedSkills[i].second, rankedSkills[i].first);
        }

        json perksArr = json::array();
        std::set<std::string> seenPerk;
        auto pushPerk = [&](RE::BGSPerk* p) {
            if (!p || !p->data.playable) return;
            const char* n = p->GetName();
            if (!n || !*n) return;
            const auto pn = Util::GameText(n);
            if (pn.empty() || seenPerk.contains(pn)) return;
            seenPerk.insert(pn);
            perksArr.push_back(pn);
        };
        if (isPlayer) {
            if (auto* pc = RE::PlayerCharacter::GetSingleton(); auto* dh = RE::TESDataHandler::GetSingleton()) {
                for (auto* p : dh->GetFormArray<RE::BGSPerk>()) {
                    if (perksArr.size() >= 36) break;
                    if (p && pc->HasPerk(p)) pushPerk(p);
                }
            }
        } else if (actor) {
            if (auto* npc = actor->GetActorBase(); npc && npc->perks && npc->perkCount > 0) {
                for (std::uint32_t i = 0; i < npc->perkCount && perksArr.size() < 36; ++i) pushPerk(npc->perks[i].perk);
            }
        }

        std::string race = "Nord", home = "Skyrim";
        if (actor && actor->GetRace() && actor->GetRace()->GetName()) race = Util::GameText(actor->GetRace()->GetName());
        if (actor && actor->GetCurrentLocation() && actor->GetCurrentLocation()->GetName()) home = Util::GameText(actor->GetCurrentLocation()->GetName());
        const int renown = Flare::Renown(isPlayer ? "" : a_who);
        return {
            { "name", isPlayer ? Util::PlayerName() : a_who },
            { "race", race },
            { "location", home },
            { "renown", renown },
            { "skills", skillsArr },
            { "topSummary", topSummary },
            { "perks", perksArr }
        };
    }

    json BuildBackgroundCheck(const std::string& a_who, const std::string& a_empSlug, const std::string& a_empName)
    {
        const bool isPlayer = a_who.empty() || Util::Lower(a_who) == Util::Lower(Util::PlayerName());
        const bool underworld = IsUnderworldEmployer(a_empSlug, a_empName);
        int totalBounty = 0, violentBounty = 0, nonViolentBounty = 0;
        json bounties = json::array();
        if (isPlayer) {
            if (auto* dh = RE::TESDataHandler::GetSingleton()) {
                for (auto* fac : dh->GetFormArray<RE::TESFaction>()) {
                    if (!fac || !fac->TracksCrimes()) continue;
                    const int gold = static_cast<int>(fac->GetCrimeGold());
                    const int vg = static_cast<int>(fac->GetCrimeGoldViolent());
                    const int nvg = static_cast<int>(fac->GetCrimeGoldNonViolent());
                    if (gold <= 0) continue;
                    const char* fn = fac->GetName();
                    std::string hname = (fn && *fn) ? Util::GameText(fn) : Util::GameText(fac->GetFormEditorID());
                    if (hname.empty()) hname = "Skyrim Hold";
                    bounties.push_back({ { "hold", hname }, { "gold", gold }, { "violent", vg }, { "nonViolent", nvg } });
                    totalBounty += gold;
                    violentBounty += vg;
                    nonViolentBounty += nvg;
                }
            }
        }
        int murders = violentBounty >= 1000 ? (violentBounty / 1000) : 0;
        int assaults = (violentBounty % 1000) >= 40 ? ((violentBounty % 1000) / 40) : 0;
        int thefts = nonViolentBounty >= 25 ? (nonViolentBounty / 25) : 0;
        int pickpockets = 0, trespasses = 0, jails = 0;
        if (auto* pc = isPlayer ? RE::PlayerCharacter::GetSingleton() : nullptr) {
            if (auto* avo = pc->AsActorValueOwner()) {
                if (avo->GetActorValue(RE::ActorValue::kPickpocket) >= 35.0f) pickpockets = static_cast<int>(avo->GetActorValue(RE::ActorValue::kPickpocket) / 10.0f);
                if (avo->GetActorValue(RE::ActorValue::kLockpicking) >= 35.0f) thefts = std::max(thefts, static_cast<int>(avo->GetActorValue(RE::ActorValue::kLockpicking) / 5.0f));
            }
        }
        const auto standing = Moderators::StandingOf(isPlayer ? "" : a_who);
        const bool onProb = standing.is_object() && standing.value("probation", false);
        const bool restricted = standing.is_object() && standing.contains("restrictions") && standing["restrictions"].is_array() && !standing["restrictions"].empty();
        const bool owesApology = standing.is_object() && standing.contains("apology") && standing["apology"].is_object();

        std::string status = "Clean Record";
        std::string summary;
        if (underworld) {
            if (thefts >= 10 || pickpockets >= 5 || murders >= 1) {
                status = "Underworld Credentials Verified";
                summary = std::format("Underworld check: {} thefts, {} pickpockets, {} murders, {} active bounty. {} {}",
                    thefts, pickpockets, murders, totalBounty,
                    jails > 2 ? std::format("Caught {} times (sloppy).", jails) : "Clean operational discretion.",
                    onProb ? "Currently under moderator scrutiny." : "");
            } else {
                status = "Untested / Clean Hands";
                summary = "Underworld check: No notable criminal record on file yet — unproven in the shadows.";
            }
        } else {
            if (totalBounty > 0 || murders > 0 || onProb || restricted) {
                status = "Red Flags Found";
                summary = std::format("Lawful check flagged: {}g active hold bounties, {} murders, {} assaults, {} thefts.{}{}",
                    totalBounty, murders, assaults, thefts,
                    onProb ? " Active Resolution Center probation." : "",
                    restricted ? " Channel sanctions on record." : "");
            } else if (assaults > 2 || thefts > 15 || owesApology) {
                status = "Minor Concerns";
                summary = std::format("No active bounties, but records note {} assaults, {} thefts{}.", assaults, thefts, owesApology ? ", pending public apology" : "");
            } else {
                status = "Clean Record";
                summary = "No unpaid hold bounties and good standing in the Oculory Resolution Center.";
            }
        }
        return {
            { "status", status },
            { "underworld", underworld },
            { "totalBounty", totalBounty },
            { "bounties", bounties },
            { "murders", murders },
            { "assaults", assaults },
            { "thefts", thefts },
            { "pickpockets", pickpockets },
            { "trespasses", trespasses },
            { "jails", jails },
            { "probation", onProb },
            { "restricted", restricted },
            { "summary", summary }
        };
    }

    json BuildSocialAudit(const std::string& a_who, const std::string& a_empSlug, const std::string& a_empName)
    {
        const bool isPlayer = a_who.empty() || Util::Lower(a_who) == Util::Lower(Util::PlayerName());
        const std::string disp = isPlayer ? Util::PlayerName() : a_who;
        const std::string low = Util::Lower(disp);
        const int renown = Flare::Renown(isPlayer ? "" : a_who);

        // Scan SkyTube Shorts authored by applicant
        int shortCount = 0, shortViews = 0;
        std::vector<std::string> shortTitles;
        const auto shorts = Shorts::PageList();
        if (shorts.is_array()) {
            for (const auto& s : shorts) {
                if (Util::Lower(Util::JStr(s, "who")) == low) {
                    ++shortCount;
                    shortViews += s.value("views", 0);
                    const auto t = Util::JStr(s, "title");
                    if (!t.empty() && shortTitles.size() < 3) shortTitles.push_back(t);
                }
            }
        }
        // Scan recent World Chat history mentioning/by applicant
        int postHits = 0;
        std::vector<std::string> snippets;
        const auto earlier = WorldChat::Earlier(disp);
        if (earlier.is_array()) {
            for (const auto& e : earlier) {
                if (Util::Lower(Util::JStr(e, "who")) == low) {
                    ++postHits;
                    const auto txt = Util::JStr(e, "text");
                    if (!txt.empty() && snippets.size() < 3) snippets.push_back(Util::Utf8Prefix(txt, 90));
                }
            }
        }
        const auto standing = Moderators::StandingOf(isPlayer ? "" : a_who);
        const bool badStanding = standing.is_object() && (standing.value("probation", false) || (standing.contains("restrictions") && !standing["restrictions"].empty()));
        const bool underworld = IsUnderworldEmployer(a_empSlug, a_empName);

        std::string opinion;
        if (badStanding && !underworld) {
            opinion = std::format("Cautious — recent Resolution Center sanctions cast doubt on {}'s public conduct ({} renown, {} SkyTube shorts).", disp, renown, shortCount);
        } else if (renown >= 150 || shortCount >= 2) {
            opinion = std::format("Strong public profile — {} carries {} Flare renown with {} SkyTube short(s) ({} views) and active World chat presence.", disp, renown, shortCount, shortViews);
        } else if (postHits > 0 || renown >= 30) {
            opinion = std::format("Steady reputation — {} is known on SkyBook & World chat ({} renown, {} recent posts, {} shorts).", disp, renown, postHits, shortCount);
        } else {
            opinion = std::format("Low public footprint — {} rarely posts on SkyBook or SkyTube ({} renown); panel will gauge character directly in interview.", disp, renown);
        }
        std::string shortSummary;
        for (std::size_t i = 0; i < shortTitles.size(); ++i) {
            if (i) shortSummary += "; ";
            shortSummary += "\"" + shortTitles[i] + "\"";
        }
        return {
            { "renown", renown },
            { "shortCount", shortCount },
            { "shortViews", shortViews },
            { "shortTitles", shortTitles },
            { "recentPosts", snippets },
            { "opinion", opinion },
            { "summary", opinion + (shortSummary.empty() ? "" : (" Notable Shorts: " + shortSummary + ".")) }
        };
    }

    json EligibleGuarantors()
    {
        json out = json::array();
        const auto people = WorldChat::People();
        if (!people.is_array()) return out;
        std::set<std::string> seen;
        for (const auto& p : people) {
            if (out.size() >= 30) break;
            if (p.value("dead", false) || Util::JStr(p, "group") == "divine") continue;
            const auto nm = Util::JStr(p, "name");
            if (nm.empty() || seen.contains(Util::Lower(nm))) continue;
            const int ren = p.value("renown", 0);
            const auto role = Util::JStr(p, "role");
            if (ren >= 20 || !role.empty()) {
                seen.insert(Util::Lower(nm));
                out.push_back({ { "name", nm }, { "role", role.empty() ? "Respected Citizen" : role }, { "renown", ren } });
            }
        }
        return out;
    }

    std::vector<std::string> PickInterviewPanel(const Vacancy& v)
    {
        std::vector<std::string> panel;
        if (v.employerKind == "guild" && !v.employerSlug.empty()) {
            panel = Factions::HighRankOfficers(v.employerSlug, 2);
        }
        if (panel.empty() && !v.poster.empty()) panel.push_back(v.poster);
        if (v.employerKind == "guild" && panel.size() < 2) {
            const auto people = WorldChat::People();
            for (const auto& p : people) {
                if (panel.size() >= 2) break;
                const auto nm = Util::JStr(p, "name");
                if (nm.empty() || p.value("dead", false) || Util::JStr(p, "group") == "divine") continue;
                if (Util::JStr(p, "badge") == v.employerSlug && std::find(panel.begin(), panel.end(), nm) == panel.end()) panel.push_back(nm);
            }
        }
        if (panel.empty()) panel.push_back(v.employer.empty() ? "Hiring Officer" : (v.employer + " Representative"));
        return panel;
    }

    void RunInterviewTurn(std::uint32_t a_iid)
    {
        InterviewRoom snap;
        {
            std::scoped_lock lock(g_mx);
            auto it = std::find_if(g_interviews.begin(), g_interviews.end(), [&](const InterviewRoom& r) { return r.id == a_iid; });
            if (it == g_interviews.end() || it->status != "open" || it->busy) return;
            it->busy = true;
            snap = *it;
        }
        if (!SkyNet::Available() || !PublicSendCustomPromptToLLM) {
            {
                std::scoped_lock lock(g_mx);
                for (auto& r : g_interviews) {
                    if (r.id == a_iid) {
                        r.busy = false;
                        r.msgs.push_back({ "System", "system", "SkyrimNet LLM is required to conduct live panel interviews. Connect SkyrimNet and try again." });
                    }
                }
            }
            PushBrowser();
            return;
        }
        std::string panelNames;
        for (std::size_t i = 0; i < snap.panel.size(); ++i) {
            if (i) panelNames += ", ";
            panelNames += snap.panel[i];
        }
        std::string perksStr;
        if (snap.dossier.contains("perks") && snap.dossier["perks"].is_array()) {
            for (std::size_t i = 0; i < snap.dossier["perks"].size() && i < 12; ++i) {
                if (i) perksStr += ", ";
                perksStr += snap.dossier["perks"][i].get<std::string>();
            }
        }
        std::string transcript;
        for (const auto& m : snap.msgs) {
            transcript += std::format("{}: {}\n", m.who, m.text);
        }
        json ctx = {
            { "title", snap.title },
            { "employer", snap.employer },
            { "employer_kind", snap.employerKind },
            { "town", snap.town },
            { "contract_type", snap.contractType },
            { "pay", snap.pay },
            { "req_skills", snap.extraSkills.empty() ? "General" : snap.extraSkills },
            { "applicant", DisplayName(snap.applicant) },
            { "top_skills", Util::JStr(snap.dossier, "topSummary", "Skilled citizen") },
            { "perks", perksStr.empty() ? "None listed" : perksStr },
            { "guarantor", snap.guarantor.empty() ? "None" : snap.guarantor },
            { "bg_summary", Util::JStr(snap.bgCheck, "summary", "Clean record") },
            { "social_summary", Util::JStr(snap.socialAudit, "summary", "Standard public profile") },
            { "cover_letter", snap.coverLetter.empty() ? "Requesting consideration for the position." : snap.coverLetter },
            { "panel_count", static_cast<int>(snap.panel.size()) },
            { "panel_names", panelNames },
            { "round", snap.round },
            { "transcript", transcript }
        };
        const bool queued = PublicSendCustomPromptToLLM("oculory_interview", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
            [a_iid](const char* a_resp, int a_ok) {
                const std::string raw = (a_ok != 0 && a_resp) ? std::string(a_resp) : std::string{};
                Util::RunOnGameThread([a_iid, raw]() {
                    std::string hireEmployer, hireTitle, hireType;
                    int hirePay = 0;
                    std::uint32_t hireVid = 0;
                    bool didHire = false;
                    {
                        std::scoped_lock lock(g_mx);
                        auto it = std::find_if(g_interviews.begin(), g_interviews.end(), [&](const InterviewRoom& r) { return r.id == a_iid; });
                        if (it == g_interviews.end()) return;
                        it->busy = false;
                        if (raw.empty()) {
                            it->msgs.push_back({ "System", "system", "The interviewing panel did not respond (SkyrimNet LLM timeout)." });
                        } else {
                            std::string clean = raw;
                            bool verdictHire = false, verdictReject = false;
                            const auto up = Util::Lower(clean);
                            if (up.find("verdict: hire") != std::string::npos) verdictHire = true;
                            else if (up.find("verdict: reject") != std::string::npos) verdictReject = true;
                            if (auto pos = Util::Lower(clean).find("verdict:"); pos != std::string::npos) {
                                clean = Util::Trim(clean.substr(0, pos));
                            }
                            std::string speaker = it->panel.empty() ? it->employer : it->panel[static_cast<std::size_t>(it->round) % it->panel.size()];
                            if (clean.starts_with("[")) {
                                if (const auto rb = clean.find("]:"); rb != std::string::npos && rb < 48) {
                                    speaker = Util::Trim(clean.substr(1, rb - 1));
                                    clean = Util::Trim(clean.substr(rb + 2));
                                }
                            }
                            if (!clean.empty()) it->msgs.push_back({ speaker, "panel", WorldChat::CleanText(clean) });
                            ++it->round;
                            if (verdictHire) {
                                it->status = "hired";
                                it->msgs.push_back({ "System", "system", std::format("Interview passed! {} offered you the position of {} ({}g/day).", it->employer, it->title, it->pay) });
                                hireVid = it->vacancyId;
                                hireEmployer = it->employer;
                                hireTitle = it->title;
                                hireType = it->contractType;
                                hirePay = it->pay;
                                const int today = Today();
                                for (auto& v : g_vacancies) {
                                    if (v.id == hireVid && v.open) {
                                        v.open = false;
                                        v.playerFilled = true;
                                        v.filledBy.clear();
                                        v.hiredDay = today;
                                        v.paidDay = today;
                                        didHire = true;
                                        break;
                                    }
                                }
                            } else if (verdictReject) {
                                it->status = "rejected";
                                it->msgs.push_back({ "System", "system", std::format("{} declined the application after review.", it->employer) });
                            }
                        }
                    }
                    if (didHire) {
                        Chat::System(std::format("Interview passed! Signed {} contract as {} with {} ({}g/day).", hireType, hireTitle, hireEmployer, hirePay));
                        Activity::Note(hireEmployer, std::format("interviewed and hired {} as {} ({}g/day)", Util::PlayerName(), hireTitle, hirePay));
                        Ledger::Count("", "job_work");
                    }
                    PushBrowser();
                });
            });
        if (!queued) {
            std::scoped_lock lock(g_mx);
            for (auto& r : g_interviews) if (r.id == a_iid) r.busy = false;
        }
    }

    // 2.9.9: Register real post-hire NPC work life, relocation, family discovery (BGSRelationship) & holiday schedule!
    void RegisterEmployeeLife(std::uint32_t a_vid, const std::string& a_npc, const std::string& a_employer, const std::string& a_workTown, int a_today)
    {
        if (a_npc.empty()) return;
        EmployeeLife el;
        el.vacancyId = a_vid;
        el.npc = a_npc;
        el.employer = a_employer;
        el.workTown = a_workTown.empty() ? "Skyrim" : a_workTown;
        el.homeTown = "Skyrim";
        el.hiredDay = el.lastTaskDay = el.lastHolidayDay = el.lastContactDay = a_today;

        RE::TESNPC* baseNpc = nullptr;
        if (auto* actor = FindActorByName(a_npc)) {
            baseNpc = actor->GetActorBase();
            if (auto* loc = actor->GetCurrentLocation(); loc && loc->GetName()) el.homeTown = Util::GameText(loc->GetName());
        }
        if (baseNpc) {
            if (auto* dh = RE::TESDataHandler::GetSingleton()) {
                for (auto* rel : dh->GetFormArray<RE::BGSRelationship>()) {
                    if (!rel || !rel->npc1 || !rel->npc2) continue;
                    RE::TESNPC* other = rel->npc1 == baseNpc ? rel->npc2 : (rel->npc2 == baseNpc ? rel->npc1 : nullptr);
                    if (!other || !other->GetName() || !*other->GetName()) continue;
                    const auto t = rel->assocType;
                    const std::string tEdid = t ? Util::Lower(t->GetFormEditorID()) : std::string{};
                    const bool isSpouse = tEdid.find("spouse") != std::string::npos || tEdid.find("lover") != std::string::npos || tEdid.find("courting") != std::string::npos;
                    const bool isFam = isSpouse || tEdid.find("parent") != std::string::npos || tEdid.find("child") != std::string::npos || tEdid.find("sibling") != std::string::npos || tEdid.find("family") != std::string::npos;
                    if (!isFam) continue;
                    const std::string oname = Util::GameText(other->GetName());
                    if (std::find(el.family.begin(), el.family.end(), oname) == el.family.end()) el.family.push_back(oname);
                    if (isSpouse && el.spouseOrLover.empty()) el.spouseOrLover = oname;
                }
            }
        }
        el.relocated = !el.workTown.empty() && !el.homeTown.empty() && Util::Lower(el.workTown) != Util::Lower(el.homeTown) && el.homeTown != "Skyrim";
        static constexpr const char* kFirstTasks[] = {
            "Inventory stock check & counter shift", "Road patrol & perimeter watch", "Supply ledger & forge prep", "Client intake & reagent sorting"
        };
        el.assignedTask = kFirstTasks[g_rng() % std::size(kFirstTasks)];
        {
            std::scoped_lock lock(g_mx);
            std::erase_if(g_workforce, [&](const EmployeeLife& x) { return Util::Lower(x.npc) == Util::Lower(a_npc); });
            g_workforce.push_back(el);
        }
        if (el.relocated && !el.family.empty()) {
            const std::string famNote = std::format("{} relocated from {} to {} for a new job at {}. Their family ({}) was notified and holiday leave has been scheduled.",
                el.npc, el.homeTown, el.workTown, el.employer, el.family.front());
            Activity::Note(el.npc, famNote);
            OcEvents::NoteNamed(el.npc, "relocation", famNote);
            for (const auto& fm : el.family) OcEvents::NoteNamed(fm, "relocation", famNote);
        }
    }

    json Page()
    {
        EnsureCatalog();
        const int today = Today();
        const float nowHr = NowHours();
        std::unique_lock lock(g_mx);
        if (g_vacancies.empty() && Enabled()) SeedVacanciesLocked(today);

        json vacs = json::array();
        for (const auto& v : g_vacancies) vacs.push_back(VacancyJson(v, today));

        json svcs = json::array();
        for (const auto& s : g_services) svcs.push_back(ServiceJson(s));

        json orders = json::array();
        for (auto it = g_orders.rbegin(); it != g_orders.rend(); ++it) orders.push_back(OrderJson(*it, nowHr));

        json freeArr = json::array();
        json myFree = { { "active", false }, { "title", "" }, { "category", "smithing" }, { "rate", 150 }, { "town", "Whiterun" }, { "bio", "" }, { "completedJobs", 0 }, { "earnedGold", 0 } };
        for (const auto& [k, f] : g_freelancers) {
            if (k.empty()) {
                myFree = { { "active", f.active }, { "title", f.title }, { "category", f.category }, { "rate", f.rate }, { "town", f.town }, { "bio", f.bio }, { "completedJobs", f.completedJobs }, { "earnedGold", f.earnedGold } };
            }
            if (!f.active) continue;
            freeArr.push_back({ { "owner", DisplayName(f.owner) }, { "you", f.owner.empty() }, { "title", f.title }, { "category", f.category }, { "rate", f.rate }, { "town", f.town }, { "bio", f.bio }, { "completedJobs", f.completedJobs }, { "earnedGold", f.earnedGold } });
        }

        json reqs = json::array();
        for (auto it = g_requests.rbegin(); it != g_requests.rend(); ++it) {
            reqs.push_back({ { "id", it->id }, { "client", it->client }, { "town", it->town }, { "title", it->title }, { "category", it->category }, { "itemForm", it->itemForm }, { "itemName", it->itemName }, { "qty", it->qty }, { "offerGold", it->offerGold }, { "ago", std::max(0, today - it->postedDay) }, { "status", it->status } });
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        json sRet = json::array();
        for (const auto& r : g_severRetainers) {
            sRet.push_back({ { "fid", r.fid }, { "name", r.name }, { "stewardHold", r.stewardHold } });
        }
        const float nowDays = nowHr / 24.0f;
        json sComms = json::array();
        for (const auto& c : g_severComms) {
            const float remH = std::max(0.0f, (c.readyAtDays - nowDays) * 24.0f);
            sComms.push_back({ { "id", c.id }, { "crafter", c.crafter }, { "itemName", c.itemName }, { "count", c.count },
                { "priceTotal", c.priceTotal }, { "balanceDue", c.balanceDue }, { "hoursLeft", std::round(remH * 10.0f) / 10.0f }, { "status", c.status } });
        }
        json interviewsArr = json::array();
        for (auto it = g_interviews.rbegin(); it != g_interviews.rend(); ++it) {
            json msgs = json::array();
            for (const auto& m : it->msgs) msgs.push_back({ { "who", m.who }, { "role", m.role }, { "text", m.text } });
            interviewsArr.push_back({
                { "id", it->id }, { "vacancyId", it->vacancyId }, { "title", it->title }, { "employer", it->employer },
                { "employerKind", it->employerKind }, { "town", it->town }, { "contractType", it->contractType }, { "pay", it->pay },
                { "panel", it->panel }, { "guarantor", it->guarantor }, { "extraSkills", it->extraSkills },
                { "coverLetter", it->coverLetter }, { "bgCheck", it->bgCheck }, { "socialAudit", it->socialAudit },
                { "msgs", msgs }, { "status", it->status }, { "round", it->round }, { "busy", it->busy },
                { "ago", std::max(0, today - it->openedDay) }
            });
        }
        json draftsObj = json::object();
        for (const auto& [vid, txt] : g_coverDrafts) draftsObj[std::to_string(vid)] = txt;
        json draftPending = json::array();
        for (const auto vid : g_coverPending) draftPending.push_back(vid);
        json workArr = json::array();
        for (const auto& w : g_workforce) {
            workArr.push_back({
                { "vacancyId", w.vacancyId }, { "npc", w.npc }, { "employer", w.employer }, { "workTown", w.workTown },
                { "homeTown", w.homeTown }, { "relocated", w.relocated }, { "family", w.family },
                { "assignedTask", w.assignedTask }, { "familyDrift", w.familyDrift }, { "affairNoted", w.affairNoted }
            });
        }
        // Build live dossier & guarantors OUTSIDE g_mx? Note: lock is currently held, so build after releasing!
        json out = {
            { "on", Enabled() },
            { "craftOn", CraftOrdersEnabled() },
            { "severOn", SeverActive() },
            { "player", Util::PlayerName() },
            { "playerGold", player ? player->GetGoldAmount() : 0 },
            { "vacancies", vacs },
            { "services", svcs },
            { "orders", orders },
            { "freelancers", freeArr },
            { "myFreelance", myFree },
            { "requests", reqs },
            { "interviews", interviewsArr },
            { "coverDrafts", draftsObj },
            { "coverPending", draftPending },
            { "workforce", workArr },
            { "severRetainers", sRet },
            { "severComms", sComms }
        };
        lock.unlock();
        out["myDossier"] = BuildDossier("");
        out["guarantors"] = EligibleGuarantors();
        return out;
    }

    json ForBusiness(const std::string& a_businessName)
    {
        EnsureCatalog();
        const int today = Today();
        const auto bslug = Slug(a_businessName);
        const auto blow = Util::Lower(a_businessName);
        std::scoped_lock lock(g_mx);
        if (g_vacancies.empty() && Enabled()) SeedVacanciesLocked(today);
        json vacs = json::array(), svcs = json::array();
        for (const auto& v : g_vacancies) {
            if (v.open && (v.employerSlug == bslug || Util::Lower(v.employer) == blow)) vacs.push_back(VacancyJson(v, today));
        }
        for (const auto& s : g_services) {
            if (s.businessSlug == bslug || Util::Lower(s.business) == blow) svcs.push_back(ServiceJson(s));
        }
        return { { "vacancies", vacs }, { "services", svcs } };
    }

    json ForGuild(const std::string& a_guildId)
    {
        EnsureCatalog();
        const int today = Today();
        const auto gid = Util::Lower(a_guildId);
        std::scoped_lock lock(g_mx);
        if (g_vacancies.empty() && Enabled()) SeedVacanciesLocked(today);
        json vacs = json::array();
        for (const auto& v : g_vacancies) {
            if (v.open && v.employerKind == "guild" && v.employerSlug == gid) vacs.push_back(VacancyJson(v, today));
        }
        return vacs;
    }

    json LookupVacancy(std::uint32_t a_id)
    {
        const int today = Today();
        std::scoped_lock lock(g_mx);
        for (const auto& v : g_vacancies) {
            if (v.id == a_id) return VacancyJson(v, today);
        }
        return json{};
    }

    json LookupService(const std::string& a_slug)
    {
        EnsureCatalog();
        const auto low = Util::Lower(a_slug);
        std::scoped_lock lock(g_mx);
        for (const auto& s : g_services) {
            if (s.slug == low) return ServiceJson(s);
        }
        return json{};
    }

    std::string BusinessSlugForNpc(const std::string& a_name)
    {
        const auto lk = Util::Lower(a_name);
        if (lk.empty()) return {};
        for (const auto& f : Economy::Businesses()) {
            const auto fn = Util::JStr(f, "name");
            if (fn.empty()) continue;
            if (Util::Lower(Util::JStr(f, "owner")) == lk) return Slug(fn);
            if (f.contains("staff") && f["staff"].is_array()) {
                for (const auto& st : f["staff"]) {
                    if (Util::Lower(Util::JStr(st, "name")) == lk) return Slug(fn);
                }
            }
        }
        return {};
    }

    std::string BusinessNameForNpc(const std::string& a_name)
    {
        const auto lk = Util::Lower(a_name);
        if (lk.empty()) return {};
        for (const auto& f : Economy::Businesses()) {
            const auto fn = Util::JStr(f, "name");
            if (fn.empty()) continue;
            if (Util::Lower(Util::JStr(f, "owner")) == lk) return fn;
            if (f.contains("staff") && f["staff"].is_array()) {
                for (const auto& st : f["staff"]) {
                    if (Util::Lower(Util::JStr(st, "name")) == lk) return fn;
                }
            }
        }
        return {};
    }

    std::string Act(const json& a_req)
    {
        EnsureCatalog();
        const auto act = Util::Lower(Util::JStr(a_req, "act"));
        const int today = Today();
        const float nowHr = NowHours();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);

        // ---- 2.9.9: LLM-Only Auto-Draft Cover Letter (zero offline fallback) ----
        if (act == "draftcover") {
            const auto vid = a_req.value("id", 0u);
            if (!SkyNet::Available() || !PublicSendCustomPromptToLLM) {
                return "SkyrimNet LLM is required to auto-draft a cover letter.";
            }
            Vacancy vac;
            bool found = false;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& v : g_vacancies) if (v.id == vid) { vac = v; found = true; break; }
                if (found) g_coverPending.insert(vid);
            }
            if (!found) return "Vacancy not found.";
            const auto dossier = BuildDossier("");
            const auto guarantor = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "guarantor")), 64);
            const auto extraSkills = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "extraSkills")), 120);
            std::string perksStr;
            if (dossier.contains("perks") && dossier["perks"].is_array()) {
                for (std::size_t i = 0; i < dossier["perks"].size() && i < 10; ++i) {
                    if (i) perksStr += ", ";
                    perksStr += dossier["perks"][i].get<std::string>();
                }
            }
            json ctx = {
                { "applicant", Util::PlayerName() },
                { "title", vac.title },
                { "employer", vac.employer },
                { "town", vac.town },
                { "contract_type", vac.contractType },
                { "pay", vac.pay },
                { "skills", vac.skills },
                { "desc", vac.desc },
                { "top_skills", Util::JStr(dossier, "topSummary") },
                { "perks", perksStr.empty() ? "None" : perksStr },
                { "renown", dossier.value("renown", 0) },
                { "guarantor", guarantor },
                { "extra_skills", extraSkills }
            };
            PushBrowser();
            const bool queued = PublicSendCustomPromptToLLM("oculory_cover_letter", SnLink::Row().c_str(), Util::Dump(ctx).c_str(),
                [vid](const char* a_resp, int a_ok) {
                    const std::string text = (a_ok != 0 && a_resp) ? WorldChat::CleanText(a_resp) : std::string{};
                    Util::RunOnGameThread([vid, text]() {
                        {
                            std::scoped_lock lock(g_mx);
                            g_coverPending.erase(vid);
                            if (!text.empty()) g_coverDrafts[vid] = text;
                        }
                        PushBrowser();
                    });
                });
            if (!queued) {
                std::scoped_lock lock(g_mx);
                g_coverPending.erase(vid);
                return "Could not reach SkyrimNet LLM to draft cover letter.";
            }
            return "Drafting cover letter via SkyrimNet LLM...";
        }

        // ---- 2.9.9: Apply with Semi-Auto CV -> Opens Dedicated Panel Interview Room ----
        if (act == "apply") {
            const auto vid = a_req.value("id", 0u);
            Vacancy vac;
            bool found = false;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& v : g_vacancies) if (v.id == vid && v.open && v.employerKind != "player") { vac = v; found = true; break; }
            }
            if (!found) return "That vacancy is no longer open.";
            const auto guarantor = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "guarantor")), 64);
            const auto extraSkills = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "extraSkills")), 120);
            const auto cover = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "coverLetter")), 400);
            const auto dossier = BuildDossier("");
            const auto bg = BuildBackgroundCheck("", vac.employerSlug, vac.employer);
            const auto soc = BuildSocialAudit("", vac.employerSlug, vac.employer);
            const auto panel = PickInterviewPanel(vac);
            std::uint32_t iid = 0;
            {
                std::scoped_lock lock(g_mx);
                // Reopen existing open interview for same vacancy if already started
                for (const auto& r : g_interviews) {
                    if (r.vacancyId == vid && r.status == "open") { iid = r.id; break; }
                }
                if (!iid) {
                    InterviewRoom ir;
                    ir.id = iid = g_nextInterviewId++;
                    ir.vacancyId = vid;
                    ir.title = vac.title;
                    ir.employer = vac.employer;
                    ir.employerKind = vac.employerKind;
                    ir.employerSlug = vac.employerSlug;
                    ir.town = vac.town;
                    ir.contractType = vac.contractType;
                    ir.pay = vac.pay;
                    ir.applicant = "";
                    ir.panel = panel;
                    ir.guarantor = guarantor;
                    ir.extraSkills = extraSkills;
                    ir.coverLetter = cover;
                    ir.dossier = dossier;
                    ir.bgCheck = bg;
                    ir.socialAudit = soc;
                    ir.openedDay = today;
                    ir.round = 1;
                    ir.msgs.push_back({ "System", "system", std::format("Private Panel Interview opened with {} ({} interviewer(s)). Verified dossier, criminal background check ({}), and social media audit attached.",
                        vac.employer, panel.size(), Util::JStr(bg, "status", "Checked")) });
                    if (!guarantor.empty()) {
                        ir.msgs.push_back({ "System", "system", std::format("Guarantor vouch attached from {}.", guarantor) });
                    }
                    if (!cover.empty()) ir.msgs.push_back({ Util::PlayerName(), "applicant", cover });
                    g_interviews.push_back(std::move(ir));
                    if (g_interviews.size() > 24) g_interviews.erase(g_interviews.begin());
                }
            }
            RunInterviewTurn(iid);
            PushBrowser();
            return std::format("Opened Panel Interview #{} with {}!", iid, vac.employer);
        }

        if (act == "interviewsay") {
            const auto iid = a_req.value("id", 0u);
            const auto txt = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "text")), 400);
            if (txt.empty()) return "Write a reply first.";
            bool ok = false;
            {
                std::scoped_lock lock(g_mx);
                for (auto& r : g_interviews) {
                    if (r.id == iid && r.status == "open" && !r.busy) {
                        r.msgs.push_back({ Util::PlayerName(), "applicant", txt });
                        ok = true;
                        break;
                    }
                }
            }
            if (!ok) return "That interview is not accepting replies right now.";
            RunInterviewTurn(iid);
            PushBrowser();
            return "Reply sent to the interviewing panel.";
        }

        if (act == "interviewwithdraw") {
            const auto iid = a_req.value("id", 0u);
            {
                std::scoped_lock lock(g_mx);
                for (auto& r : g_interviews) if (r.id == iid && r.status == "open") r.status = "withdrawn";
            }
            PushBrowser();
            return "Withdrew from the interview.";
        }

        // ---- Employment Vacancy Actions ----
        if (act == "accept") {
            const auto vid = a_req.value("id", 0u);
            std::string employer, title, contractType;
            int pay = 0;
            {
                std::scoped_lock lock(g_mx);
                auto it = std::find_if(g_vacancies.begin(), g_vacancies.end(), [&](const Vacancy& v) { return v.id == vid; });
                if (it == g_vacancies.end() || !it->open) return "That vacancy is no longer open.";
                if (it->employerKind == "player") return "You posted that vacancy yourself.";
                // Accept contract directly for the player!
                it->open = false;
                it->playerFilled = true;
                it->filledBy.clear();
                it->hiredDay = today;
                it->paidDay = today;
                employer = it->employer;
                title = it->title;
                contractType = it->contractType;
                pay = it->pay;
            }
            Chat::System(std::format("Signed {} contract as {} with {} ({}g/day).", contractType, title, employer, pay));
            Activity::Note(employer, std::format("hired {} as {} ({}g/day)", Util::PlayerName(), title, pay));
            PushBrowser();
            return std::format("Hired as {} at {} ({}g/day)!", title, employer, pay);
        }

        if (act == "resign") {
            const auto vid = a_req.value("id", 0u);
            std::string employer, title;
            {
                std::scoped_lock lock(g_mx);
                auto it = std::find_if(g_vacancies.begin(), g_vacancies.end(), [&](const Vacancy& v) { return v.id == vid; });
                if (it == g_vacancies.end() || !it->playerFilled) return "You do not hold that contract.";
                employer = it->employer;
                title = it->title;
                it->playerFilled = false;
                it->open = true;
                it->hiredDay = 0;
                it->paidDay = 0;
            }
            Chat::System(std::format("You ended your {} contract with {}.", title, employer));
            PushBrowser();
            return std::format("Resigned from {} at {}.", title, employer);
        }

        if (act == "postvacancy") {
            const auto title = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "title")), 64);
            const auto ctype = Util::Lower(Util::JStr(a_req, "contractType", "permanent"));
            const int days = ctype == "temporary" || ctype == "apprentice" ? std::clamp(a_req.value("days", 7), 1, 60) : 0;
            const int pay = std::clamp(a_req.value("pay", 60), 10, 2000);
            const int bonus = std::clamp(a_req.value("bonus", 0), 0, 5000);
            const auto desc = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "desc")), 240);
            const auto town = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "town", "Whiterun")), 48);
            const auto skills = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "skills", "General Trade")), 80);
            const auto sJob = ValidSeverJob(Util::JStr(a_req, "severJob"), title, skills);
            const auto sArr = ValidSeverArrangement(Util::JStr(a_req, "severArrangement"), ctype);
            if (title.empty()) return "Enter a job title first.";
            std::string empName = Util::PlayerName() + "'s Enterprise";
            for (const auto& f : Economy::Businesses()) {
                if (Util::JStr(f, "kind") == "yours") { empName = Util::JStr(f, "name", empName); break; }
            }
            std::uint32_t newId = 0;
            {
                std::scoped_lock lock(g_mx);
                Vacancy v;
                v.id = newId = g_nextVacId++;
                v.title = title;
                v.employer = empName;
                v.employerSlug = Slug(empName);
                v.employerKind = "player";
                v.poster = "";
                v.town = town;
                v.contractType = (ctype == "temporary" || ctype == "apprentice" || ctype == "freelance") ? ctype : "permanent";
                v.days = days;
                v.pay = pay;
                v.bonus = bonus;
                v.desc = desc.empty() ? "Looking for dependable help. Apply via the Oculory Jobs Exchange." : desc;
                v.skills = skills;
                v.postedDay = today;
                v.open = true;
                v.severJob = sJob;
                v.severArrangement = sArr;
                g_vacancies.insert(g_vacancies.begin(), std::move(v));
            }
            if (a_req.value("advertise", true)) {
                const std::string msg = std::format("[Hiring] {} seeks {} ({}, {}g/day) in {}. Details & apply: http://skyrim.net/jobs/{}",
                    empName, title, ctype, pay, town, newId);
                WorldChat::PlayerSays(msg, "guild", {}, 0);
            }
            PushBrowser();
            return std::format("Posted vacancy #{} ({}) to Oculory Jobs!", newId, title);
        }

        if (act == "hireapp") {
            const auto vid = a_req.value("id", 0u);
            const auto who = Util::Trim(Util::JStr(a_req, "name"));
            if (who.empty()) return "Pick an applicant to hire.";
            std::string title, sJob, sArr, emp, wTown;
            {
                std::scoped_lock lock(g_mx);
                auto it = std::find_if(g_vacancies.begin(), g_vacancies.end(), [&](const Vacancy& v) { return v.id == vid; });
                if (it == g_vacancies.end() || it->employerKind != "player" || !it->open) return "That vacancy cannot be filled.";
                it->open = false;
                it->filledBy = who;
                it->playerFilled = false;
                it->hiredDay = today;
                it->paidDay = today;
                it->apps.clear();
                title = it->title;
                emp = it->employer;
                wTown = it->town;
                sJob = ValidSeverJob(it->severJob, it->title, it->skills);
                sArr = ValidSeverArrangement(it->severArrangement, it->contractType);
                it->severJob = sJob;
                it->severArrangement = sArr;
            }
            RegisterEmployeeLife(vid, who, emp, wTown, today);
            if (SeverActive()) {
                if (auto* actor = FindActorByName(who)) {
                    if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new SeverHireCb(vid, who, sJob, sArr));
                        vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_Hire",
                            RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor), RE::BSFixedString(sJob), RE::BSFixedString(sArr)), cb);
                    }
                }
            }
            WorldChat::WhisperFromNpc(who, std::format("Glad to be on board as {}! I'll put in the hours.", title));
            PushBrowser();
            return std::format("Hired {} as {}.", who, title);
        }

        if (act == "closevacancy") {
            const auto vid = a_req.value("id", 0u);
            std::string dismissName;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& v : g_vacancies) {
                    if (v.id == vid && v.employerKind == "player" && v.severRetainer && !v.filledBy.empty()) dismissName = v.filledBy;
                }
                g_vacancies.erase(std::remove_if(g_vacancies.begin(), g_vacancies.end(), [&](const Vacancy& v) { return v.id == vid && v.employerKind == "player"; }), g_vacancies.end());
            }
            if (!dismissName.empty() && SeverActive()) {
                if (auto* actor = FindActorByName(dismissName)) {
                    if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
                        vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_Dismiss", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none);
                    }
                }
                PollSeverBridge();
            }
            PushBrowser();
            return "Closed your job listing.";
        }

        // ---- 2.9.4: SeverActions 4.9.6 Enterprise & Steward Controls ----
        if (act == "sever_collect_all" || act == "sever_pay_all_arrears" || act == "sever_collect" ||
            act == "sever_pay_arrears" || act == "dismissretainer" || act == "sever_steward_collect" || act == "sever_comm_remove") {
            if (!SeverActive()) return "SeverActions Enterprises bridge is not active.";
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) return "Papyrus VM unavailable.";
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
            if (act == "sever_collect_all") {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_CollectAll", RE::MakeFunctionArguments(), none);
                Chat::System("Collecting escrow from all SeverActions enterprise retainers.");
                PushBrowser();
                return "Collected escrow from all retainers.";
            }
            if (act == "sever_pay_all_arrears") {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_PayAllArrears", RE::MakeFunctionArguments(), none);
                Chat::System("Settled arrears for all SeverActions enterprise retainers.");
                PushBrowser();
                return "Settled arrears for all retainers.";
            }
            if (act == "sever_steward_collect") {
                const auto hold = Util::Trim(Util::JStr(a_req, "hold"));
                if (!hold.empty()) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new SeverGoldResultCb(hold + " Steward Vault"));
                    vm->DispatchStaticCall("SeverActionsNativeExt2", "Steward_CollectHold", RE::MakeFunctionArguments(RE::BSFixedString(hold)), cb);
                    return std::format("Collecting {} steward vault...", hold);
                }
                const auto who = Util::Trim(Util::JStr(a_req, "name"));
                if (auto* actor = FindActorByName(who)) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new SeverGoldResultCb(who + "'s Steward Vault"));
                    vm->DispatchStaticCall("SeverActionsNativeExt2", "Steward_Collect", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), cb);
                    return std::format("Collecting steward vault from {}...", who);
                }
                return "Could not find that steward.";
            }
            if (act == "sever_comm_remove") {
                const int cid = a_req.value("id", 0);
                if (cid <= 0) return "Invalid commission ID.";
                vm->DispatchStaticCall("SeverActionsNativeExt", "Native_Commission_Remove", RE::MakeFunctionArguments(static_cast<std::int32_t>(cid)), none);
                {
                    std::scoped_lock lock(g_mx);
                    std::erase_if(g_severComms, [&](const SeverCommInfo& c) { return c.id == cid; });
                }
                PushBrowser();
                return std::format("Cleared SeverActions commission #{}.", cid);
            }
            const auto who = Util::Trim(Util::JStr(a_req, "name"));
            auto* actor = FindActorByName(who);
            if (!actor) return std::format("{} is not currently loaded in Skyrim.", who);
            if (act == "sever_collect") {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_Collect", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none);
                Chat::System(std::format("Collected SeverActions escrow from {}.", who));
                return std::format("Collected escrow from {}.", who);
            }
            if (act == "sever_pay_arrears") {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_PayArrears", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none);
                Chat::System(std::format("Paid SeverActions wage arrears to {}.", who));
                return std::format("Paid arrears to {}.", who);
            }
            if (act == "dismissretainer") {
                vm->DispatchStaticCall("SeverActionsNativeExt2", "Venture_Dismiss", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none);
                {
                    std::scoped_lock lock(g_mx);
                    for (auto& v : g_vacancies) {
                        if (v.employerKind == "player" && Util::Lower(v.filledBy) == Util::Lower(who)) {
                            v.severRetainer = false;
                            v.filledBy.clear();
                            v.open = true;
                        }
                    }
                    std::erase_if(g_severRetainers, [&](const SeverRetainerInfo& r) { return Util::Lower(r.name) == Util::Lower(who); });
                    g_severRetainerNames.erase(Util::Lower(who));
                }
                Chat::System(std::format("Amicably dismissed {} from your SeverActions enterprise.", who));
                PollSeverBridge();
                PushBrowser();
                return std::format("Dismissed {} from your enterprise.", who);
            }
        }

        // ---- Craft & Service Orders (Smithing, Alchemy, Enchanting, Spell, Training, Healing, Escort) ----
        if (act == "order") {
            if (!player || !coin) return "Cannot place orders right now.";
            if (player->IsInCombat()) return "Not in the middle of a fight.";
            const auto slug = Util::Lower(Util::JStr(a_req, "slug"));
            const auto formId = a_req.value("form", 0u);
            const int qty = std::clamp(a_req.value("qty", 1), 1, 20);
            const std::string delivery = Util::Lower(Util::JStr(a_req, "delivery", "courier")) == "collect" ? "collect" : "courier";

            ServiceOffer sv;
            bool found = false;
            {
                std::scoped_lock lock(g_mx);
                for (const auto& s : g_services) {
                    if (s.slug == slug) { sv = s; found = true; break; }
                }
            }
            if (!found) return "That service provider is no longer available.";

            // Direct Spell Teaching
            if (sv.category == "spell") {
                auto* sp = formId ? RE::TESForm::LookupByID<RE::SpellItem>(formId) : nullptr;
                if (!sp) return "Choose a spell to learn.";
                const std::string spName = Util::GameText(sp->GetName());
                if (player->HasSpell(sp)) return "You already know " + spName + ".";
                int price = sv.basePrice;
                for (const auto& it : sv.items) if (it.form == formId) { price = it.value; break; }
                if (player->GetGoldAmount() < price) return std::format("You need {} gold (you have {}).", GoldStr(price), GoldStr(player->GetGoldAmount()));
                player->RemoveItem(coin, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                player->AddSpell(sp);
                Economy::Pay({}, sv.provider, price);
                SeverRecordLedger(price, true, "Oculory Jobs", sv.provider, sv.town, "Spell lesson: " + spName);
                Ledger::Count(sv.provider, "deals");
                Ledger::Count("", "deals");
                Ledger::Count(sv.provider, "spells_taught");
                Ledger::Count("", "trained");
                Activity::Note(sv.provider, std::format("taught {} the spell {} for {} gold", Util::PlayerName(), spName, price));
                Chat::System(std::format("Learned {} from {} for {} gold.", spName, sv.provider, GoldStr(price)));
                PushBrowser();
                return std::format("Learned {} from {} for {} gold!", spName, sv.provider, GoldStr(price));
            }

            // Direct Skill Training (opens Skyrim's Training Menu or schedules meet)
            if (sv.category == "training") {
                const auto tr = WorldChat::TraderOf(sv.provider);
                auto* actor = tr.ref ? RE::TESForm::LookupByID<RE::Actor>(tr.ref) : nullptr;
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                if (actor && vm && !actor->IsDead()) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
                    Browser::Close();
                    if (vm->DispatchStaticCall("Game", "ShowTrainingMenu", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), none)) {
                        return std::format("Opening {} training with {}.", sv.skill, sv.provider);
                    }
                }
                return Meetings::Schedule(sv.provider, "outside", "now", true);
            }

            // Temple Healing & Cure Disease
            if (sv.category == "healing") {
                const int price = sv.basePrice;
                if (player->GetGoldAmount() < price) return std::format("You need {} gold for temple healing.", GoldStr(price));
                player->RemoveItem(coin, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                Economy::Pay({}, sv.provider, price);
                SeverRecordLedger(price, true, "Oculory Jobs", sv.provider, sv.town, "Temple healing & cure disease");
                auto* avOwner = player->AsActorValueOwner();
                if (avOwner) {
                    avOwner->RestoreActorValue(RE::ActorValue::kHealth, 9999.0f);
                    avOwner->RestoreActorValue(RE::ActorValue::kStamina, 9999.0f);
                    avOwner->RestoreActorValue(RE::ActorValue::kMagicka, 9999.0f);
                }
                if (auto* mt = player->AsMagicTarget()) {
                    if (auto* effects = mt->GetActiveEffectList()) {
                        for (auto* ae : *effects) {
                            if (ae && ae->spell && ae->spell->GetSpellType() == RE::MagicSystem::SpellType::kDisease) {
                                ae->Dispel(true);
                            }
                        }
                    }
                }
                Chat::System(std::format("{} restored your vigor and cleansed all diseases ({} gold).", sv.provider, GoldStr(price)));
                PushBrowser();
                return std::format("Healed & cleansed by {} for {} gold.", sv.provider, GoldStr(price));
            }

            // Soul-Gem Weapon Recharge (formId == 0 on enchanting service)
            if (sv.category == "enchanting" && formId == 0) {
                const int price = sv.basePrice;
                if (player->GetGoldAmount() < price) return std::format("You need {} gold to recharge your weapons.", GoldStr(price));
                player->RemoveItem(coin, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                Economy::Pay({}, sv.provider, price);
                SeverRecordLedger(price, true, "Oculory Jobs", sv.provider, sv.town, "Soul-gem weapon recharge");
                if (auto* avOwner = player->AsActorValueOwner()) {
                    avOwner->RestoreActorValue(RE::ActorValue::kRightItemCharge, 9999.0f);
                    avOwner->RestoreActorValue(RE::ActorValue::kLeftItemCharge, 9999.0f);
                }
                Chat::System(std::format("{} recharged your equipped enchanted weapons for {} gold.", sv.provider, GoldStr(price)));
                PushBrowser();
                return std::format("Equipped enchanted weapons recharged by {} ({} gold).", sv.provider, GoldStr(price));
            }

            // Sellsword / Escort Contract
            if (sv.category == "escort") {
                const int price = sv.basePrice;
                if (player->GetGoldAmount() < price) return std::format("You need {} gold to retain {}.", GoldStr(price), sv.provider);
                player->RemoveItem(coin, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                Economy::Pay({}, sv.provider, price);
                SeverRecordLedger(price, true, "Oculory Jobs", sv.provider, sv.town, "Escort retainer: " + sv.provider);
                const auto meetMsg = Meetings::Schedule(sv.provider, "outside", "now", true);
                Chat::System(std::format("Retained {} for escort duty ({} gold). {}", sv.provider, GoldStr(price), meetMsg));
                PushBrowser();
                return std::format("Hired {} for {} gold — heading to meet you!", sv.provider, GoldStr(price));
            }

            // Custom Craft / Brew / Enchanting Item Order by Quantity (1..20)
            if (!CraftOrdersEnabled()) return "Custom crafting orders are switched off in the SKSE menu.";
            const CraftItem* chosen = nullptr;
            for (const auto& it : sv.items) if (it.form == formId) { chosen = &it; break; }
            if (!chosen) return "Select an item to order.";
            auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(chosen->form);
            if (!obj) return "That item form is unavailable in this load order.";

            const int unitPrice = std::max(10, static_cast<int>(std::lround(chosen->value * 1.15f)));
            const int courierFee = delivery == "courier" ? std::clamp(12 + qty * 3, 15, 75) : 0;
            const int totalGold = unitPrice * qty + courierFee;
            if (player->GetGoldAmount() < totalGold) {
                return std::format("Order costs {} gold ({} x {}g{}), but you only have {} gold.",
                    GoldStr(totalGold), qty, GoldStr(unitPrice), courierFee ? std::format(" + {}g courier", courierFee) : "", GoldStr(player->GetGoldAmount()));
            }
            player->RemoveItem(coin, totalGold, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            Economy::Pay({}, sv.provider, totalGold);
            SeverRecordLedger(totalGold, true, "Oculory Craft Order", sv.provider, sv.town, std::format("{}x {}", qty, chosen->name));
            Ledger::Count(sv.provider, "deals");
            Ledger::Count("", "deals");
            Ledger::Count("", "craft_ordered");
            Ledger::Count(sv.provider, "craft_showcase");

            // Realistic in-game crafting time: 1.5..8 game hours depending on quantity
            const float craftHours = std::clamp(1.2f + qty * 0.35f, 1.5f, 8.0f);
            CraftOrder ord;
            {
                std::scoped_lock lock(g_mx);
                ord.id = g_nextOrderId++;
                ord.provider = sv.provider;
                ord.business = sv.business;
                ord.businessSlug = sv.businessSlug;
                ord.serviceType = sv.category;
                ord.itemForm = chosen->form;
                ord.itemName = chosen->name;
                ord.qty = qty;
                ord.unitPrice = unitPrice;
                ord.courierFee = courierFee;
                ord.totalGold = totalGold;
                ord.delivery = delivery;
                ord.orderedHour = nowHr;
                ord.readyHour = nowHr + craftHours;
                ord.status = "crafting";
                ord.town = sv.town;
                g_orders.push_back(ord);
                if (g_orders.size() > 80) g_orders.erase(g_orders.begin());
            }
            // 2.9.4: Mirror Collect-in-Person orders into SeverActions CommissionStore so crafters know about them in dialogue too
            if (delivery == "collect" && SeverActive()) {
                if (auto* crafter = FindActorByName(sv.provider)) {
                    if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new SeverCommAddCb(ord.id));
                        vm->DispatchStaticCall("SeverActionsNativeExt", "Native_Commission_Add",
                            RE::MakeFunctionArguments(static_cast<RE::Actor*>(crafter), static_cast<RE::Actor*>(player),
                                static_cast<RE::TESForm*>(obj), static_cast<std::int32_t>(qty),
                                RE::BSFixedString(chosen->name), RE::BSFixedString(sv.provider), RE::BSFixedString(Util::PlayerName()),
                                static_cast<std::int32_t>(totalGold), static_cast<std::int32_t>(totalGold), craftHours / 24.0f),
                            cb);
                    }
                }
            }
            WorldChat::WhisperFromNpc(sv.provider, std::format("Order #{} received: {}x {} ({}g paid). I'll have {} ready in about {:.0f} hours{}.",
                ord.id, qty, chosen->name, GoldStr(totalGold), qty == 1 ? "it" : "them", std::ceil(craftHours),
                delivery == "courier" ? " and send via Oculory Courier straight to your pack" : (" for pickup at " + sv.business)));
            Chat::System(std::format("Ordered {}x {} from {} for {} gold ({}).", qty, chosen->name, sv.provider, GoldStr(totalGold), delivery == "courier" ? "Oculory Delivery" : "Collect in person"));
            PushBrowser();
            return std::format("Ordered {}x {} ({}g) — ready in ~{:.0f}h!", qty, chosen->name, GoldStr(totalGold), std::ceil(craftHours));
        }

        // Collect a ready "collect in person" order (or claim instant pickup)
        if (act == "collect") {
            if (!player) return "Unavailable.";
            const auto oid = a_req.value("id", 0u);
            CraftOrder done;
            {
                std::scoped_lock lock(g_mx);
                auto it = std::find_if(g_orders.begin(), g_orders.end(), [&](const CraftOrder& o) { return o.id == oid; });
                if (it == g_orders.end()) return "Order not found.";
                if (it->status == "crafting" && nowHr < it->readyHour) {
                    return std::format("{} is still crafting your order (~{:.1f}h remaining).", it->provider, it->readyHour - nowHr);
                }
                if (it->status != "ready" && it->status != "crafting") return "That order has already been claimed.";
                it->status = "collected";
                done = *it;
            }
            if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(done.itemForm)) {
                player->AddObjectToContainer(obj, nullptr, done.qty, nullptr);
            }
            if (done.severCommId > 0 && SeverActive()) {
                if (auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton()) {
                    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
                    vm->DispatchStaticCall("SeverActionsNativeExt", "Native_Commission_Remove",
                        RE::MakeFunctionArguments(static_cast<std::int32_t>(done.severCommId)), none);
                }
                PollSeverBridge();
            }
            Chat::System(std::format("Collected {}x {} from {} ({}).", done.qty, done.itemName, done.provider, done.business));
            PushBrowser();
            return std::format("Collected {}x {}!", done.qty, done.itemName);
        }

        // ---- Self-Employed Profile & Client Requests ----
        if (act == "savefreelance") {
            const bool active = a_req.value("active", true);
            const auto title = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "title")), 64);
            const auto cat = Util::Lower(Util::JStr(a_req, "category", "smithing"));
            const int rate = std::clamp(a_req.value("rate", 150), 15, 5000);
            const auto town = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "town", "Whiterun")), 48);
            const auto bio = Util::Utf8Prefix(Util::Trim(Util::JStr(a_req, "bio")), 240);
            if (active && title.empty()) return "Give your self-employed listing a headline first.";
            {
                std::scoped_lock lock(g_mx);
                auto& f = g_freelancers[""];
                f.owner = "";
                f.active = active;
                f.title = title;
                f.category = cat;
                f.rate = rate;
                f.town = town;
                f.bio = bio;
            }
            if (active && a_req.value("advertise", false)) {
                WorldChat::PlayerSays(std::format("[Self-Employed] {} — {} ({}g base rate, {}). Book via Oculory: http://skyrim.net/jobs",
                    title, bio.empty() ? "Accepting orders & contracts." : bio, rate, town), "trade", {}, 0);
            }
            PushBrowser();
            return active ? "Self-employed profile saved and listed!" : "Self-employed listing paused.";
        }

        if (act == "fulfillreq") {
            if (!player || !coin) return "Unavailable.";
            const auto rid = a_req.value("id", 0u);
            ClientRequest cr;
            {
                std::scoped_lock lock(g_mx);
                auto it = std::find_if(g_requests.begin(), g_requests.end(), [&](const ClientRequest& r) { return r.id == rid; });
                if (it == g_requests.end() || it->status != "open") return "That request is no longer open.";
                cr = *it;
            }
            if (cr.itemForm != 0) {
                auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(cr.itemForm);
                if (!obj) return "Required item is not available.";
                const auto inv = player->GetInventory();
                int have = 0;
                if (const auto invIt = inv.find(obj); invIt != inv.end()) have = invIt->second.first;
                if (have < cr.qty) return std::format("You need {}x {} in your inventory (you have {}).", cr.qty, cr.itemName, have);
                player->RemoveItem(obj, cr.qty, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            }
            player->AddObjectToContainer(coin, nullptr, cr.offerGold, nullptr);
            Economy::Pay(cr.client, "", cr.offerGold);
            SeverRecordLedger(cr.offerGold, false, "Oculory Freelance", cr.client, cr.town, cr.title);
            {
                std::scoped_lock lock(g_mx);
                for (auto& r : g_requests) if (r.id == rid) r.status = "completed";
                auto& f = g_freelancers[""];
                ++f.completedJobs;
                f.earnedGold += cr.offerGold;
            }
            WorldChat::WhisperFromNpc(cr.client, std::format("Fine work on {}! Sent {} gold through Oculory.", cr.title, GoldStr(cr.offerGold)));
            Chat::System(std::format("Completed freelance order '{}' for {} (+{} gold).", cr.title, cr.client, GoldStr(cr.offerGold)));
            PushBrowser();
            return std::format("Delivered order for {} (+{} gold)!", cr.client, GoldStr(cr.offerGold));
        }

        if (act == "declinereq") {
            const auto rid = a_req.value("id", 0u);
            {
                std::scoped_lock lock(g_mx);
                for (auto& r : g_requests) if (r.id == rid && r.status == "open") r.status = "declined";
            }
            PushBrowser();
            return "Declined client request.";
        }

        return "Unknown Jobs action.";
    }

    void Tick()
    {
        if (!Enabled()) return;
        const auto now = std::chrono::steady_clock::now();
        if (now - g_lastTick < std::chrono::seconds(8)) return;
        g_lastTick = now;

        EnsureCatalog();
        if (SeverActive() && (g_lastSeverPoll == std::chrono::steady_clock::time_point{} || now - g_lastSeverPoll >= std::chrono::seconds(25))) {
            g_lastSeverPoll = now;
            PollSeverBridge();
        }
        const int today = Today();
        const float nowHr = NowHours();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* coin = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
        bool dirty = false;

        // 1. Check pending crafting/brewing/enchanting orders for completion & Oculory Courier auto-delivery!
        std::vector<CraftOrder> toDeliver, toNotifyReady;
        {
            std::scoped_lock lock(g_mx);
            for (auto& o : g_orders) {
                if (o.status != "crafting" || nowHr < o.readyHour) continue;
                if (o.delivery == "courier") {
                    o.status = "delivered";
                    toDeliver.push_back(o);
                    dirty = true;
                } else {
                    o.status = "ready";
                    toNotifyReady.push_back(o);
                    dirty = true;
                }
            }
        }
        for (const auto& o : toDeliver) {
            if (player) {
                if (auto* obj = RE::TESForm::LookupByID<RE::TESBoundObject>(o.itemForm)) {
                    player->AddObjectToContainer(obj, nullptr, o.qty, nullptr);
                }
            }
            WorldChat::WhisperFromNpc(o.provider, std::format("Your order #{} ({}x {}) is finished and has been delivered to your inventory via Oculory Courier!", o.id, o.qty, o.itemName));
            Chat::System(std::format("Oculory Courier delivered {}x {} from {} ({}).", o.qty, o.itemName, o.provider, o.business));
        }
        for (const auto& o : toNotifyReady) {
            WorldChat::WhisperFromNpc(o.provider, std::format("Your order #{} ({}x {}) is ready for pickup at {}!", o.id, o.qty, o.itemName, o.business));
        }

        // 2. Daily vacancy seeding, employment payroll, autonomous NPC applications & player freelance client requests
        if (today != g_lastSeedDay) {
            g_lastSeedDay = today;
            std::scoped_lock lock(g_mx);
            SeedVacanciesLocked(today);
            dirty = true;
        }

        if (today > g_lastPayrollDay) {
            g_lastPayrollDay = today;
            std::vector<std::tuple<std::string, std::string, std::string, int, bool>> payouts;   // employer, title, town, gold, finished
            std::vector<std::tuple<std::string, std::string, std::string, int>> npcPayroll;      // employee, title, town, gold
            {
                std::scoped_lock lock(g_mx);
                for (auto& v : g_vacancies) {
                    if (v.open || v.completed) continue;
                    if (v.paidDay >= today) continue;
                    const int owedDays = std::clamp(today - v.paidDay, 1, 7);
                    v.paidDay = today;
                    const int elapsed = today - v.hiredDay;
                    bool done = v.days > 0 && elapsed >= v.days;
                    int amount = v.pay * owedDays + (done ? v.bonus : 0);
                    if (done) v.completed = true;
                    if (v.playerFilled) {
                        payouts.emplace_back(v.employer, v.title, v.town, amount, done);
                    } else if (!v.filledBy.empty() && v.employerKind == "player") {
                        // SeverActions manages weekly retainer payroll natively; only run Oculory payroll for non-SeverActions hires
                        if (!v.severRetainer) {
                            Economy::Pay("", v.filledBy, amount);
                            npcPayroll.emplace_back(v.filledBy, v.title, v.town, amount);
                        }
                    } else if (!v.filledBy.empty()) {
                        Economy::Pay(v.poster, v.filledBy, amount);
                    }
                    dirty = true;
                }
            }
            for (const auto& [emp, title, town, gold, done] : payouts) {
                if (player && coin && gold > 0) {
                    player->AddObjectToContainer(coin, nullptr, gold, nullptr);
                    SeverRecordLedger(gold, false, "Oculory Wages", emp, town, std::format("{} ({})", title, emp));
                    Chat::System(done
                        ? std::format("Completed {} contract with {} — paid {} gold (incl. completion bonus)!", title, emp, GoldStr(gold))
                        : std::format("Daily wages from {} ({}): +{} gold.", emp, title, GoldStr(gold)));
                }
            }
            for (const auto& [who, title, town, gold] : npcPayroll) {
                SeverRecordLedger(gold, true, "Oculory Payroll", who, town, std::format("Payroll: {} ({})", who, title));
            }

            // 2.9.9: Post-hire real NPC work tasks, holiday leave, family relationship drift & optional affair events (SkyrimNet)
            struct LifeNote { std::string npc, partner, kind, text; bool scheduleHoliday = false; std::string homeTown; };
            std::vector<LifeNote> lifeNotes;
            const bool allowAffairs = Config::Get("wcRelocCheating") != json(false);
            {
                std::scoped_lock lock(g_mx);
                static constexpr const char* kWorkTasks[] = {
                    "Fulfilled customer forge/stock orders", "Completed town perimeter patrol shift",
                    "Organized guild/shop supply inventory", "Handled courier dispatches and ledger tally",
                    "Prepared wares and tended the counter"
                };
                for (auto& w : g_workforce) {
                    if (today - w.lastTaskDay >= 2) {
                        w.lastTaskDay = today;
                        w.assignedTask = kWorkTasks[g_rng() % std::size(kWorkTasks)];
                        lifeNotes.push_back({ w.npc, "", "work_task", std::format("{} completed work task at {}: {}.", w.npc, w.employer, w.assignedTask), false, "" });
                    }
                    if (w.relocated && !w.family.empty()) {
                        if (today - w.lastHolidayDay >= 10) {
                            w.lastHolidayDay = today;
                            w.lastContactDay = today;
                            w.familyDrift = std::max(0, w.familyDrift - 2);
                            lifeNotes.push_back({ w.npc, w.family.front(), "holiday",
                                std::format("{} was granted holiday leave from {} to visit family ({}) back in {}.", w.npc, w.employer, w.family.front(), w.homeTown), true, w.homeTown });
                        } else if (today - w.lastContactDay >= 4) {
                            w.lastContactDay = today;
                            ++w.familyDrift;
                            if (w.familyDrift >= 3 && !w.driftNoted) {
                                w.driftNoted = true;
                                lifeNotes.push_back({ w.npc, w.family.front(), "family_drift",
                                    std::format("{} has been working far away in {} at {} with little contact home; distance is growing between {} and {}.",
                                        w.npc, w.workTown, w.employer, w.npc, w.family.front()), false, "" });
                            } else if (allowAffairs && w.familyDrift >= 5 && !w.affairNoted && !w.spouseOrLover.empty()) {
                                w.affairNoted = true;
                                lifeNotes.push_back({ w.npc, w.spouseOrLover, "affair",
                                    std::format("After weeks away from {} in {}, whispers say {} has grown romantically close to someone local near {} — straining ties with {}.",
                                        w.homeTown, w.workTown, w.npc, w.employer, w.spouseOrLover), false, "" });
                            }
                        }
                    }
                }
            }
            for (const auto& ln : lifeNotes) {
                Activity::Note(ln.npc, ln.text);
                OcEvents::NoteNamed(ln.npc, ln.kind, ln.text);
                if (!ln.partner.empty()) OcEvents::NoteNamed(ln.partner, ln.kind, ln.text);
                if (ln.scheduleHoliday && !ln.homeTown.empty()) Meetings::Schedule(ln.npc, ln.homeTown, "in 2 hours", false);
            }

            // Autonomous NPC applicants for player's open vacancies + client requests for self-employed player
            const auto people = WorldChat::People();
            std::vector<std::string> npcs;
            for (const auto& p : people) {
                if (!p.value("dead", false) && Util::JStr(p, "group") != "divine") {
                    const auto nm = Util::JStr(p, "name");
                    if (!nm.empty()) npcs.push_back(nm);
                }
            }
            if (!npcs.empty()) {
                std::scoped_lock lock(g_mx);
                for (auto& v : g_vacancies) {
                    if (v.employerKind == "player" && v.open && v.apps.size() < 4 && (g_rng() % 100) < 55) {
                        const auto& cand = npcs[g_rng() % npcs.size()];
                        const auto clow = Util::Lower(cand);
                        bool dup = g_severRetainerNames.contains(clow);   // 2.9.4: skip existing SeverActions retainers
                        for (const auto& a : v.apps) if (Util::Lower(a.name) == clow) dup = true;
                        if (!dup) {
                            v.apps.push_back({ cand, "Saw your listing on Oculory Jobs — ready to start right away.", today });
                            dirty = true;
                        }
                    }
                }
                // Generate an organic client request if the player is actively listed as Self-Employed
                const auto myIt = g_freelancers.find("");
                int openReqs = 0;
                for (const auto& r : g_requests) if (r.status == "open") ++openReqs;
                if (myIt != g_freelancers.end() && myIt->second.active && openReqs < 3 && (g_rng() % 100) < 65) {
                    const auto& client = npcs[g_rng() % npcs.size()];
                    const auto& cat = myIt->second.category;
                    ClientRequest req;
                    req.id = g_nextReqId++;
                    req.client = client;
                    req.town = myIt->second.town.empty() ? "Whiterun" : myIt->second.town;
                    req.category = cat;
                    req.postedDay = today;
                    req.status = "open";
                    if (cat == "smithing" && !g_smithItems.empty()) {
                        const auto& it = g_smithItems[g_rng() % std::min<std::size_t>(g_smithItems.size(), 18)];
                        req.itemForm = it.form;
                        req.itemName = it.name;
                        req.qty = 1 + static_cast<int>(g_rng() % 3);
                        req.offerGold = std::max(myIt->second.rate, static_cast<int>(it.value * req.qty * 1.35f));
                        req.title = std::format("Forge {}x {}", req.qty, it.name);
                    } else if (cat == "alchemy" && !g_alchItems.empty()) {
                        const auto& it = g_alchItems[g_rng() % std::min<std::size_t>(g_alchItems.size(), 18)];
                        req.itemForm = it.form;
                        req.itemName = it.name;
                        req.qty = 2 + static_cast<int>(g_rng() % 4);
                        req.offerGold = std::max(myIt->second.rate, static_cast<int>(it.value * req.qty * 1.35f));
                        req.title = std::format("Brew {}x {}", req.qty, it.name);
                    } else {
                        req.qty = 1;
                        req.offerGold = std::max(80, myIt->second.rate + static_cast<int>(g_rng() % 120));
                        req.title = std::format("Freelance {} commission", cat);
                    }
                    g_requests.push_back(std::move(req));
                    dirty = true;
                }
            }
        }

        if (dirty) PushBrowser();
    }

    std::optional<json> PickRecruitVacancy()
    {
        if (!Enabled()) return std::nullopt;
        EnsureCatalog();
        const int today = Today();
        std::scoped_lock lock(g_mx);
        if (g_vacancies.empty()) SeedVacanciesLocked(today);
        std::vector<const Vacancy*> open;
        for (const auto& v : g_vacancies) {
            if (v.open && v.employerKind != "player" && !v.poster.empty()) open.push_back(&v);
        }
        if (open.empty()) return std::nullopt;
        const auto* v = open[g_rng() % open.size()];
        return VacancyJson(*v, today);
    }

    json Save()
    {
        std::scoped_lock lock(g_mx);
        json vacs = json::array();
        for (const auto& v : g_vacancies) {
            json apps = json::array();
            for (const auto& a : v.apps) apps.push_back({ { "n", a.name }, { "m", a.note }, { "d", a.day } });
            vacs.push_back({ { "id", v.id }, { "t", v.title }, { "e", v.employer }, { "es", v.employerSlug }, { "ek", v.employerKind },
                { "p", v.poster }, { "tw", v.town }, { "ct", v.contractType }, { "days", v.days }, { "pay", v.pay }, { "bon", v.bonus },
                { "desc", v.desc }, { "sk", v.skills }, { "pd", v.postedDay }, { "op", v.open }, { "cmp", v.completed },
                { "fb", v.filledBy }, { "pf", v.playerFilled }, { "hd", v.hiredDay }, { "paid", v.paidDay },
                { "sj", v.severJob }, { "sa", v.severArrangement }, { "sr", v.severRetainer }, { "apps", apps } });
        }
        json ords = json::array();
        for (const auto& o : g_orders) {
            ords.push_back({ { "id", o.id }, { "pr", o.provider }, { "b", o.business }, { "bs", o.businessSlug }, { "st", o.serviceType },
                { "f", o.itemForm }, { "in", o.itemName }, { "q", o.qty }, { "up", o.unitPrice }, { "cf", o.courierFee }, { "tg", o.totalGold },
                { "dl", o.delivery }, { "oh", o.orderedHour }, { "rh", o.readyHour }, { "s", o.status }, { "tw", o.town }, { "nt", o.notes },
                { "sc", o.severCommId } });
        }
        json fl = json::array();
        for (const auto& [k, f] : g_freelancers) {
            fl.push_back({ { "k", k }, { "o", f.owner }, { "a", f.active }, { "t", f.title }, { "c", f.category },
                { "r", f.rate }, { "tw", f.town }, { "b", f.bio }, { "cj", f.completedJobs }, { "eg", f.earnedGold } });
        }
        json rqs = json::array();
        for (const auto& r : g_requests) {
            rqs.push_back({ { "id", r.id }, { "cl", r.client }, { "tw", r.town }, { "t", r.title }, { "c", r.category },
                { "f", r.itemForm }, { "in", r.itemName }, { "q", r.qty }, { "g", r.offerGold }, { "pd", r.postedDay }, { "s", r.status } });
        }
        json wf = json::array();
        for (const auto& w : g_workforce) {
            wf.push_back({ { "vid", w.vacancyId }, { "npc", w.npc }, { "emp", w.employer }, { "wt", w.workTown }, { "ht", w.homeTown },
                { "rel", w.relocated }, { "fam", w.family }, { "sp", w.spouseOrLover }, { "tsk", w.assignedTask },
                { "hd", w.hiredDay }, { "td", w.lastTaskDay }, { "hl", w.lastHolidayDay }, { "cd", w.lastContactDay },
                { "dr", w.familyDrift }, { "dn", w.driftNoted }, { "an", w.affairNoted } });
        }
        return { { "nv", g_nextVacId }, { "no", g_nextOrderId }, { "nr", g_nextReqId }, { "ni", g_nextInterviewId },
            { "v", vacs }, { "o", ords }, { "f", fl }, { "r", rqs }, { "wf", wf } };
    }

    void Load(const json& a_j, SKSE::SerializationInterface* a_intfc)
    {
        std::scoped_lock lock(g_mx);
        g_vacancies.clear();
        g_orders.clear();
        g_freelancers.clear();
        g_requests.clear();
        g_interviews.clear();
        g_coverDrafts.clear();
        g_coverPending.clear();
        g_workforce.clear();
        g_lastSeedDay = -999;
        g_lastPayrollDay = -999;
        if (!a_j.is_object()) return;
        g_nextVacId = std::max(1u, a_j.value("nv", 1u));
        g_nextOrderId = std::max(1u, a_j.value("no", 1u));
        g_nextReqId = std::max(1u, a_j.value("nr", 1u));
        g_nextInterviewId = std::max(1u, a_j.value("ni", 1u));

        const auto resolveForm = [&](RE::FormID raw) -> RE::FormID {
            if (!raw || !a_intfc) return raw;
            RE::FormID resolved = 0;
            return a_intfc->ResolveFormID(raw, resolved) ? resolved : 0;
        };

        if (a_j.contains("v") && a_j["v"].is_array()) {
            for (const auto& x : a_j["v"]) {
                Vacancy v;
                v.id = x.value("id", g_nextVacId++);
                v.title = Util::JStr(x, "t");
                v.employer = Util::JStr(x, "e");
                v.employerSlug = Util::JStr(x, "es");
                v.employerKind = Util::JStr(x, "ek", "business");
                v.poster = Util::JStr(x, "p");
                v.town = Util::JStr(x, "tw");
                v.contractType = Util::JStr(x, "ct", "permanent");
                v.days = x.value("days", 0);
                v.pay = x.value("pay", 50);
                v.bonus = x.value("bon", 0);
                v.desc = Util::JStr(x, "desc");
                v.skills = Util::JStr(x, "sk");
                v.postedDay = x.value("pd", 0);
                v.open = x.value("op", true);
                v.completed = x.value("cmp", false);
                v.filledBy = Util::JStr(x, "fb");
                v.playerFilled = x.value("pf", false);
                v.hiredDay = x.value("hd", 0);
                v.paidDay = x.value("paid", 0);
                v.severJob = Util::JStr(x, "sj");
                v.severArrangement = Util::JStr(x, "sa");
                v.severRetainer = x.value("sr", false);
                if (x.contains("apps") && x["apps"].is_array()) {
                    for (const auto& a : x["apps"]) v.apps.push_back({ Util::JStr(a, "n"), Util::JStr(a, "m"), a.value("d", 0) });
                }
                g_vacancies.push_back(std::move(v));
            }
        }
        if (a_j.contains("o") && a_j["o"].is_array()) {
            for (const auto& x : a_j["o"]) {
                CraftOrder o;
                o.id = x.value("id", g_nextOrderId++);
                o.provider = Util::JStr(x, "pr");
                o.business = Util::JStr(x, "b");
                o.businessSlug = Util::JStr(x, "bs");
                o.serviceType = Util::JStr(x, "st");
                o.itemForm = resolveForm(x.value("f", 0u));
                o.itemName = Util::JStr(x, "in");
                o.qty = x.value("q", 1);
                o.unitPrice = x.value("up", 50);
                o.courierFee = x.value("cf", 0);
                o.totalGold = x.value("tg", 50);
                o.delivery = Util::JStr(x, "dl", "courier");
                o.orderedHour = x.value("oh", 0.0f);
                o.readyHour = x.value("rh", 0.0f);
                o.status = Util::JStr(x, "s", "crafting");
                o.town = Util::JStr(x, "tw");
                o.notes = Util::JStr(x, "nt");
                o.severCommId = x.value("sc", 0);
                g_orders.push_back(std::move(o));
            }
        }
        if (a_j.contains("f") && a_j["f"].is_array()) {
            for (const auto& x : a_j["f"]) {
                SelfEmployed f;
                const auto k = Util::JStr(x, "k");
                f.owner = Util::JStr(x, "o");
                f.active = x.value("a", false);
                f.title = Util::JStr(x, "t");
                f.category = Util::JStr(x, "c", "smithing");
                f.rate = x.value("r", 150);
                f.town = Util::JStr(x, "tw");
                f.bio = Util::JStr(x, "b");
                f.completedJobs = x.value("cj", 0);
                f.earnedGold = x.value("eg", 0);
                g_freelancers[k] = std::move(f);
            }
        }
        if (a_j.contains("r") && a_j["r"].is_array()) {
            for (const auto& x : a_j["r"]) {
                ClientRequest r;
                r.id = x.value("id", g_nextReqId++);
                r.client = Util::JStr(x, "cl");
                r.town = Util::JStr(x, "tw");
                r.title = Util::JStr(x, "t");
                r.category = Util::JStr(x, "c");
                r.itemForm = resolveForm(x.value("f", 0u));
                r.itemName = Util::JStr(x, "in");
                r.qty = x.value("q", 1);
                r.offerGold = x.value("g", 150);
                r.postedDay = x.value("pd", 0);
                r.status = Util::JStr(x, "s", "open");
                g_requests.push_back(std::move(r));
            }
        }
        if (a_j.contains("wf") && a_j["wf"].is_array()) {
            for (const auto& x : a_j["wf"]) {
                EmployeeLife w;
                w.vacancyId = x.value("vid", 0u);
                w.npc = Util::JStr(x, "npc");
                w.employer = Util::JStr(x, "emp");
                w.workTown = Util::JStr(x, "wt");
                w.homeTown = Util::JStr(x, "ht");
                w.relocated = x.value("rel", false);
                w.family = x.value("fam", std::vector<std::string>{});
                w.spouseOrLover = Util::JStr(x, "sp");
                w.assignedTask = Util::JStr(x, "tsk");
                w.hiredDay = x.value("hd", 0);
                w.lastTaskDay = x.value("td", 0);
                w.lastHolidayDay = x.value("hl", 0);
                w.lastContactDay = x.value("cd", 0);
                w.familyDrift = x.value("dr", 0);
                w.driftNoted = x.value("dn", false);
                w.affairNoted = x.value("an", false);
                if (!w.npc.empty()) g_workforce.push_back(std::move(w));
            }
        }
    }

    void Clear()
    {
        std::scoped_lock lock(g_mx);
        g_vacancies.clear();
        g_orders.clear();
        g_freelancers.clear();
        g_requests.clear();
        g_interviews.clear();
        g_coverDrafts.clear();
        g_coverPending.clear();
        g_workforce.clear();
        g_nextVacId = 1;
        g_nextOrderId = 1;
        g_nextReqId = 1;
        g_nextInterviewId = 1;
        g_catalogBuilt = false;
        g_services.clear();
        g_smithItems.clear();
        g_alchItems.clear();
        g_enchItems.clear();
        g_lastSeedDay = -999;
        g_lastPayrollDay = -999;
        g_lastSeverPoll = {};
        g_severRetainers.clear();
        g_severRetainerNames.clear();
        g_severComms.clear();
        g_severStagingRetainers.clear();
        g_severStagingComms.clear();
        g_severCommPendingFields.clear();
    }
}
