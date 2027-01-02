#include "Oculory.h"
#include "PublicAPI.h"

// SNC:SMF-API: SKSE Menu Framework (Nexus 120352) draws Dear ImGui menus for SKSE plugins through its own DLL; the
// vendored header (include/smf/SKSEMenuFramework.h) finds SKSEMenuFramework.dll's exports at run time, so without that
// mod nothing here runs and Oculory works as before. The section is "Oculory" in its menu (its own hotkey opens it).
// Every change is saved at once to Oculory_Settings.json (see Config); the box's own look stays on its gear page.

#define _SILENCE_CXX17_CODECVT_HEADER_DEPRECATION_WARNING
#include "SKSEMenuFramework.h"

namespace
{
    using namespace ImGuiMCP;

    std::atomic_int g_capturing{ 0 };   // the next key pressed becomes: 1 the open key, 2 Oculory's own key (2.0.0)

    // DirectInput scan codes, as the game's keyboard events carry them.
    std::string KeyLabel(std::uint32_t a_code)
    {
        static const std::unordered_map<std::uint32_t, const char*> kNames = {
            { 1, "Escape" }, { 2, "1" }, { 3, "2" }, { 4, "3" }, { 5, "4" }, { 6, "5" }, { 7, "6" }, { 8, "7" }, { 9, "8" },
            { 10, "9" }, { 11, "0" }, { 12, "-" }, { 13, "=" }, { 14, "Backspace" }, { 15, "Tab" }, { 16, "Q" }, { 17, "W" },
            { 18, "E" }, { 19, "R" }, { 20, "T" }, { 21, "Y" }, { 22, "U" }, { 23, "I" }, { 24, "O" }, { 25, "P" }, { 26, "[" },
            { 27, "]" }, { 28, "Enter" }, { 29, "Left Ctrl" }, { 30, "A" }, { 31, "S" }, { 32, "D" }, { 33, "F" }, { 34, "G" },
            { 35, "H" }, { 36, "J" }, { 37, "K" }, { 38, "L" }, { 39, ";" }, { 40, "'" }, { 41, "`" }, { 42, "Left Shift" },
            { 43, "\\" }, { 44, "Z" }, { 45, "X" }, { 46, "C" }, { 47, "V" }, { 48, "B" }, { 49, "N" }, { 50, "M" }, { 51, "," },
            { 52, "." }, { 53, "/" }, { 54, "Right Shift" }, { 55, "Num *" }, { 56, "Left Alt" }, { 57, "Space" },
            { 58, "Caps Lock" }, { 59, "F1" }, { 60, "F2" }, { 61, "F3" }, { 62, "F4" }, { 63, "F5" }, { 64, "F6" }, { 65, "F7" },
            { 66, "F8" }, { 67, "F9" }, { 68, "F10" }, { 69, "Num Lock" }, { 70, "Scroll Lock" }, { 71, "Num 7" },
            { 72, "Num 8" }, { 73, "Num 9" }, { 74, "Num -" }, { 75, "Num 4" }, { 76, "Num 5" }, { 77, "Num 6" }, { 78, "Num +" },
            { 79, "Num 1" }, { 80, "Num 2" }, { 81, "Num 3" }, { 82, "Num 0" }, { 83, "Num ." }, { 87, "F11" }, { 88, "F12" },
            { 156, "Num Enter" }, { 157, "Right Ctrl" }, { 181, "Num /" }, { 183, "Print Screen" }, { 184, "Right Alt" },
            { 197, "Pause" }, { 199, "Home" }, { 200, "Up" }, { 201, "Page Up" }, { 203, "Left" }, { 205, "Right" },
            { 207, "End" }, { 208, "Down" }, { 209, "Page Down" }, { 210, "Insert" }, { 211, "Delete" },
        };
        const auto it = kNames.find(a_code);
        return it != kNames.end() ? it->second : std::format("key {}", a_code);
    }

    void Hear(const std::string& key)   // whatever goes by a setting hears that it changed
    {
        if (key == "worldChat" || key.starts_with("wc") || key.starts_with("cm") || key.starts_with("dc") || key.starts_with("sbFriendShow") || key == "ptSeeInvites" || key == "lgNews" || key == "qsNotices" || key == "popFriend" || key == "popParty" || key == "noticeBadges") WorldChat::OnSetting(key);
        if (key == "ecOn" || key == "dlOn" || key == "lgOn") WorldChat::OnSetting("wcAware");   // what NPCs are told of it
        if (key == "ecOn" || key == "ecNsfw" || key == "ecCourtesans" || key == "wcNsfw") Economy::LookAgain();   // 2.3.0
        if (key == "historyLines") {   // 2.3.0: the box follows (and its gear page shows it)
            Chat::Trim();
            WorldChat::PushPage();
        }
        if (key == "nrEnabled") Neural::OnSetting();   // 2.0.8
        if (key == "typeOnly") Util::RunOnGameThread([] { Typing::OnSetting(); });   // 2.6.3
        if (key.starts_with("media")) UIState::PushMediaPrefs();   // 2.8.4
        if (key.starts_with("snEvent")) SkyNet::SyncEventTriggers();   // 2.8.4
    }
    void Save(const char* a_key, const json& a_value)
    {
        Config::Set(a_key, a_value);
        Hear(a_key);
    }

    // What the pointer rests on is explained in the help box at the foot of the page (2.0.2), as a mod configuration
    // menu does, instead of in tooltips that covered the settings below them.
    // A tab that is one list (the roster, each NPC's pictures) has no help pane: there it is a tooltip.
    std::string g_help, g_helpTitle, g_helpWarn;   // g_helpWarn: a warning, shown in yellow above the help
    bool g_tabHelp = true;
    void Tip(const char* a_text)
    {
        if (!a_text || !*a_text || !IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) return;
        if (g_tabHelp) {
            g_help = a_text;
            g_helpTitle.clear();
            g_helpWarn.clear();
        } else if (BeginTooltip()) {
            PushTextWrapPos(GetFontSize() * 30.0f);
            TextUnformatted(a_text);
            PopTextWrapPos();
            EndTooltip();
        }
    }

    // What NPCs could take a selfie with around you, and the selfie tools' notes (SelfieTools, Retake all)
    std::mutex g_aroundMx;
    std::vector<Selfies::Found> g_around;
    std::string g_aroundNote, g_takeNote;

    // 2.1.1: a picture's tooltip, wrapped to about a quarter of the screen (one long line before, half the screen wide)
    void WrapTip(const std::string& a_text)
    {
        if (!BeginTooltip()) return;
        PushTextWrapPos(std::max(GetFontSize() * 18.0f, GetMainViewport()->Size.x * 0.23f));
        TextUnformatted(a_text.c_str());
        PopTextWrapPos();
        EndTooltip();
    }

    ImVec4 HexColor(const std::string& a_hex)
    {
        unsigned v = 0xC9A84C;
        if (a_hex.size() == 7 && a_hex[0] == '#') v = static_cast<unsigned>(std::strtoul(a_hex.c_str() + 1, nullptr, 16));
        return ImVec4(((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f, 1.0f);
    }
    // The flare tiers' colours in the menu, as the box shows their glow.
    ImVec4 FlareColor(int a_tier)
    {
        static constexpr const char* kColors[] = { "#9a927e", "#e8b36a", "#d9a94e", "#7fd0ff", "#a9b8ff", "#ffd75e", "#5fe0ff", "#ff7a5a",
            "#ff9ae0", "#fff1b8", "#c9a0ff" };
        return HexColor(kColors[std::clamp(a_tier, 0, 10)]);
    }

    // The picture viewers (2.0.0): an opaque frame on a dimmed menu, the words in full white. 1.17.0 drew them with the
    // menu's see-through popup colour and the description in the faded "disabled" grey, hard to read over the list.
    struct Viewer
    {
        Viewer()
        {
            PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.06f, 0.06f, 0.07f, 1.0f));
            PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.72f));
            PushStyleColor(ImGuiCol_Border, ImVec4(0.55f, 0.48f, 0.34f, 1.0f));
            SetNextWindowBgAlpha(1.0f);
        }
        ~Viewer() { PopStyleColor(3); }
        static void Words(const std::string& a_text, float a_width)
        {
            PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.94f, 0.91f, 1.0f));
            PushTextWrapPos(GetCursorPosX() + a_width);
            TextUnformatted(a_text.c_str());
            PopTextWrapPos();
            PopStyleColor();
        }
    };

    // 2.0.4: pictures in rows that wrap at the width there is: a_n cells of a_cell wide each. Begin, then Next before each.
    struct Grid
    {
        float cell, avail, x0;
        int perRow, col = 0;
        explicit Grid(float a_cell) : cell(a_cell), avail(GetContentRegionAvail().x), x0(GetCursorPosX())
        {
            const float gap = GetStyle()->ItemSpacing.x;
            perRow = std::max(1, static_cast<int>((avail + gap) / (cell + gap)));
        }
        void Next()
        {
            if (col > 0) SameLine(x0 + static_cast<float>(col) * (cell + GetStyle()->ItemSpacing.x));
            if (++col >= perRow) col = 0;
        }
    };
    // Text cut to a width, with an ellipsis.
    std::string FitText(const std::string& a_text, float a_width)
    {
        if (CalcTextSize(a_text.c_str()).x <= a_width) return a_text;
        std::string t = a_text;
        while (!t.empty() && CalcTextSize((t + "...").c_str()).x > a_width) {
            t.pop_back();
            while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();   // whole UTF-8 letters
            if (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0xC0) t.pop_back();
        }
        return t + "...";
    }
    // A picture's preview size: larger on big screens (the font grows with the screen), at least 224 px.
    float PreviewSize() { return std::max(224.0f, GetFontSize() * 13.0f); }

    // Each NPC's meme pictures: pick someone, see the pictures with their descriptions, delete one or have them all
    // taken again.
    void PictureChecker()
    {
        static std::string who;
        const auto all = Pictures::All();
        if (all.empty()) {
            TextDisabled("No pictures yet. They are taken of people of the channel near you, one at a time.");
            return;
        }
        if (!TreeNode("Pictures of each NPC###wcPicChecker")) return;
        std::size_t count = 0;
        for (const auto& [name, pics] : all) count += pics.size();
        TextDisabled("%zu pictures of %zu people, in Data/%s/Oculory/pictures (under MO2: overwrite).", count, all.size(), Hosts::UsePrisma() ? "PrismaUI/views" : "Magelight");
        const auto* chosen = &all.front();
        for (const auto& row : all) {
            if (row.first == who) chosen = &row;
        }
        who = chosen->first;   // (1.11.0 set this after the list, so a pick in it never stuck)
        const auto preview = chosen->first + " (" + std::to_string(chosen->second.size()) + ")";
        SetNextItemWidth(260.0f);
        if (BeginCombo("Whose###wcPicWho", preview.c_str())) {
            for (const auto& row : all) {
                const auto label = row.first + " (" + std::to_string(row.second.size()) + ")###wcPicWho_" + row.first;
                if (Selectable(label.c_str(), &row == chosen)) {
                    who = row.first;
                    chosen = &row;
                }
            }
            EndCombo();
        }
        SameLine();
        if (Button("Take theirs again###wcPicRetake")) {
            Pictures::ForgetPerson(who);
            TreePop();
            return;
        }
        // Previews at 224 px; a click opens the picture itself at full size (640 px, less on a short screen).
        static std::string viewFile, viewDescription;
        bool openView = false;
        const float size = PreviewSize();
        Grid grid(size);
        std::string removeId;
        for (const auto& p : chosen->second) {
            PushID(p.id.c_str());
            grid.Next();
            BeginGroup();
            const auto path = Pictures::PathOf(p.file);
            const auto tex = path.empty() ? ImTextureID{} : SKSEMenuFramework::LoadTexture(path, { size, size });
            if (tex) Image(tex, ImVec2(size, size));
            else Button(path.empty() ? "missing" : "no preview", ImVec2(size, size));
            if (tex && IsItemClicked()) {
                viewFile = p.file;
                viewDescription = p.description;
                openView = true;
            }
            if (IsItemHovered()) WrapTip(p.description + "\n" + p.file + "\n(click for full size)");
            if (SmallButton("Delete")) removeId = p.id;
            SameLine();
            TextDisabled("%s", FitText(p.id, size * 0.6f).c_str());
            EndGroup();
            PopID();
        }
        if (!removeId.empty()) {
            for (const auto& p : chosen->second) {
                if (p.id == removeId) {
                    SKSEMenuFramework::DisposeTexture(Pictures::PathOf(p.file));
                    if (const auto full = Pictures::FullOf(p.file); !full.empty()) SKSEMenuFramework::DisposeTexture(full);
                    if (p.file == viewFile) viewFile.clear();
                }
            }
            Pictures::Remove(who, removeId);
        }
        if (openView) OpenPopup("Picture###wcPicView");
        bool viewing = true;
        Viewer frame;
        if (BeginPopupModal("Picture###wcPicView", &viewing, ImGuiWindowFlags_AlwaysAutoResize)) {
            const float side = std::min(640.0f, std::max(256.0f, GetMainViewport()->Size.y * 0.75f));
            const auto full = viewFile.empty() ? std::string{} : Pictures::FullOf(viewFile);
            auto tex = full.empty() ? ImTextureID{} : SKSEMenuFramework::LoadTexture(full, { side, side });
            if (!tex && !viewFile.empty()) {   // the preview, larger, if the JPEG does not load
                const auto thumb = Pictures::PathOf(viewFile);
                if (!thumb.empty()) tex = SKSEMenuFramework::LoadTexture(thumb, { side, side });
            }
            if (tex) {
                Image(tex, ImVec2(side, side));
                if (IsItemClicked()) CloseCurrentPopup();
            } else {
                TextDisabled("The picture is gone from the folder.");
            }
            Viewer::Words(viewDescription, side);
            if (Button("Close###wcPicViewClose")) CloseCurrentPopup();
            EndPopup();
        }
        TreePop();
    }

    // 2.1.3: the memes NPCs posted, as they posted them (pictures/posted): newest first, the ones not checked yet first
    // shown. Check them, take one out of the library, or have the NPC's own picture deleted so it is not posted again.
    void PostedLibrary()
    {
        static int show = 0;   // 0 not checked yet, 1 all
        const auto list = Pictures::PostedList();
        std::size_t unchecked = 0;
        for (const auto& p : list) unchecked += p.checked ? 0 : 1;
        const auto title = std::format("Posted memes ({}, {} not checked)###wcPostedLib", list.size(), unchecked);
        if (!TreeNode(title.c_str())) return;
        if (list.empty()) {
            TextDisabled("None yet. Each meme picture an NPC posts in World chat is kept here, in pictures/posted.");
            TreePop();
            return;
        }
        TextDisabled("Each meme picture an NPC posted in World chat, kept in Data/%s/Oculory/pictures/posted (under MO2: overwrite); it stays when their own picture is deleted or taken again.",
            Hosts::UsePrisma() ? "PrismaUI/views" : "Magelight");
        RadioButton("Not checked yet###wcPostedShow0", &show, 0);
        SameLine();
        RadioButton("All###wcPostedShow1", &show, 1);
        SameLine();
        BeginDisabled(unchecked == 0);
        if (Button("Mark all as checked###wcPostedAll")) Pictures::PostedCheck({}, true);
        EndDisabled();
        static std::string viewFile, viewText;
        bool openView = false;
        const float size = PreviewSize();
        Grid grid(size);
        std::string removeFile, dropWho, dropId;
        int shown = 0;
        for (const auto& p : list) {
            if (show == 0 && p.checked) continue;
            ++shown;
            PushID(p.file.c_str());
            grid.Next();
            BeginGroup();
            const auto path = Pictures::PathOf(p.file);
            const auto tex = path.empty() ? ImTextureID{} : SKSEMenuFramework::LoadTexture(path, { size, size });
            if (tex) Image(tex, ImVec2(size, size));
            else Button(path.empty() ? "missing" : "no preview", ImVec2(size, size));
            const auto text = std::format("{} posted it in #{} on day {} ({})", p.who, p.post, p.day, p.id) + (p.cap.empty() ? std::string{} : "\nOn it: " + p.cap) +
                              (p.text.empty() ? std::string{} : "\n\n" + p.text) + (p.sourceKept ? std::string{} : "\n\nTheir own picture has been deleted or taken again since.");
            if (tex && IsItemClicked()) {
                viewFile = p.file;
                viewText = text;
                openView = true;
            }
            if (IsItemHovered()) WrapTip(text + "\n\n(click for full size)");
            bool checked = p.checked;
            if (Checkbox("Checked", &checked)) Pictures::PostedCheck(p.file, checked);
            SameLine();
            if (SmallButton("Remove")) removeFile = p.file;
            if (IsItemHovered()) WrapTip("Takes this copy out of the library. Their own picture stays.");
            if (p.sourceKept) {
                SameLine();
                if (SmallButton("Not again")) dropWho = p.who, dropId = p.id;
                if (IsItemHovered()) WrapTip(std::format("Deletes {}'s own picture '{}', so it is not posted again; another is taken in its place later. This copy stays.", p.who, p.id));
            }
            TextDisabled("%s", FitText(std::format("#{} {}", p.post, p.who), size).c_str());
            EndGroup();
            PopID();
        }
        if (!shown) TextDisabled("All checked.");
        if (!removeFile.empty()) {
            SKSEMenuFramework::DisposeTexture(Pictures::PathOf(removeFile));
            if (const auto full = Pictures::FullOf(removeFile); !full.empty()) SKSEMenuFramework::DisposeTexture(full);
            if (removeFile == viewFile) viewFile.clear();
            Pictures::PostedRemove(removeFile);
        }
        if (!dropWho.empty()) Pictures::Remove(dropWho, dropId);
        if (openView) OpenPopup("Posted meme###wcPostedView");
        bool viewing = true;
        Viewer frame;
        if (BeginPopupModal("Posted meme###wcPostedView", &viewing, ImGuiWindowFlags_AlwaysAutoResize)) {
            const float side = std::min(640.0f, std::max(256.0f, GetMainViewport()->Size.y * 0.75f));
            const auto full = viewFile.empty() ? std::string{} : Pictures::FullOf(viewFile);
            auto tex = full.empty() ? ImTextureID{} : SKSEMenuFramework::LoadTexture(full, { side, side });
            if (!tex && !viewFile.empty()) {
                if (const auto thumb = Pictures::PathOf(viewFile); !thumb.empty()) tex = SKSEMenuFramework::LoadTexture(thumb, { side, side });
            }
            if (tex) {
                Image(tex, ImVec2(side, side));
                if (IsItemClicked()) CloseCurrentPopup();
            } else {
                TextDisabled("The picture is gone from the folder.");
            }
            Viewer::Words(viewText, side);
            if (Button("Close###wcPostedViewClose")) CloseCurrentPopup();
            EndPopup();
        }
        TreePop();
    }

    // Each NPC's selfies and eye pictures (1.15.0): pick someone, see them with what they are of, delete any.
    void SelfieChecker()
    {
        static std::string who;
        static int show = 0;   // 0 selfies, 1 eye pictures, 2 both
        const auto all = Eyes::List();
        if (all.empty()) {
            TextDisabled("No selfies or eye pictures yet.");
            return;
        }
        if (!TreeNode("Selfies and eye pictures of each NPC###wcSelfieChecker")) return;
        std::size_t selfies = 0, eyes = 0;
        for (const auto& [name, list] : all) {
            for (const auto& e : list) (e.selfie ? selfies : eyes) += 1;
        }
        TextDisabled("%zu selfies and photos (NSFW ones in its nsfw folder) and %zu eye pictures of %zu people, in Data/%s/Oculory/pictures (under MO2: overwrite).", selfies, eyes, all.size(), Hosts::UsePrisma() ? "PrismaUI/views" : "Magelight");
        const auto* chosen = &all.front();
        for (const auto& row : all) {
            if (row.first == who) chosen = &row;
        }
        who = chosen->first;
        const auto label = [](const std::pair<std::string, std::vector<Eyes::Entry>>& a_row) {
            std::size_t s = 0, e = 0;
            for (const auto& x : a_row.second) (x.selfie ? s : e) += 1;
            return a_row.first + " (" + std::to_string(s) + " selfie" + (s == 1 ? "" : "s") + ", " + std::to_string(e) + " eye)";
        };
        SetNextItemWidth(300.0f);
        if (BeginCombo("Whose###wcSelfieWho", label(*chosen).c_str())) {
            for (const auto& row : all) {
                if (Selectable((label(row) + "###wcSelfieWho_" + row.first).c_str(), &row == chosen)) {
                    who = row.first;
                    chosen = &row;
                }
            }
            EndCombo();
        }
        SameLine();
        RadioButton("Selfies###wcSelfieShow0", &show, 0);
        SameLine();
        RadioButton("Eye pictures###wcSelfieShow1", &show, 1);
        SameLine();
        RadioButton("Both###wcSelfieShow2", &show, 2);
        // 2.1.1: Retake all: this NPC's selfies and photos deleted, and as many taken again (Selfies::Retake)
        static std::string retakeWho, retakeNote;
        std::size_t theirs = 0;
        for (const auto& e : chosen->second) theirs += e.selfie ? 1 : 0;
        SameLine();
        BeginDisabled(theirs == 0);
        if (Button("Retake all###wcSelfieRetake")) {
            retakeWho = who;
            OpenPopup("Retake all###wcSelfieRetakeAsk");
        }
        EndDisabled();
        if (IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) WrapTip("Deletes this NPC's selfies and photos, and they take as many new ones: at once if they are free near you, else the next time they are, before anyone else (any subject, even ones they had).");
        if (BeginPopupModal("Retake all###wcSelfieRetakeAsk", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            Text("Delete %s's %zu selfie(s) and photo(s) and take them again?", retakeWho.c_str(), theirs);
            TextDisabled("The files are deleted; this cannot be undone.");
            if (Button("Retake all###wcSelfieRetakeYes")) {
                const auto row = std::find_if(all.begin(), all.end(), [&](const auto& r) { return r.first == retakeWho; });
                int count = 0;
                if (row != all.end()) {
                    for (const auto& e : row->second) {
                        if (!e.selfie) continue;
                        SKSEMenuFramework::DisposeTexture(Pictures::PathOf(e.file));
                        if (const auto full = Pictures::FullOf(e.file); !full.empty()) SKSEMenuFramework::DisposeTexture(full);
                        Eyes::Remove(retakeWho, e.file);
                        ++count;
                    }
                }
                const auto name = retakeWho;
                retakeNote = std::format("{}'s {} selfie(s) deleted.", name, count);
                Util::RunOnGameThread([name, count]() {
                    const auto note = Selfies::Retake(name, count, WorldChat::Wanted());
                    std::scoped_lock lock(g_aroundMx);
                    g_takeNote = note;
                });
                CloseCurrentPopup();
            }
            SameLine();
            if (Button("Cancel###wcSelfieRetakeNo")) CloseCurrentPopup();
            EndPopup();
        }
        if (!retakeNote.empty()) TextDisabled("%s", retakeNote.c_str());
        static std::string viewFile, viewText;
        bool openView = false;
        const float size = PreviewSize();
        Grid grid(size);
        std::string removeFile;
        int shown = 0;
        for (const auto& e : chosen->second) {
            if ((show == 0 && !e.selfie) || (show == 1 && e.selfie)) continue;
            ++shown;
            PushID(e.file.c_str());
            grid.Next();
            BeginGroup();
            const auto path = Pictures::PathOf(e.file);
            const auto tex = path.empty() ? ImTextureID{} : SKSEMenuFramework::LoadTexture(path, { size, size * (e.selfie ? 1.25f : 0.5625f) });
            const ImVec2 box(size, size * (e.selfie ? 1.25f : 0.5625f));
            if (tex) Image(tex, box);
            else Button(path.empty() ? "missing" : "no preview", box);
            const auto text = std::string(e.photo ? "A photo they took\n" : "") + (e.subject.empty() ? std::string{} : "Of: " + e.subject + "\n") + (e.place.empty() ? std::string{} : "At: " + e.place + "\n") +
                              "Day " + std::to_string(e.day) + (e.nsfw ? " (NSFW: posted only while NSFW is on)" : "") + "\n\n" + e.description;
            if (tex && IsItemClicked()) {
                viewFile = e.file;
                viewText = text;
                openView = true;
            }
            if (IsItemHovered()) WrapTip(text + "\n\n" + e.file + " (click for full size)");
            if (SmallButton("Delete")) removeFile = e.file;
            {   // the id and what it is of, cut to the picture's width so the rows keep their place
                const float room = size - GetItemRectSize().x - GetStyle()->ItemSpacing.x;
                SameLine();
                const auto label = e.id + (e.photo ? " (photo)" : "") + (e.subject.empty() ? std::string{} : ": " + e.subject);
                TextDisabled("%s", FitText(label, std::max(40.0f, room)).c_str());
            }
            EndGroup();
            PopID();
        }
        if (!shown) TextDisabled("None of that kind.");
        if (!removeFile.empty()) {
            SKSEMenuFramework::DisposeTexture(Pictures::PathOf(removeFile));
            if (const auto full = Pictures::FullOf(removeFile); !full.empty()) SKSEMenuFramework::DisposeTexture(full);
            if (removeFile == viewFile) viewFile.clear();
            Eyes::Remove(who, removeFile);
        }
        if (openView) OpenPopup("Selfie###wcSelfieView");
        bool viewing = true;
        Viewer frame;
        if (BeginPopupModal("Selfie###wcSelfieView", &viewing, ImGuiWindowFlags_AlwaysAutoResize)) {
            const float side = std::min(720.0f, std::max(256.0f, GetMainViewport()->Size.y * 0.75f));
            // The picture itself (sharp at this size), its preview if the JPEG does not load.
            const auto full = viewFile.empty() ? std::string{} : Pictures::FullOf(viewFile);
            auto tex = full.empty() ? ImTextureID{} : SKSEMenuFramework::LoadTexture(full, { side, side });
            if (!tex && !viewFile.empty()) {
                if (const auto path = Pictures::PathOf(viewFile); !path.empty()) tex = SKSEMenuFramework::LoadTexture(path, { side, side });
            }
            if (tex) {
                Image(tex, ImVec2(side, side));
                if (IsItemClicked()) CloseCurrentPopup();
            } else {
                TextDisabled("The picture is gone from the folder.");
            }
            Viewer::Words(viewText, side);
            if (Button("Close###wcSelfieViewClose")) CloseCurrentPopup();
            EndPopup();
        }
        TreePop();
    }

    // What NPCs could take a selfie with around you, and who has had what lately (1.15.0).
    void SelfieTools()
    {
        if (Button("Take a selfie session now###wcSelfieNow")) {
            Util::RunOnGameThread([]() {
                const auto note = Selfies::TakeNow(WorldChat::Wanted());
                std::scoped_lock lock(g_aroundMx);
                g_takeNote = note;
            });
        }
        Tip("The nearest free NPC of the channel (standing, idle) starts a session now, without the wait.");
        SameLine();
        if (Button("What is around me?###wcSelfieAround")) {
            Util::RunOnGameThread([]() {
                auto found = Selfies::Around(nullptr, WorldChat::Wanted());
                std::scoped_lock lock(g_aroundMx);
                g_around = std::move(found);
                g_aroundNote = g_around.empty() ? "Nothing to take a selfie with around you." : std::to_string(g_around.size()) + " subject(s) around you:";
            });
        }
        Tip("Lists what an NPC near you could take a selfie with here, best first (a realm, a place, the sky and moments are where you "
            "are; the rest with how far it is). Dimmed: had lately by the nearest NPC.");
        SameLine();
        if (Button("Forget who had what###wcSelfieForget")) Selfies::ForgetMemory();
        Tip("Every NPC may take a selfie with anything again (the subjects each has had are kept in your save).");
        TextDisabled("Sessions: %s", Selfies::Status().c_str());
        {
            std::scoped_lock lock(g_aroundMx);
            if (!g_takeNote.empty()) TextDisabled("%s", g_takeNote.c_str());
            if (!g_aroundNote.empty()) {
                TextDisabled("%s", g_aroundNote.c_str());
                for (const auto& f : g_around) {
                    const auto line = std::format("  {} ({}, {}){}", f.name, f.kind, f.score, f.meters > 0.0f ? std::format(", {:.0f} m", f.meters) : std::string{});
                    if (f.fresh) Text("%s", line.c_str());
                    else TextDisabled("%s", line.c_str());
                }
            }
        }
        if (TreeNode("Who has had what###wcSelfieMemory")) {
            const auto memory = Selfies::Memory();
            if (memory.empty()) TextDisabled("Nobody has taken a selfie with anything yet (in this save).");
            for (const auto& [npc, list] : memory) {
                std::string text;
                for (const auto& [name, days] : list) text += (text.empty() ? "" : ", ") + name + std::format(" ({:.0f} d ago)", std::max(0.0, days));
                TextWrapped("%s: %s", npc.c_str(), text.c_str());
            }
            TreePop();
        }
    }

    // The player's flare and badges, the ladder of tiers and who burns brightest in the hum.
    void FlarePanel()
    {
        const auto s = WorldChat::FlareStatus();
        const int tier = std::clamp(s.value("tier", 0), 0, 10);
        const int score = s.value("renown", 0) + s.value("standing", 0), next = s.value("next", 0);
        Text("Your flare:");
        SameLine();
        if (tier) TextColored(FlareColor(tier), "%d %s", tier, Flare::TierName(tier));
        else TextDisabled("none yet");
        SameLine();
        TextDisabled("(score %d: renown %d + standing %d from your level)", score, s.value("renown", 0), s.value("standing", 0));
        if (next > 0) {
            const int from = tier ? Flare::StandingFor(tier) : 0;
            const float part = next > from ? static_cast<float>(score - from) / static_cast<float>(next - from) : 1.0f;
            const auto label = std::format("{} / {} to {} {}", score, next, tier + 1, Flare::TierName(tier + 1));
            ProgressBar(std::clamp(part, 0.0f, 1.0f), ImVec2(-1.0f, 0.0f), label.c_str());
        } else {
            TextDisabled("Mythic is as bright as a mortal burns.");
        }
        if (const auto fx = s.value("fx", json::array()); tier > 0 && fx.is_array() && !fx.empty()) {
            const auto v = Config::Values();
            const int chosen = std::clamp(v.value("wcFlareFx", 1) - 1, 0, static_cast<int>(fx.size()) - 1);
            const auto preview = fx[chosen].get<std::string>();
            SetNextItemWidth(220.0f);
            if (BeginCombo("Your effect###wcFlareFx", preview.c_str())) {
                for (int i = 0; i < static_cast<int>(fx.size()); ++i) {
                    if (Selectable(fx[i].get<std::string>().c_str(), i == chosen)) Save("wcFlareFx", i + 1);
                }
                EndCombo();
            }
            Tip("The look of your name at your tier, as Discord lets you pick an effect. Each tier offers its own; NPCs "
                "get one of theirs at random, kept for good. From Crowned on they move: shines, glints, sparks, embers, "
                "lightning, halos, comets.");
        }
        if (const auto hype = s.value("hype", json::object()); hype.is_object()) {
            Text("Hype today: %d of %d", hype.value("left", 0), hype.value("daily", 0));
            SameLine();
            TextDisabled("(a new day, a new measure)");
        }
        std::string badges;
        for (const auto& b : s.value("badges", json::array())) badges += (badges.empty() ? "" : ", ") + b.get<std::string>();
        Text("Your badges: %s", badges.empty() ? "none (join a guild, a court or an order)" : badges.c_str());

        if (TreeNode("The ten tiers###wcFlareLadder")) {
            TextWrapped("Renown is resonance: the lattice tunes itself to the voices the hum favours. A like on a post is +1 "
                        "for its writer, a dislike -1, a hype boost its hype / 10 (a Spark +1 up to a Thu'um +50), and deeds "
                        "told as news earn what they are worth: a troll +4, a giant +6, a dragon priest +12, a quest finished +5 "
                        "(+3 each for the party), a place cleared +3 (+2), a dragon soul +4. Standing is where one starts: your "
                        "level x 2, jarls Crowned, the Emperor and living legends Heartsung, demigods Mythic, the gods and "
                        "Princes Ascendant, the greatest of them Et'Ada. Mortals stop at Mythic.");
            static constexpr const char* kWho[] = { "", "a voice the hum has started to carry", "townsfolk people talk about",
                "guild members of note; the Dwemer glyphs wake", "courts, guild masters, the great families' heads",
                "jarls and generals", "claimants to the throne, the war's leaders", "the Emperor, living legends, the eldest dragons",
                "demigods: Alduin, Tsun (the mortal limit)", "the Divines and the Princes", "Akatosh and the mightiest Princes" };
            if (BeginTable("##wcLadder", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                TableSetupColumn("Tier", ImGuiTableColumnFlags_WidthStretch, 0.9f);
                TableSetupColumn("Score", ImGuiTableColumnFlags_WidthStretch, 0.4f);
                TableSetupColumn("Who starts there", ImGuiTableColumnFlags_WidthStretch, 2.2f);
                TableHeadersRow();
                for (const auto& l : s.value("ladder", json::array())) {
                    const int t = l.value("tier", 0);
                    TableNextRow();
                    TableNextColumn();
                    TextColored(FlareColor(t), "%d %s", t, l.value("title", std::string{}).c_str());
                    TableNextColumn();
                    Text("%d", l.value("need", 0));
                    TableNextColumn();
                    TextDisabled("%s", kWho[std::clamp(t, 0, 10)]);
                }
                EndTable();
            }
            TreePop();
        }
        const auto top = s.value("top", json::array());
        if (top.empty() || !TreeNode("Most renowned###wcFlareTop")) return;
        if (BeginTable("##wcFlareTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.6f);
            TableSetupColumn("Flare", ImGuiTableColumnFlags_WidthStretch, 0.9f);
            TableSetupColumn("Renown", ImGuiTableColumnFlags_WidthStretch, 0.5f);
            TableSetupColumn("Badge", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            TableHeadersRow();
            for (const auto& r : top) {
                TableNextRow();
                TableNextColumn();
                TextUnformatted(r.value("name", std::string{}).c_str());
                TableNextColumn();
                TextUnformatted(r.value("tier", std::string{}).c_str());
                TableNextColumn();
                Text("%d", r.value("renown", 0));
                TableNextColumn();
                TextUnformatted(r.value("badge", std::string{}).c_str());
            }
            EndTable();
        }
        TreePop();
    }

    // ---- the form (2.0.2) ------------------------------------------------------------------------------------------
    // A settings page as a mod's settings should read. Every setting is one row: its name on the left, its control on
    // the right, every control in one column at one width; click a switch's name to flip it. Rows sit under headed
    // sections; a setting that depends on another is indented under it and greyed out while that one is off. Each page
    // is split into tabs, and what the pointer rests on is explained in a box at the foot of the page. (2.0.0 only cut
    // the old single column of loose widgets into two.) Rows go into a two-column table that opens with the first row and
    // closes for anything that spans the page (a heading, a list, a picture checker).
    int g_formN = 0;          // tables made this frame (their IDs)
    bool g_form = false;      // a form table is open
    int g_depth = 0;          // how far the next rows are indented (Dep)
    int g_off = 0;            // greyed-out levels around the next rows (Dep, a page that waits for World chat)
    bool g_firstSection = true;
    constexpr ImVec4 kGold{ 0.86f, 0.74f, 0.45f, 1.0f };
    constexpr ImVec4 kWarn{ 1.0f, 0.72f, 0.3f, 1.0f };

    void FormOpen()
    {
        if (g_form) return;
        g_form = BeginTable(("##form" + std::to_string(++g_formN)).c_str(), 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX);
        if (g_form) {
            TableSetupColumn("##name", ImGuiTableColumnFlags_WidthStretch, 0.46f);
            TableSetupColumn("##control", ImGuiTableColumnFlags_WidthStretch, 0.54f);
        }
    }
    void FormClose()
    {
        if (g_form) EndTable();
        g_form = false;
    }
    // A section of a tab: its heading across the page, in gold.
    void Section(const char* a_title)
    {
        FormClose();
        if (!g_firstSection) {
            Spacing();
            Spacing();
        }
        g_firstSection = false;
        PushStyleColor(ImGuiCol_Text, kGold);
        SeparatorText(a_title);
        PopStyleColor();
    }
    // Rows that depend on the setting above: indented under it, greyed out while it is off (a_indent false: greyed out
    // only, for rows that need something without being part of it).
    struct Dep
    {
        explicit Dep(bool a_off, bool a_indent = true) : off(a_off), indent(a_indent)
        {
            BeginDisabled(off);
            if (off) ++g_off;
            if (indent) ++g_depth;
        }
        ~Dep()
        {
            if (indent) --g_depth;
            if (off) --g_off;
            EndDisabled();
        }
        Dep(const Dep&) = delete;
        Dep& operator=(const Dep&) = delete;
        bool off, indent;
    };

    // One row: RowName draws the name and leaves the cursor in the control column at its full width; RowEnd, after the
    // control, lights the row up while the pointer is on it, puts its help in the box, and says whether its name was
    // clicked.
    struct Row
    {
        float top = 0.0f, nameBottom = 0.0f, controlX = 0.0f;
    };
    Row RowName(const char* a_label)
    {
        FormOpen();
        TableNextRow();
        TableNextColumn();
        Row r;
        r.top = GetCursorScreenPos().y;
        if (g_depth) SetCursorPosX(GetCursorPosX() + 18.0f * g_depth);
        AlignTextToFramePadding();
        TextWrapped("%s", a_label);
        r.nameBottom = GetItemRectMax().y;
        TableNextColumn();
        r.controlX = GetCursorScreenPos().x;
        SetNextItemWidth(-1.0f);
        return r;
    }
    bool RowEnd(const Row& a_row, const char* a_label, const char* a_tip, const char* a_warn = nullptr)
    {
        const auto mouse = GetMousePos();
        const float bottom = std::max(a_row.nameBottom, GetItemRectMax().y) + GetStyle()->CellPadding.y;
        const bool hovered = IsWindowHovered() && mouse.y >= a_row.top - GetStyle()->CellPadding.y && mouse.y < bottom;
        if (!hovered) return false;
        g_help = a_tip ? a_tip : "";
        g_helpTitle = a_label;
        g_helpWarn = a_warn ? a_warn : "";
        TableSetBgColor(ImGuiTableBgTarget_RowBg1, GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, 0.11f)));
        return g_off == 0 && mouse.x < a_row.controlX && IsMouseClicked(0);
    }
    // A line under the rows (counts, what was found): in the control column, wrapped.
    void Note(const std::string& a_text, ImVec4 a_color = ImVec4(0.0f, 0.0f, 0.0f, 0.0f))
    {
        if (a_text.empty()) return;
        if (g_form) {
            TableNextRow();
            TableNextColumn();
            TableNextColumn();
        }
        PushTextWrapPos(0.0f);
        if (a_color.w > 0.0f) TextColored(a_color, "%s", a_text.c_str());
        else TextDisabled("%s", a_text.c_str());
        PopTextWrapPos();
    }
    void Warn(const std::string& a_text) { Note(a_text, kWarn); }
    // A line across the whole page (a hint above a list).
    void Line(const std::string& a_text)
    {
        FormClose();
        PushTextWrapPos(0.0f);
        TextDisabled("%s", a_text.c_str());
        PopTextWrapPos();
    }

    std::unordered_map<std::string, std::string> g_labels;   // 2.6.6: settings by what their rows say (once drawn), for the profiles

    void Toggle(const json& a_v, const char* a_key, const char* a_label, const char* a_tip, const char* a_warn = nullptr)
    {
        g_labels.try_emplace(a_key, a_label);
        bool on = a_v.value(a_key, false);
        const auto row = RowName(a_label);
        const bool changed = Checkbox(("##" + std::string(a_key)).c_str(), &on);
        if (RowEnd(row, a_label, a_tip, a_warn) && !changed) {
            on = !on;
            Save(a_key, on);
        } else if (changed) {
            Save(a_key, on);
        }
    }

    // A slider is saved when it is let go (or its typed value entered), not on every frame of the drag.
    std::unordered_map<std::string, float> g_dragging;

    // 2.1.9: a distance in game units and, in brackets, in metres (70 units to one): two decimals at most, none it does
    // not need.
    std::string Metres(float a_units)
    {
        auto text = std::format("{:.2f}", std::round(a_units) / 70.0f);
        while (text.ends_with('0')) text.pop_back();
        if (text.ends_with('.')) text.pop_back();
        return text + " m";
    }
    std::string UnitsText(float a_units) { return std::format("{:.0f} units ({})", a_units, Metres(a_units)); }

    void Slider(const json& a_v, const char* a_key, const char* a_label, float a_min, float a_max, const char* a_format,
        bool a_int, const char* a_tip, bool a_halves = false)
    {
        g_labels.try_emplace(a_key, a_label);
        const auto it = g_dragging.find(a_key);
        float value = it != g_dragging.end() ? it->second : a_v.value(a_key, a_min);
        const auto row = RowName(a_label);
        // 2.1.9: game units with what they are in metres: "210 units (3 m)"
        const std::string text = std::string_view(a_format).ends_with(" units") ? UnitsText(value) : std::string(a_format);
        SliderFloat(("##" + std::string(a_key)).c_str(), &value, a_min, a_max, text.c_str(), ImGuiSliderFlags_AlwaysClamp);
        if (IsItemDeactivatedAfterEdit()) {
            g_dragging.erase(a_key);
            if (a_int) {
                Save(a_key, static_cast<int>(std::lround(value)));
            } else if (a_halves) {
                Save(a_key, std::round(value * 2.0f) / 2.0f);
            } else {
                Save(a_key, std::round(value));
            }
        } else if (IsItemActive()) {
            g_dragging[a_key] = value;
        } else {
            g_dragging.erase(a_key);
        }
        RowEnd(row, a_label, a_tip);
    }

    // 2.1.1: a time from a_min to a_max seconds on a log scale (10 s and an hour on one slider), shown as "45 s", "2 min
    // 30 s", "1 h"; saved in seconds, snapped to 5 s under a minute, 30 s under ten, whole minutes above.
    std::string DurationText(int a_s)
    {
        if (a_s < 60) return std::format("{} s", a_s);
        if (a_s >= 3600 && a_s % 3600 == 0) return std::format("{} h", a_s / 3600);
        const int m = a_s / 60, r = a_s % 60;
        return r ? std::format("{} min {} s", m, r) : std::format("{} min", m);
    }
    int SnapSeconds(float a_s)
    {
        const int s = static_cast<int>(std::lround(a_s));
        if (s < 60) return std::max(5, (s + 2) / 5 * 5);
        if (s < 600) return (s + 15) / 30 * 30;
        return (s + 30) / 60 * 60;
    }
    void Duration(const json& a_v, const char* a_key, const char* a_label, float a_min, float a_max, float a_default, const char* a_tip)
    {
        const auto it = g_dragging.find(a_key);
        float value = it != g_dragging.end() ? it->second : static_cast<float>(a_v.value(a_key, a_default));
        g_labels.try_emplace(a_key, a_label);
        const auto row = RowName(a_label);
        auto text = DurationText(SnapSeconds(std::clamp(value, a_min, a_max)));   // no % in it: shown as it is
        SliderFloat(("##" + std::string(a_key)).c_str(), &value, a_min, a_max, text.c_str(), ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
        if (IsItemDeactivatedAfterEdit()) {
            g_dragging.erase(a_key);
            Save(a_key, SnapSeconds(std::clamp(value, a_min, a_max)));
        } else if (IsItemActive()) {
            g_dragging[a_key] = value;
        } else {
            g_dragging.erase(a_key);
        }
        RowEnd(row, a_label, a_tip);
    }
    // 2.1.1: a whole number from a_min to a_max, and one more step past it saved as -1: "Unlimited"
    void SliderOrNone(const json& a_v, const char* a_key, const char* a_label, int a_min, int a_max, int a_default, const char* a_tip)
    {
        const auto it = g_dragging.find(a_key);
        const int saved = a_v.value(a_key, a_default);
        g_labels.try_emplace(a_key, a_label);
        float value = it != g_dragging.end() ? it->second : static_cast<float>(saved < 0 ? a_max + 1 : saved);
        const auto row = RowName(a_label);
        const int shown = static_cast<int>(std::lround(value));
        const auto text = shown > a_max ? std::string("Unlimited") : std::to_string(shown);
        SliderFloat(("##" + std::string(a_key)).c_str(), &value, static_cast<float>(a_min), static_cast<float>(a_max + 1), text.c_str(), ImGuiSliderFlags_AlwaysClamp);
        if (IsItemDeactivatedAfterEdit()) {
            g_dragging.erase(a_key);
            const int v = static_cast<int>(std::lround(value));
            Save(a_key, v > a_max ? -1 : v);
        } else if (IsItemActive()) {
            g_dragging[a_key] = value;
        } else {
            g_dragging.erase(a_key);
        }
        RowEnd(row, a_label, a_tip);
    }

    void Choice(const json& a_v, const char* a_key, const char* a_label,
        std::initializer_list<std::pair<const char*, const char*>> a_options, const char* a_tip)
    {
        g_labels.try_emplace(a_key, a_label);
        const auto current = Util::Lower(a_v.value(a_key, std::string{}));
        const char* preview = current.c_str();
        for (const auto& [value, label] : a_options) {
            if (current == value) preview = label;
        }
        const auto row = RowName(a_label);
        if (BeginCombo(("##" + std::string(a_key)).c_str(), preview)) {
            for (const auto& [value, label] : a_options) {
                if (Selectable(label, current == value)) {
                    Save(a_key, std::string(value));
                }
            }
            EndCombo();
        }
        RowEnd(row, a_label, a_tip);
    }
    // 2.4.0: a curse laid by hand, to see it: on whom, which one; and off again.
    void CurseTest()
    {
        static std::string s_who, s_id = "cheese-head", s_said;
        static const json s_book = Curses::Book();
        const auto all = Curses::All();
        ImGuiMCP::TextWrapped("%s", all.empty() ? "Nobody is cursed right now." : (std::to_string(all.size()) + " cursed right now.").c_str());
        for (const auto& c : all) {
            const auto text = (c.you ? Util::PlayerName() : c.name) + ": " + Curses::What(c.id) + (c.worse ? " (worse)" : "") + ", " + std::to_string(static_cast<int>(c.left) + 1) + " h left";
            ImGuiMCP::BulletText("%s", text.c_str());
            ImGuiMCP::SameLine();
            if (ImGuiMCP::SmallButton(("Lift###lift" + c.name).c_str())) Curses::Lift(c.you ? std::string{} : c.name, "lifted in the menu");
        }
        if (BeginCombo("Try on###mdWho", s_who.empty() ? "Choose someone" : s_who.c_str())) {
            for (const auto& w : WorldChat::Walkers()) {
                if (Selectable(w.name.c_str(), s_who == w.name)) s_who = w.name;
            }
            EndCombo();
        }
        const auto label = [](const json& c) { return c.value("god", std::string{}) + ": " + c.value("name", std::string{}) + " (" + c.value("kind", std::string{}) + ")"; };
        std::string now = s_id;
        for (const auto& c : s_book) {
            if (c.value("id", std::string{}) == s_id) now = label(c);
        }
        if (BeginCombo("Curse###mdWhat", now.c_str())) {
            for (const auto& c : s_book) {
                if (Selectable(label(c).c_str(), c.value("id", std::string{}) == s_id)) s_id = c.value("id", std::string{});
            }
            EndCombo();
        }
        if (ImGuiMCP::Button("Lay it on them") && !s_who.empty()) {
            const auto why = Curses::Lay(s_who, s_id, "you wanted to see it");
            s_said = why.empty() ? s_who + " is cursed. A second time makes it worse, where there is a worse form." : "Not " + s_who + ": " + why + ".";
        }
        ImGuiMCP::SameLine();
        if (ImGuiMCP::Button("Lift them all")) Curses::LiftAll("lifted in the menu"), s_said = "All lifted.";
        if (!s_said.empty()) ImGuiMCP::TextWrapped("%s", s_said.c_str());
    }
    // A choice kept as a number (0, 1, 2...).
    void Pick(const json& a_v, const char* a_key, const char* a_label, std::initializer_list<const char*> a_options, int a_default, const char* a_tip)
    {
        const int n = static_cast<int>(a_options.size());
        const int raw = a_v.value(a_key, a_default), current = raw >= 0 && raw < n ? raw : a_default;
        const auto row = RowName(a_label);
        if (BeginCombo(("##" + std::string(a_key)).c_str(), a_options.begin()[current])) {
            for (int i = 0; i < n; ++i) {
                if (Selectable(a_options.begin()[i], current == i)) Save(a_key, i);
            }
            EndCombo();
        }
        RowEnd(row, a_label, a_tip);
    }
    // A text field saved when it is left (a SkyrimNet LLM row's name).
    void TextField(const json& a_v, const char* a_key, const char* a_label, const char* a_default, const char* a_tip)
    {
        static std::unordered_map<std::string, std::array<char, 96>> buffers;
        auto& buf = buffers[a_key];
        const auto row = RowName(a_label);
        const auto id = "##" + std::string(a_key);
        if (!IsAnyItemActive()) std::snprintf(buf.data(), buf.size(), "%s", a_v.value(a_key, std::string(a_default)).c_str());
        InputText(id.c_str(), buf.data(), buf.size());
        if (IsItemDeactivatedAfterEdit()) Save(a_key, std::string(buf.data()));
        RowEnd(row, a_label, a_tip);
    }
    // A key to pick: its name, Change, and Clear for one that may be none. a_which is what g_capturing waits for.
    void KeyField(const char* a_label, const char* a_key, std::uint32_t a_code, int a_which, bool a_clearable, const char* a_tip)
    {
        const auto row = RowName(a_label);
        AlignTextToFramePadding();
        Text("%s", a_code ? KeyLabel(a_code).c_str() : "none");
        SameLine(0.0f, 12.0f);
        const auto n = std::to_string(a_which);
        if (g_capturing.load() == a_which) {
            Button(("Press a key (Escape cancels)##key" + n).c_str());
        } else if (Button(("Change##key" + n).c_str())) {
            g_capturing = a_which;
        }
        if (a_clearable && a_code) {
            SameLine();
            if (Button(("Clear##key" + n).c_str())) Config::Set(a_key, 0);
        }
        RowEnd(row, a_label, a_tip);
    }
    // A button on a row, with a note beside it ("12 kept"). Returns whether it was pressed.
    // 2.0.5: a button for something that cannot be undone: the first click turns it into "Sure? Click again" for four
    // seconds, and only a second click in that time acts.
    bool SureButton(const std::string& a_label, const char* a_id)
    {
        static std::string armed;
        static std::chrono::steady_clock::time_point armedAt{};
        const auto now = std::chrono::steady_clock::now();
        const bool isArmed = armed == a_id && now - armedAt < std::chrono::seconds(4);
        const auto text = std::format("{}##{}", isArmed ? std::string("Sure? Click again") : a_label, a_id);
        if (!Button(text.c_str())) return false;
        if (isArmed) {
            armed.clear();
            return true;
        }
        armed = a_id;
        armedAt = now;
        return false;
    }

    bool Action(const char* a_label, const char* a_button, const std::string& a_beside = {}, const char* a_tip = nullptr)
    {
        const auto row = RowName(a_label);
        const bool pressed = Button(a_button);
        if (!a_beside.empty()) {
            SameLine(0.0f, 12.0f);
            AlignTextToFramePadding();
            TextDisabled("%s", a_beside.c_str());
        }
        RowEnd(row, a_label, a_tip);
        return pressed;
    }

    // A page: its tabs, each tab's settings on the left and the help pane on the right (below them on a narrow
    // window), at most about 1180 wide and centred on a wider one. The help pane keeps the last setting the pointer
    // rested on until another one, so moving across the gap between rows does not blank it. The menu's grey for notes
    // is made lighter (the framework's "disabled" grey is hard to read on its dark see-through window) and rows get a
    // faint alternate shade.
    bool g_pageOff = false;    // the page waits for World chat: its tabs' settings are greyed out
    bool g_helpSide = true;    // the help pane beside the settings (wide enough), else below them
    std::string g_helpTab;     // the tab the help pane belongs to
    float HelpHeight() { return GetTextLineHeightWithSpacing() * 6.0f + GetStyle()->WindowPadding.y * 2.0f; }
    struct Page
    {
        explicit Page(const char* a_id)
        {
            PushStyleColor(ImGuiCol_TextDisabled, ImVec4(0.72f, 0.71f, 0.68f, 1.0f));
            PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(1.0f, 1.0f, 1.0f, 0.03f));
            PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8.0f, 4.0f));
            // 2.0.4: the whole width, from the left. 2.0.2 capped it at 1180 pixels and centred it: on a 5K screen that
            // was a narrow strip in the middle of the panel, and pictures did not fit.
            const float w = GetContentRegionAvail().x;
            g_helpSide = w >= 56.0f * GetFontSize();
            BeginChild(a_id, ImVec2(w, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
            g_formN = 0;
            g_depth = 0;
            g_off = 0;
            g_pageOff = false;
            g_tabHelp = true;
            g_firstSection = true;
        }
        ~Page()
        {
            FormClose();
            EndChild();
            PopStyleVar();
            PopStyleColor(3);
        }
        Page(const Page&) = delete;
        Page& operator=(const Page&) = delete;
    };
    void HelpPane()
    {
        PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.35f));
        BeginChild("##help", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Border);
        if (g_help.empty() && g_helpTitle.empty()) {
            TextColored(kGold, "%s", "Help");
            PushTextWrapPos(0.0f);
            TextDisabled("%s", "Rest the pointer on a setting to read here what it does. Click a switch's name to flip it. "
                               "Greyed-out settings wait for the one above them.");
            PopTextWrapPos();
        } else {
            if (!g_helpTitle.empty()) {
                PushTextWrapPos(0.0f);
                TextColored(kGold, "%s", g_helpTitle.c_str());
                PopTextWrapPos();
                Spacing();
            }
            if (!g_helpWarn.empty()) {
                PushTextWrapPos(0.0f);
                TextColored(kWarn, "%s", g_helpWarn.c_str());
                PopTextWrapPos();
                Spacing();
            }
            PushTextWrapPos(0.0f);
            TextUnformatted(g_help.empty() ? "No more to say about this one." : g_help.c_str());
            PopTextWrapPos();
        }
        Spacing();
        TextDisabled("%s", "Saved at once to SKSE/Plugins/Oculory_Settings.json.");
        EndChild();
        PopStyleColor();
    }
    // A tab of a page: its settings scroll on their own beside (or above) the help pane.
    // A list (the roster, each NPC's pictures) takes the tab's whole width, without the pane.
    bool Tab(const char* a_name, bool a_help = true)
    {
        if (!BeginTabItem(a_name)) return false;
        if (g_helpTab != a_name) {
            g_helpTab = a_name;
            g_help.clear();
            g_helpTitle.clear();
            g_helpWarn.clear();
        }
        g_tabHelp = a_help;
        const auto size = !a_help ? ImVec2(0.0f, 0.0f) : g_helpSide ? ImVec2(std::floor(GetContentRegionAvail().x * 0.62f), 0.0f) : ImVec2(0.0f, -HelpHeight());
        BeginChild("##body", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        BeginDisabled(g_pageOff);
        if (g_pageOff) ++g_off;
        g_firstSection = true;
        Spacing();
        return true;
    }
    void EndTab()
    {
        FormClose();
        Spacing();
        if (g_pageOff) --g_off;
        EndDisabled();
        EndChild();
        if (g_tabHelp) {
            if (g_helpSide) SameLine();
            HelpPane();
        }
        EndTabItem();
    }
    bool Tabs(const char* a_id)
    {
        FormClose();
        return BeginTabBar(a_id, ImGuiTabBarFlags_FittingPolicyScroll);
    }

    // Roster groups in menu order: key, name in the table.
    constexpr std::pair<const char*, const char*> kGroups[] = { { "court", "court" }, { "faction", "faction" },
        { "notable", "townsfolk" }, { "legend", "legend" }, { "divine", "Daedra/god" }, { "follower", "follower" },
        { "met", "met" }, { "local", "local trade" }, { "questgiver", "quest giver" }, { "added", "added" } };

    const char* GroupName(const std::string& a_group)
    {
        for (const auto& [key, name] : kGroups) {
            if (a_group == key) return name;
        }
        return a_group.empty() ? "-" : "added";
    }

    // Case-insensitive "contains" for the roster search (UTF-8 bytes compared as they are; ASCII folded).
    bool Contains(std::string_view a_hay, std::string_view a_needle)
    {
        if (a_needle.empty()) return true;
        const auto it = std::search(a_hay.begin(), a_hay.end(), a_needle.begin(), a_needle.end(), [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        });
        return it != a_hay.end();
    }

    // A combo or button wide enough for its longest text in the menu's own font (fixed widths cut words off at
    // bigger UI scales).
    float FitWidth(const std::vector<std::string>& a_texts, bool a_arrow)
    {
        float w = 0.0f;
        for (const auto& t : a_texts) w = std::max(w, CalcTextSize(t.c_str()).x);
        return w + GetStyle()->FramePadding.x * 2.0f + (a_arrow ? GetFrameHeight() : 0.0f) + 6.0f;
    }

    // The roster as one table: search, filters by group and by status, sorting by any column (click its header). The
    // table is as long as the list and scrolls with the page.
    void RosterTable(const json& a_v)
    {
        struct Row
        {
            int order;
            std::string name, group, role;
            int status;   // 0 in the channel, 1 taken out or ignored, 2 dead in this game
            int flare = 0;
            std::string badge, badgeColor;
        };
        std::vector<Row> rows;
        for (const auto& m : WorldChat::Roster()) rows.push_back({ static_cast<int>(rows.size()), m.name, m.group, m.role, 0, m.flare, m.badge, m.badgeColor });
        const auto removed = a_v.value("wcRemoved", json::array());
        if (removed.is_array()) {
            for (const auto& r : removed) {
                if (r.is_string()) rows.push_back({ static_cast<int>(rows.size()), r.get<std::string>(), "", "", 1 });
            }
        }
        const auto dead = WorldChat::Dead();
        for (const auto& d : dead) rows.push_back({ static_cast<int>(rows.size()), d, "", "", 2 });

        static char search[96] = {};
        static std::string group;   // "" = all
        static int status = 0;      // 0 in the channel, 1 taken out, 2 dead, 3 everyone
        static const char* kStatus[] = { "In the channel", "Taken out or ignored", "Dead in this game", "Everyone" };

        SetNextItemWidth(FitWidth({ "Search name or role..." }, false) + 60.0f);
        InputTextWithHint("##wcSearch", "Search name or role", search, sizeof(search));
        Tip("Shows only those whose name, role or group contains this.");
        SameLine();
        SetNextItemWidth(FitWidth({ kStatus[0], kStatus[1], kStatus[2], kStatus[3] }, true));
        if (BeginCombo("##wcStatus", kStatus[status])) {
            for (int i = 0; i < 4; ++i) {
                if (Selectable(kStatus[i], status == i)) status = i;
            }
            EndCombo();
        }
        SameLine();
        std::map<std::string, int> counts;
        for (const auto& r : rows) {
            if (r.status == 0) ++counts[r.group];
        }
        const std::string preview = group.empty() ? "All groups" : std::format("{} ({})", GroupName(group), counts[group]);
        std::vector<std::string> groupTexts{ "All groups" };
        for (const auto& [key, n] : counts) groupTexts.push_back(std::format("{} ({})", GroupName(key), n));
        SetNextItemWidth(FitWidth(groupTexts, true));
        if (BeginCombo("##wcGroup", preview.c_str())) {
            if (Selectable("All groups", group.empty())) group.clear();
            for (const auto& [key, name] : kGroups) {
                const auto it = counts.find(key);
                if (it == counts.end()) continue;
                if (Selectable(std::format("{} ({})", name, it->second).c_str(), group == key)) group = key;
            }
            EndCombo();
        }
        Tip("Groups apply to those in the channel; the taken out and the dead are listed by name only.");
        if (search[0] || !group.empty() || status != 0) {
            SameLine();
            if (SmallButton("Clear")) {
                search[0] = 0;
                group.clear();
                status = 0;
            }
        }

        std::vector<Row*> shown;
        for (auto& r : rows) {
            if (status != 3 && r.status != status) continue;
            if (!group.empty() && r.group != group) continue;
            if (!Contains(r.name, search) && !Contains(r.role, search) && !Contains(GroupName(r.group), search) && !Contains(r.badge, search) &&
                !(r.flare && Contains(Flare::TierName(r.flare), search)))
                continue;
            shown.push_back(&r);
        }

        TextDisabled("%zu shown of %zu in the channel. Click a column to sort by it, again to reverse.", shown.size(),
            static_cast<std::size_t>(std::count_if(rows.begin(), rows.end(), [](const Row& r) { return r.status == 0; })));
        // No scroll area of its own: the whole list is part of the page, which scrolls as before.
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                                          ImGuiTableFlags_SizingStretchProp;
        if (!BeginTable("##wcRosterTable", 7, flags)) return;
        TableSetupColumn("#", ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_WidthFixed, CalcTextSize("0000").x + 8.0f, 0);
        TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.4f, 1);
        float groupWidth = CalcTextSize("taken out").x;
        for (const auto& [key, name] : kGroups) groupWidth = std::max(groupWidth, CalcTextSize(name).x);
        TableSetupColumn("Group", ImGuiTableColumnFlags_WidthFixed, groupWidth + 16.0f, 2);
        TableSetupColumn("Flare", ImGuiTableColumnFlags_WidthFixed, CalcTextSize("10 Heartsung").x + 12.0f, 5);
        TableSetupColumn("Badge", ImGuiTableColumnFlags_WidthStretch, 1.0f, 6);
        TableSetupColumn("Role", ImGuiTableColumnFlags_WidthStretch, 2.0f, 3);
        TableSetupColumn("##action", ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_WidthFixed, FitWidth({ "Restore", "Remove" }, false) + 4.0f, 4);
        TableHeadersRow();

        if (auto* specs = TableGetSortSpecs(); specs && specs->SpecsCount > 0 && specs->Specs) {
            const auto column = specs->Specs[0].ColumnUserID;
            const bool asc = specs->Specs[0].SortDirection != ImGuiSortDirection_Descending;
            const auto key = [&](const Row* r) -> std::tuple<std::string, int> {
                switch (column) {
                case 1: return { Util::Lower(r->name), r->order };
                case 2: return { std::format("{}{}", r->status, GroupName(r->group)), r->order };
                case 3: return { Util::Lower(r->role), r->order };
                case 5: return { std::format("{:02}", 10 - r->flare), r->order };   // highest first
                case 6: return { r->badge.empty() ? "~" : Util::Lower(r->badge), r->order };
                default: return { {}, r->order };
                }
            };
            std::stable_sort(shown.begin(), shown.end(), [&](const Row* a, const Row* b) { return asc ? key(a) < key(b) : key(b) < key(a); });
        }

        for (const auto* r : shown) {
            PushID(r->name.c_str());
            TableNextRow();
            TableNextColumn();
            TextDisabled("%d", r->order + 1);
            TableNextColumn();
            Text("%s", r->name.c_str());
            TableNextColumn();
            if (r->status == 0) {
                TextDisabled("%s", GroupName(r->group));
            } else {
                TextDisabled("%s", r->status == 1 ? "taken out" : "dead");
            }
            TableNextColumn();
            if (r->flare > 0) {
                TextColored(FlareColor(r->flare), "%d %s", r->flare, Flare::TierName(r->flare));
                if (IsItemHovered()) SetTooltip("Flare %d of 10: %s", r->flare, Flare::TierName(r->flare));
            } else if (r->status == 0) {
                TextDisabled("-");
            }
            TableNextColumn();
            if (!r->badge.empty()) TextColored(HexColor(r->badgeColor), "%s", r->badge.c_str());
            TableNextColumn();
            TextDisabled("%s", r->role.c_str());
            if (IsItemHovered() && !r->role.empty()) SetTooltip("%s", r->role.c_str());
            TableNextColumn();
            if (r->status == 0 && SmallButton("Remove")) WorldChat::Remove(r->name);
            if (r->status == 1 && SmallButton("Restore")) WorldChat::Restore(r->name);
            PopID();
        }
        EndTable();
        if (!dead.empty() && (status == 2 || status == 3) && Button("Let the dead back in")) WorldChat::ClearDead();
    }

    // ---- the tabs (2.0.2): each a function of the settings it shows --------------------------------------------------
    bool On(const json& v, const char* a_key, bool a_default = true) { return v.value(a_key, a_default); }

    // Chatbox ----------------------------------------------------------------------------------------------------------
    void TabOpening(const json& v)
    {
        Section("The chatbox");
        KeyField("Open key", "openKey", static_cast<std::uint32_t>(v.value("openKey", 28)), 1, false,
            "The key that opens the box for typing (Enter by default). Press Change, then the key you want; Escape cancels.");
        Toggle(v, "openInDialogue", "Open it in the dialogue menu too",
            "In the dialogue menu Enter picks topics, so the box does not open there unless this is on.");
        Toggle(v, "typeInGame", "Type without leaving the game",
            "The box takes the keys itself: no menu opens, so your health bar and other HUD stay up, the box doesn't redraw, "
            "and the game goes on while you type. Oculory draws its own cursor for the mouse while you type (drag the box "
            "and the type box, its buttons, the emoji panel, names). Off: the box takes the keyboard through the UI "
            "framework's own mode, as before (needed for typing with an input method for Chinese, Japanese or Korean). "
            "Where a menu has the cursor (a dialogue) the box always does that.");
        if (On(v, "typeInGame")) {
            Slider(v, "typeMouse", "Its cursor's speed", 20.0f, 400.0f, "%.0f%%", true,
                "How far the box's own cursor goes for a move of the mouse.");
            Toggle(v, "typeWinCursor", "Windows' own cursor",
                "The cursor in the box is Windows' own: it moves at your monitor's rate, right with your hand, however many frames the game makes, "
                "with frame generation or without. Off, or where Windows won't show it: the box draws its own, which comes a few frames behind.");
            Toggle(v, "typeOnly", "Other hotkeys off while typing",
                "While you type in the box no other mod's hotkey works: an x in a word is only an x. Mods that listen to the game's keys never hear them; those that ask Windows for them "
                "(SkyrimNet's hotkeys, for one) and overlays that read the window's keys find none pressed. They work again as soon as the box is closed and the keys are up. "
                "Oculory's own browser key still works in the box when it types no character, and so do Alt+Tab, Alt+F4 and the keys of programs outside the game. "
                "The same switch is on the chatbox's settings page.");
            if (!Typing::Available()) Warn("This game version's input isn't one Oculory knows: the box takes the keyboard through the UI framework.");
        }
        Toggle(v, "pauseGame", "Pause the game while typing", "Takes effect the next time the box opens. Only when typing through the UI framework.");
        Toggle(v, "closeAfterSend", "Close the box after sending", "Off keeps it open for the next line.");

        Section("Pop-ups and notices");
        Toggle(v, "wcPing", "Pings", "Somebody in World calls you (@ and your name) or answers a post of yours: it stands out in the channel, and you hear a sound. "
            "The other way round, whoever you call or answer hears it from their device, if they are near.");
        if (v.value("wcPing", true)) {
            Toggle(v, "wcPingWhispers", "Whispers ping too", "The same for a whisper to you.");
            Toggle(v, "wcPingCard", "Ping card", "While the chatbox and Oculory are closed, a card at the right of the screen shows who it was and what they wrote, for six seconds. It takes no input.");
            Slider(v, "wcPingVolume", "Ping volume", 0.0f, 100.0f, "%.0f%%", true, "How loud the ping is (0: none). A little quieter while the chatbox is open. Several at once ring once.");
        }
        Toggle(v, "popFriend", "Friend request pop-up",
            "A window for each friend request someone sends you. Off by default: the chat, the red number and your SkyBook page tell of it. "
            "While a pop-up is up it has the mouse; Left and Right (or A and D) choose, Enter or E answers, Escape leaves it for later, and every "
            "other key stays the game's. It never comes up in a fight, a talk or a menu.");
        Toggle(v, "popParty", "Group invitation pop-up", "The same for an invitation to a group. Off by default: the Party tab and the red number tell of it.");
        Toggle(v, "noticeBadges", "Red numbers", "How many whispers, answers, mentions, friend requests and invitations wait for you: on your avatar, on Oculory's SkyBook tab and on your page there. "
            "The number stands until you have seen them: click it beside the chatbox for the list (accept, decline or answer there), open the Notifications on your page, "
            "or answer the post or whisper itself. A request or an invitation counts until it is answered.");
        Note("The portrait studio's question after a load is its own setting (Pictures > Portraits > Ask after a load), off by default too.");

        Section("Oculory, the browser");
        Choice(v, "obKeyMod", "Opens with the open key and",
            { { "shift", "Shift" }, { "ctrl", "Ctrl" }, { "alt", "Alt" }, { "off", "nothing" } },
            "Hold this and press the box's open key to open or close Oculory. The box's header has an Oculory button too.");
        KeyField("Its own key", "obKey", static_cast<std::uint32_t>(v.value("obKey", 0)), 2, true,
            "A key of its own that opens and closes Oculory, besides the open key with the modifier above. None by default.");
        Toggle(v, "obPause", "Pause the game while Oculory is open", "Off: World chat goes on while you read, and new posts come in.");
        Toggle(v, "obChat", "The chatbox works beside it",
            "While Oculory is open the chatbox stays open too: click its line, or press the open key while you are not typing in Oculory, "
            "and write. Escape or a click in Oculory takes you back. Off: only one of them has the mouse and the keyboard.");
        if (auto* host = Hosts::Get(); host && !host->HasBrowser()) Warn("Oculory's page (browser.html) is missing: reinstall Oculory.");
        else Note(Browser::IsOpen() ? "Open now." : "Its window, text size, looks and tabs are kept between games.");
    }
    void TabLines(const json& v)
    {
        Section("What you send");
        Toggle(v, "playerTTS", "Speak your line with SkyrimNet's player voice", "Off sends the line silently.");
        Slider(v, "targetMaxDistance", "Who you talk to: range", 200.0f, 10000.0f, "%.0f units", false,
            "The NPC under the crosshair, the last NPC who spoke to you, or the one you name with @ must be this close.");

        Section("What the box shows");
        Toggle(v, "captureGameSubtitles", "The game's own subtitles", "Vanilla and mod dialogue that is not SkyrimNet's.");
        Slider(v, "floatingMaxDistance", "Overheard lines: range", 200.0f, 10000.0f, "%.0f units", false,
            "Lines NPCs say to each other (floating subtitles) are shown from this close.");
        Toggle(v, "captureNotifications", "The game's notifications", "The messages at the top left of the screen.");
        Toggle(v, "hideInMenus", "Hide in menus", "Inventory, map, journal and other full-screen menus hide the box.");
        Toggle(v, "othersOnTop", "Let other UI draw over the box",
            "Other mods' Magelight pages are drawn over the box, and it steps aside while another mod's menu "
            "(a SkyUI or UIExtensions menu, a mod's own menu, a message box), a SKSE Menu Framework window or another "
            "page that takes input is open. Takes effect at once.");

        Section("History");
        Toggle(v, "prefillHistory", "Fill it with recent history after a load",
            "SkyrimNet's recent events, so the box is not empty when a save loads.");
        {
            Dep d(!On(v, "prefillHistory"));
            Slider(v, "prefillCount", "Lines of history", 5.0f, 100.0f, "%.0f", true, "How many recent events fill the box.");
        }
        Slider(v, "historyLines", "Lines kept in each channel", 100.0f, 1000.0f, "%.0f", true,
            "World, Trade, Party, Faction, whispers and everything else each keep this many of their last lines, in the box, in "
            "Oculory and with the save. The gear page of the chatbox has the same setting.");
    }
    void TabBoxAdvanced(const json& v)
    {
        Section("Log");
        Choice(v, "logLevel", "Oculory.log", { { "info", "Normal" }, { "debug", "Detailed (debug)" } },
            "Detailed also traces keys, sends, SkyrimNet's answers and captured lines in Oculory.log (never the "
            "text itself). Takes effect at once.");
        Toggle(v, "logActivity", "Activity log",
            "Oculory_activity.log beside Oculory.log: what each NPC did, one line each with the time. Selfies and photos (the pose, "
            "where the device was at the shot, kept or not and why, the picture's file), eye pictures, World posts and whispers "
            "(the post's number and words), reactions (to which post), the slate taken out to read or write and for how long, "
            "party and faction lines, Flare purchases. Search it for a name to follow someone. New each session.");
        Toggle(v, "probe", "The probe",
            "Oculory_probe.log beside Oculory.log: a frame-by-frame record of the camera, the player, the menus and the input, "
            "from a second before to six seconds after you press Enter, open or close the browser or the box, and when an NPC "
            "takes a picture. Each frame where something changed gets a line (the camera's state, place, direction and field of "
            "view, the zoom, the player, the first-person body, the controls, the input context, the menus), with every menu "
            "opened or closed and every animation event of the player, and a line when another plugin moved the camera after "
            "the game's own camera update. Ends with a summary and the SKSE plugins loaded (names only). New each session.");
        Section("UI framework");
        Choice(v, "uiHost", "Drawn by", { { "auto", "The one installed" }, { "magelight", "Magelight UI" }, { "prismaui", "PrismaUI" } },
            "Which UI framework draws the box, the feed and the browser. The one installed: Oculory's Magelight download puts its page "
            "in Data/Magelight/Oculory, the PrismaUI download in Data/PrismaUI/views/Oculory, and the one whose page is there draws "
            "it (Magelight when both are). The pictures and avatars live beside the page; the first start with PrismaUI copies "
            "those taken under Magelight across. Takes effect the next time the game starts.");
        Note(std::string("Now drawn by ") + (Hosts::UsePrisma() ? "PrismaUI." : "Magelight UI."));
        Section("The box's look");
        Line("The box's font, colours, filters and tabs are set on its own gear page, in the box itself.");

        Section("This playthrough");   // 2.1.4
        Line("Oculory tells playthroughs apart (an ID kept with every save of one; a new game makes a new one) and numbers each "
             "save in it, with the one it goes on from, so an older save loaded and played on is a branch of its own. They are "
             "listed in SKSE\\Oculory\\sessions, beside the playthrough's journal. SkyrimNet or not.");
        if (const auto st = WorldChat::PlaythroughStatus(); !st.empty()) Note(st);
    }

    // World chat -------------------------------------------------------------------------------------------------------
    void WorldSwitch(const json& v)
    {
        if (const auto note = WorldChat::RowNote(); !note.empty()) {
            PushTextWrapPos(0.0f);
            TextColored(kWarn, "%s", note.c_str());
            PopTextWrapPos();
        }
        Toggle(v, "worldChat", "World chat",
            "Skyrim's notable people talk in a World channel of the chatbox, like a World of Warcraft world chat. Write "
            "to it with /1 or /world in front of a line, or switch the box to World with its World tab or by clicking "
            "Say. /w Name whispers to one of them, /r answers the last whisper; click a name to whisper, right-click it "
            "for more. Needs SkyrimNet.");
        FormClose();
    }
    // 2.1.4: SkyrimNet is optional. What only works through it (World chat's writers, its talks, its history, its events)
    // is greyed out until it is found; the rest of Oculory goes on without it.
    bool SnMissing() { return !SkyNet::Available(); }
    void SnNote(const char* a_what = "This needs SkyrimNet")
    {
        if (SnMissing()) Warn(std::string(a_what) + ", which isn't loaded: greyed out until Oculory finds it (it looks when the game starts).");
    }

    void TabActivity(const json& v)
    {
        SnNote("World chat's people write through SkyrimNet");
        Dep sn(SnMissing(), false);
        Section("Conversations");
        Slider(v, "wcAmbientMinutes", "They start a conversation every", 0.0f, 30.0f, "%.1f min", false,
            "About this often, new topics start on their own (0 = never). Their messages come at random intervals that "
            "add up to this time, not all at once. Waits while the game is paused.", true);
        Slider(v, "wcReplyCooldown", "Answers come over", 0.0f, 180.0f, "%.0f s", false,
            "Answers (to you, to a subject, to someone called out by @name) have their own timer, apart from the one above: "
            "one answer turn's messages come at random intervals that add up to this time, and more answers may follow "
            "after it. 0 = as soon as written.", false);
        Toggle(v, "wcReplyToPlayer", "Answer you", "When you write in World, those addressed (or with something to say) answer.");
        Slider(v, "wcMomentum", "Conversations go on", 0.0f, 90.0f, "%.0f%%", true,
            "The chance that, after a few messages, someone answers or chimes in again (lower each time).");
        Choice(v, "wcMerge", "One turn writes", { { "off", "One thing: a turn for everything" }, { "jobs", "The talk, with news and ads along" }, { "full", "A stretch of talk, with news and ads" } },
            "2.7.0: how much World chat gets out of one request to the model. Most of a request is the same whatever it is for: the channel, "
            "the rules, who is there. So news, ads, requests and the gods' words ride along with the next talk (within two and a half "
            "minutes), and a talk is a stretch of messages that answer each other, posted over the next minutes. When you write, or "
            "something happens, what is left of it is dropped and people turn to that. Your messages and whispers, reactions, pictures "
            "just taken and contest entries keep turns of their own: nobody waits for them. The first choice is how it was before.");
        {
            Dep d(Config::Get("wcMerge") != json("full"));
            Slider(v, "wcThreadLines", "Messages in a stretch, at most", 3.0f, 8.0f, "%.0f", true, "One person fewer than messages writes them, two more at the longest. More of them cost little more, but the later ones know less of what happened since.");
        }
        Note(WorldChat::LanesNote());
        Slider(v, "wcMaxLines", "Messages at a time, at most", 1.0f, 6.0f, "%.0f", true,
            "One request to the model writes this many messages at most (with stretches of talk: the answers to you alone): a new topic's spread over the conversation time, answers "
            "spaced as set above.");

        Section("What happens");
        Toggle(v, "wcReactToEvents", "Talk about what happens",
            "What happens (below) gets talked about by those it concerns, and is known to everyone in the channel.");
        {
            Dep d(!On(v, "wcReactToEvents"));
            Slider(v, "wcEventCooldown", "At most once every", 0.5f, 15.0f, "%.1f min", false,
                "Events that happen sooner wait and are talked about together.", true);
            Toggle(v, "wcEventQuests", "Your quests",
                "Quests you finish (misc tasks left out), when Deeds earn renown is off; with it on they are told as deeds. Quests "
                "you take up or move on are your own business: nobody in the channel hears of them.");
            Toggle(v, "wcEventDragonSouls", "Dragon souls", "Dragon souls you absorb.");
            Toggle(v, "wcEventDeaths", "Deaths (spoilers)",
                "Off: when someone in the channel dies, World chat only says they left the channel, and nobody talks of it. "
                "On: every notable death is announced the WoW Hardcore way (\"Nazeem the level 9 Redguard Merchant has been "
                "slain by Uthgerd the Unbroken in Whiterun!\") and talked about. A spoiler for deaths you have not seen.");
        }

        Section("Notices in World");   // 2.6.0: together; the box's gear page has them too
        Toggle(v, "mdMotdSay", "The message of the day", "From the day's two moderators, a Divine and a Daedric Prince, each morning of the game.");
        Toggle(v, "sbFriendShowRequests", "Friend requests between NPCs", "\"Friend request: Lydia > Mjoll the Lioness\" as a line of the Network's own. Requests to you always reach you.");
        Toggle(v, "sbFriendShowBlocks", "Who blocks whom", "\"Hulda blocked Nazeem on SkyBook.\" People who can't stand each other do, seldom: with their answer to a friend request, or out of the blue. "
            "Their friendship ends with it, and for three weeks neither sends the other a request or whispers to them.");
        Toggle(v, "sbFriendShowAnswers", "Their answers", "\"Mjoll the Lioness accepted (declined) Lydia's friend request.\"");
        Toggle(v, "ptSeeInvites", "Group invites between NPCs", "Who invites whom, the answer and how many are in the party. Invites to you always reach you.");
        Toggle(v, "wcShowLeft", "Who left the channel", "\"Nazeem left the channel.\"");
        Toggle(v, "wcFlareNotices", "Whose flare rises", "\"Lydia's resonator now burns Burnished (flare 2).\" At most one every 90 seconds.");
        Toggle(v, "lgNews", "Great achievements as news", "Gold, Aetherium, secrets, and whatever nobody in Skyrim had before.");
        Note("The same switches are on the chatbox's gear page, and they hide the lines already there. NPCs' whispers to each other: Whispers, above.");

        Section("News and the gods");
        Toggle(v, "wcNews", "Network news",
            "Now and then the Network itself posts harmless gossip about people in the channel (Maven got watered-down "
            "mead at the Bee and Barb and is furious!), and those it is about may answer. It changes nothing in the game.");
        {
            Dep d(!On(v, "wcNews"));
            Slider(v, "wcNewsMinutes", "News about every", 0.0f, 30.0f, "%.1f min", false,
                "About this often (0 = never). Waits while the game is paused.", true);
        }
        Toggle(v, "wcDivineComments", "Gods and Princes comment on mortals",
            "Now and then a Daedric Prince or a Divine in the channel speaks of a mortal: you, for a deed of yours (a "
            "quest, a dragon soul), or someone the news or the happenings named, true to their sphere. Needs the Daedric "
            "Princes and Divines in the channel (People tab).");
        {
            Dep d(!On(v, "wcDivineComments"));
            Slider(v, "wcDivineMinutes", "One about every", 0.0f, 60.0f, "%.1f min", false,
                "About this often (0 = never). Waits while the game is paused.", true);
        }
        Toggle(v, "lxQuote", "Gods quote the Lexicon in chat",
            "When something that was said or done runs into what the Lexicon says (spam, cruelty, a deal, how a thing works), a god "
            "who writes may quote it: the words turn blue, and a click opens the entry in a window, with a button to its page. "
            "You can quote it too: [[spam]] or [[spam|your own words]].");

        Section("The moderators");   // 2.4.0
        Toggle(v, "mdOn", "The gods keep order in World chat",
            "All the gods and Princes keep order in World; each game day a Divine and a Daedric Prince are the day's moderators. They step in when somebody posts the same thing over and over, keeps "
            "after one person only to hurt them, or tells where somebody is who keeps it back, and when you report someone (the menu on a "
            "name, or /report Name why). A warning first, then a curse; silence for three hours only the third time in a week. Nobody is banned.");
        {
            Dep d(!On(v, "mdOn"));
            Toggle(v, "mdMotd", "Message of the day", "Each morning of the game the day's two moderators, a Divine and a Prince, each have a word for everybody: on Skyrim.net's front page, on the moderators' page and as lines in World. One request to the model a game day; without one, they say something of their own.");
            Toggle(v, "mdStrict", "Strict", "They step in sooner. Off: quarrels and insults are what the channel is for.");
            Toggle(v, "mdNudeConsent", "Consent check on nude pictures of others", "Nude pictures of another person are allowed only if consensual. The pictured NPC can decide in character whether to report the poster, and moderators may also ask the poster if the subject consented. Non-consensual images are removed.");
            Toggle(v, "mdCaseRooms", "Private moderator case group chats", "Moderators pull the involved people (and you, only if you are involved) into a temporary private group chat (and Resolution Center docket) to hear the case, then close it with a brief public verdict summary.");
            Toggle(v, "mdExpandedActions", "Expanded moderation sanctions", "Beyond warnings, curses and silence, moderators can issue gold restitution fines, renown deductions, channel or media posting restrictions, ordered public apologies, post redactions, binding truces, and 24-hour probation.");
            Toggle(v, "mdNpcDisputes", "NPCs file Resolution Center reports on real wrongs", "When an NPC experiences a real Oculory wrong (non-consensual nude picture, repeated harassment, doxxing, or a real broken deal), they can file a case in the Resolution Center (never fabricated).");
            Choice(v, "mdCurses", "Curses", { { "off", "Off: warnings only" }, { "looks", "Words, pages and looks" }, { "all", "All of them" } },
                "All: they also happen to people: falls, dances, a chicken that pecks. Never to children, and never to anyone with a part in a "
                "running quest, or essential or protected (your followers aside): those only get curses on words, pages and looks. Only in a calm "
                "moment, without damage. What is seen on people is never saved, and a chicken left in a save is taken away after loading.");
            Toggle(v, "mdYou", "You can be cursed too", "And silenced. Off: the gods only warn you.");
            Slider(v, "mdHours", "A curse lasts", 1.0f, 72.0f, "%.0f game hours", true, "At once for the next one.");
            Slider(v, "mdEvery", "Falls, pecks and dances about every", 0.5f, 20.0f, "%.1f min", false, "Real minutes, only while you are near.");
            Toggle(v, "mdSounds", "Curses can be heard", "The bell, the chains, the dogs, the chicken.");
            {
                Dep s(!On(v, "mdSounds"));
                Slider(v, "mdVolume", "How loud", 0.0f, 100.0f, "%.0f%%", true, "");
            }
            CurseTest();
        }

        Section("Where people are");
        Toggle(v, "plOn", "Show where people are",
            "SkyBook pages and the card on a name show where somebody is, as openly as each of them wants: everyone, friends only or "
            "nobody. An innkeeper wants to be found, a thief does not, and some change their mind. In World chat nobody knows where "
            "another person is unless that shows it, they are together, or it was said.");
        {
            Dep d(!On(v, "plOn"));
            Choice(v, "plShare", "Who sees where you are", { { "public", "Everyone" }, { "friends", "Friends on SkyBook" }, { "private", "Nobody" } },
                "Your place on your own page and card. Those who travel with you never show more than you do.");
            Toggle(v, "plDox", "Telling a hidden place is doxxing",
                "Whoever tells World where somebody is who keeps it back (you too) loses renown, the person hides for some days and holds "
                "it against them, and a god soon speaks up about it. It has to be said of them (\"Lydia is in Riften\"): a tag, or where the "
                "writer is themselves, is nothing. Where somebody lives or works is no secret. If a god is wrong, tell them so in World: "
                "they look at it again.");
        }

        Section("Whispers");
        Toggle(v, "wcNpcWhispers", "NPCs whisper to you",
            "Someone whispers to you unasked when they decide to (World chat > Decisions): you wrote to or about them, someone wrote "
            "about you, or they want something from you. Only people who know you do. Often nobody does. A merchant whispers you an offer only when you asked in World for something they "
            "have in stock (\"WTB ebony ingot\", \"anyone selling a healing potion?\"). Answer with Shift+click on the name or /r.");
        Toggle(v, "wcNpcWhispersBetween", "See NPCs whisper to each other",
            "Two NPCs whisper when one of them has something to say to the other alone (World chat > Decisions), or a merchant "
            "answers someone who asked for something they have: "
            "\"[A] whispers to [B]: ...\", shown a little faded.");
        {
            Dep d(!On(v, "wcNpcWhispers") && !On(v, "wcNpcWhispersBetween", false));
            Slider(v, "wcNpcWhisperMinutes", "Whispers at most every", 0.0f, 30.0f, "%.1f min", false,
                "How often someone may (0 = never), if someone has decided to; the same person waits ten minutes. Waits while the game is paused.", true);
        }
        Toggle(v, "wcAsked", "They message the chat when asked",
            "Ask someone in a talk to message someone through the world chat (\"tell your mother how you are\") or to post in "
            "World, and they do: SkyrimNet's actions get Oculory_WorldChat, and the one whispered answers. Needs "
            "SkyrimNet's actions on. A whisper you asked for always shows, even with See NPCs whisper to each other off.");

        Section("Ads and requests");
        Toggle(v, "wcTradeChannel", "Trade has a channel of its own",
            "What is bought, sold and offered goes in the chatbox's Trade tab (/2 or /trade), and World stays for everything else. "
            "Off: trade posts are part of World, as before.");
        {
            Dep d(!On(v, "wcTradeChannel"));
            Toggle(v, "wcTradeInWorld", "Show trade posts in World too", "Your own always show there.");
        }
        Toggle(v, "wcAds", "Ads and requests",
            "Skyrim's merchants, trainers, services and quest givers post in World. Anyone ignored or dead is left out; "
            "whisper one of them to talk to them.");
        {
            Dep d(!On(v, "wcAds"));
            Slider(v, "wcAdMinutes", "One about every", 0.0f, 30.0f, "%.1f min", false,
                "About this often someone advertises or asks for help (0 = never). Waits while the game is paused.", true);
            Toggle(v, "wcAdsTrade", "Merchants and trainers",
                "WTS ads for an item from a merchant's actual stock at its value; trainers offer their skill and level "
                "(Faendal: Adept level Archery in Riverwood).");
            Toggle(v, "wcAdsWanted", "People ask for things (WTB)",
                "Anyone of the channel may post that they want to buy something or need work done: a blade mended, a wound healed, a "
                "potion brewed, a bard, a guard, passage. A merchant who has the thing in stock, at its price, or someone of that "
                "trade answers a minute or two later.");
            Toggle(v, "wcAdsServices", "Services",
                "Bards, innkeepers (rooms 10 gold), carriage drivers, horses (1000 gold), the boat to Solstheim, swords for "
                "hire (500 gold), stewards' houses until you own them, weddings at the Temple of Mara, fences and mills "
                "buying firewood.");
            Toggle(v, "wcAdsQuests", "Quest givers",
                "People of the hold you are in who have a quest you have not begun ask for help, from SkyrimNet's quest "
                "leads (their dialogue as the game offers it now; main quests left out). Each quest at most twice a save. "
                "Needs SkyrimNet's Dialogue Actions on.");
            Toggle(v, "wcJobs", "Jobs, contracts & services exchange",
                "Enables the Oculory Jobs & Services Exchange (http://skyrim.net/jobs): permanent, temporary, apprentice, "
                "and freelance employment contracts, autonomous NPC hiring & payroll, and self-employed listings.");
            Toggle(v, "wcCraftOrders", "Custom smithing, alchemy & enchanting orders",
                "Lets you commission real craftable weapons, armor, potions, poisons, and enchanted gear by quantity (1-20) "
                "from Skyrim's smiths, alchemists, and court wizards — collected in person or delivered by Oculory Courier.");
            Toggle(v, "wcJobsSeverBridge", "Sync with SeverActions Enterprises & Economy",
                "When SeverActions 4.9.6+ is installed, hiring on your enterprise vacancies registers real SeverActions retainers, "
                "Collect-in-Person craft orders sync bidirectionally with SeverActions' CommissionStore, Oculory Jobs gold flows are "
                "recorded in the SeverActions Cash-Book Ledger, and you can collect escrow, pay arrears, or collect steward vaults from Oculory Jobs.");
            Dep f(!On(v, "wcFlare"), false);
            Slider(v, "wcAdFlare", "Blue broadcasts from flare", 0.0f, 10.0f, "%.0f", true,
                "An ad rings out in the announcement blue only from someone whose flare is at least this (2 = Burnished); below "
                "it the same post goes out as an ordinary one. Network news is not affected. Each ad adds to its writer's "
                "renown, so a merchant who keeps advertising earns the blue in time. 0 = every ad is blue. Needs Flare on "
                "(Standing page).");
        }
    }
    void FolderButton(const char* a_label, const char* a_kind);
    void TabWriting(const json& v)
    {
        SnNote("How World chat's people write goes to SkyrimNet");
        std::optional<Dep> sn;
        sn.emplace(SnMissing(), false);
        Section("Chat speak");
        Toggle(v, "wcWow", "WoW chat speak",
            "lol, lmao, gg, glhf, brb, afk, wts, lfg, noob... and gamer slang (poggers, sadge, copium, kekw, skill issue...), "
            "typos, caps and !!!1. Used for emphasis, not in every line.");
        Toggle(v, "wcBrainrot", "Brainrot", "skibidi, rizz, gigachad, sigma, no cap, fr fr, bussin, aura, cooked, rent free... Both can be on.");
        Toggle(v, "wcModernMemes", "Modern memes",
            "The memes of the day: six seven, let him cook, -1000 aura, delulu is the solulu, he tryna ignore it, huss huss huss... "
            "Some turns the writers get four of them, each with a short guide: what it means, and when and what for people "
            "post it. At most one per answer, only where it fits, in Skyrim's terms, and not one just used. The list is "
            "SKSE/Plugins/Oculory/modern_memes.json: add your own, it is read again when it changes.");
        if (On(v, "wcModernMemes"))
            Slider(v, "wcModernMemesChance", "How often (posts)", 5.0f, 100.0f, "%.0f%%", true,
                "In how many of a hundred World chat turns the writers get some memes to pick from. They need not use one.");
        Toggle(v, "wcMemeTalk", "Modern memes in talks too",
            "People may say one out loud in SkyrimNet's talks, as you would quote a joke you read, with a guide to how each is "
            "said. Never in grief, danger or a tender moment. Off: only in writing.");
        if (On(v, "wcMemeTalk"))
            Slider(v, "wcMemeTalkChance", "How often (talks)", 5.0f, 100.0f, "%.0f%%", true,
                "In how many of a hundred spoken answers the speaker has some memes in mind. They need not say one.");
        if (On(v, "wcModernMemes") || On(v, "wcMemeTalk")) Note(std::format("{} memes in modern_memes.json.", ModernMemes::Count()));
        Toggle(v, "wcEmoji", "Emojis",
            "Ordinary emojis and 50 Skyrim ones, a mudcrab in 18 moods among them (:sweetroll:, :fusrodah:, :arrowknee:, :chicken:, :bucket:, :wabbajack:...), drawn in the box.");
        {
            Dep d(!On(v, "wcEmoji"));
            Toggle(v, "wcOwnEmojis", "Your own emojis too",
                "People use the emojis you made, in what they write and as reactions, by what you said they mean. Off: only you do, and "
                "people read what they mean in place of them.");
        }
        FolderButton(std::format("Emojis of your own: {}", Emojis::Count()).c_str(), "emojis");
        Note("To make one: the smile at the end of the line you type in, then Yours, then the + (a picture from your PC or the clipboard, a "
             "name, what it means, a category). The pencil on one of them changes or deletes it. Many at once: Add many there, or drop pictures, "
             "folders, .zip or .7z files on the game's window while that tab is open; you look through them before any is kept. A thousand at most.");
        Toggle(v, "wcAscii", "Text faces", "¯\\_(ツ)_/¯, (╯°□°)╯︵ ┻━┻, ( ͡° ͜ʖ ͡°), ಠ_ಠ, (づ｡◕‿‿◕｡)づ, o7, <3 and other kaomoji, now and then.");
        Toggle(v, "wcMarks", "Marked words", "People mark a word now and then, as on Discord: bold, italic, underlined, struck out for a joke, hidden until clicked, or a quote. Off: only you do.");
        Toggle(v, "wcHashtags", "Hashtags", "Now and then a hashtag meme made up for the moment: #ulfricsucks, #justiceforlydia, #sweetrollgate.");

        sn.reset();   // who knows whom and SkyBook friends work without SkyrimNet too
        Section("Who knows whom");
        Toggle(v, "wcFamiliarity", "People know each other only as well as they really do",
            "Oculory keeps, with your save, how each pair of people knows each other, and adds to it as things happen: family and "
            "lovers, friends, rivals and enemies (from the game's own relationships), fellow guild or order members, people of "
            "their own town, travelling together with you, talking to each other (SkyrimNet's talks and memory of shared "
            "moments), and replies, names, reactions, whispers and party chat on the network. World chat's writers know each "
            "other only that well (the famous by reputation, everyone else as strangers) and write from where they are; "
            "SkyBook's profiles show it (Knows); whispers and the Sandbox's profile browsing lean on it.");
        {
            Dep d(SnMissing(), false);
            Toggle(v, "wcTiesInTalks", "Tell it in SkyrimNet's talks",
                "The one speaking in a SkyrimNet talk also knows whom they know and how (their character bio: "
                "character_bio/7160_oculory_ties), so a talk agrees with what they write on Oculory.");
        }
        Note(std::format("{} pair(s) kept in this save.", Familiarity::Count()));

        Section("SkyBook friends");   // 2.1.4
        Toggle(v, "sbFriends", "People have friends on SkyBook",
            "NPCs send each other friend requests for reasons of their own, and the one asked decides on the answer (World chat > "
            "Decisions); NPCs who know you may send you one, and you can send them from SkyBook (a profile's Add friend), the "
            "name menu or /friend add Name. Friends show on SkyBook's profiles, and who knows whom counts them. /friends lists "
            "yours; /friend accept|decline|remove Name.");
        if (On(v, "sbFriends")) {
            Slider(v, "sbFriendMax", "Friends each keeps at most", 5.0f, 200.0f, "%.0f", true, "A request to someone with this many is turned down.");
            Toggle(v, "sbWalls", "Friends write on each other's pages",   // 2.5.0
                "On SkyBook: people on their friends' pages and on yours, and you on theirs. Whoever's page it is answers under it.");
            {
                Dep d(!On(v, "sbWalls"));
                Slider(v, "sbWallsDay", "Posts on pages a game day, at most", 0.0f, 30.0f, "%.0f", true, "They write and answer when they decide to (World chat > Decisions). What you write always gets an answer.");
            }
            Toggle(v, "sbFriendToPlayer", "NPCs may send you requests", "Only those with a reason to: they travel with you, met you, whispered or wrote with you.");
        }

        sn.emplace(SnMissing(), false);
        Section("Replies");
        Toggle(v, "wcReplies", "Reply to posts, not @Name",
            "An NPC answering a post replies to it: the box shows the post they answer above their words (its writer's name, a "
            "few lines of it, a small picture for a selfie or photo); click it to find the post. @Name is then for talking to "
            "someone in public, not for answering a post: a reply needs no @ of the one it answers, and a message that starts "
            "with @Name right after that person's post becomes a reply to it. How many lines of the post show is set on the "
            "box's gear page (Replies).");

        Section("Adult talk");
        Toggle(v, "wcNsfw", "NSFW (adult talk)",
            "Off by default. On, World chat is an adults' channel: swearing and crude words, dirty jokes, innuendo and adult "
            "subjects (sex, drink, skooma, gore), each person still in their own way. Children leave the channel while it is "
            "on. Off, they keep to Skyrim's mild curses and no sexual talk.");
    }
    void TabNetwork(const json& v)
    {
        SnNote();
        Dep sn(SnMissing(), false);
        Section("In SkyrimNet's dialogue");
        Toggle(v, "wcRemember", "They remember the chat",
            "Each conversation becomes a SkyrimNet memory for those who wrote in it and for your followers, and each "
            "whisper for the one you whispered, so they can bring it up face to face.");
        Toggle(v, "wcRecall", "NPCs recall the world chat in a talk",
            "When you talk to someone, SkyrimNet is told what they wrote in World themselves (their last posts, kept "
            "with the save), what was written to or about them, your whispers with them, and the channel's latest lines. So "
            "someone who asked for help in World knows it when you come to them.");
        {
            Dep d(!On(v, "wcRecall"));
            Toggle(v, "snSmart", "Only what the talk needs",
                "They are reminded of the newest few posts, and of older ones the talk touches: a name, a thing, a place that was just said. Asked about the network they get much more, "
                "and their whole SkyBook page. Memories get their own posts and what was written to them. Saves most of what Oculory adds to SkyrimNet's prompts; the two counts below are then the most they get. "
                "Off = all of it, every time.");
            {
                Dep smart(!On(v, "snSmart"));
                Slider(v, "snSmartBack", "Look back over", 50.0f, 1000.0f, "%.0f posts", true,
                    "How many of World's posts are searched for those a talk touches. Further back costs next to nothing: only what fits is given, a few posts, each with its day and time, "
                    "and none that SkyrimNet's own history already tells them. The chatbox has to keep as many (History).");
            }
            Slider(v, "wcRecallOwn", "Their own posts", 0.0f, 250.0f, "%.0f", true,
                "How many of their own last posts they are reminded of in a talk (up to 250 are kept). With \"Only what the talk needs\" off, every one is part of each of their replies' prompt.");
            Slider(v, "wcRecallChannel", "The channel's latest", 0.0f, 250.0f, "%.0f lines", true,
                "How many of World's latest lines they know in a talk. With \"Only what the talk needs\" off, every one is part of each of their replies' prompt.");
        }
        Slider(v, "wcTalkChance", "Posts come up in talk", 0.0f, 100.0f, "%.0f%%", true,
            "The chance that a post by you or by someone beside you is brought up out loud in ordinary SkyrimNet dialogue: "
            "the one who posted mentions it to those around, or a follower or someone close by points out they saw it on "
            "their resonator (for your posts, they bring it up with you). At most one in 90 seconds. 0 = never. Needs "
            "SkyrimNet's plugin API 20.");

        Section("What Skyrim knows of it");
        Toggle(v, "wcAware", "Everyone knows the network exists",
            "SkyrimNet world knowledge: NPCs know Skyrim's notable people share this chat (common folk are not in it).");
        {
            Dep d(!On(v, "wcAware"));
            Toggle(v, "wcLore", "With a lore reason for it",
                "The Dwemer machinery beneath Skyrim never stopped: Blackreach and the old tonal works still hum, and Dwemer "
                "resonators found in the ruins send words through that hum. Already there in a new game; nothing to unlock. "
                "Also told to those in the chat.");
        }
    }
    void TabPeople(const json& v)
    {
        Section("Who is in the channel");
        Toggle(v, "wcCourts", "Jarls and their courts", "Jarls, stewards, housecarls, court wizards and the great families.");
        Toggle(v, "wcFactions", "Guild and faction leaders", "Companions, College, Thieves Guild, Dark Brotherhood, Bards College, Legion, Thalmor, Greybeards, Blades, Dawnguard, Silver Hand.");
        Toggle(v, "wcLegends", "Main quest, DLC and legends", "Alduin, Paarthurnax, Miraak, Harkon, Valerica, Serana, Neloth, the heroes of Sovngarde, M'aiq and more.");
        Toggle(v, "wcModDragons", "Named dragons from mods", "Opt-in: auto-detect unique named dragons added by installed mods (such as Wyrmstooth or Legacy of the Dragonborn). Off by default so modded bosses and spawns stay out of World chat.");
        Toggle(v, "wcDivines", "Daedric Princes and the Divines", "All seventeen Princes and the Nine Divines. They post rarely.");
        Toggle(v, "wcFollowers", "Your followers", "While they follow you.");
        Toggle(v, "wcMet", "Unique NPCs you have talked to", "Through SkyrimNet, the last 40.");
        Toggle(v, "wcNotables", "Notable townsfolk",
            "Housecarls, the great families' kin, smiths, innkeepers, bards and the people Skyrim's stories keep coming "
            "back to: Lydia, Nazeem, Ysolda, Belethor, Mjoll, Erandur, Uthgerd and many more.");
        Toggle(v, "wcQuestGivers", "Quest givers of your hold",
            "Those in the hold you are in who have a quest you have not begun (SkyrimNet's quest leads), so they can "
            "ask for help themselves. They leave once their quest is begun.");
        Pick(v, "wcLocals", "Merchants, trainers and services", { "None", "Of your hold", "All of Skyrim" }, 1,
            "Every unique merchant, trainer, innkeeper, bard, carriage driver, stablemaster, sword for hire and "
            "fence: of the hold you are in (they change as you travel), or of all Skyrim (several hundred).");

        Section("Names");
        Toggle(v, "wcTitles", "Titles before names",
            "Jarl Balgruuf the Greater, Arch-Mage Savos Aren, Harbinger Kodlak Whitemane, Steward Proventus Avenicci: "
            "a title in front of the name in the box, as WoW shows one. Clicking a name still gives @ and the name alone.");

        Section("Add someone");
        if (Action("The NPC under your crosshair", "Add##wcAddCross", {}, "Look at someone and add them to the channel.")) WorldChat::AddCrosshair();
        {
            static char addName[96] = {};
            const char* label = "By name";
            const char* tip = "Anyone, even someone who is not in the game: they join under that name.";
            const auto row = RowName(label);
            SetNextItemWidth(std::max(80.0f, GetContentRegionAvail().x - 60.0f));
            InputText("##wcAddName", addName, sizeof(addName));
            SameLine();
            if (Button("Add##wcAddName") && addName[0]) {
                WorldChat::Add(addName);
                addName[0] = 0;
            }
            RowEnd(row, label, tip);
        }
        if (const auto note = WorldChat::MenuNote(); !note.empty()) Note(note);
    }
    // 2.7.0: what people decide for themselves (Minds.cpp)
    void TabDecisions(const json& v)
    {
        SnNote("People decide through SkyrimNet's model");
        Dep sn(SnMissing(), false);
        Section("What people decide for themselves");
        Toggle(v, "cmOn", "People make up their own minds",
            "Every few minutes some of the channel's people think about what they want on the network, each from who they are "
            "(SkyrimNet's biography), what has just happened to them and whom they know: whom to befriend, whom to turn down or "
            "block, whom to invite or whisper to, what to save for and buy in the Flare shop, which quest to go for, what to write "
            "on their page. One request to the model does it for many people. Off: none of that happens on its own.");
        Dep on(!On(v, "cmOn"));
        Slider(v, "cmMinutes", "A turn every", 0.0f, 60.0f, "%.0f min", true, "0: never on its own. An NPC who is asked something answers in the next turn; you are answered at once, as before.");
        Slider(v, "cmPeople", "People in a turn", 4.0f, 30.0f, "%.0f", true,
            "Whoever has something to answer or something happen to them comes first; a quarter of the places go to the quiet ones, "
            "so everybody gets a turn in time. Each person costs about 425 tokens, and the turn about 900 besides.");
        Choice(v, "cmBusy", "How much comes of it", { { "calm", "Calm: most do nothing" }, { "normal", "Normal: about a third do nothing" }, { "busy", "Busy: most do something" } },
            "Also how many friend requests, whispers, purchases and so on one turn may bring.");
        TextField(v, "cmVariant", "LLM row for it", "", "A SkyrimNet row of its own for these turns. Empty uses Oculory's row. A model that keeps many people apart does it best.");
        Section("What they may do");
        Toggle(v, "cmShop", "Save for, buy and wear things of the Flare shop", "With the points they earned, at your prices. Whoever wants something they can't pay yet saves for it and buys it once they can.");
        Toggle(v, "cmQuests", "Go for quests and contests", "Whoever sets out for one writes or reacts more until it is done.");
        Toggle(v, "cmPages", "Write a status and a few words about themselves", "On their SkyBook page, and the status on the card of their name. Yours: /status and /about, or on your page.");
        Note("Friend requests: World chat > Writing. Whispers: World chat > Activity. Invitations: World chat > Parties.");
        Section("Who they are");
        Toggle(v, "cmBios", "World chat's writers get their biography", "What they are like and what they want, from SkyrimNet, beside the way they speak: about 250 tokens for each of up to three people a turn.");
        Section("What they have in mind");
        if (Action("Let some of them think now", "Now##cmNow", {}, "The next turn at once.")) Minds::Now();
        Note(Minds::Status());
        static json s_list = json::array();
        static double s_at = -10;
        if (const double now = GetTime(); now - s_at > 3.0) s_at = now, s_list = Minds::List();
        if (s_list.empty()) return;
        FormClose();
        if (BeginTable("##cmList", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
            TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            TableSetupColumn("What they are after", ImGuiTableColumnFlags_WidthStretch, 1.8f);
            TableSetupColumn("Saves for, goes for", ImGuiTableColumnFlags_WidthStretch, 1.1f);
            TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 1.5f);
            TableHeadersRow();
            for (const auto& p : s_list) {
                TableNextRow();
                TableNextColumn();
                TextWrapped("%s", p.value("name", std::string{}).c_str());
                TableNextColumn();
                TextWrapped("%s", p.value("aim", std::string{}).c_str());
                TableNextColumn();
                const auto wish = p.value("wish", std::string{}), quest = p.value("quest", std::string{});
                TextWrapped("%s", (wish + (wish.empty() || quest.empty() ? "" : "; ") + quest).c_str());
                TableNextColumn();
                TextWrapped("%s", p.value("status", std::string{}).c_str());
            }
            EndTable();
        }
    }
    // 2.3.0: what people live from, and what they agree on
    void TabWork(const json& v)
    {
        Section("Work and trade");
        Toggle(v, "ecOn", "Everyone has a living",
            "Smiths, farmers, innkeepers, hunters, bards and the rest work, buy and sell by the game's clock, wherever you are: goods, "
            "prices, good weeks and bad ones, kept in Oculory's own books. No shop, chest or purse of the game is touched and no request goes "
            "to the model. SkyBook shows each one's work and since when, and has a page for every shop, inn, mill and mine.");
        {
            Dep d(!On(v, "ecOn"));
            Toggle(v, "ecAds", "They sell what they make", "Makers offer their goods in Trade at the market's price, and ask for what their trade runs short of.");
            Toggle(v, "ecTroubles", "Things go wrong", "Every 3 to 9 days of the game somewhere a mine floods, wolves drive off the game or a cart goes in a river, and prices follow.");
            Toggle(v, "ecNews", "Shortages and prices are news", "The Network tells of them.");
            Toggle(v, "ecNames", "Businesses without a name get one",
                "A business is called what the game calls its place (The Bannered Mare). An NPC's that stands in no such place gets a name from the model, "
                "once: one short request each. Yours: type one on its SkyBook page, or press Suggest a name there.");
            Toggle(v, "ecEnterprises", "SeverActions: Enterprises",
                "With SeverActions' Enterprises installed: whoever works for you, or for another NPC, has that job here too, with the date they "
                "were hired. They join World chat, sell for the business in Trade, and the business has a page on SkyBook, which you can name there.");
        }
        Section("Offer cards");
        Toggle(v, "dcOn", "Things for sale come with a card",
            "Ads in Trade and answers to requests show the thing itself, how many are left and the price, with Buy, Haggle and Refuse under it. What "
            "happens to it changes the card where it stands, and when all are gone it says SOLD OUT. Haggling is Oculory's own arithmetic: trading "
            "costs no tokens. What you buy is real: your gold for the real thing. Pictures need Phantasm.");
        {
            Dep d(!On(v, "dcOn"));
            Toggle(v, "dcPlain", "Posts in their own words too", "A post that sells or asks for something gets its card whoever wrote it: Oculory reads the names and prices in it and finds the things among the game's. Several things are a row of small buttons. "
                "Whoever asks for something you have buys it from you. A room or a lesson has Rent or Train, which are the game's own.");
            {
                Dep t(!On(v, "wcTradeChannel"));
                Toggle(v, "dcInWorld", "Show them in World too", "Off: a trade post seen in World is only its words; the card is in the Trade channel. What is offered to you, in a whisper or in its own window, always shows. Also on the chatbox's gear page.");
            }
            Toggle(v, "dcSell", "You sell too", "Sell something on the Trade tab, or Offer something in the menu on a name. People buy at what a thing is worth to them, with their own purse.");
            {
                Dep t(!On(v, "dcSell"));
                Toggle(v, "dcFavourites", "Favourites are for sale too", "The list to sell from has your favourites as well. What you wear, improved, enchanted, renamed or poisoned, and what a quest needs, is never in it; it says how much is held back and why.");
                Toggle(v, "dcStolen", "What you stole, too", "Things that belong to somebody else are in the list as well. Nobody in the channel asks where they come from.");
            }
            Toggle(v, "dcWords", "The model writes the ads", "Off: the few words over a card come from a list. On: each ad is a request to the model, as before.");
            Toggle(v, "dcPop", "A window for offers to you", "An offer to you, or a bid for something of yours, opens beside your avatar as well. Shift and the open key put the cursor in its own line: a price there is your haggle, \"deal\" and \"no\" are the buttons, and anything else goes to whoever you trade with.");
            Dep w(!On(v, "dcPop"));
            Choice(v, "dcSide", "Where it opens", { { "drag", "Where I drag it" }, { "left", "Left of the avatar" }, { "right", "Right of it" }, { "top", "Above it" }, { "below", "Below it" } },
                "Where I drag it: at first left of your avatar, or right of it when there is no room. The others go to the other side when there is no room.");
            if (v.value("dcSide", std::string("drag")) == "drag" && Action("Its place", "Back beside the avatar", {}, "Forgets where you dragged it.")) {
                Config::Set("dcPos", json{ { "x", -1.0 }, { "y", -1.0 } });
                Util::Task("Offer window", []() { WorldChat::PushPage(); });
            }
        }
        Section("Storefronts, delivery & receipts");
        Toggle(v, "stOn", "Merchant storefronts & courier delivery",
            "Merchants and businesses link their live Skyrim store tab (http://skyrim.net/store) on Trade ads and SkyBook pages. "
            "Browse real vendor chests & inventories, order items with 1-3 day hold-distance courier delivery, track official receipts "
            "(1,000 per business, 100 per NPC), request refunds on lost parcels, and escalate rejected refunds to the Resolution Center.");
        {
            Dep d(!On(v, "stOn"));
            Slider(v, "stLostChance", "Lost-in-transit parcel chance (%)", 0.0f, 35.0f, "%.0f%%", true,
                "Base percentage chance a courier shipment suffers full or partial loss on the road (scaled by delivery distance "
                "and route hazards like The Reach, The Pale, The Rift, or Solstheim). Affected orders can be refunded or disputed.");
            Slider(v, "stErrorChance", "Merchant shipping error chance (%)", 0.0f, 25.0f, "%.0f%%", true,
                "Chance a delivered order arrives short-shipped, with the wrong item packed, or swapped with another Skyrim "
                "customer's parcel. Automatic arrival inspection notifies both parties and attaches evidence for refunds or disputes.");
            Toggle(v, "stNpcOrders", "NPCs place store orders too",
                "NPCs occasionally order supplies from Skyrim's storefronts, building real receipt histories and occasionally filing lost-package disputes.");
        }
        Section("Deals");
        Toggle(v, "dlOn", "Requests end in deals",
            "Whoever asks for a thing or for work, and whoever answers, settle it in a whisper: they haggle, agree or not, and the gold changes "
            "hands in Oculory's books. Most deals are kept; the others have a story. An offer whispered to you: /deal takes it, for your real gold "
            "and the real thing from that merchant's chest.");
        {
            Dep d(!On(v, "dlOn") || !On(v, "ecOn"));
            Toggle(v, "dlBeatings", "Grudges in other hands",
                "Someone cheated or mocked may whisper to a sellsword or a thief to give the other a beating. Whoever gets one is laid up for some days "
                "and complains about it in World. Nothing happens to them in the game itself. Never children, the gods or you.");
            Toggle(v, "dlBounties", "Bounties on bandits", "People pay sellswords to deal with nameless bandits, and the Network tells how it went.");
            Toggle(v, "dlDeaths", "Some of them really die",
                "Off by default, and not undone but by an older save. Now and then a bounty falls on a named bandit far from you, who is not of the channel, "
                "essential to nothing, in no quest, sells nothing and is nobody you have met.");
        }
        Section("After dark");
        {
            Dep d(!On(v, "wcNsfw") || !On(v, "ecOn"), false);
            Toggle(v, "ecNsfw", "Company for coin",
                "Needs NSFW (Writing). Courtesans are a trade like any other: they advertise with a wink, people ask for them, and the rest is settled in a "
                "whisper. Grown-ups only, by their own choice, and nothing is described. SeverActions' courtesans come by themselves; others by name:");
            static char names[256] = {};
            const auto now = Config::Get("ecCourtesans");
            if (!IsAnyItemActive()) {
                std::string all;
                for (const auto& n : now.is_array() ? now : json::array()) {
                    if (n.is_string()) all += (all.empty() ? "" : ", ") + n.get<std::string>();
                }
                std::snprintf(names, sizeof(names), "%s", all.c_str());
            }
            const auto row = RowName("Who");
            InputText("##ecCourtesans", names, sizeof(names));
            if (IsItemDeactivatedAfterEdit()) {
                json list = json::array();
                std::stringstream in{ std::string(names) };
                for (std::string n; std::getline(in, n, ',');) {
                    if (n = Util::Trim(n); !n.empty()) list.push_back(n);
                }
                Save("ecCourtesans", list);
            }
            RowEnd(row, "Who", "Names with commas between them. Children are never taken, whatever is written here.");
        }
    }
    // 2.5.0
    void TabGames(const json& v)
    {
        const bool ledger = On(v, "lgOn");
        if (!ledger) Note("Quests and special events are counted by the achievements, which are off (Achievements).");
        Section("Quests");
        Toggle(v, "qsOn", "Quests of the day and the week",
            "Each morning of the game a god, a Prince or a living dragon asks everybody for something, and once a week for something bigger: sell ten things, post three "
            "photos, make two friends, clear a dungeon. Whoever does it gets Flare points and renown, you and the people of the channel alike; where only you can do a thing, "
            "for them a good day at their own trade counts. The list is SKSE/Plugins/Oculory/games.json: change it or add your own.");
        {
            Dep dn(!On(v, "qsOn"));
            Slider(v, "qsDayMin", "A day, at least", 0.0f, 5.0f, "%.0f", true, "Quests of the day. The first comes in the morning, the others in the course of the day.");
            Slider(v, "qsDayMax", "A day, at most", 0.0f, 5.0f, "%.0f", true, "Beyond the least, each is one god's turn, and whether they take it depends on their mood. Several at once pay less each, so a day is worth about as much as before.");
            Slider(v, "qsWeekMin", "A week, at least", 0.0f, 5.0f, "%.0f", true, "Quests of the week.");
            Slider(v, "qsWeekMax", "A week, at most", 0.0f, 5.0f, "%.0f", true, "Quests of the week.");
        }
        Toggle(v, "qsMoods", "As the gods are in the mood", "Each god has a temper (Peryite never misses a day, Sanguine can hardly be bothered) and a mood: many who did what they asked please them, nobody makes them sulk. "
            "A keen one pays more; a lazy one comes late, writes little and pays less, or leaves it altogether, which the page tells. For quests and challenges. Off: always as many as the most.");
        Toggle(v, "qsNotices", "A card under the hosts' posts", "Under every post of a host about what they have set: its name, whether it is new, what is to be done, until when, what it is worth, how far you are or how many are in it, "
            "Enter on a challenge, and a link to its place on the page Quests and challenges. Off: their words alone.");
        {
            Dep dq(!On(v, "cmQuests", true) || !On(v, "cmOn", true));
            Slider(v, "qsShare", "People who go for one", 0.0f, 100.0f, "%.0f%%", true,
                "Of those who write in World, how many at most take on a quest or a contest on a game day (40% by default). They choose by who they are and what they want points for, really work on it, say how it goes, ask, compare and brag. 0: none. Needs What people decide for themselves.");
        }
        Toggle(v, "qsNews", "Winners are news", "The Network tells who was first and who won.");
        Section("Challenges");
        Toggle(v, "chOn", "Challenges of the day and the week",
            "Contests with a deadline and one winner: the meme of the day, the ugliest selfie, the worst pickup line, a complaint to a god. People answer the host's post with "
            "their entry, once each, and so can you (Enter this, on the card under the post, or /enter for words). The channel votes with likes, dislikes and hype; the three best go to the host, "
            "who picks one, may overrule the crowd, and says why. With fewer than three entries it goes on once, then is called off, not without a complaint. Needs SkyrimNet.");
        {
            Dep d(!On(v, "chOn"));
            Slider(v, "chDayMin", "A day, at least", 0.0f, 5.0f, "%.0f", true, "Challenges of the day.");
            Slider(v, "chDayMax", "A day, at most", 0.0f, 5.0f, "%.0f", true, "Challenges of the day. No god or dragon hosts two at once. Each is a contest of its own, with its entries and a verdict: more of them use more requests to the model.");
            Slider(v, "chWeekMin", "A week, at least", 0.0f, 5.0f, "%.0f", true, "Challenges of the week.");
            Slider(v, "chWeekMax", "A week, at most", 0.0f, 5.0f, "%.0f", true, "Challenges of the week.");
            Slider(v, "chEntries", "NPCs who take part, about", 3.0f, 15.0f, "%.0f", true, "Each writes one turn of World chat's LLM row; a picture is taken or drawn as for any other post. Fewer in each when several are on.");
            Toggle(v, "chVision", "The host sees the pictures", "The three best pictures go to the model with the verdict (SkyrimNet's vision row). Off, or without one: the host goes by their descriptions.");
        }
        Section("Special events");
        Toggle(v, "evOn", "Something out of the ordinary, now and then",
            "Ten of them: a day of double Flare points, a sale in the Flare market, two factions against each other, a riddle, someone in hiding, a dragon hunt, the best selfie "
            "of all Skyrim. Bigger rewards, and for some a thing to wear that cannot be bought.");
        {
            Dep d(!On(v, "evOn"));
            Slider(v, "evMin", "Not sooner than after", 1.0f, 30.0f, "%.0f game days", true, "Since the last one.");
            Slider(v, "evMax", "Not later than after", 1.0f, 60.0f, "%.0f game days", true, "A day between the two is drawn.");
        }
        Section("The hosts");
        Toggle(v, "qsModel", "They choose and announce in their own words",
            "One request to the model each time something new is set: the host picks from what can really be done today and writes the announcement. Off: drawn at random, with ready words.");
        Slider(v, "qsHostPosts", "Posts of their own a game day", 0.0f, 6.0f, "%.0f", true,
            "Whoever has set something looks after it: each host says something about it unasked, at most so often a game day (2 by default; all of them together four times that): how it is done, how it stands, a nudge before the end, praise, a tease. Never two hosts in a row, not in a busy channel, and in place of another god's word. 0: none. Whoever asks what there is to do is answered by a host whatever is set here.");
        Choice(v, "qsDragons", "Dragons", { { "all", "Every one that lives" }, { "met", "Those you have met" }, { "off", "None" } },
            "Alduin, Paarthurnax, Odahviing and Durnehviir, as long as they live. They only set quests and challenges: no moderating, no curses.");
        Note("Win or finish often for the same host and you are their champion, until somebody pleases them more.");
        Section("The Hall of Echoes");
        Note("Every winner, with the verdict and the two who came next, at skyrim.net/hall. Each has a code such as H27: write it in World and everyone knows what you mean. "
             "Kept outside the save, one for each playthrough; an older save hides what came later.");
        Toggle(v, "hallComments", "People comment there", "Mostly on the newest, and on an old one somebody has just brought up. Two or three people a request.");
        {
            Dep d(!On(v, "hallComments"));
            Slider(v, "hallPerDay", "Comments a game day, at most", 1.0f, 60.0f, "%.0f", true, "");
            Slider(v, "hallRecent", "A winner is of interest for", 1.0f, 14.0f, "%.0f game days", true, "The winner of a week: three times as long. After that only when somebody cites it, or once in a while.");
        }
        Slider(v, "hallKeep", "Winners kept, at most", 0.0f, 1000.0f, "%.0f", true, "0: all of them. The oldest go first, for good.");
        Section("Now");
        if (const auto now = Contests::Status(); !now.empty()) Note(now);
        else Note("Nothing is on.");
        if (Action("The day's things", "Set new ones now", {}, "As on a new morning: a quest and a challenge of the day, if there is none, and the week's when due."))
            Util::Task("Quests now", []() { Contests::SetNow(); });
        if (Action("A special event", "Begin one now", {}, "Ends the one that is on."))
            Util::Task("Event now", []() { Contests::EventNow(); });
    }
    // 2.3.0
    void TabDeeds(const json& v)
    {
        Section("Achievements");
        Toggle(v, "lgOn", "Achievements",
            "68 ladders and 43 secrets, for people of the channel and for you: posts, likes, friends, pictures, things sold, forged and brewed, dungeons, "
            "dragons. Each step gives Flare points, a little renown, and for good 0.1 to 1 % (a secret 1 to 3 %) more of either. On SkyBook, a "
            "page's Achievements.");
        Dep d(!On(v, "lgOn"));
        Toggle(v, "lgPlayer", "Yours too", "What the game has counted so far (dungeons, quests, locks...) counts, quietly, the next time each goes up.");
        Toggle(v, "lgNews", "Great ones are news", "Gold, Aetherium, secrets, and whatever nobody in Skyrim had before.");
        Toggle(v, "lgBrag", "People bring theirs up", "Now and then someone lets World know what they have just earned, in their own way.");
        Toggle(v, "lgGoals", "They know what is close", "Writers now and then hear what they are close to, which makes them a little keener on it: another selfie, a friend request.");
        Section("Taking part");
        Toggle(v, "lgActive", "Taking part is worth something",
            "A new friend +2 renown and 50 points, a reply +1 to both, a picture 10 points, a short 50, a hundred views +2, joining a party 25, leading a full one +3 and 100, "
            "the day's first post 25 to 100. Told off at court: -1.");
        Slider(v, "lgRenownDaily", "Renown a day, at most", 0.0f, 100.0f, "%.0f", true, "From taking part and from achievements together, each person alike. Likes, hype and deeds in the news are not limited.");
        Section("The bonus for good, at most");
        Slider(v, "lgBonusMax", "Flare points", 0.0f, 150.0f, "%.0f%%", true, "However many achievements someone has.");
        Slider(v, "lgRenownBonusMax", "Renown", 0.0f, 100.0f, "%.0f%%", true, "However many achievements someone has.");
    }
    void TabParties(const json& v)
    {
        SnNote("Party and faction chat are written through SkyrimNet");
        Dep sn(SnMissing(), false);
        Section("Parties");
        Toggle(v, "ptParty", "Parties and faction chat",
            "You and your followers are a party; invite others (right-click a name, /invite) and they tag along with you "
            "(SeverActions). /p party chat, /f faction chat. Off: no parties, no party or faction chat.");
        Dep party(!On(v, "ptParty"));
        Slider(v, "ptMaxPlayer", "Your party at most", 2.0f, 40.0f, "%.0f", true,
            "Your followers are in it whatever the size; above this no one more can be invited.");
        Slider(v, "ptMaxNpc", "An NPC party at most", 2.0f, 40.0f, "%.0f", true, "How many people a party of NPCs can have.");
        Toggle(v, "ptNpcInvitePlayer", "NPCs invite you", "Someone with a reason may invite you to a group: you have three minutes to answer, on the Party tab, with /accept or /decline, or in its pop-up (The chatbox > Pop-ups).");
        Toggle(v, "ptNpcInviteNpc", "NPCs invite each other", "NPCs form parties of their own for company and talk, when one of them wants to and the other agrees (World chat > Decisions); nobody moves in the world for them.");
        Slider(v, "ptPlayerInviteMinutes", "You, at most every", 5.0f, 240.0f, "%.0f min", true,
            "An invitation to you comes at most once in this long; the other times, NPCs invite each other.");
        Toggle(v, "ptSeeOtherParties", "See other parties' chat", "NPC parties' chat shows in World (faded).");
        Slider(v, "ptChatMinutes", "Party chat every", 0.0f, 60.0f, "%.0f min", true, "0: they only answer what you write in party chat.");
        const auto st = Party::State();
        Note(std::format("Your party: {} of {}{}", st.value("size", 1), st.value("max", 5), st.value("over", false) ? " (over the limit)" : ""));
        Toggle(v, "ptFactionChat", "Faction chat", "The people of your factions (by badge) talk in the Faction tab now and then and answer you there.");
        {
            Dep faction(!On(v, "ptFactionChat"));
            Slider(v, "ptFactionMinutes", "Faction chat every", 0.0f, 60.0f, "%.0f min", true, "0: they only answer what you write there.");
        }
        Section("Pace");
        Toggle(v, "ptPace", "Lines one by one",
            "A party or faction turn's lines (up to three) come one by one, as World chat's do: the first a moment after the turn "
            "(a few seconds when it answers you), each next one some seconds after the one before. Someone near you takes the "
            "slate out and the line comes when they have typed it. Off: all of a turn's lines at once.");
        Dep pace(!On(v, "ptPace"));
        Slider(v, "ptPaceMin", "Between lines, at least", 1.0f, 120.0f, "%.0f s", true, "The shortest wait between two lines of the same chat.");
        Slider(v, "ptPaceMax", "Between lines, at most", 1.0f, 300.0f, "%.0f s", true, "The longest wait between two lines of the same chat.");
        Toggle(v, "ptCombatQuick", "Quick call-outs in a fight",
            "In your party while you fight, or sneak with an enemy near, the lines come a second or two apart, without the slate.");
    }
    // 2.1.4: SkyrimNet: what Oculory found of it, keeping World chat in step with its history, its events, its settings
    // page for Oculory, Oculory's LLM row.
    void TabSkyrimNet(const json& v)
    {
        const auto st = SnLink::Status();
        Section("SkyrimNet");
        const bool found = st.value("detected", false);
        if (!found) {
            Warn("SkyrimNet isn't loaded. Oculory looks for it when the game starts and turns all of this on by itself once it "
                 "is there; until then it is greyed out. Without it Oculory still tells playthroughs and their saves apart "
                 "(World chat > Advanced shows this one).");
        }
        Dep sn(!found, false);
        static const char* kTimeline[] = { "nothing came after this save", "its check of this save is under way", "kept what came after this save",
            "cleared what came after this save" };
        const int tl = st.value("timeline", -1);
        if (found) Note(std::format("Found: plugin API {}{}; memory system {}{}.", st.value("version", 0), st.value("version", 0) >= 22 ? "" : " (Oculory uses all of it from 22)",
            st.value("memory", false) ? "ready" : "not ready yet", tl >= 0 && tl <= 3 ? std::string("; history: ") + kTimeline[tl] : std::string{}));
        if (const auto calls = st.value("calls", json::object()); calls.is_object()) {
            std::string missing;
            static const std::pair<const char*, const char*> kNames[] = { { "events", "events of its own type" }, { "timeline", "the keep-or-clear check" },
                { "saveId", "the save's ID" }, { "plugin", "its settings page" }, { "decorators", "bio parts" }, { "pairs", "shared events" },
                { "actions", "native actions" } };
            for (const auto& [k, name] : kNames) {
                if (!calls.value(k, false)) missing += std::string(missing.empty() ? "" : ", ") + name;
            }
            if (!missing.empty()) Warn("This SkyrimNet has no " + missing + ": what needs it is off. A newer SkyrimNet has them.");
        }

        Section("In step with its history");
        Toggle(v, "snSync", "Keep World chat in step with SkyrimNet's history",
            "Load an older save and SkyrimNet asks whether to keep what came after it or clear it. Cleared: World chat is as the "
            "save has it, as SkyrimNet is. Kept: SkyrimNet's people remember what came after, so World chat's posts, the NPCs' own "
            "posts, whispers, who knows whom and SkyBook friends come back as they were too, from Oculory's journal of the "
            "playthrough (beside the logs, in SKSE\\Oculory\\sessions, by SkyrimNet's save ID). Who is dead goes by the save.");
        if (On(v, "snSync")) {
            Slider(v, "snJournalMinutes", "Journal written every", 1.0f, 30.0f, "%.0f min", true,
                "The playthrough's journal is written this often while you play, and at each save, so even a game that crashed "
                "before saving comes back as SkyrimNet remembers it.");
            if (const auto note = WorldChat::SyncStatus(); !note.empty()) Note("This game: " + note);
        }

        Section("Events in its history");
        Toggle(v, "snEvents", "What people do on Oculory goes in SkyrimNet's history",
            "An event of Oculory's own type (oculory_activity) for those near: so a talk afterwards knows that Lydia just posted, "
            "that Serana took a selfie on the steps. Only for people in the loaded world and you. Nobody reacts to them out loud "
            "(Posts come up in talk does that).");
        {
            Dep d(!On(v, "snEvents"));
            Toggle(v, "snEventsPosts", "Posts and whispers", "Posts in World, party and faction chat; whispers between you and someone, heard by the two alone.");
            Toggle(v, "snEventsDevice", "Using the device", "Reading the channel, looking through SkyBook, browsing the Flare shop: once in three minutes each person.");
            Toggle(v, "snEventsPictures", "Selfies and photos", "A selfie or a photo someone took and kept, with what it shows.");
            Toggle(v, "snEventsShorts", "SkyTube shorts", "Someone filmed a short.");
            Toggle(v, "snEventsFriends", "SkyBook friends", "Friend requests sent and friendships made.");
            Toggle(v, "snEventsInterrupted", "Interrupted on the device",
                "Something or someone made them stop: a fight and with whom, someone asking them to put it away for a talk, a telling-off at court and by whom, a fall, an alarm. "
                "It says what they were doing on it, such as a post half written. Also when they were asked to put it away and refused, and why.");
            Toggle(v, "snEventsCurses", "Curses and warnings",   // 2.4.0
                "Who was warned, silenced or cursed by a god and why, and what a curse does to them (a fall, a peck). People near also see "
                "a curse for what it is, and talk about it: the dagger hilt in a back, the wheel of cheese for a head.");
            Toggle(v, "snEventsPutAway", "Put away by choice",
                "They stopped of their own accord, and why: to sleep, to work and at what, to swim or ride, to sneak, to have a weapon in hand, to give someone their full attention, or because they saw someone else told off.");
        }

        Section("In its talks");
        Toggle(v, "wcRecall", "NPCs recall the world chat in a talk", "Their own posts, what was written to or about them, the channel's latest (World chat > Network has the counts).");
        Toggle(v, "wcPageInTalks", "NPCs know their own SkyBook page", "Friends, standing, likes, achievements, posts, pictures, shorts and work, with the numbers on the page: in talks, in whispers, and when you ask them in World chat.");
        Toggle(v, "wcTiesInTalks", "Who knows whom in talks", "Whom the speaker knows and how (needs Who knows whom, World chat > Writing).");
        Slider(v, "wcTalkChance", "Posts come up in talk", 0.0f, 100.0f, "%.0f%%", true, "Someone near you brings up a post out loud now and then (at most one in 90 seconds).");
        Toggle(v, "wcAsked", "They message the chat when asked", "SkyrimNet's MessageWorldChat action.");

        Section("Its settings page for Oculory");
        Toggle(v, "snApplyPlugin", "Follow SkyrimNet's settings page for Oculory",
            "SkyrimNet's Settings > Plugins > Oculory has these switches too. One changed there is applied here (in the game, or "
            "between games); the first time Oculory only notes them, so a choice made here stands until you change it there.");
        if (const auto applied = st.value("applied", std::string{}); !applied.empty()) Note("Applied from there: " + applied);

        Section("Oculory's LLM row");
        Toggle(v, "snRowFallback", "Use SkyrimNet's default model while Oculory's row has none",
            "SkyrimNet refuses requests on a row with no model (\"Model name is required\"). With this on, the first refusal makes "
            "Oculory send on SkyrimNet's default model for the rest of the game.");
        Note("Sending on: " + st.value("row", std::string{}));
        if (st.value("fallback", false)) Warn("Oculory's row (oculory_network) has no model in SkyrimNet. Choose one on SkyrimNet's AI > LLMs page to give Oculory its own.");
        if (const auto note = WorldChat::RowNote(); !note.empty()) Warn(note);
    }

    void TabWorldAdvanced(const json& v)
    {
        SnNote("Prompts and LLM rows are SkyrimNet's");
        Dep sn(SnMissing(), false);
        Section("Prompts");
        Slider(v, "wcPromptLines", "Lines of chat a turn reads", 10.0f, 250.0f, "%.0f", true,
            "How far back those who write next have read the channel. Each line makes every World chat prompt longer: about 30 to "
            "50 tokens apiece.");
        Slider(v, "wcPromptRoster", "People named in a prompt", 20.0f, 400.0f, "%.0f", true,
            "A bigger channel is listed to the model by a sample of this many, the same for a quarter of an hour so a "
            "server's prompt cache keeps it; whoever is part of the talk is always named too. More costs more tokens.");
        Section("SkyrimNet LLM rows");
        TextField(v, "wcVariant", "Oculory's row", "",
            "Oculory has its own row on SkyrimNet's AI > LLMs page, oculory_network: World chat, reactions, party and "
            "faction chat and invites all go on it. Set its model, provider, temperature and other settings there. Type "
            "another row's name here to use that one instead; empty uses Oculory's own.");
        TextField(v, "wcReactVariant", "Row for reactions", "",
            "2.1.5: the reactions turn (who of the channel likes, dislikes or reacts to which new posts) on a row of its own. "
            "Its answer is a few short lines, so a fast model without thinking does it well; a thinking model spends 20 to 50 "
            "seconds on it. Empty uses Oculory's row above.");
        TextField(v, "wcVisionRow", "Row for pictures", "vision",
            "Pictures (your snips, NPCs' eye pictures, selfies and photos) are described by this SkyrimNet LLM row, and that "
            "description is what people in World chat read. It needs a model that sees images: SkyrimNet's own vision row "
            "(the one OmniSight uses) is the default. Empty uses it too.");
    }
    void TabRoster(const json& v)
    {
        Line(std::format("{} in the channel. Remove someone and they leave it; the dead leave by themselves.", WorldChat::Roster().size()));
        Spacing();
        RosterTable(v);
    }

    // Pictures ---------------------------------------------------------------------------------------------------------
    void TabMemes(const json& v)
    {
        Line(Pictures::Status());
        Section("Meme pictures (Phantasm)");
        Toggle(v, "wcPictures", "Meme pictures",
            "With Phantasm installed, people of the channel near you have meme pictures taken of themselves (a pose, a face, "
            "a light), kept on disk with a description, and post one now and then in World, from anywhere. Without "
            "Phantasm they keep and post the ones they have.");
        Dep d(!On(v, "wcPictures"));
        Toggle(v, "wcPhantasmPoses", "Pose-pack poses in the pictures",
            "Phantasm plays a pose's own animation file on the NPC, so the Poser Hotkeys pose packs you have go into the meme "
            "pictures too: a few V-signs, hearts, standing, kneeling and sitting poses, dances and ballet poses, picked each "
            "session (the files are found through the packs' FNIS lists). Takes effect for pictures planned after it is set.");
        Slider(v, "wcPictureCount", "Pictures each", 1.0f, 24.0f, "%.0f", true,
            "How many pictures each NPC gets, picked at random from the catalog (SKSE/Plugins/Oculory/memes.json): "
            "only poses they can play.");
        Slider(v, "wcPictureChance", "Offered in", 0.0f, 100.0f, "%.0f%% of turns", true,
            "How often the writers of a turn are offered their pictures; they post one only if it fits, at most one a turn.");
        if (Action("Everyone's meme pictures", "Take them all again", {}, "Forgets every meme picture; they are taken again as people come near.")) Pictures::Forget();
    }
    // 2.2.0: Windows Explorer on where they are kept
    void FolderButton(const char* a_label, const char* a_kind)
    {
        static std::map<std::string, std::string> s_said;   // the menu's thread
        if (Action(a_label, std::format("Open the folder##{}", a_kind).c_str(), s_said[a_kind], "In Windows Explorer, with the newest one picked out. Under Mod Organizer that is where the files really are (Overwrite, usually).")) {
            s_said[a_kind] = Folders::Open(a_kind);
        }
    }
    void TabEyes(const json& v)
    {
        Section("Eye pictures");
        Toggle(v, "wcEyes", "NPCs take pictures of what they see",
            "Now and then, while you roam, a notable NPC near you takes a picture of what is in front of their eyes: the "
            "camera is put at their eyes for a few frames, the last is kept, and SkyrimNet's vision row says what it shows "
            "(who is there, where, when). Each NPC keeps their latest ones and posts them in World, from anywhere, as they do "
            "their meme pictures. Needs the vision row (World chat > Advanced).");
        {
            Dep d(!On(v, "wcEyes"));
            if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                Slider(v, "wcEyesMinutes", "At most one every", 1.0f, 60.0f, "%.0f min", true, "Real minutes between two eye pictures (while you roam).");
            }
            Slider(v, "wcEyesCount", "Kept per NPC", 1.0f, 40.0f, "%.0f", true, "Each NPC's newest eye pictures; the oldest go as new ones come.");
            Toggle(v, "wcEyesHold", "Hold the screen while the camera is away",
                "On, the screen keeps its last frame for the few frames drawn from the NPC's eyes (a short hitch, about 80 ms). Off, "
                "you see those frames (a flash of their view). Turn it off if a frame generation mod stutters on it.");
            Toggle(v, "wcPictureExposure", "Brighten dark eye pictures",
                "What NPCs see in the dark is brightened, as eyes get used to it. Selfies and photos are kept as the device took "
                "them: its light does that work.");
            {
                Dep e(!Poses::EnaPoser(), false);
                Toggle(v, "wcEyesPoses", "Hold up the slate first (EnaPoser)",
                    "With EnaPoser installed, a free NPC (standing, idle) first holds up the resonance slate in one of EnaPoser's photo "
                    "poses, and the picture is taken from it. Others take it from their eyes as before.");
            }
            if (Action("Eye pictures", "Delete them", std::format("{} kept", Eyes::Count(Eyes::Kind::Eye)), "Deletes every NPC's eye pictures.")) Eyes::Forget(Eyes::Kind::Eye);
        }

        Section("Your pictures");
        Toggle(v, "wcPhotoMode", "Your Photo Mode photos go to World chat",
            "With powerofthree's Photo Mode: when you close it, your newest photo from it is put in World chat's picture slot and "
            "described, ready to post with your words.");
        Note("Photo Mode " + PhotoMode::Status());

        Section("The files");
        FolderButton("Eye pictures", "eye");
        FolderButton("Your pictures", "yours");
    }
    // The avatar studio (2.0.0): portraits of the network's people who were never near you.
    std::string g_reportPath;
    void TabPortraits(const json& v)
    {
        // 2.0.5: one portrait per person, taken one of two ways; one section (2.0.4's "Take them again" up here also ran
        // the scanner, so two places did the same, and neither said they make the same picture)
        Section("Portraits");
        Toggle(v, "wcAvatars", "Avatars (Phantasm)",
            "One portrait for each person, used everywhere their face shows: the chat, World chat, Oculory's pages and SkyBook "
            "profiles. Head and shoulders on a transparent ground, taken with Phantasm and kept in the avatars folder beside Oculory's page (Data/Magelight/Oculory, or Data/PrismaUI/views/Oculory with the PrismaUI download). "
            "It is taken one of two ways. In person: when they are near you, from the real NPC, in what they wear then (you too). "
            "In the studio: the scanner below draws everyone else from a copy of them in their default outfit. A studio portrait "
            "is taken again in person the next time they come near. Without one, a monogram in their colour; gods have drawn "
            "sigils, creatures an emblem.");
        {   // 2.7.2: one of them
            static std::string s_who;   // "" you
            const auto row = RowName("Whose");
            if (BeginCombo("###faceWho", s_who.empty() ? "You" : s_who.c_str())) {
                if (Selectable("You", s_who.empty())) s_who.clear();
                for (const auto& w : WorldChat::Walkers()) {
                    if (Selectable(w.name.c_str(), s_who == w.name)) s_who = w.name;
                }
                EndCombo();
            }
            RowEnd(row, "Whose", "The portrait the four buttons below are about: yours, or anyone's of the channel. The same is on the menu of a name in the chatbox (right click) and on their SkyBook page.");
            const char* label = "This portrait";
            const auto at = RowName(label);
            if (Button("Take it again###faceAgain")) Pictures::Face("again", s_who);
            SameLine();
            if (Button("A picture of your own...###facePick")) Pictures::Face("pick", s_who);
            SameLine();
            if (Button("Paste one###facePaste")) Pictures::Face("paste", s_who);
            SameLine();
            if (Button("The old one back###faceBack")) Pictures::Face("back", s_who);
            RowEnd(at, label,
                "Again: the old one stays until the new one is there. Somebody who is not near you is taken when you meet them, or by the scanner. "
                "A picture of your own is cut to a square (the upper part of a tall one) and stays: neither Phantasm nor the scanner nor the buttons "
                "below replace it. A portrait of you without a head is never kept: it is tried again.");
            if (s_who.empty()) Note(Pictures::FaceStatus());
        }
        Toggle(v, "wcDragonFaces", "Portraits of the dragons",
            "Alduin, Paarthurnax, Odahviing, Durnehviir and every other dragon of the channel, painted from their own model and textures as your "
            "mods have them. Only the files are read: no dragon is placed in the world, so no quest can start or go on because of it. Whoever "
            "can't be painted keeps the drawn emblem. Off: the emblem for those without a portrait.");
        const auto all = Pictures::AvatarCount(), studio = Pictures::StudioAvatarCount();
        Note(std::format("{} portrait(s): {} taken in person, {} in the studio.", all, all - std::min(all, studio), studio));

        Section("The scanner: portraits of people never near you");
        const auto st = Studio::Status();
        if (!st.value("ready", false)) {
            Warn("Needs Phantasm.");
            return;
        }
        Toggle(v, "stAsk", "Ask after a load, a rest or a fast travel",
            "When more portraits than the number below can be taken, a window asks whether to take them now. It asks at most once every 30 minutes, never in a fight.");
        {
            Dep d(!On(v, "stAsk"));
            Slider(v, "stAskOver", "Ask when more than", 1.0f, 100.0f, "%.0f missing", true, "How many people without a portrait it takes before the window asks.");
        }
        Toggle(v, "stBackground", "Take one now and then",
            "Off by default. On, one missing portrait is taken every 90 seconds at a quiet moment (no fight, no menu, no talk), "
            "so the rest fill in by themselves. A scan does them all at once instead.",
            "It switches SkyrimNet off for several seconds every now and then, and each portrait is a stutter: a copy of the NPC "
            "is placed near you to draw their avatar.");
        Slider(v, "stCopies", "Scanner: at once", 1.0f, 8.0f, "%.0f", true, "How many people the scanner works on at the same time. More is faster; each is a short hitch.");
        Toggle(v, "stPauseSkyrimNet", "Switch SkyrimNet off while copies are out",
            "SkyrimNet notices every actor that appears, copies too, and keeps an entry for each. On, a scan (the scanner window "
            "or the button below) and Take one now and then switch SkyrimNet off from just before the first copy until the last "
            "one is gone: its master switch (the one its toggle hotkey flips) and its event processing, quietly, without the "
            "hotkey's notices. Only what was on is turned off, and it is put back as it was; a crash or a load in between is put "
            "right after the next load.");
        Toggle(v, "stNoRows", "No SkyrimNet row for a copy",
            "2.1.5: SkyrimNet keeps a row in its database for every named actor near you, and a studio copy got one too "
            "(an empty name with an id), one per portrait. On, the NPC's own name is empty for the few seconds a copy of them "
            "is out, and put back once it is deleted, because SkyrimNet leaves out an actor with no name. Never while that NPC "
            "is loaded somewhere: that copy is named as before. Rows that earlier scans left stay in SkyrimNet's database.");
        const int missing = st.value("missing", 0), skipped = st.value("skipped", 0);
        const auto state = st.value("state", std::string("idle"));
        {
            const char* label = "The scanner";
            const char* tip = "Takes every missing portrait now, a few at a time; its window shows each one as it is taken.";
            const auto row = RowName(label);
            if (state == "run") {
                const int total = st.value("total", 0), done = st.value("done", 0);
                ProgressBar(total ? static_cast<float>(done) / total : 0.0f, ImVec2(-90.0f, 0.0f), std::format("{} / {}", done, total).c_str());
                SameLine();
                if (Button("Stop##stStop")) Util::Task("Studio stop", []() { Studio::Stop(); });
            } else if (Button(missing ? std::format("Take the {} missing portraits##stTake", missing).c_str() : "Nothing to take##stTake")) {
                if (missing) Util::Task("Studio start", []() { Studio::Start(true); });
            }
            RowEnd(row, label, tip);
        }
        if (state == "run") {
            Note(st.value("paused", false)
                    ? "Waiting: the game is paused while this menu is open. Close the menu: the scanner window opens and carries on."
                    : "Close this menu to watch it in the scanner window.",
                ImVec4(0.55f, 0.85f, 1.0f, 1.0f));
        }
        Note(std::format("{} can be taken now; {} cannot (leveled, or not in this game).", missing, skipped));
        if (state != "run") {   // 2.0.5: take them again, or delete them (each asks for a second click)
            const char* label = "Take them again";
            const auto row = RowName(label);
            if (SureButton(std::format("The {} from the studio", studio), "stAgainStudio")) {
                Pictures::ForgetStudioAvatars();
                Util::Task("Studio start", []() { Studio::Start(true); });
            }
            SameLine();
            if (SureButton(std::format("All {}", all), "stAgainAll")) {
                Pictures::ForgetAvatars();
                Util::Task("Studio start", []() { Studio::Start(true); });   // 2.0.4 called it here, off the game thread
            }
            RowEnd(row, label,
                "Deletes portraits and starts the scanner on everyone without one (its window opens when this menu closes). "
                "The studio ones: only those the scanner took; the ones taken in person stay. All: every portrait, yours too, but not those you chose a picture for; the "
                "people near you are taken in person again within seconds, the rest by the scanner. Each asks for a second click.");
            const char* delLabel = "Delete them";
            const auto delRow = RowName(delLabel);
            if (SureButton(std::format("Delete all {} portraits", all), "stDeleteAll")) Pictures::ForgetAvatars();
            RowEnd(delRow, delLabel,
                "Deletes every portrait, yours too, and takes none: monograms until a portrait is taken again. With Avatars on, "
                "the people near you are taken in person again within seconds; the scanner takes the rest when you start it (or "
                "Take one now and then, or the window after a load). Asks for a second click.");
        }
        if (Action("The avatar report", "Write it", g_reportPath.empty() ? std::string{} : "Written: " + std::filesystem::path(g_reportPath).filename().string(),
                "Oculory_avatars.txt beside the SKSE logs: everyone of the network, where their portrait came from and why one could not be taken.")) {
            g_reportPath = Studio::WriteReport();
        }
        const auto rows = st.value("rows", json::array());
        if (rows.empty()) return;
        Section("The latest");
        const float size = 40.0f;
        int shown = 0;
        for (auto it = rows.rbegin(); it != rows.rend() && shown < 8; ++it, ++shown) {
            const auto name = it->value("name", std::string{}), avatar = it->value("avatar", std::string{});
            const auto why = it->value("why", std::string{});
            const auto rowState = it->value("state", std::string{});
            const bool ok = rowState == "ok";
            ImTextureID tex{};
            if (ok && !avatar.empty()) {
                std::string path = std::string(Hosts::UsePrisma() ? "Data\\PrismaUI\\views\\Oculory\\" : "Data\\Magelight\\Oculory\\") + avatar;   // 2.0.5: beside the page in use
                std::replace(path.begin(), path.end(), '/', '\\');
                tex = SKSEMenuFramework::LoadTexture(path, { size, size });
            }
            if (tex) Image(tex, ImVec2(size, size));
            else Dummy(ImVec2(size, size));
            SameLine();
            // the menu's font has no emoji or check marks: the result in words, in colour
            AlignTextToFramePadding();
            Text("%s", name.c_str());
            SameLine();
            if (ok) TextColored(ImVec4(0.45f, 0.9f, 0.45f, 1.0f), "%s", "taken");
            else if (rowState == "skip") TextDisabled("%s", ("skipped: " + why).c_str());
            else TextColored(ImVec4(1.0f, 0.55f, 0.35f, 1.0f), "%s", ("not taken: " + why).c_str());
        }
    }
    // How an NPC's picture is read from the screen (eye pictures, selfies and photos).
    void TabCamera(const json& v)
    {
        Section("Reading the picture from the screen");
        Toggle(v, "wcQuick", "Quick pictures",
            "Your view stands still for two frames for a picture (a twentieth of a second at 40 frames a second) instead of up to a whole second. The picture is taken before the game's effects and "
            "the upscaler and finished by Oculory, and what those, frame generation included, are given in its place is your own last frame: nothing flickers and nothing has to settle. "
            "With an upscaler the picture comes from the smaller image it works from, enlarged, so it is a little softer. Off: the slow way below. (Only where the hidden camera further down isn't at work.)");
        if (On(v, "wcQuick", true)) Slider(v, "wcQuickFrames", "Frames of a quick picture", 1.0f, 6.0f, "%.0f", true,
            "The first frame from the lens can still have shadows and lights as they were for your own place; the second is right. More only if pictures come out with something missing.");
        Slider(v, "wcHopFrames", "Frames before a slow picture", 3.0f, 30.0f, "%.0f", true,
            "The camera moves to the NPC's lens and the picture is read this many frames later (10 by default, 3 before 2.1.1). DLSS and "
            "other temporal upscalers build each frame from the ones before, so the first frames after the jump come out soft and low-res; "
            "a depth-of-field effect also focuses over several frames. Raise it if pictures are still soft. The screen keeps its last frame meanwhile.");
        Toggle(v, "wcPictureHidden", "Never show NPCs' pictures on your screen",
            "An NPC's picture is drawn by the game from their lens. It is taken out of the frame, and your own last view put back, before the HUD, "
            "frame generation or anything else gets to see it; the world stands still for that moment, the HUD does not. Where that cannot be done, no "
            "pictures are taken. Off: they are taken all the same, with the screen held as well as it can be (with frame generation they may show).");
        Note(Screen::HiddenStatus());
        Toggle(v, "wcKeepHud", "Keep the HUD on",
            "On: nothing on your screen is hidden while an NPC takes a picture; it is the frame from just before the HUD is drawn. "
            "Off: the game's menus are switched off for those frames, as before 2.1.6, which makes the HUD, World chat and every "
            "page drawn through Magelight UI blink. Only for a HUD that gets into pictures.");
        Toggle(v, "wcHoldRefresh", "Keep the screen refreshing",
            "While a picture is taken the screen keeps your view still. On: by showing its last frame again at the normal rate. "
            "Off: by not presenting new frames for a moment (0.1 to 0.4 s), as before 2.0.5; on a G-Sync or FreeSync display, "
            "OLED and VA panels most of all, that stall makes the screen flicker white or dark.");
        Toggle(v, "wcHoldExposure", "Hold the exposure",
            "On: while the camera is at the NPC's lens, the game's eye adaptation stands still, so the frames from there (a close, "
            "lit face or a dark corner) do not change the exposure of your own view: without it the screen could come back too "
            "bright or too dark for a moment after each picture. Only the game's own adaptation; an ENB's adaptation is its own. "
            "Left alone while Photo Mode is changing the image.");
        Choice(v, "wcReshadeMode", "ReShade while a picture is taken",
            { { "dof", "Depth of field off" }, { "all", "All effects off" }, { "off", "Leave it as it is" } },
            "Oculory registers itself as a ReShade add-on and switches off, for the few frames a picture is read from, either the depth-of-field techniques "
            "(their names have DOF, DepthOfField or Bokeh; the rest of your preset stays in the picture) or every effect, then puts them back as they were. "
            "Needs ReShade 6.0 or later with add-on support.");
        Note(Screen::ReshadeStatus());

        // 2.1.9: the test that says whether a camera of its own can take over from the jump to the lens
        Section("The hidden camera");
        const bool was = On(v, "hcOn", true);
        Toggle(v, "hcOn", "Use the hidden camera",
            "NPCs' pictures are drawn off-screen, after your own frame and before anything of it is shown: your view never jumps, nothing stands still, menus and the chatbox "
            "may be open, and several people can take pictures at once. Off, or where it cannot be used: your own camera goes to the lens for a moment, as before. "
            "Each picture draws the world once more, so that one frame takes longer. Not for Skyrim VR.",
            "New, and the boldest thing Oculory does to the game's renderer. If the game stops while it draws, it is off the next time you start.");
        if (!was && Config::Get("hcOn") == json(true)) Config::Set("hcCrashed", false), Eyes::HiddenAgain();
        Note(Eyes::HiddenStatus());
        {
            Dep d(!On(v, "hcOn", true));
            Slider(v, "hcPictures", "Selfies and photos at once, at most", 1.0f, 10.0f, "%.0f", true, "People taking pictures at the same time. One picture a frame, so they take turns; more people, more requests to describe pictures.");
            Slider(v, "hcShorts", "Shorts at once, at most", 1.0f, 5.0f, "%.0f", true, "Filmed or being made. Each needs a live view of Phantasm's, which is the costly part; two near each other hear one another.");
            Slider(v, "hcRange", "How far from you", 500.0f, 5000.0f, "%.0f units", true, "People further away take no pictures and film nothing. Far off, the game animates people less often, and a pose may look stiff.");
            Slider(v, "hcFps", "Wait below", 0.0f, 60.0f, "%.0f frames a second", true, "While the game runs slower than this, pictures wait (over the last second or so). Below 20: never.");
            Choice(v, "hcFinish", "The picture's finish", { { "own", "Oculory's own" }, { "game", "The game's effects" } },
                "Oculory's own: taken before the game's effects, with a tone curve of its own; your view is left alone. With an upscaler (DLSS, FSR) it is as large as the game really draws. "
                "The game's effects: they run for it too, upscaler included: truer and larger, but your next frames may show a trace of it. With Community Shaders or an upscaler these run only once a frame, so it is Oculory's own there whatever is set here.");
        }
        Section("The second camera (a test)");
        Note("Draws the world a second time in one frame, from in front of whoever is nearest to you, without moving your camera. If your view stays clean here, "
             "the hidden camera above is safe to use. Save first: it calls the game's renderer in a way it never does itself.");
        if (Action("Try it", "Try the second camera", {}, "Close the menu and stand still, with someone in view. It takes four goes in some eight seconds, writes what they cost and whether your own view changed "
                                                          "into Oculory.log, and puts pictures beside the log, in the Oculory folder: your own view, and what each of its three ways to begin the second view gives. The first that is lit is used from then on.")) {
            Util::RunOnGameThread([]() { Eyes::TestSecondCamera(); });
        }
        if (const auto found = Eyes::TestText(); !found.empty()) Note(found);
    }

    // 2.0.8: Oculory's own DLSS NR over the pictures it takes
    void TabNeural(const json& v)
    {
        Section("DLSS neural rendering");
        Toggle(v, "nrEnabled", "Run pictures through DLSS NR",
            "NVIDIA's neural rendering (what NVIDIA calls DLSS 5's) over the pictures Oculory takes itself: eye pictures, selfies, "
            "photos, your picture button and meme pictures, before they are saved and described. Phantasm already runs it over the "
            "pictures it draws (portraits, look pictures) when its own NR is on; this covers the rest. It needs an RTX card and the "
            "nvngx_dlssnr.dll a neural rendering mod installs (Skyrim Upscaler, Theo's Render Pipeline, Open Shaders), and "
            "OculoryNR.dll from this mod. It starts while the game loads to its menu (turned on in play: now, and the game may "
            "stand still a few seconds), keeps several hundred MB of the game's memory for the session, and each picture takes "
            "a moment longer to post. A fault in NVIDIA's code is a crash to desktop.",
            "Experimental: off by default.");
        Note(Neural::Status());
        Pick(v, "nrModel", "Model", { "A", "B", "C" }, 1, "NVIDIA's model (their A, B, C).");
        Slider(v, "nrIntensity", "Intensity", 0.0f, 100.0f, "%.0f%%", true, "How strongly NR changes the picture.");
        Slider(v, "nrTone", "Tone", 0.0f, 100.0f, "%.0f%%", true, "NR's tone strength.");
        Slider(v, "nrStructure", "Structure", 0.0f, 100.0f, "%.0f%%", true, "NR's structure strength.");
        Slider(v, "nrSkin", "Skin", 0.0f, 100.0f, "%.0f%%", true, "NR's strength on skin (through its own skin mask).");
        Slider(v, "nrRuns", "Passes", 1.0f, 8.0f, "%.0f", true, "How many times NR runs over a picture, each pass over what the last one made: more is stronger and slower, and "
            "from three or four on it can look painted. (Until 2.6.2 every pass was given the same picture and the later ones changed nothing, whatever this said.) Oculory.log says how far each pass took a picture from the one that was shot.");
        Toggle(v, "nrAsap", "As soon as possible",
            "On, an NPC's picture goes through NR right after it is taken, while you play: it is posted at once, and the chat and Oculory show the better one a moment "
            "later. Each takes your graphics card for a second or so, which may be felt as a stutter. Off, NR waits until the game is paused or loading. Your own "
            "pictures always go through it before they are posted.");
        {
            Dep d(!On(v, "nrAsap", true));
            Slider(v, "nrCooldown", "Wait between pictures", 0.0f, 60.0f, "%.0f s", true,
                "In play: how long NR leaves your graphics card alone after a picture. 0: one right after another. Never during a fight, and no wait while the game is paused.");
        }
        TextField(v, "nrLibrary", "Library", "auto",
            "Where nvngx_dlssnr.dll comes from: auto (the copy a neural rendering mod installed: the one loaded in the game, else "
            "the first under Data/SKSE/Plugins, Data/Shaders or the game's folder), a folder that holds one, or the library file "
            "itself. Read when NR starts.");
        Toggle(v, "nrUnsigned", "Allow an unsigned library",
            "An NVIDIA-signed copy runs through NVIDIA's loader; an unsigned one (a community build for an older card, a "
            "pre-release) is loaded directly when this is on. Read when NR starts.");
    }

    // Selfies and photos -----------------------------------------------------------------------------------------------
    void TabSessions(const json& v)
    {
        Section("Selfie sessions");
        Toggle(v, "wcSelfies", "NPCs take selfies",
            "NPCs of the channel near you take selfies in sessions: when one has had some time to themselves (idle, not walking, "
            "talking or fighting), they take a few selfies in a row, each with something worth it around them (a landmark, a "
            "realm, a slain dragon, a famous place, someone they know, the aurora...), walking there between them. Interrupted, "
            "the session pauses and they take the rest when they are free again with something new around them. When it ends, "
            "they post the best of them in World. Needs the vision row.");
        {
            Dep d(!On(v, "wcSelfies"));
            if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                Slider(v, "wcSelfiesPerSession", "Selfies per session", 1.0f, 25.0f, "%.0f", true, "How many selfies one session takes.");
                Duration(v, "wcSelfiesSeconds", "Between sessions", 10.0f, 3600.0f, 300.0f,
                    "Real time from the end of one session to the start of the next, 10 seconds to an hour (a paused session resumes "
                    "without waiting, and a follower may start one at once after a notable kill).");
                Slider(v, "wcSelfieIdleSeconds", "Free for at least", 0.0f, 120.0f, "%.0f s", true,
                    "How long an NPC must have stood idle (in an idle or sandbox package, not walking, sitting, talking or fighting) before "
                    "a session starts or resumes; for a follower, you must have stood still that long too.");
            }
            Slider(v, "wcSelfieRoam", "They walk up to", 300.0f, 4000.0f, "%.0f units", true,
                "How far from where the session began an NPC walks to stand by a subject.");
            Slider(v, "wcSelfieSubjectDays", "Same subject again after", 0.0f, 60.0f, "%.0f game days", true,
                "Each NPC remembers what they have had a selfie with (kept in your save) and takes one with the same thing again only after "
                "this many game days (0: any time). Common things count by kind: one forge covers every forge.");
            Choice(v, "wcPictureSize", "Size of pictures", { { "screen", "As the screen" }, { "2560", "2560 pixels at most" }, { "1920", "1920 pixels at most" } },
                "Selfies and photos of everyone's, yours and what you snip, are kept with every pixel the screen has. The chat and the pages load small copies; the picture itself is read when you open it. Smaller ones take less of your disk.");
            Choice(v, "wcPictureShape", "Shape of pictures", { { "screen", "The whole screen" }, { "upright", "Selfies upright, photos the whole screen" }, { "classic", "Selfies upright, photos 16:9" } },
                "The whole screen: nothing is cut off. Upright: a selfie is the middle of it, 4 by 5, as phones take them.");
            if (const auto all = Pictures::DiskUse(); !all.empty()) Note(("All pictures together: " + all + ". \"Kept per NPC\" sets how many there can be.").c_str());
            Slider(v, "wcSelfiesCount", "Kept per NPC", 1.0f, 60.0f, "%.0f", true, "Each NPC's newest selfies and photos; the oldest go as new ones come. NSFW ones count by themselves (below).");
            if (Action("Selfies and photos", "Delete them", std::format("{} kept", Eyes::Count(Eyes::Kind::Selfie)), "Deletes every NPC's selfies and photos, but the NSFW ones.")) Eyes::Forget(Eyes::Kind::Selfie);
        }

        // 2.0.9: a selfie's pace
        if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
            Section("Taking one");
            Slider(v, "wcShotLead", "Before: tapping and sliding", 0.0f, 30.0f, "%.0f s", true,
                "Before a selfie or a photo, the device comes out by the arm alone and they tap and slide through it about this long "
                "(it varies a little), then line up for it. 0: straight to the pose.");
            Slider(v, "wcShotAfter", "After: tapping away at it", 0.0f, 60.0f, "%.0f s", true,
                "After the shot the pose ends, the device comes down to their chest and they tap away at it about this long (posting "
                "it), then put it away. 0: only the short look of Device time.");
        }

        // 2.0.9: the device held by the arm alone
        Section("The device on the move");
        Choice(v, "wcArmHold", "Holding it by the arm alone",
            { { "auto", "When they can't stop for a pose" }, { "always", "Always, never a full pose" }, { "off", "Off: a pose or nothing" } },
            "Walking, running or sitting, an NPC writes and reads without a pose: only their arm comes up with the device, held before "
            "their chest wherever they turn or run, while the rest of them goes on as it was. Always: also when they stand, "
            "in place of the phone or reading pose.");

        // 2.0.9: selfies in OStim scenes
        Toggle(v, "wcAskedPictures", "They take pictures when asked",
            "Ask someone near you to take a photo of a person or a thing, or a selfie, alone or with you: they do it when they agree (SkyrimNet's actions "
            "TakePhoto and TakeSelfie, for its Actions v2). It is kept and posted like any other of theirs. Asked to take one and post it (TakeSelfieAndPost), they put it in World chat "
            "at once, with the words you agreed on or their own.");

        Section("The files");
        FolderButton("Selfies", "selfie");
        FolderButton("Photos", "photo");

        // 2.6.1: a storage of their own
        Section("NSFW selfies and photos");
        {
            Line("Those with someone undressed in them or taken in a scene. They are kept apart from the others, in the nsfw folder beside them, with a limit of their own.");
            FolderButton("NSFW pictures", "nsfw");
            Slider(v, "wcNsfwCount", "Kept per NPC##nsfw", 1.0f, 200.0f, "%.0f", true, "Each NPC's newest NSFW selfies and photos; the oldest go as new ones come.");
            {
                Dep d(!On(v, "wcNsfw"));
                Toggle(v, "wcNsfwPost", "They may go in World chat", "Off: they are taken and kept, but nobody posts them. Needs NSFW (World chat).");
                Toggle(v, "wcNsfwBook", "They show on SkyBook", "Off: a person's page leaves them out. Needs NSFW (World chat).");
            }
            if (Action("NSFW selfies and photos", "Delete them", std::format("{} kept", Eyes::Count(Eyes::Kind::Nsfw)), "Deletes every NPC's NSFW selfies and photos.")) Eyes::Forget(Eyes::Kind::Nsfw);
        }

        Section("What covers a face");
        Line("A blindfold, a mask, a helmet or anything else on a face is part of the look, and the picture is kept. Switch one on to have pictures with it thrown away instead.");
        Toggle(v, "wcRefuseBlindfold", "No blindfolds", "Selfies and photos of people wearing one are not kept. Off by default. The picture's description row checks it, so each one refused costs that request; they try again as after any other bad picture.");
        Toggle(v, "wcRefuseMask", "No masks or veils", "The same for a mask or a veil over the face. Off by default.");
        Toggle(v, "wcRefuseHelmet", "No helmets, hats or hoods", "The same for anything worn on the head. Off by default.");
        Toggle(v, "wcRefuseOrnament", "No other face ornaments", "The same for glasses, gags, rings and chains on the face. Off by default.");

        Section("In scenes (OStim)");
        {
            Dep d(!On(v, "wcNsfw"));
            Choice(v, "wcSceneArm", "The device in a scene",
                { { "always", "Held out, whatever the hand was doing" }, { "free", "Held out when a hand is free" }, { "off", "Put away for the scene" } },
                "Whoever is on their device in a scene holds it out before their face, on the side where nobody is, while the scene goes on. Always: the arm is "
                "taken from the scene's animation (the hand most out of the way). When a hand is free: only while one touches nobody. Needs NSFW on.");
            Toggle(v, "wcSceneShots", "Selfies in scenes",
                "In an OStim scene near you that has gone on a while, its NPCs take a selfie with the others now and then, by the arm alone, while the "
                "scene goes on: with the hand the line above allows. In your own scenes too, with Quick pictures or the hidden camera (Camera), which "
                "leave your view alone. They are kept with the NSFW ones. Never with a child near. Needs NSFW on and the vision row.");
            if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                Slider(v, "wcSceneSelfieMinutes", "At most one per scene every", 1.0f, 60.0f, "%.0f min", true, "Real minutes between two selfies in the same scene.");
                Slider(v, "wcSceneSelfieAfter", "Not before", 5.0f, 300.0f, "%.0f s", true, "Seconds a scene has gone on before the first.");
            }
            Note(Scenes::Status());
        }

        Section("Where");
        {
            Dep d(!On(v, "wcSelfies"), false);
            Toggle(v, "wcSelfiesInDungeons", "Selfies in dungeons", "Selfies inside dungeons (crypts, Dwemer ruins, caves, lairs).");
            Toggle(v, "wcPhotosInDungeons", "Photos in dungeons", "Photos inside dungeons. With selfies off there, every picture in one is a photo.");
            Toggle(v, "wcNoSignal", "No signal in Oblivion and Sovngarde",
                "Selfies taken in the Soul Cairn, Apocrypha or Sovngarde, where the resonance does not reach, are posted when you are "
                "back in Tamriel, marked where they were taken.");
        }

        Section("Judging and posting");
        {
            Dep d(!On(v, "wcSelfies"), false);
            Toggle(v, "wcJudgePictures", "They judge their pictures",
                "NPCs look at each selfie and photo on their screen. A poor one (washed out, too dark, blurred, crooked) the fussy "
                "take again, with the light turned up or down when that was the trouble; others keep it as it is when they don't "
                "mind or the moment matters more. Once a subject.");
        }
        Slider(v, "wcPostPicsMin", "Pictures per post: at least", 1.0f, 6.0f, "%.0f", true,
            "When an NPC posts photos of their own (selfies, eye pictures), at least this many go in one post (padded with their "
            "newest). Meme pictures always go one a post.");
        Slider(v, "wcPostPicsMax", "Pictures per post: at most", 1.0f, 6.0f, "%.0f", true,
            "And at most this many: after a selfie session the NPC picks the best of them for one post.");
    }
    void TabSubjects(const json& v)
    {
        Dep all(!On(v, "wcSelfies"), false);
        if (!On(v, "wcSelfies")) Warn("Selfies are off (Sessions tab).");
        Section("What they take selfies with");
        Toggle(v, "wcSelfieTrophies", "Trophy selfies",
            "Once a fight is over, with a notable foe just slain: a dragon (kneeling beside it, with EnaPoser), a dragon priest, a "
            "giant, a dungeon's boss or a named enemy.");
        Toggle(v, "wcSelfieSky", "The sky", "Outdoors: under the aurora, at sunrise and sunset, under the moons; their back to it, the lens lower.");
        Toggle(v, "wcSelfieWithPlayer", "Selfies and photos with you",
            "Followers, your friends and those who know you well, and others once your flare is bright enough, walk up beside you for a "
            "selfie when you have stood still for a few seconds, or take a photo of you.");
        {
            Dep d(!On(v, "wcSelfieWithPlayer"));
            Slider(v, "wcSelfieYouShare", "How often you are in them", 0.0f, 100.0f, "%.0f of 100", true,
                "Of the pictures people take near you, about how many have you in them. The rest are of places, things and each other. 0: only when they have nothing else.");
        }
        Toggle(v, "wcYouInFirst", "In first person too",
            "The game hides your body in first person. For the picture's own frame it is shown, so you are in people's selfies, photos and "
            "eye pictures wherever you stand; you never see it on your screen. Off: only in third person.");
        Toggle(v, "wcSelfieFriends", "With followers and friends", "Side by side with a follower or someone of the channel standing near.");
        Toggle(v, "wcSelfieCommon", "Common things as a last resort",
            "A forge, an anvil, an alchemy lab and the like, only when nothing better is in reach (they never start a session).");

        Section("Photos");
        Toggle(v, "wcPhotos", "Photos too",
            "In a session some pictures are photos of what caught the NPC's eye instead of selfies, for the reasons people take "
            "them: a fox that held still, the sky, a landmark to remember, the Dragonborn caught off guard, a friend, a meal on "
            "the table. They hold the slate up (EnaPoser's photo poses) or let it hover in front of them, and face what it is "
            "of. Kept and posted with the selfies, each with why they took it.");
        Dep d(!On(v, "wcPhotos"));
        Slider(v, "wcPhotoShare", "How often a photo", 0.0f, 300.0f, "%.0f%%", true,
            "100% is each kind's own chance (an animal 65%, the sky 45%, a landmark 35%, a person 25%...); 0 none, 200 twice as often.");
    }
    void TabPoses(const json& v)
    {
        Dep all(!On(v, "wcSelfies"), false);
        if (!On(v, "wcSelfies")) Warn("Selfies are off (Sessions tab).");
        Section("Selfie Studio");
        if (Action("Angle profiles", "Open Selfie Studio", std::format("{} enabled", SelfieStudio::EnabledCount()),
                "Open the in-game Selfie Studio to pose an NPC's arm and phone directly, preview the lens, and save angle profiles to SKSE/Plugins/Oculory/selfie_angles.json. Every selfie uses the enabled profiles without restrictions.")) {
            SelfieStudio::OpenFor(0);
        }
        Section("Poses");
        Toggle(v, "wcSelfiePoses", "Poses",
            "The poses of the Poser Hotkeys pose packs you have (EnaPoser's V-signs, hearts, standing, kneeling, sitting, dance "
            "and ballet poses, and other packs' standing, kneeling and sitting ones): a different one each time (an NPC's last "
            "40 are left out). Now and then (below) one of EnaPoser's phone selfies instead, held at arm's length. Off, or with "
            "no pose pack, the arm is snapped toward the lens.");
        {
            const auto n = Poses::PosingCount();
            Note(n ? std::format("{} poses found in your pose packs.", n) : "No pose pack found (SKSE/Plugins/PoserHotKeys/poserdata).");
        }
        {
            Dep d(!On(v, "wcSelfiePoses"));
            Toggle(v, "wcHandsFreePoses", "Hands-free poses (the device hovering)",
                "Off (the default): every selfie is one of EnaPoser's phone selfie poses, the device held up at arm's length toward "
                "their face, as a real selfie is taken (2.0.4; before, pose-pack poses were struck with the device put in whichever "
                "hand was free, which never looked like taking a selfie). On: the pose packs' poses too (hearts, V-signs, dances), "
                "the device hovering in front of them by Dwemer levitation, mixed with the phone selfies as Held up instead says.");
            const auto c = Poses::CountHands();
            if (c.total) {
                Note(std::format("Measured: {} of {} poses. {} leave a hand free for the device, {} need both hands{}.",
                    c.measured, c.total, c.oneHand, c.busy, c.measured < c.total ? " (the rest are measured the first time they are struck)" : ""));
            }
            Dep e(!Poses::EnaPoser() || !On(v, "wcHandsFreePoses", false));
            Slider(v, "wcSelfieHeldChance", "Held up instead", 0.0f, 100.0f, "%.0f%% of selfies", true,
                "With hands-free poses on: how many selfies are one of EnaPoser's phone selfie poses (the device at arm's length) "
                "instead of a pose-pack pose with the device hovering. With hands-free poses off, every selfie is a phone selfie.");
        }

        Section("Hands and faces");
        Toggle(v, "wcSelfieGestures", "Hand gestures",
            "In a snapped selfie, the free hand makes a V-sign, a thumbs-up or a wave, or stays as it is.");
        Toggle(v, "wcSelfieFaces", "Faces",
            "A face goes on for the selfie: one from a Poser Hotkeys Plus face pack you have (Nuance and the like, read from "
            "SKSE/Plugins/PoserHotKeys/FaceData), else Oculory's own six.");
        {
            const auto packs = Poses::FacePacks();
            Note(packs.empty() ? "No face pack found: Oculory's own faces." : "Face packs: " + packs);
        }

        Section("Undressed selfies (NSFW)");
        const bool nsfw = On(v, "wcNsfw", false);
        Dep n(!nsfw, false);
        Toggle(v, "wcNsfwSelfies", "Undressed selfies",
            "Only with NSFW on, adults only. Now and then, in a selfie session, the NPC is asked through SkyrimNet (their own "
            "profile, where they are, who can see, and what they wear piece by piece, with the body slots each covers) whether "
            "they would take anything off for these selfies; mostly they keep it all on. If they choose to, they say why, the "
            "pieces they chose come off by their slots (what was in each slot is remembered, enchantments and tempering too), "
            "SkyrimNet is told what came off, what that leaves bare and why, and Phantasm draws them as they are so the vision "
            "row can tell them how they look. The selfies come within a minute; then everything goes back on in its own slot. "
            "A save made meanwhile is dressed again on load.");
        if (!nsfw) Note("Needs NSFW on (World chat > Writing).");
        Dep d(!On(v, "wcNsfwSelfies"));
        Slider(v, "wcUndressAskChance", "Asked in", 0.0f, 100.0f, "%.0f%% of sessions", true,
            "How often a selfie session asks the NPC at all (what they answer is up to them).");
        Slider(v, "wcUndressAskDays", "At most once every", 0.0f, 30.0f, "%.0f game days", true, "Per NPC.");
        Slider(v, "wcUndressSeconds", "Time for each undressed selfie", 20.0f, 300.0f, "%.0f s", true,
            "If the selfie has not come by then (a pause, a fight, they walked off), everything goes back on.");
        Note(Undress::Status());
    }
    void SmackPicker(const json& a_v);   // below: the smack animations, picked from the idles of the load order

    // 2.0.9: Oculory Sandbox
    void TabSandbox(const json& v)
    {
        Section("What they do, and when");
        Toggle(v, "wcAuto", "Automatic",
            "What people do on their device follows what goes on around them. It is out whenever nothing needs their hands. They read what they "
            "have not read yet, for as long as it takes them; look up whoever wrote it; go to the Flare shop when they have earned points; film "
            "a short in a place where nobody has yet; take selfies when there is something new around them to take one with, one after another; "
            "react when the talk has settled over something new; and send friend requests as they get to know each other. No timers, waits, "
            "chances or limits. Off: the pace is set by hand, and its sliders appear (here, under Sessions, Shorts and The device, on "
            "Eye pictures, and in World chat).");
        Toggle(v, "wcPhysical", "Only with the device in hand",
            "Everyone whose 3D is loaded does what they do on Oculory with their device in hand, step by step: posts, answers, "
            "reactions, whispers, party and faction chat, friend requests, the shop. While something keeps the device away "
            "nothing gets done (a line that can't be written for three minutes is dropped), and in a talk they know World chat "
            "only as it was when they last looked. People far off write as before. Off: they may post unseen, as before 2.1.6.");

        Section("Their free time");
        Toggle(v, "wcSandbox", "NPCs spend time on their device",
            "World chat's people near you take their device out whenever nothing needs their hands, and stay on it: standing, "
            "sitting, walking, running, following you, on guard. It is not an AI package: only their arms are Oculory's, so "
            "whatever package they run (a follower mod's too) goes on. They put it away for a fight (theirs or yours), a "
            "drawn weapon, a scene, sleep, work at a bench or a forge, water, a horse, sneaking, an alarm or a picture, and "
            "take it out again when that is over. They talk with it in hand. On it they scroll World chat, look through SkyBook "
            "pages, browse the Flare shop (and buy something now and then), chat (a post of theirs is typed there and then) "
            "and upload a selfie. Needs the arm alone (The device on the move, not Off).");
        {
            Dep d(!On(v, "wcSandbox", true));
            Toggle(v, "wcSandboxEveryone", "Anyone, not only World chat's people",
                "A guard at their post, a patron at the inn: they scroll too. Only World chat's people post, shop and upload. Off by default since 2.1.6.");
            if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                Toggle(v, "wcSandboxUploads", "Uploads", "Now and then a quick selfie session where they stand; its best goes to World chat. Needs selfies on.");
                SliderOrNone(v, "wcSandboxMax", "At once, at most", 0, 50, -1, "How many people near you may be on their device at the same time: 0 to 50 (the nearest first), or Unlimited at the far right.");
                Slider(v, "wcSandboxAfter", "Out after", 1.0f, 120.0f, "%.0f s", true, "How long nothing must have needed their hands before the device comes out (it varies a little, so not everyone reaches for it at once).");
                Slider(v, "wcSandboxShare", "On it", 10.0f, 100.0f, "%.0f%%", true, "How much of their free time they spend on it. 100%: until something needs their hands. Less: they put it away for a break now and then.");
            }
            Note(Sandbox::Status());
        }
        Slider(v, "wcLingerSeconds", "Keep out after activity", 0.0f, 120.0f, "%.0f s", true,
            "After finishing a post, reaction, selfie, or showing their phone, how long an NPC stays looking at and browsing their phone before putting it away (default 30 s, resets on any new phone activity).");
        Toggle(v, "wcDualGrip", "Two-thumb dual grip when typing",
            "NPCs smoothly switch between single-handed browsing/viewing and a two-handed dual-thumb grip when typing posts, whispers, bids, or editing titles.");
        Toggle(v, "wcEyeGaze", "Eye-first object gaze (with OGaze sync)",
            "NPCs look at their phone screen, selfie camera lens, and shown screens with their eyes first while capping head tilt so chins never bury into their chest. Automatically syncs held arms with OGaze when installed.");
        {
            Dep eg(!On(v, "wcEyeGaze", true));
            Slider(v, "wcGazeHeadMaxDown", "Max head-down tilt", 10.0f, 55.0f, "%.0f deg", true,
                "Maximum downward neck/head tilt when looking down at a phone; the eyes carry the remaining angle (default 28 deg).");
        }
        Note(OGazeLink::Status());

        Section("Phone ownership & factions");
        {
            Toggle(v, "wcPhoneFilter", "Filter resonator ownership by Skyrim faction",
                "Control which Skyrim social groups & factions can pull out a resonator/phone. Default keeps townsfolk, merchants, nobles, guards, guilds, and followers ON while excluding beggars, bandits, Forsworn, necromancers, and outlaws.");
            Dep pf(!On(v, "wcPhoneFilter", true));
            json map = v.contains("wcPhoneFactions") && v["wcPhoneFactions"].is_object() ? v["wcPhoneFactions"] : json::object();
            struct FRow { const char* key; const char* label; bool def; };
            static constexpr FRow kRows[] = {
                { "citizens", "Citizens & Townsfolk", true }, { "merchants", "Merchants & Artisans", true },
                { "nobles", "Nobles, Jarls & Courts", true }, { "guards", "Guards & Soldiers", true },
                { "companions", "The Companions", true }, { "college", "College of Winterhold", true },
                { "thieves", "Thieves Guild", true }, { "brotherhood", "Dark Brotherhood", true },
                { "dawnguard", "Dawnguard", true }, { "volkihar", "Volkihar Clan", true },
                { "bards", "Bards College", true }, { "priests", "Priests & Vigilants", true },
                { "followers", "Followers & Mod NPCs", true }, { "beggars", "Beggars", false },
                { "bandits", "Bandits", false }, { "forsworn", "Forsworn", false },
                { "necromancers", "Necromancers & Warlocks", false }, { "outlaws", "Prisoners & Outlaws", false }
            };
            bool dirty = false;
            int colIdx = 0;
            for (const auto& r : kRows) {
                if (colIdx % 2 == 1) SameLine(260.0f);
                bool cur = map.contains(r.key) && map[r.key].is_boolean() ? map[r.key].get<bool>() : r.def;
                if (Checkbox(r.label, &cur)) {
                    map[r.key] = cur;
                    dirty = true;
                }
                ++colIdx;
            }
            if (dirty) Save("wcPhoneFactions", map);
        }

        Section("Showing the phone to others");
        {
            Toggle(v, "wcShowPhone", "NPCs can show their phone screen",
                "NPCs can pull up specific content (a selfie, photo, meme, World chat post, SkyTube short, SkyBook page, or Flare item), "
                "walk over if needed, and hold their phone screen perpendicularly toward the viewer's face — either when asked (including "
                "NPC-to-NPC requests) or on their own initiative. While holding it out they track the viewer's face height, follow closely "
                "to keep viewing distance, and naturally turn their whole body with their legs when needed. Needs SkyrimNet Actions v2 (plugin API 22) for asked/dialogue triggers.");
            {
                Dep d(!On(v, "wcShowPhone", true));
                Slider(v, "wcShowMinSeconds", "Hold out at least", 5.0f, 60.0f, "%.0f s", true,
                    "Minimum time (in seconds) an NPC keeps holding their phone screen toward the viewer before putting it down (default 10 s).");
                Slider(v, "wcShowMaxSeconds", "Hold out at most", 5.0f, 120.0f, "%.0f s", true,
                    "Maximum time (in seconds) an NPC keeps holding their phone screen toward the viewer (default 30 s).");
                const int curMin = v.value("wcShowMinSeconds", 10);
                const int curMax = v.value("wcShowMaxSeconds", 30);
                if (curMin > curMax) Save("wcShowMaxSeconds", curMin);
                Toggle(v, "wcShowAuto", "NPCs decide to show on their own",
                    "Free NPCs near you with fresh selfies, photos, memes, posts, or shorts will occasionally pull one up, walk over to you or another nearby NPC, verbally get their attention, and hold out the screen.");
                {
                    Dep a(!On(v, "wcShowAuto", true));
                    Slider(v, "wcShowAutoMinutes", "Autonomous show every", 1.0f, 30.0f, "%.0f min", true,
                        "Roughly how many real minutes between autonomous NPC phone shows near you (varies slightly).");
                }
                static std::mutex s_showTestMx;
                static std::string s_showTestNote;
                std::string noteCopy;
                {
                    std::scoped_lock lock(s_showTestMx);
                    noteCopy = s_showTestNote;
                }
                if (Action("Test right now", "Nearest NPC shows phone", noteCopy,
                        "Has the nearest free NPC pull up content, walk over, speak up, and hold their phone screen out toward your face.")) {
                    Util::RunOnGameThread([]() {
                        auto r = ShowPhone::TestNearest();
                        std::scoped_lock lock(s_showTestMx);
                        s_showTestNote = std::move(r);
                    });
                }
                Note(ShowPhone::Status());
            }
        }

        Section("In a jarl's hall");
        {
            Dep d(!On(v, "wcSandbox", true));
            Toggle(v, "wcTalkAway", "Can be asked to put it away",
                "People talk with their device in hand: in Skyrim's dialogue menu, in its scripted lines and through SkyrimNet. They put it away for a talk only "
                "when they are asked to: say so yourself (they may refuse, if that is who they are), or a proud, strict or impatient NPC tells them (\"look at me "
                "when I talk to you\") and they comply or refuse too: the LLM decides, from who they are, who asks, how, and what they are in the middle of. They may also choose to. It stays away until that talk is over. Needs SkyrimNet with Actions v2 (plugin API 22). "
                "Off: nobody asks, and nobody puts it away for a talk.");
            Toggle(v, "wcSandboxCourt", "Told off at court",
                "Someone on their device in a jarl's hall (a guard, a courtier, the housecarl) may be told off by the jarl or the "
                "jarl's housecarl, in a line SkyrimNet voices, and put it away. A jarl on their device gets a word from the "
                "housecarl or the steward. The jarls World chat knows by name. Automatic: when they are seen at it; the others who see it put "
                "theirs away too, and keep it away while they are watched. A guard caught again gets a smack; anyone told twice keeps it away "
                "until they leave the hall.");
            {
                Dep c(!On(v, "wcSandboxCourt", true));
                if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                    Slider(v, "wcCourtScoldChance", "Told off", 0.0f, 100.0f, "%.0f%%", true, "How often someone on their device at court is noticed and told off.");
                    Slider(v, "wcCourtMinutes", "One telling-off per hall every", 1.0f, 60.0f, "%.0f min", true, "Real minutes, at most.");
                    Slider(v, "wcCourtSmackChance", "Guards: a smack too", 0.0f, 100.0f, "%.0f%%", true,
                        "How often a guard told off by someone close by gets a smack for it and lands on the floor (PushActorAway).");
                }
                Slider(v, "wcCourtSmackForce", "How hard", 1.0f, 10.0f, "%.0f", true, "PushActorAway's force: 2 to 4 knocks them over where they stand; 8 and up sends them flying.");
                SmackPicker(v);
            }
        }
    }

    // A checkbox for one key of an object setting (2.1.0: who films shorts).
    // 2.1.1: the smack's animations, picked from the idles of the load order that look like one (a punch, a kick, a slap,
    // a shove...), ticked in the order they are tried; saved as wcCourtSmackAnims (a comma list, as before, so an event
    // typed into an older version's text field is kept). With none ticked, or none that plays, the scolder jabs a finger.
    void SmackPicker(const json& a_v)
    {
        static const std::vector<std::string> kWords = { "punch", "kick", "slap", "smack", "shove", "push", "headbutt", "brawl", "jab",
            "elbow", "uppercut", "strike", "bash", "swat" };   // not "hit" or "knee" (white, kneel)
        static std::vector<std::string> idles;
        static bool read = false;
        if (!read) {
            read = true;
            idles = Poses::IdlesLike(kWords);
        }
        std::vector<std::string> chosen;
        {
            const auto list = a_v.value("wcCourtSmackAnims", std::string{});
            std::size_t at = 0;
            while (at <= list.size()) {
                const auto comma = list.find(',', at);
                auto one = Util::Trim(list.substr(at, comma == std::string::npos ? std::string::npos : comma - at));
                if (!one.empty()) chosen.push_back(one);
                if (comma == std::string::npos) break;
                at = comma + 1;
            }
        }
        const auto has = [&](const std::string& a) {
            return std::any_of(chosen.begin(), chosen.end(), [&](const std::string& c) { return _stricmp(c.c_str(), a.c_str()) == 0; });
        };
        const auto save = [&]() {
            std::string out;
            for (const auto& c : chosen) out += (out.empty() ? "" : ",") + c;
            Save("wcCourtSmackAnims", out);
        };
        const auto preview = chosen.empty() ? std::string("None: a finger jab") : chosen.size() == 1 ? chosen.front() : std::format("{} chosen, tried in order", chosen.size());
        const auto row = RowName("Smack animations");
        if (BeginCombo("##wcCourtSmackAnims", preview.c_str())) {
            if (idles.empty()) TextDisabled("No punch, kick, slap or shove idles in your load order.");
            for (const auto& idle : idles) {
                const bool on = has(idle);
                const auto label = (on ? std::format("{}. {}", std::find_if(chosen.begin(), chosen.end(), [&](const std::string& c) { return _stricmp(c.c_str(), idle.c_str()) == 0; }) - chosen.begin() + 1, idle) : idle) +
                                   "###smack_" + idle;
                if (Selectable(label.c_str(), on, ImGuiSelectableFlags_DontClosePopups)) {
                    if (on) std::erase_if(chosen, [&](const std::string& c) { return _stricmp(c.c_str(), idle.c_str()) == 0; });
                    else chosen.push_back(idle);
                    save();
                }
            }
            for (const auto& c : chosen) {   // typed in by hand before 2.1.1 (an animation event): kept, and can be taken off
                if (std::any_of(idles.begin(), idles.end(), [&](const std::string& i) { return _stricmp(i.c_str(), c.c_str()) == 0; })) continue;
                if (Selectable((c + " (an animation event)###smackev_" + c).c_str(), true, ImGuiSelectableFlags_DontClosePopups)) {
                    const auto gone = c;
                    std::erase_if(chosen, [&](const std::string& x) { return x == gone; });
                    save();
                    break;
                }
            }
            EndCombo();
        }
        RowEnd(row, "Smack animations",
            "What the jarl or housecarl does to the guard they caught on the device, before the guard is knocked over: the "
            "animations ticked here are tried in the order ticked, and the first the scolder's body takes plays. The list is "
            "the idles of your load order named like a punch, kick, slap or shove (an animation pack registers its idles "
            "through the behaviour engine). The base game has none that plays outside a fight, so with none ticked, or none "
            "that plays, they jab a finger at the guard.");
    }

    void ToggleIn(const json& a_v, const char* a_obj, const std::string& a_key, const char* a_label, bool a_default, const char* a_tip)
    {
        json obj = a_v.contains(a_obj) && a_v[a_obj].is_object() ? a_v[a_obj] : json::object();
        bool on = obj.contains(a_key) && obj[a_key].is_boolean() ? obj[a_key].get<bool>() : a_default;
        const auto row = RowName(a_label);
        const bool changed = Checkbox(("##" + std::string(a_obj) + "_" + a_key).c_str(), &on);
        if (RowEnd(row, a_label, a_tip) && !changed) {
            obj[a_key] = !on;
            Save(a_obj, obj);
        } else if (changed) {
            obj[a_key] = on;
            Save(a_obj, obj);
        }
    }

    // 2.1.0: SkyTube shorts
    void TabShorts(const json& v)
    {
        Section("SkyTube shorts");
        Toggle(v, "wcShorts", "NPCs film shorts",
            "Someone of World chat near you films a short on their device, selfie style, and posts it to SkyTube (Oculory's browser): "
            "the model plans it from who they are (a title, what they say, words on screen, a filter and effects), the device comes up "
            "by the arm alone, and they say their piece out loud in SkyrimNet's voice while it films. They are filmed moving with a "
            "Phantasm live view over a frame from their lens. Needs Phantasm and SkyrimNet.");
        {
            Dep d(!On(v, "wcShorts", true));
            Toggle(v, "wcSandboxShorts", "In the sandbox", "People on their device (Phone use) film a short where they stand now and then.");
            Toggle(v, "wcShortsWalking", "Walking shorts",
                "The plan may have them film it walking, talking into it as they go, when they are near you (the game draws and animates "
                "people in full only near you): they walk 10 to 14 m on with the device held up, and the background is a new frame from "
                "their lens every few seconds, crossfaded, falling back as they walk away from it.");
            {
                Dep w(!On(v, "wcShortsWalking", true));
                Slider(v, "wcShortsWalkRange", "Walking only within", 500.0f, 3000.0f, "%.0f units", true, "How near you they must be to film walking.");
                Slider(v, "wcShortsBgEvery", "A new background every", 1.0f, 10.0f, "%.1f s", false,
                    "While they walk: each new background frame is a camera hop to their lens, your view held still for three frames.", true);
            }
            Slider(v, "wcShortsSoft", "Background softness", 0.0f, 12.0f, "%.0f", true, "How soft the place behind them is, like a phone's portrait mode. 0: as sharp as they are.");
            if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                Slider(v, "wcShortsMinutes", "One short every", 1.0f, 240.0f, "%.0f min", true, "Real minutes from one short to the next, at the least.");
            }
            Slider(v, "wcShortsYours", "Your own, at most", 5.0f, 40.0f, "%.0f s", true,
                "The film button under your avatar films what you see, without the HUD, with Skyrim's sound. The open key stops it. It goes on SkyTube, and its still into the chatbox for your words, "
                "which become its title.");
            Slider(v, "wcShortsMaxSeconds", "At most", 5.0f, 30.0f, "%.0f s", true, "The longest a short is: what they say, and a moment either side.");
            Toggle(v, "wcShortsSound", "Record Skyrim's sound",
                "What they say, and the place around them, recorded from Skyrim's own sound while it films, as a phone would: you hear "
                "them say it too, and it needs them within earshot. Only Skyrim is recorded, never another program (Windows' per-process "
                "capture, which needs Windows 11). Off, or on Windows 10: captions and words on screen only.");
            Toggle(v, "wcShortsCaptions", "Captions", "What they said, word by word over the picture.");
            Toggle(v, "wcShortsMp4", "Keep an MP4 too",
                "short.mp4 in each short's folder (H.264 with AAC sound, the words on screen drawn in), for watching or sharing outside the "
                "game. Through Windows' Media Foundation (an N edition needs the Media Feature Pack).");
            Toggle(v, "wcShortsPost", "Tell World chat", "They post about their new short in World chat, with a still from it.");
            Slider(v, "wcShortsVolume", "Sound when played", 0.0f, 100.0f, "%.0f%%", true, "How loud a short's sound plays while SkyTube shows it.");
            Slider(v, "wcShortsKept", "SkyTube holds at most", 10.0f, 1000.0f, "%.0f", true,
                "Shorts kept in all (each about 20 to 60 MB; they are twice as wide as before 2.2.0). A new one past it takes the place of the lowest rated (its World post's "
                "likes, dislikes and boosts, and your own vote on SkyTube), else the oldest.");
            Slider(v, "wcShortsPerNpc", "Each person at most", 1.0f, 20.0f, "%.0f", true,
                "A person's own shorts kept. Their new one past it takes the place of their lowest rated, else their oldest.");
            Section("SkyTube Music (Skyrim bards)");
            {
                Toggle(v, "wcMusic", "Skyrim bards release songs on SkyTube Music",
                    "Known Skyrim Bard-faction NPCs (Bards College & tavern bards across Skyrim's 9 holds) compose original songs via SkyrimNet about fresh notable Skyrim & Oculory events (one song per event stack, zero player bias), complete with playable instrument audio, synced karaoke lyrics, 50x50 vinyl covers, and 1.0-5.0 star ratings.");
                Dep m(!On(v, "wcMusic", true));
                Slider(v, "wcMusicPerWeek", "Max bard songs per week", 1.0f, 20.0f, "%.0f", true,
                    "Maximum autonomous bard songs dropped across Skyrim per in-game week (default 5).");
                Slider(v, "wcMusicPerDay", "Max bard songs per day", 1.0f, 10.0f, "%.0f", true,
                    "Maximum autonomous bard songs dropped across Skyrim per in-game day (default 2).");
                Slider(v, "wcMusicKept", "Songs kept on SkyTube Music", 10.0f, 200.0f, "%.0f", true,
                    "Total tracks kept on SkyTube Music before the oldest rolls off (default 80).");
                Slider(v, "wcMusicVolume", "Music playback volume", 10.0f, 100.0f, "%.0f%%", true,
                    "Playback volume for SkyTube Music songs.");
                static std::string s_musicMsg;
                if (Button("Have a bard drop a song now")) {
                    Util::RunOnGameThread([]() { s_musicMsg = Music::DropNow(); });
                }
                SameLine();
                Note(s_musicMsg.empty() ? Music::Status() : s_musicMsg);
            }
            static std::mutex s_mx;
            static std::string s_said;
            std::string said;
            {
                std::scoped_lock lock(s_mx);
                said = s_said;
            }
            FolderButton("The shorts' files", "shorts");
            if (Action("A short now", "Film one", said, "The nearest free person of World chat near you films a short now (for a test).")) {
                Util::RunOnGameThread([]() {
                    auto note = Shorts::FilmNow();
                    std::scoped_lock lock(s_mx);
                    s_said = std::move(note);
                });
            }
            if (Action("Shorts", "Delete them", std::format("{} kept", Shorts::Count()), "Deletes every short: frames, sounds and MP4s.")) Shorts::Forget();
            Note(Shorts::Status());
        }

        Section("Who films shorts");
        {
            Dep d(!On(v, "wcShorts", true));
            Note("The people of World chat in the groups ticked here, unless their faction is unticked below.");
            static const std::tuple<const char*, const char*, bool, const char*> kGroups[] = {
                { "court", "Jarls and their courts", true, "Jarls, stewards, housecarls, court wizards." },
                { "faction", "Guilds and factions", true, "Guild and faction leaders and members (the Companions, the College, the Legion...)." },
                { "legend", "Legends", true, "The main quest's and the DLCs' people, living legends." },
                { "notable", "Notable townsfolk", true, "Housecarls, the great families, smiths, innkeepers, bards." },
                { "follower", "Followers", true, "Those who travel with you." },
                { "added", "People you added", true, "Added to World chat from the menu or the crosshair." },
                { "questgiver", "Quest givers", true, "Those who have work for you." },
                { "trader", "Merchants and trainers who advertise", true, "Those whose ads run in World chat." },
                { "local", "Locals: merchants, trainers, services", false, "The hold's (or all Skyrim's) everyday merchants, trainers and services." },
                { "met", "People you have met", false, "Anyone you have talked to: often nobody in particular." },
                { "guards", "Guards", false, "Guards of any hold (never otherwise, whatever their group)." },
            };
            for (const auto& [key, label, on, tip] : kGroups) ToggleIn(v, "wcShortsGroups", key, label, on, tip);
        }
        Section("Factions");
        {
            Dep d(!On(v, "wcShorts", true));
            Note("Unticked, the faction's members film none (whatever their group).");
            std::vector<std::pair<std::string, std::string>> badges;
            for (const auto all = Flare::BadgeCatalog(); const auto& [id, b] : all.items()) {
                if (id == "daedra" || id == "aedra") continue;
                badges.emplace_back(b.value("label", id), id);
            }
            std::sort(badges.begin(), badges.end());
            for (const auto& [label, id] : badges) ToggleIn(v, "wcShortsFactions", id, label.c_str(), true, nullptr);
        }
    }

    void TabDevice(const json& v)
    {
        Section("The slate");
        Toggle(v, "wcSlate", "NPCs hold the slate while they write and read",
            "The Dwemer resonance slate the world chat runs on: an NPC near you who writes a post takes it out a few seconds "
            "before it appears (the book-reading pose, the slate in place of the book), and NPCs named in a post read it on "
            "theirs. Only standing, idle NPCs; two at a time.");
        {
            Dep d(!On(v, "wcSlate"));
            Slider(v, "wcTypeSpeed", "Typing speed", 50.0f, 200.0f, "%.0f%%", true,
                "How fast NPCs type. 100% is as before: each has a pace of their own, about four to eight letters a second, and all of them get "
                "faster or slower with this. Their finger, the letters on the screen and the sounds go along, and a post you see someone write "
                "appears sooner or later. A whisper of several messages comes in at this pace too. Reading and scrolling stay as they are.");
            Toggle(v, "wcSlateSound", "Typing sounds",
                "The device's sounds at the NPC, only for what they really do: a soft tap each time their finger lands on the screen, the "
                "typing while they type, a short sound when the post goes out, the camera. Off, the shutter is silent too.");
            {
                Dep sv(!On(v, "wcSlateSound", true));
                Slider(v, "wcSoundReach", "Heard within", 70.0f, 1400.0f, "%.0f units", true,
                    "How far from you a device's sounds carry. They fade with distance and are "
                    "barely heard at the edge; farther away, not at all.");
                // 2.1.7: a phone's sounds, four of each, rolled by these shares
                struct Kind
                {
                    const char* title;
                    const char* when;
                    std::array<std::array<const char*, 3>, 4> each;   // setting, label, what it is
                };
                static const std::array<Kind, 4> s_kinds{ {
                    { "Typing", "rolled for each post", { { { "wcTypingRound", "Typing: round bubbles", "Each key a small round pop that glides up." },
                        { "wcTypingLight", "Typing: light bubbles", "Higher and quicker." }, { "wcTypingDeep", "Typing: deep bubbles", "Lower and slower." },
                        { "wcTypingAndroid", "Typing: Android keyboard", "As on an Android phone." } } } },
                    { "Scroll taps", "rolled each time a device comes out", { { { "wcTapRound", "Tap: round bubble", "Each time their finger lands on the screen while they read." },
                        { "wcTapLight", "Tap: light bubble", "Higher and quicker." }, { "wcTapDeep", "Tap: deep bubble", "Lower and slower." },
                        { "wcTapAndroid", "Tap: Android tick", "As on an Android phone." } } } },
                    { "Camera", "rolled for each picture", { { { "wcCameraWarm", "Camera: warm shutter", "A recorded shutter with some body under it." },
                        { "wcCameraSoft", "Camera: soft shutter", "The most muffled." }, { "wcCameraClear", "Camera: clear shutter", "The most detail." },
                        { "wcCameraAndroid", "Camera: Android camera", "As on an Android phone." } } } },
                    { "Sent", "rolled for each post", { { { "wcSentMuted", "Sent: two warm notes", "When the post goes out." }, { "wcSentAndroid", "Sent: one soft note", "Short." },
                        { "wcSentVelvet", "Sent: one soft note, lower", "Short and rounder." }, { "wcSentBubbles", "Sent: two bubbles", "Goes with the bubbles of the typing." } } } },
                } };
                Note("Each sound comes in four, picked at random by these shares. Only how they compare counts: 25 each is a quarter each, 0 never comes up, and all four at 0 is silence.");
                for (const auto& k : s_kinds) {
                    int all = 0;
                    std::string now;
                    for (const auto& c : k.each) all += std::clamp(v.value(c[0], 25), 0, 100);
                    for (const auto& c : k.each) {
                        const int share = std::clamp(v.value(c[0], 25), 0, 100);
                        Slider(v, c[0], c[1], 0.0f, 100.0f, "%.0f%%", true, c[2]);
                        if (all > 0 && share > 0) now += std::format("{}{} {:.0f}%", now.empty() ? "" : ", ", std::string_view(c[1]).substr(std::string_view(c[1]).find(": ") + 2), 100.0f * share / all);
                    }
                    if (all != 100) Note(std::format("{} ({}): {}.", k.title, k.when, all ? "comes to " + now : std::string("silent")));
                }
                Slider(v, "wcSlateVolume", "Device sounds volume", 10.0f, 200.0f, "%.0f%%", true,
                    "How loud the typing, the taps, the sent sound and the camera are. They play at the NPC, so they fade with distance like any sound in the world.");
                static std::mutex s_soundsMx;
                static std::string s_sounds;
                std::string said;
                {
                    std::scoped_lock lock(s_soundsMx);
                    said = s_sounds;
                }
                if (Action("Hear them", "Play them at me", said,
                        "Plays one of each at you, picked by the shares above: two taps, a few seconds of typing, sent, the camera. Again for others. They start when "
                        "you close this menu (the game is paused while it is open).")) {
                    Util::Task("Sound test", []() {
                        auto r = Slate::TestSounds();
                        std::scoped_lock lock(s_soundsMx);
                        s_sounds = std::move(r);
                    });
                }
            }
            if (!On(v, "wcPhysical", true)) Slider(v, "wcSlateRange", "Within", 300.0f, 6000.0f, "%.0f units", true, "How far from you NPCs take the slate out.");
            Slider(v, "wcLiveBright", "Live screen brightness", 10.0f, 200.0f, "%.0f%%", true,
                "How bright live phone screens glow (85% by default). Updates held screens immediately and uses a calibrated highlight curve so photos stay detailed and never wash out to white under Community Shaders or HDR.");
            Slider(v, "wcScreenBright", "Photo brightness", 10.0f, 150.0f, "%.0f%%", true,
                "How bright the slate's screen glows: the picture just taken, and the live World feed. The screen shows them by its own "
                "light, not the room's or the device's, so it looks the same anywhere; lower it if bloom makes it glare. Pictures taken "
                "and screens lit after a change show it.");
            Toggle(v, "wcLiveScreens", "Live screens",
                "While an NPC scrolls World chat on the slate, its screen shows the World feed as it is: the newest posts with their "
                "pictures, avatars and reactions, scrolling with their fingertip (a swipe drags the posts with it, a tap presses the post "
                "under the finger). Drawn by Oculory with Windows' own fonts (Segoe UI and its colour emoji); the nearest screens get the "
                "most frames.");
            {
                Dep lv(!On(v, "wcLiveScreens", true));
                Slider(v, "wcLiveMax", "Live screens at once", 1.0f, 8.0f, "%.0f", true,
                    "At most this many live at once, the nearest to you first. The others show the slate's usual screen.");
                Slider(v, "wcLiveRange", "Live within", 140.0f, 3000.0f, "%.0f units", true,
                    "How far from you a slate's screen stays live. Within 2 m (140 u) or when shown it runs at Max close-up FPS (default 60), to 6 m at 15 FPS, beyond that at 4 FPS.");
                Choice(v, "wcLiveRes", "Screen resolution",
                    { { "standard", "Standard (512x1024)" }, { "high", "High HD (1024x2048)" } },
                    "Power-of-two GPU texture with full hardware mipmaps (DLSS 5 NR safe). High HD renders 4x sharper text, icons, and photos.");
                {
                    const int curFps = v.contains("wcLiveMaxFps") && v["wcLiveMaxFps"].is_number() ? v["wcLiveMaxFps"].get<int>() : 60;
                    const bool is60 = curFps >= 50;
                    const auto row = RowName("Max close-up refresh rate");
                    if (BeginCombo("##wcLiveMaxFps", is60 ? "60 FPS (default)" : "30 FPS")) {
                        if (Selectable("30 FPS", !is60)) Save("wcLiveMaxFps", 30);
                        if (Selectable("60 FPS (default)", is60)) Save("wcLiveMaxFps", 60);
                        EndCombo();
                    }
                    RowEnd(row, "Max close-up refresh rate",
                        "Applies only within 2 metres (140 units) or when an NPC is actively showing their phone; static frames skip redundant GPU uploads.");
                }
                Choice(v, "wcLiveScrollStyle", "Screen scroll style",
                    { { "crisp", "Crisp step (DLSS 5 NR / FG friendly)" }, { "smooth", "Smooth glide" } },
                    "Crisp step uses shorter, snappier scroll flicks with longer settled reading pauses so DLSS 5 NR and Frame Generation keep phone text sharp instead of temporally smearing it.");
                Toggle(v, "wcPoseProbe", "Log NPC body & phone-pose diagnostics",
                    "Automatically logs one snapshot per NPC + grip mode (body weight, race, scale, worn gloves, hand scales, phone-local finger/palm coords & clip flags) to Oculory_pose_probe.log.");
                {
                    static std::string s_probeMsg;
                    if (Button("Dump nearby phone poses now")) {
                        Util::RunOnGameThread([]() {
                            const int n = Poses::DumpNearbyPoses(true);
                            s_probeMsg = n > 0 ? std::format("Wrote {} NPC phone pose snapshot(s) to Oculory_pose_probe.log.", n) : "No nearby NPCs are holding a phone right now.";
                        });
                    }
                    if (!s_probeMsg.empty()) { SameLine(); Note(s_probeMsg); }
                }
                Toggle(v, "wcLiveApps", "The screen follows what they do",
                    "2.1.5: the screen shows what the NPC is doing on it, in time with their fingers: the post they write typed key by key "
                    "on its keyboard and sent as it goes out, a reaction or a boost tapped on its post as it lands in World chat, the "
                    "SkyBook page they look through with its pictures, the Flare shop and what they buy, the camera and a look at the "
                    "photo just taken, the SkyTube editor for a short, and whispers and party lines sliding in as banners. Off: the World "
                    "feed only, while they scroll it (2.1.4).");
                {
                    Dep ap(!On(v, "wcLiveApps", true));
                    Toggle(v, "wcLiveIntro", "Lock and home screens",
                        "2.1.5: a device that has just come out opens from its lock screen (the time, the date, what came in) with a swipe "
                        "up, then its home screen, and the app they want is tapped.");
                    Toggle(v, "wcLivePhone", "On EnaPoser's phone too",
                        "2.1.5: with EnaPoser's smartphone as everyone's device, its screen panel gets the live screen too. The panel is "
                        "measured once from its mesh (the log says how), so the picture fits it and the fingertip lands where the screen "
                        "has it.");
                }
                Note(LiveScreens::Status());
            }
            Dep e(!Poses::EnaPoser(), false);
            Toggle(v, "wcDevicePhone", "Use EnaPoser's smartphone instead of the slate",
                "With EnaPoser installed: its smartphone is the device everyone uses. NPCs write and read in its phone poses, and "
                "its selfie and photo poses keep their phone. Off: the Dwemer resonance slate, in place of the book or the phone.");
            {
                Dep f(!On(v, "wcDevicePhone", false));
                Toggle(v, "wcPhoneScreen", "Solid phone screen",
                    "EnaPoser's smartphone has a see-through screen behind its camera overlay (you see the hand behind it). On, the panel "
                    "behind it is made black on the phones NPCs hold (in memory only; EnaPoser's files are not touched, and while loaded it "
                    "may apply to every copy of that phone, yours included).");
            }
            Dep g(On(v, "wcDevicePhone", false), false);
            Toggle(v, "wcSlatePoses", "EnaPoser's phone poses for writing",
                "With EnaPoser installed: its standing phone poses instead of the book-reading pose (the phone swapped for the slate).");
        }
        if (!Poses::EnaPoser()) Note("EnaPoser is not installed: the phone settings wait for it.");

        if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
            Section("How long they use it");
            {
                Dep d(!On(v, "wcSlate"), false);
                Toggle(v, "wcDeviceAuto", "Auto: from what they do",
                    "How long an NPC holds the slate follows what they do with it: the letters they type (each NPC at a pace of their own), "
                    "the emojis and tags they pick, the pictures they choose or look at, the words they read, the reactions they add. "
                    "A short post takes a few seconds, a long one with pictures half a minute at most. Also a photo's framing (longer "
                    "with someone else in it, or with the light to come on) and the look at it after. Off: the same time for every use.");
                {
                    Dep a(!On(v, "wcDeviceAuto"));
                    Slider(v, "wcDeviceScale", "Time scale", 50.0f, 200.0f, "%.0f%%", true,
                        "All of Auto's times slower (above 100%) or quicker (below).");
                }
                {
                    Dep f(On(v, "wcDeviceAuto"));
                    Slider(v, "wcDeviceSeconds", "Each use", 2.0f, 30.0f, "%.0f s", true,
                        "How long every use of the device lasts without Auto (a picture's framing and its review take 40% of it each).");
                }
                Toggle(v, "wcPostsWait", "Posts wait for the writer",
                    "A post by an NPC you can see appears when they finish typing it (the slate comes out first), and the rest of that "
                    "exchange waits as long. Off: posts keep their time, and a writer who took the slate out late puts it away when the "
                    "post appears. NPCs out of sight post on time either way.");
                Toggle(v, "wcPoseHold", "Keep the pose until done",
                    "When the reading or phone pose ends on its own before they are done (their AI moved on), it is played again, three "
                    "times at most; after that the slate stays in their hand until they finish. Off: they put it away when the pose ends.");
            }
        }

        Section("Pictures on the device");
        {
            Dep d(!On(v, "wcSelfies"), false);
            Toggle(v, "wcShutterSound", "Shutter sound", "The device clicks when it takes a picture (heard at the NPC). Which click: the Camera shares, with the device's sounds.");
            Toggle(v, "wcKeepPhoto", "Last picture stays on the screen",
                "Each NPC's last picture stays on their slate's screen whenever they take it out, until the next one (kept with the save).");
        }

        Section("Its light");
        Dep s(!On(v, "wcSelfies"), false);
        Toggle(v, "wcDeviceLight", "Light on the device in the dark",
            "Where it is dark, a small light at the device comes on for the picture: toward their face for a selfie, out the "
            "back for a photo. It lights what is close, the way a phone's light does.");
        Dep d(!On(v, "wcDeviceLight"));
        Toggle(v, "wcDeviceLamp", "Show the lamp",
            "A small glowing lamp on the device while its light is on, so you can see where the light comes from: on the slate's "
            "top edge for a selfie (its glow shows over the edge from behind), on its back for a photo, on the back of "
            "EnaPoser's phone for a photo (for a selfie the phone's screen is its light). Hidden for the picture itself.");
        Slider(v, "wcDeviceLightLevel", "Dark below", 5.0f, 100.0f, "light level %.0f", true,
            "The light level where they stand (the one sneaking uses) under which the light comes on.");
        Slider(v, "wcDeviceLightStrength", "Strength", 10.0f, 200.0f, "%.0f%%", true,
            "How strong the device's light is. 100% is a soft fill that lifts a close face evenly (1.17.0's light was about "
            "300 to 400%). With Follow the darkness on, this is its strength in pitch dark.");
        Toggle(v, "wcDeviceLightAuto", "Follow the darkness",
            "The device meters the dark like a phone's auto flash: the darker it is where they stand, the stronger the light, "
            "a faint glow just under Dark below, the full strength in pitch dark. Off: always the set strength, no mistakes.");
        Dep a(!On(v, "wcDeviceLightAuto"));
        Slider(v, "wcLightMistakes", "Light misjudged", 0.0f, 50.0f, "%.0f%% of lit pictures", true,
            "How often the metering gets it badly wrong, as real cameras do: far too strong (a washed-out, shiny face), too "
            "weak (a dim one) or no light at all. The picture is kept as it came out, and people can point it out.");
    }

    // Standing ---------------------------------------------------------------------------------------------------------
    void TabFlare(const json& v)
    {
        Section("Flare");
        Toggle(v, "wcFlare", "Flare",
            "Ten tiers of renown in the hum, each with a title and its own glow on the name, like Discord's Nitro name "
            "effects but earned, never bought. The Dwemer lattice under Skyrim tunes itself to the voices it carries: the "
            "more a name is spoken in the hum and the greater the deeds told of it, the brighter it burns in every "
            "resonator. Jarls start Crowned, the gods and Princes burn at the top. Kept with each save.");
        {
            Dep d(!On(v, "wcFlare"));
            Toggle(v, "wcDeeds", "Deeds earn renown",
                "What you, your followers and the channel's people do near you is told as Network news with the renown it earned: "
                "notable foes slain (trolls, giants, dragon priests, bandit chiefs, named enemies: not dragons), quests finished and "
                "places cleared (shared with your party), and your dragon souls. Reactions to that news credit whom it is about.");
        }

        Section("Likes, dislikes and hype");
        Dep f(!On(v, "wcFlare"), false);
        Toggle(v, "wcReactions", "Likes, dislikes and hype",
            "Renown comes from what others make of a post, as on Discord: a like (resonance) is +1 for its writer, a dislike "
            "(dissonance) -1, a hype boost its hype / 10. Hover a World post (box open) and click the face to react; click a "
            "reaction under a post to add yours. Every few minutes the model reads the posts written since its last look and a "
            "dozen people of the channel, and says who likes, loves, hypes or dislikes which, each for a reason of their own. Their reactions come in one by one over the next "
            "minutes. Posting alone earns nothing.");
        {
            Dep d(!On(v, "wcReactions"));
            Choice(v, "wcReactLevel", "How freely", { { "few", "Few: only what stands out" }, { "normal", "Normal: about one a post" }, { "lots", "Lots: about two a post" } },
                "How many reactions people give in all. They are never spread evenly: a good post, or a stupid one, gathers several, "
                "a dull one none.");
            if (!On(v, "wcAuto", true)) {   // 2.1.6: a pace set by hand
                Slider(v, "wcReactMinutes", "People react every", 1.0f, 15.0f, "%.0f min", false,
                    "How often the people of the channel react (one model turn each time; sooner after you post).");
            }
            Toggle(v, "wcReactAttention", "Reactions draw attention",
                "As on any real feed: a post people react to (a like, a dislike, an emoji, a boost, yours most of all) gets noticed. "
                "While it is warm (the heat halves every ten minutes) it is shown again to readers who have not reacted yet, from its "
                "first reaction on, within a minute or two: they stack the emoji that is there or add their own.");
            Toggle(v, "wcNpcHype", "They hype posts they like",
                "Each day (in game) everyone gets hype to boost posts, more for a brighter flare: 50 without a flare, 100 at "
                "Kindled, up to 1200 at Et'Ada. Someone hypes a post that stands out for them, a love usually brings a boost, and a like the "
                "likelier the more likes are there; at most one boost a day each. Boosts, plainest to flashiest: Spark 10, Ember 20, Soul Gem 50, Tonal Bolt 100, Aetherium Star 200, "
                "Thu'um 500 hype; 10 hype make 1 renown.");
        }

        Section("Badges");
        Toggle(v, "wcBadges", "Badges",
            "A guild's, court's or order's sigil and tag beside its members' names, as a Discord server tag: COMP for the "
            "Companions, CoW for the College, WHRN for Whiterun's court, SONS for the Stormcloaks... Secret guilds (the "
            "Thieves Guild, the Dark Brotherhood) show theirs only to a fellow member. Yours come from the factions you "
            "join. Each NPC's badge and flare are also in the roster (World chat > Roster).");
        {
            const bool wasBuff = On(v, "gcBuffsOn", true);
            Toggle(v, "gcBuffsOn", "Guild tier member buffs (+1% to +15%)",
                "Stacking faction-specific permanent bonuses earned as your Guild Halls advance from Tier 1 (+1%) up to Tier 5 (+15% total) — e.g. Magicka & Spell power for College of Winterhold, Blood magic & Frost ward for Volkihar, Melee & Stamina for Companions. Fully reversible with zero ESP.");
            if (On(v, "gcBuffsOn", true) != wasBuff) Util::RunOnGameThread([]() { Factions::SyncBuffs(); });
            Toggle(v, "wcRelocCheating", "Relocated worker relationship drift & affairs",
                "When a hired NPC relocates to another hold for work and neglects family/spouse visits or messages over time, their relationship drifts (told to SkyrimNet) and can organically spark an affair storyline in their new town.");
        }
    }
    void TabPanel(const json& v)
    {
        Section("Your panel");
        Dep f(!On(v, "wcFlare"), false);
        Toggle(v, "wcPanel", "Your panel in the chat window",
            "Your avatar and name in your flare, your tier and a bar to the next, renown, the likes and hype your posts got "
            "today and in all, and your hype left today. Hover a name in World for the same card of anyone.");
        Dep d(!On(v, "wcPanel"));
        Toggle(v, "wcPanelFloat", "Outside the chat window",
            "Your avatar, flare, bar and badge float on their own, outside the chat window, so the chat has the window's whole "
            "width. Drag them anywhere while the box is open (Enter); hover or click for your card. Off: a slim rail at one end of the window.");
        const bool floating = On(v, "wcPanelFloat");
        if (floating) {
            if (Action("Where it floats", "Put it back beside the window", {}, "Moves your floating avatar back to its place beside the chat window.")) {
                Config::Set("wcPanelPos", json{ { "x", -1.0 }, { "y", -1.0 } });
                Util::Task("Panel position", []() { WorldChat::PushPage(); });
            }
        } else {
            Choice(v, "wcPanelSide", "Panel side", { { "right", "Right" }, { "left", "Left" } }, "Which end of the chat window the panel sits at.");
        }
    }

    // The full-width panels, each a tab of its own.
    void TabPictureList(const json&)
    {
        PictureChecker();
        PostedLibrary();   // 2.1.3
    }
    void TabSelfieList(const json&)
    {
        SelfieTools();
        Spacing();
        SelfieChecker();
    }
    void TabSelfieStudio(const json&) { SelfieStudio::RenderTab(); }
    void TabTiers(const json&) { FlarePanel(); }

    // ---- the pages ---------------------------------------------------------------------------------------------------
    // Pages that need World chat say so at the top and grey out their settings while it is off.
    void NeedsWorld(const json& a_v)
    {
        g_pageOff = !a_v.value("worldChat", true);
        if (g_pageOff) {
            TextColored(kWarn, "%s", "World chat is off (World chat page): these settings wait for it.");
            Spacing();
        }
    }
    struct TabDef
    {
        const char* name;
        void (*fn)(const json&);
        bool help = true;
    };
    void TabRow(const char* a_id, std::initializer_list<TabDef> a_tabs, const json& a_v)
    {
        if (!Tabs(a_id)) return;
        for (const auto& t : a_tabs) {
            if (Tab(t.name, t.help)) {
                t.fn(a_v);
                EndTab();
            }
        }
        EndTabBar();
    }

    void __stdcall PageChatbox()
    {
        Page page("##cbPage");
        const auto v = Config::Values();
        TabRow("##cbTabs", { { "Opening", TabOpening }, { "Lines", TabLines }, { "Advanced", TabBoxAdvanced } }, v);
    }

    // 2.8.4: SkyrimNet event types -> horizontal Oculory action tabs on top, event types down the side,
    // with per-event toggle + cooldown slider (matching SkyrimNet's Per-Event Settings layout).
    void TabSnEvents(const json& v)
    {
        Section("SkyrimNet event triggers");
        Toggle(v, "snEventTriggers", "Trigger NPC actions on SkyrimNet events",
            "When a toggled SkyrimNet event fires, the acting NPC (or a nearby witness for player events) performs one of the enabled Oculory actions below.");
        {
            Dep d(!On(v, "snEventTriggers", true));
            Slider(v, "snEventCooldown", "Default cooldown", 0.0f, 600.0f, "%.0f s", true,
                "Default per-event cooldown in seconds when an event's own cooldown slider hasn't been customized.");
            Slider(v, "snEventChance", "Trigger chance", 5.0f, 100.0f, "%.0f%%", true,
                "Chance that an enabled SkyrimNet event triggers an NPC action when it fires. If several action tabs are enabled for the same event, one is chosen at random.");
        }

        Section("Per-event settings");
        if (!SkyNet::Available()) Note("SkyrimNet is not detected; registered and saved event types are still shown and will activate when SkyrimNet is running.");

        const auto isActOn = [](const json& row, const char* k) -> bool {
            if (!row.is_object() || !row.contains(k)) return false;
            const auto& val = row[k];
            if (val.is_boolean()) return val.get<bool>();
            if (val.is_object()) return val.value("on", false);
            return false;
        };
        const auto getActCd = [](const json& row, const char* k, int defCd) -> int {
            if (row.is_object() && row.contains(k) && row[k].is_object() && row[k].contains("cd") && row[k]["cd"].is_number()) {
                return std::clamp(static_cast<int>(row[k]["cd"].get<double>()), 0, 600);
            }
            return std::clamp(defCd, 0, 600);
        };
        const int defaultCd = v.contains("snEventCooldown") && v["snEventCooldown"].is_number()
            ? std::clamp(static_cast<int>(v["snEventCooldown"].get<double>()), 0, 600) : 45;

        static char filterBuf[96] = {};
        static char addBuf[64] = {};
        static std::string catFilter;
        static bool onlyEnabled = false;

        json actions = v.contains("snEventActions") && v["snEventActions"].is_object() ? v["snEventActions"] : json::object();
        const auto events = SkyNet::EventTypes();

        std::set<std::string> cats;
        for (const auto& ev : events) if (!ev.category.empty()) cats.insert(ev.category);

        SetNextItemWidth(190.0f);
        InputTextWithHint("##snEvFilter", "Search event or name...", filterBuf, sizeof(filterBuf));
        SameLine();
        SetNextItemWidth(145.0f);
        if (BeginCombo("##snEvCat", catFilter.empty() ? "All categories" : catFilter.c_str())) {
            if (Selectable("All categories", catFilter.empty())) catFilter.clear();
            for (const auto& c : cats) {
                if (Selectable(c.c_str(), catFilter == c)) catFilter = c;
            }
            EndCombo();
        }
        SameLine();
        Checkbox("Enabled only##snEvOnly", &onlyEnabled);
        SameLine();
        if (Button("Reload SN Events##snEvScan")) SkyNet::ScanEventTypes();
        Tip("Reloads all registered SkyrimNet and plugin event types from SkyrimNet's config/Events.yaml and live event history.");
        SameLine();
        SetNextItemWidth(150.0f);
        InputTextWithHint("##snEvAdd", "Custom event...", addBuf, sizeof(addBuf));
        SameLine();
        if (Button("Add##snEvAddBtn") && addBuf[0]) {
            SkyNet::AddCustomEventType(addBuf);
            addBuf[0] = 0;
        }
        Tip("Add any custom SkyrimNet event type string manually.");

        struct ActTab { const char* key; const char* title; const char* desc; };
        constexpr ActTab kActTabs[5] = {
            { "photo",  "Photo",  "NPC takes a photo and posts it in chat along with a comment." },
            { "selfie", "Selfie", "NPC takes a selfie and posts it in chat along with a comment." },
            { "short",  "Short",  "NPC films a SkyTube short and posts it in chat along with a comment." },
            { "meme",   "Meme",   "NPC posts a meme picture in chat along with a comment." },
            { "chat",   "Chat",   "NPC posts in World chat about what they are doing." },
        };

        const auto needle = Util::Lower(Util::Trim(filterBuf));
        if (BeginTabBar("##snActionTabs")) {
            bool dirty = false;
            for (const auto& tab : kActTabs) {
                int countOn = 0;
                for (const auto& ev : events) {
                    if (actions.contains(ev.type) && isActOn(actions[ev.type], tab.key)) ++countOn;
                }
                const std::string tabLabel = countOn > 0
                    ? std::format("{} ({})###snAct_{}", tab.title, countOn, tab.key)
                    : std::format("{}###snAct_{}", tab.title, tab.key);
                if (BeginTabItem(tabLabel.c_str())) {
                    TextDisabled("%s  (%zu registered SN & plugin events, %d enabled for %s)", tab.desc, events.size(), countOn, tab.title);
                    const auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY;
                    if (BeginTable("##snEventsActionTable", 5, flags, ImVec2(0.0f, 410.0f))) {
                        TableSetupScrollFreeze(0, 1);
                        TableSetupColumn("Event Type", ImGuiTableColumnFlags_WidthStretch, 2.0f);
                        TableSetupColumn("Display Name", ImGuiTableColumnFlags_WidthStretch, 2.3f);
                        TableSetupColumn("Category", ImGuiTableColumnFlags_WidthFixed, 110.0f);
                        TableSetupColumn("Enabled", ImGuiTableColumnFlags_WidthFixed, 64.0f);
                        TableSetupColumn("Cooldown", ImGuiTableColumnFlags_WidthFixed, 155.0f);
                        TableHeadersRow();

                        for (const auto& ev : events) {
                            if (!catFilter.empty() && ev.category != catFilter) continue;
                            if (!needle.empty() && ev.type.find(needle) == std::string::npos && Util::Lower(ev.displayName).find(needle) == std::string::npos &&
                                Util::Lower(ev.category).find(needle) == std::string::npos) continue;
                            json row = actions.contains(ev.type) && actions[ev.type].is_object() ? actions[ev.type] : json::object();
                            bool on = isActOn(row, tab.key);
                            if (onlyEnabled && !on) continue;
                            int cd = getActCd(row, tab.key, defaultCd);

                            TableNextRow();
                            TableSetColumnIndex(0);
                            if (ev.seen > 0) Text("%s (%u)", ev.type.c_str(), ev.seen);
                            else if (!ev.snEnabled) TextDisabled("%s", ev.type.c_str());
                            else Text("%s", ev.type.c_str());

                            TableSetColumnIndex(1);
                            if (!ev.snEnabled) TextDisabled("%s (off in SN)", ev.displayName.c_str());
                            else Text("%s", ev.displayName.c_str());

                            TableSetColumnIndex(2);
                            TextDisabled("%s", ev.category.c_str());

                            TableSetColumnIndex(3);
                            const std::string cid = std::format("##snEv_{}_{}", ev.type, tab.key);
                            bool rowChanged = false;
                            if (Checkbox(cid.c_str(), &on)) {
                                rowChanged = true;
                            }
                            Tip(tab.desc);

                            TableSetColumnIndex(4);
                            {
                                Dep cdDep(!on);
                                SetNextItemWidth(145.0f);
                                const std::string sid = std::format("##snCd_{}_{}", ev.type, tab.key);
                                if (SliderInt(sid.c_str(), &cd, 0, 600, "%ds")) {
                                    rowChanged = true;
                                }
                                Tip("Cooldown in seconds before this NPC can trigger this action on this event again (0s = no cooldown).");
                            }

                            if (rowChanged) {
                                if (on) row[tab.key] = json{ { "on", true }, { "cd", cd } };
                                else row.erase(tab.key);
                                bool anyLeft = false;
                                for (const auto& t2 : kActTabs) if (isActOn(row, t2.key)) { anyLeft = true; break; }
                                if (anyLeft) actions[ev.type] = row;
                                else actions.erase(ev.type);
                                dirty = true;
                            }
                        }
                        EndTable();
                    }
                    EndTabItem();
                }
            }
            EndTabBar();
            if (dirty) Save("snEventActions", actions);
        }
    }

    void __stdcall PageWorld()
    {
        Page page("##wcPage");
        const auto v = Config::Values();
        WorldSwitch(v);
        Spacing();
        g_pageOff = !v.value("worldChat", true);
        TabRow("##wcTabs",
            { { "Activity", TabActivity }, { "Writing", TabWriting }, { "Network", TabNetwork }, { "Decisions", TabDecisions }, { "People", TabPeople },
                { "Roster", TabRoster, false }, { "Parties", TabParties }, { "Work", TabWork }, { "Quests", TabGames }, { "Achievements", TabDeeds }, { "SkyrimNet", TabSkyrimNet }, { "SN Events", TabSnEvents, false }, { "Advanced", TabWorldAdvanced } },
            v);
    }

    void TabCapture(const json& v)
    {
        Section("Post-capture review & edit studio");
        Toggle(v, "mediaEditor", "Open review & edit studio after capture",
            "After you take a selfie, photo, snip, short, or pick a meme from the chat input bar, pop up a preview and editor window (crop, rotate/flip, Skyrim filters, lighting, meme captions, stickers, or short trim & effects) before accepting.");
        Section("Where each capture goes");
        Note("Choose whether media created from the chat input bar goes straight into chat, uploads directly to SkyBook (or SkyTube for shorts), or asks each time. When set to Ask, the review window shows Chat and Upload buttons; otherwise it shows only Accept.");
        const std::initializer_list<std::pair<const char*, const char*>> skybookOpts = {
            { "chat", "Always in chat" },
            { "upload", "Always upload to SkyBook" },
            { "ask", "Ask" }
        };
        const std::initializer_list<std::pair<const char*, const char*>> skytubeOpts = {
            { "chat", "Always in chat" },
            { "upload", "Always upload to SkyTube" },
            { "ask", "Ask" }
        };
        Choice(v, "mediaDestSelfie", "Selfie", skybookOpts,
            "Always in chat: inserts the selfie into your chat input bar. Always upload to SkyBook: publishes directly to your SkyBook gallery and wall. Ask: shows Chat and Upload buttons.");
        Choice(v, "mediaDestPhoto", "Photo", skybookOpts,
            "Always in chat: inserts the quick photo into your chat input bar. Always upload to SkyBook: publishes directly to your SkyBook gallery and wall. Ask: shows Chat and Upload buttons.");
        Choice(v, "mediaDestSnip", "Snip", skybookOpts,
            "Always in chat: inserts the snipped screenshot into your chat input bar. Always upload to SkyBook: publishes directly to your SkyBook gallery and wall. Ask: shows Chat and Upload buttons.");
        Choice(v, "mediaDestShort", "Short (SkyTube)", skytubeOpts,
            "Always in chat: attaches your filmed short to chat. Always upload to SkyTube: publishes directly to SkyTube without adding it to the chat bar. Ask: shows Chat and Upload buttons.");
        Choice(v, "mediaDestMeme", "Meme", skybookOpts,
            "Always in chat: posts or attaches memes in chat. Always upload to SkyBook: publishes directly to your SkyBook gallery and wall. Ask: shows Chat and Upload buttons.");
        Choice(v, "mediaDestUpload", "Uploaded / pasted image", skybookOpts,
            "Always in chat: inserts images shared or pasted from your PC into chat. Always upload to SkyBook: publishes directly to your SkyBook gallery and wall. Ask: shows Chat and Upload buttons.");
    }

    void __stdcall PagePictures()
    {
        Page page("##picPage");
        const auto v = Config::Values();
        NeedsWorld(v);
        TabRow("##picTabs",
            { { "Your captures", TabCapture }, { "Meme pictures", TabMemes }, { "Eye pictures", TabEyes }, { "Portraits", TabPortraits }, { "Camera", TabCamera }, { "Neural rendering", TabNeural },
                { "Each NPC's pictures", TabPictureList, false } },
            v);
    }

    void __stdcall PageSelfies()
    {
        Page page("##sfPage");
        const auto v = Config::Values();
        NeedsWorld(v);
        TabRow("##sfTabs",
            { { "Selfie studio", TabSelfieStudio, false }, { "Phone use", TabSandbox }, { "Sessions", TabSessions }, { "Subjects", TabSubjects }, { "Poses", TabPoses }, { "The device", TabDevice }, { "Shorts", TabShorts },
                { "Each NPC's selfies", TabSelfieList, false } },
            v);
    }

    // 2.6.6: settings profiles
    std::string LabelOf(const std::string& a_key)
    {
        static const std::map<std::string, const char*> kNames{ { "snSmart", "Only what the talk needs" }, { "snSmartBack", "Look back over (posts)" }, { "wcRecall", "NPCs recall the world chat in a talk" },
            { "wcRecallOwn", "Their own posts" }, { "wcRecallChannel", "The channel's latest" }, { "wcPageInTalks", "NPCs know their own SkyBook page" }, { "wcTiesInTalks", "Who knows whom in talks" },
            { "wcAware", "Everyone knows the network exists" }, { "wcLore", "The lore of the network" }, { "wcPromptLines", "Lines of chat a turn reads" }, { "wcPromptRoster", "People named in a prompt" },
            { "wcTalkChance", "Posts come up in talk" }, { "snEvents", "What people do goes in SkyrimNet's history" }, { "snEventsPosts", "Events: posts and whispers" }, { "snEventsDevice", "Events: using the device" },
            { "snEventsPictures", "Events: selfies and photos" }, { "snEventsShorts", "Events: shorts" }, { "snEventsFriends", "Events: SkyBook friends" }, { "snEventsInterrupted", "Events: interrupted" },
            { "snEventsPutAway", "Events: put away by choice" }, { "snEventsCurses", "Events: curses" } };
        if (const auto it = kNames.find(a_key); it != kNames.end()) return it->second;
        const auto it = g_labels.find(a_key);
        return it != g_labels.end() ? it->second : a_key;
    }
    void __stdcall PageProfiles()
    {
        Page page("##prPage");
        static std::string chosen, said;
        static char name[64] = {}, rename[64] = {};
        static bool sure = false;
        static json all;
        static std::chrono::steady_clock::time_point looked{};
        const auto now = std::chrono::steady_clock::now();
        if (all.is_null() || now - looked > 400ms) all = Profiles::List(), looked = now;
        const auto again = [&] { all = Profiles::List(), sure = false; };
        const auto used = all.value("now", std::string{});
        if (chosen.empty()) chosen = used.empty() ? all["list"][0].value("name", std::string{}) : used;
        const json* p = nullptr;
        for (const auto& x : all["list"]) if (x.value("name", std::string{}) == chosen) p = &x;
        if (!p) p = &all["list"][0], chosen = p->value("name", std::string{});
        Section("Settings profiles");
        Note(used.empty() ? "In use: your own settings (no profile fits them as they are)." : "In use: " + used + ".");
        {
            const auto row = RowName("Profile");
            if (BeginCombo("##prName", chosen.c_str())) {
                for (const auto& x : all["list"]) {
                    const auto n = x.value("name", std::string{});
                    if (Selectable((n + (x.value("own", false) ? "" : "  *") + "##pr" + n).c_str(), n == chosen)) chosen = n, sure = false, said.clear(), rename[0] = 0;
                }
                EndCombo();
            }
            RowEnd(row, "Profile", "A star marks the ready made ones. They change only how much of Oculory goes into prompts. Your own hold every setting but your keys, places on the screen and names you typed in.");
        }
        // (a combo choice shows from the next frame on)
        const auto note = p->value("note", std::string{});
        if (!note.empty()) TextWrapped("%s", note.c_str());
        const auto& what = (*p)["changes"];
        if (what.empty()) TextWrapped("%s", "Your settings are just as this one has them.");
        else {
            TextWrapped("%s", std::format("Using it changes {} setting{}:", what.size(), what.size() == 1 ? "" : "s").c_str());
            std::size_t n = 0;
            for (const auto& c : what) {
                if (++n > 24) break;
                BulletText("%s", std::format("{}: {} -> {}", LabelOf(c[0].get<std::string>()), c[1].get<std::string>(), c[2].get<std::string>()).c_str());
            }
            if (what.size() > 24) BulletText("%s", std::format("and {} more", what.size() - 24).c_str());
        }
        if (Button("Use this profile") && !what.empty()) {
            Profiles::Apply(chosen);
            said = "Used: " + chosen + ".";
            again();
        }
        if (all.value("undo", false)) {
            SameLine();
            if (Button("Undo the last one")) Profiles::Undo(), said = "Your settings are as they were before.", again();
        }
        if (!said.empty()) Note(said);
        if (p->value("own", false)) {
            Section("This profile");
            if (Button("Save the settings as they are into it")) Profiles::Update(chosen), said = "Saved into " + chosen + ".", again();
            const auto row = RowName("New name");
            SetNextItemWidth(std::max(80.0f, GetContentRegionAvail().x - 90.0f));
            InputText("##prRename", rename, sizeof(rename));
            SameLine();
            if (Button("Rename##pr") && rename[0]) {
                if (const auto to = Profiles::Rename(chosen, rename); !to.empty()) chosen = to, rename[0] = 0;
                again();
            }
            RowEnd(row, "New name", "Another name for this profile.");
            if (Button(sure ? "Click again to delete it" : "Delete this profile")) {
                if (std::exchange(sure, true)) Profiles::Remove(chosen), said = "Deleted: " + chosen + ".", chosen.clear(), again();
            }
        }
        Section("A new one");
        {
            const auto row = RowName("Name");
            SetNextItemWidth(std::max(80.0f, GetContentRegionAvail().x - 70.0f));
            InputText("##prNew", name, sizeof(name));
            SameLine();
            if (Button("Save##prNew") && name[0]) {
                if (const auto n = Profiles::Keep(name); !n.empty()) chosen = n, said = "Saved: " + n + ".", name[0] = 0;
                again();
            }
            RowEnd(row, "Name", "Keeps all your settings as they are now under this name, to come back to them later. The file is Data/SKSE/Plugins/Oculory_Profiles.json.");
        }
    }

    void __stdcall PageStanding()
    {
        Page page("##stPage");
        const auto v = Config::Values();
        NeedsWorld(v);
        TabRow("##stTabs", { { "Flare", TabFlare }, { "Your panel", TabPanel }, { "Tiers and renown", TabTiers, false } }, v);
    }

    // ---- 2.10.1: Supported Plugins & Integrations main tab ---------------------------------------------------------
    enum class PlugLight
    {
        Off = 0,     // not installed / not detected
        Standby = 1, // detected, but feature disabled in settings or waiting for save/runtime
        Active = 2,  // detected and actively in use
    };

    struct PlugFeature
    {
        std::string name;
        PlugLight light = PlugLight::Off;
        std::string status;
        std::string detail;
    };

    struct PlugEntry
    {
        std::string id;
        std::string name;
        std::string role;
        PlugLight light = PlugLight::Off;
        std::string summary;
        std::vector<PlugFeature> features;
    };

    void DrawGlowLight(PlugLight a_light, float a_radius = 5.2f)
    {
        const float h = GetTextLineHeight();
        const float boxW = a_radius * 3.4f;
        const auto p = GetCursorScreenPos();
        Dummy(ImVec2(boxW, h));
        if (auto* dl = GetWindowDrawList()) {
            const ImVec2 c(p.x + boxW * 0.5f, p.y + h * 0.52f);
            if (a_light == PlugLight::Active) {
                ImDrawListManager::AddCircleFilled(dl, c, a_radius * 2.05f, IM_COL32(36, 235, 118, 28), 24);
                ImDrawListManager::AddCircleFilled(dl, c, a_radius * 1.48f, IM_COL32(42, 245, 128, 72), 24);
                ImDrawListManager::AddCircleFilled(dl, c, a_radius, IM_COL32(58, 250, 136, 255), 24);
                ImDrawListManager::AddCircleFilled(dl, ImVec2(c.x - a_radius * 0.28f, c.y - a_radius * 0.28f), a_radius * 0.34f, IM_COL32(225, 255, 238, 235), 12);
                ImDrawListManager::AddCircle(dl, c, a_radius + 0.5f, IM_COL32(160, 255, 198, 175), 24, 1.0f);
            } else if (a_light == PlugLight::Standby) {
                ImDrawListManager::AddCircleFilled(dl, c, a_radius * 1.90f, IM_COL32(255, 188, 52, 26), 24);
                ImDrawListManager::AddCircleFilled(dl, c, a_radius * 1.38f, IM_COL32(255, 192, 62, 68), 24);
                ImDrawListManager::AddCircleFilled(dl, c, a_radius, IM_COL32(255, 198, 70, 255), 24);
                ImDrawListManager::AddCircleFilled(dl, ImVec2(c.x - a_radius * 0.25f, c.y - a_radius * 0.25f), a_radius * 0.32f, IM_COL32(255, 245, 210, 220), 12);
                ImDrawListManager::AddCircle(dl, c, a_radius + 0.5f, IM_COL32(255, 222, 140, 165), 24, 1.0f);
            } else {
                ImDrawListManager::AddCircleFilled(dl, c, a_radius * 0.92f, IM_COL32(72, 78, 88, 190), 20);
                ImDrawListManager::AddCircle(dl, c, a_radius * 0.96f, IM_COL32(118, 126, 138, 150), 20, 1.1f);
            }
        }
    }

    ImVec4 LightColor(PlugLight a_light)
    {
        if (a_light == PlugLight::Active) return ImVec4(0.32f, 0.96f, 0.56f, 1.0f);
        if (a_light == PlugLight::Standby) return ImVec4(1.00f, 0.78f, 0.32f, 1.0f);
        return ImVec4(0.56f, 0.60f, 0.66f, 1.0f);
    }

    std::filesystem::path MenuDataDir()
    {
        wchar_t buf[MAX_PATH]{};
        const DWORD n = ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(std::wstring(buf, n)).parent_path() / L"Data";
    }

    bool HasModEsp(const char* a_name)
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        return dh && dh->LookupModByName(a_name) != nullptr;
    }

    bool HasDll(const wchar_t* a_dll)
    {
        return ::GetModuleHandleW(a_dll) != nullptr;
    }

    std::vector<PlugEntry> CollectSupportedPlugins(const json& v)
    {
        std::vector<PlugEntry> out;
        const auto dataDir = MenuDataDir();
        std::error_code ec;

        // 1. SkyrimNet (top of page!)
        {
            const bool snAvail = SkyNet::Available();
            const bool snDll = HasDll(L"SkyrimNet.dll");
            const int apiVer = (snAvail && PublicGetVersion) ? PublicGetVersion() : 0;
            const bool memReady = snAvail && PublicIsMemorySystemReady && PublicIsMemorySystemReady();
            const bool hasPrompt = snAvail && PublicSendCustomPromptToLLM && apiVer >= 8;
            const bool hasDecision = snAvail && PublicSendCustomDecisionToLLM && apiVer >= 12;
            const bool hasEvents = snAvail && PublicRegisterEventCallback && PublicGetRecentEvents;
            const bool hasMemory = snAvail && PublicAddMemory && PublicGetMemoriesForActor && PublicAddWorldKnowledge;
            const bool hasDecor = snAvail && PublicRegisterDecorator;
            const bool hasActionsV2 = snAvail && (PublicRegisterNativeActionHandler || PublicRegisterCPPAction);
            const auto promptDir = dataDir / L"SKSE" / L"Plugins" / L"SkyrimNet" / L"external" / L"community.oculory" / L"prompts";
            int promptCount = 0;
            if (std::filesystem::exists(promptDir, ec)) {
                for (const auto& e : std::filesystem::directory_iterator(promptDir, ec)) {
                    if (e.is_regular_file() && e.path().extension() == L".prompt") ++promptCount;
                }
            }
            const bool snEventsOn = v.value("snEvents", true);
            const bool wcMusicOn = v.value("wcMusic", true);

            PlugEntry e;
            e.id = "skyrimnet";
            e.name = "SkyrimNet";
            e.role = "Required · Core AI & LLM Engine";
            e.light = snAvail ? PlugLight::Active : (snDll ? PlugLight::Standby : PlugLight::Off);
            e.summary = snAvail
                ? std::format("Connected (Public API v{} · {} prompt templates)", apiVer, promptCount)
                : (snDll ? "SkyrimNet.dll loaded, waiting for API handshake" : "Not detected (SkyrimNet.dll)");
            e.features = {
                { "Public API & Memory Database", memReady ? PlugLight::Active : (snAvail ? PlugLight::Standby : PlugLight::Off),
                  memReady ? "Active" : (snAvail ? "Waiting for save" : "Not found"),
                  snAvail ? std::format("SkyrimNet API v{} ({})", apiVer, memReady ? "memory DB ready" : "load a save to activate memory DB") : "Requires SkyrimNet.dll" },
                { "Custom LLM Prompts (v8+)", hasPrompt ? PlugLight::Active : PlugLight::Off,
                  hasPrompt ? "Active" : "Unavailable",
                  "Powers World chat, SkyBook posts, Resolution Center rulings, quests, cover letters, interviews & SkyTube Music" },
                { "Decision Model (v12+)", hasDecision ? PlugLight::Active : (snAvail ? PlugLight::Standby : PlugLight::Off),
                  hasDecision ? "Active" : (snAvail ? "Fallback mode" : "Unavailable"),
                  "Powers NPC join/reply/refusal choices, ShowPhone consent, and job/case decisions" },
                { "Event Feed & Dialogue Listeners", hasEvents ? PlugLight::Active : PlugLight::Off,
                  hasEvents ? "Active" : "Unavailable",
                  "Subscribes to live dialogue, combat, crime, death, quest & SN Event triggers" },
                { "Oculory History -> SkyrimNet Events", (snAvail && snEventsOn) ? PlugLight::Active : (snAvail ? PlugLight::Standby : PlugLight::Off),
                  (snAvail && snEventsOn) ? "Active" : (snAvail ? "Disabled in settings" : "Unavailable"),
                  "Writes World chat posts, whispers, pictures, shorts, friends, meetings & verdicts into SkyrimNet history (snEvents)" },
                { "Memories, World Knowledge & Decorators", (hasMemory && hasDecor) ? PlugLight::Active : (snAvail ? PlugLight::Standby : PlugLight::Off),
                  (hasMemory && hasDecor) ? "Active" : "Unavailable",
                  "Injects Oculory channel recall, SkyBook profile awareness & relationships into NPC conversations" },
                { "Actions v2 & Native Handlers", hasActionsV2 ? PlugLight::Active : PlugLight::Off,
                  hasActionsV2 ? "Active" : "Unavailable",
                  std::format("Oculory.ShowPhone, Oculory.AskToShowPhone, spell teaching & {} deployed prompt files{}", promptCount, wcMusicOn ? " (incl. Bard Music)" : "") },
            };
            out.push_back(std::move(e));
        }

        // 2. UI Host (Magelight UI / PrismaUI)
        {
            const bool hasMagelight = HasDll(L"MagelightUI.dll") || std::filesystem::exists(dataDir / L"Magelight" / L"Oculory" / L"index.html", ec);
            const bool hasPrisma = HasDll(L"PrismaUI.dll") || std::filesystem::exists(dataDir / L"PrismaUI" / L"views" / L"Oculory" / L"index.html", ec);
            const bool usePrisma = Hosts::UsePrisma();
            const bool hostUp = Hosts::Get() != nullptr;
            const bool feedOk = Hosts::Ready("feed");
            const bool inputOk = Hosts::Ready("input");
            const bool browserOk = Hosts::Ready("browser");

            PlugEntry e;
            e.id = "uihost";
            e.name = "UI Host (Magelight UI / PrismaUI)";
            e.role = "Required · Chatbox & Oculory Browser";
            e.light = (hostUp && (feedOk || browserOk)) ? PlugLight::Active : ((hasMagelight || hasPrisma) ? PlugLight::Standby : PlugLight::Off);
            e.summary = hostUp
                ? std::format("Using {} (Feed: {}, Browser: {})", usePrisma ? "PrismaUI" : "Magelight UI", feedOk ? "ready" : "loading", browserOk ? "ready" : "loading")
                : "No active UI host detected";
            e.features = {
                { "Magelight UI", (!usePrisma && hostUp) ? PlugLight::Active : (hasMagelight ? PlugLight::Standby : PlugLight::Off),
                  (!usePrisma && hostUp) ? "Active host" : (hasMagelight ? "Installed (unused)" : "Not installed"),
                  "Recommended webview host for Oculory Chatbox & Browser (Data/Magelight/Oculory)" },
                { "PrismaUI", (usePrisma && hostUp) ? PlugLight::Active : (hasPrisma ? PlugLight::Standby : PlugLight::Off),
                  (usePrisma && hostUp) ? "Active host" : (hasPrisma ? "Installed (unused)" : "Not installed"),
                  "Alternative webview host (Data/PrismaUI/views/Oculory)" },
                { "Chatbox Feed & Input Views", (feedOk && inputOk) ? PlugLight::Active : (hostUp ? PlugLight::Standby : PlugLight::Off),
                  (feedOk && inputOk) ? "Active" : (feedOk ? "Feed ready" : "Waiting"),
                  "Renders World/Trade/LFM/Recruit/Party/Faction/Whisper/FMR chatbox & smooth scroll" },
                { "Oculory Browser View", browserOk ? PlugLight::Active : (hostUp ? PlugLight::Standby : PlugLight::Off),
                  browserOk ? "Active" : "Waiting",
                  "Renders Skyrim.net, SkyBook, SkyTube Shorts & Music, Flare Market, Storefronts, Jobs & Resolution Center" },
            };
            out.push_back(std::move(e));
        }

        // 3. Phantasm
        {
            const bool dll = HasDll(L"Phantasm.dll");
            const bool avail = Pictures::Available();
            const auto pVer = Pictures::PhantasmVersion();
            const bool avatarsOn = v.value("wcAvatars", true);
            const bool picsOn = v.value("wcPictures", true);
            const bool posesOn = v.value("wcPhantasmPoses", true);
            const bool shortsAvail = Shorts::Available();
            const bool shortsOn = v.value("wcShorts", true);

            PlugEntry e;
            e.id = "phantasm";
            e.name = "Phantasm";
            e.role = "Recommended · Portraits, Memes & SkyTube Shorts";
            e.light = avail ? PlugLight::Active : (dll ? PlugLight::Standby : PlugLight::Off);
            e.summary = avail
                ? std::format("Active (API v{} · {})", pVer, Pictures::Status())
                : (dll ? "Phantasm.dll loaded (check version / status)" : "Not detected (Phantasm.dll)");
            e.features = {
                { "Phantasm Studio API", avail ? PlugLight::Active : (dll ? PlugLight::Standby : PlugLight::Off),
                  avail ? std::format("Active (v{})", pVer) : (dll ? "Loaded" : "Not found"),
                  "Off-screen character, pose & item studio renderer" },
                { "NPC & Player Portraits", (avail && avatarsOn) ? PlugLight::Active : (avail ? PlugLight::Standby : PlugLight::Off),
                  (avail && avatarsOn) ? "Active" : (avail ? "Disabled in settings" : "Unavailable"),
                  "Generates avatars for Chatbox, SkyBook profiles & SkyTube Music vinyl covers (wcAvatars)" },
                { "Meme Pictures & Item Previews", (avail && picsOn) ? PlugLight::Active : (avail ? PlugLight::Standby : PlugLight::Off),
                  (avail && picsOn) ? "Active" : (avail ? "Disabled in settings" : "Unavailable"),
                  "Renders NPC meme shoots, crafted items & Storefront/Trade item thumbnails (wcPictures)" },
                { "Pose-Pack Cutouts", (avail && posesOn) ? PlugLight::Active : (avail ? PlugLight::Standby : PlugLight::Off),
                  (avail && posesOn) ? "Active" : (avail ? "Disabled in settings" : "Unavailable"),
                  "Transparent character cutouts for memes and album artwork (wcPhantasmPoses)" },
                { "SkyTube Shorts Recorder", shortsAvail ? PlugLight::Active : ((avail && !shortsOn) ? PlugLight::Standby : PlugLight::Off),
                  shortsAvail ? "Active" : ((avail && !shortsOn) ? "Disabled in settings" : "Unavailable"),
                  Shorts::Status() },
            };
            out.push_back(std::move(e));
        }

        // 4. SeverActions
        {
            const bool hasEsp = HasModEsp("SeverActions.esp");
            const bool hasNative = HasDll(L"SeverActionsNative.dll");
            const bool entOn = v.value("ecEnterprises", true);
            const bool jobsBridgeOn = v.value("wcJobsSeverBridge", true);

            PlugEntry e;
            e.id = "severactions";
            e.name = "SeverActions";
            e.role = "Optional · Enterprises, Economy, Companions & Spell Teaching";
            e.light = (hasEsp || hasNative) ? PlugLight::Active : PlugLight::Off;
            e.summary = (hasEsp && hasNative)
                ? "Active (SeverActions.esp + SeverActionsNative.dll)"
                : hasEsp ? "Active (SeverActions.esp detected)"
                : hasNative ? "Active (SeverActionsNative.dll detected)"
                : "Not detected (SeverActions.esp / SeverActionsNative.dll)";
            e.features = {
                { "SeverActions.esp", hasEsp ? PlugLight::Active : PlugLight::Off,
                  hasEsp ? "Loaded" : "Not found",
                  "Provides Enterprises, job arrangements, companion tag-along state & spell-teaching actions" },
                { "SeverActionsNative.dll", hasNative ? PlugLight::Active : PlugLight::Off,
                  hasNative ? "Loaded" : "Not found",
                  "Native enterprise/economy & cash-book bridge" },
                { "Enterprises & Jobs Bridge", (hasEsp && entOn && jobsBridgeOn) ? PlugLight::Active : ((hasEsp || hasNative) ? PlugLight::Standby : PlugLight::Off),
                  (hasEsp && entOn && jobsBridgeOn) ? "Active" : ((hasEsp || hasNative) ? "Disabled in settings" : "Unavailable"),
                  "Syncs player/NPC businesses, staff rosters, vacancies & Commissions into Oculory Jobs & SkyBook (ecEnterprises / wcJobsSeverBridge)" },
                { "Party & Companion Tag-Along", hasEsp ? PlugLight::Active : PlugLight::Off,
                  hasEsp ? "Active" : "Unavailable",
                  "Recognizes SeverActions companions in Oculory Party chat & group events" },
                { "Spell Teaching -> Julianos Quests", hasEsp ? PlugLight::Active : PlugLight::Off,
                  hasEsp ? "Active" : "Unavailable",
                  "Tracks spells taught via SeverActions/SkyrimNet toward daily/weekly Julianos quests" },
            };
            out.push_back(std::move(e));
        }

        // 5. OGaze
        {
            const bool dll = HasDll(L"OGaze.dll");
            const bool api = OGazeLink::Available();
            const bool gazeOn = v.value("wcEyeGaze", true);

            PlugEntry e;
            e.id = "ogaze";
            e.name = "OGaze";
            e.role = "Optional · Eye-First Gaze & Pre-Physics Arm Coordination";
            e.light = api ? PlugLight::Active : (dll ? PlugLight::Standby : PlugLight::Off);
            e.summary = api
                ? "Connected (OGaze SKSE Messaging API v2)"
                : (dll ? "OGaze.dll loaded (API v2 handshake not received)" : "Not detected (OGaze.dll)");
            e.features = {
                { "OGaze Messaging API v2", api ? PlugLight::Active : (dll ? PlugLight::Standby : PlugLight::Off),
                  api ? "Active" : (dll ? "Outdated / waiting" : "Not found"),
                  "Direct zero-dependency SKSE messaging bridge (OGaze 3.5.2+)" },
                { "Pre-Physics Frame Callback", api ? PlugLight::Active : PlugLight::Off,
                  api ? "Active" : "Unavailable",
                  "Locks held phone arms & eyes in Main::Update before Faster HDT-SMP steps cloth/hair physics" },
                { "Held-Hand Shoulder Coordination", api ? PlugLight::Active : PlugLight::Off,
                  api ? "Active" : "Unavailable",
                  "Reports held left/right phone hands (SetHandHeld) so OGaze suppresses shoulder twist" },
                { "Phone Eye-First Gaze", (api && gazeOn) ? PlugLight::Active : (gazeOn ? PlugLight::Standby : PlugLight::Off),
                  (api && gazeOn) ? "Active (OGaze synced)" : (gazeOn ? "Standalone native gaze" : "Disabled in settings"),
                  "Coordinates eye-first looking at the phone screen, selfie lens & ShowPhone (wcEyeGaze)" },
            };
            out.push_back(std::move(e));
        }

        // 6. Faster HDT-SMP
        {
            const bool smp = HasDll(L"hdtsmp64.dll");
            PlugEntry e;
            e.id = "hdtsmp";
            e.name = "Faster HDT-SMP";
            e.role = "Visual / Physics · Cloth & Hair Stability";
            e.light = smp ? PlugLight::Active : PlugLight::Off;
            e.summary = smp ? "Detected (hdtsmp64.dll) · SMP shake protection active" : "Not detected (hdtsmp64.dll)";
            e.features = {
                { "HDT-SMP Physics Runtime", smp ? PlugLight::Active : PlugLight::Off,
                  smp ? "Active" : "Not found",
                  "Detected automatically for sleeve, cloak, and hair physics coordination" },
                { "Hair & Sleeve Shake Guard", smp ? PlugLight::Active : PlugLight::Off,
                  smp ? "Active" : "Standby",
                  "Skips CarryBelow teleportation on SMP hair/cloth bone chains and preserves previousWorld motion vectors" },
            };
            out.push_back(std::move(e));
        }

        // 7. RaceMenu / SKEE & OBody NG
        {
            const bool skee = HasDll(L"skee64.dll");
            const bool obody = HasDll(L"OBody.dll");
            PlugEntry e;
            e.id = "body";
            e.name = "RaceMenu (SKEE) & OBody NG";
            e.role = "Visual / Skeleton · Per-NPC Body & Hand Calibration";
            e.light = (skee || obody) ? PlugLight::Active : PlugLight::Standby;
            e.summary = (skee && obody)
                ? "Detected (skee64.dll + OBody.dll) · Auto hand & 3BA bust calibration active"
                : skee ? "Detected (skee64.dll) · Auto hand & body calibration active"
                : obody ? "Detected (OBody.dll) · 3BA bust & hand calibration active"
                : "Vanilla / native skeleton calibration active";
            e.features = {
                { "RaceMenu / SKEE (skee64.dll)", skee ? PlugLight::Active : PlugLight::Off,
                  skee ? "Detected" : "Not found",
                  "Supports per-NPC scale & body morph compatibility during phone poses" },
                { "OBody NG (OBody.dll)", obody ? PlugLight::Active : PlugLight::Off,
                  obody ? "Detected" : "Not found",
                  "Compensates holding/tapping clearance for varied 3BA bust presets" },
                { "Self-Calibrating Hand & Glove IK", PlugLight::Active,
                  "Always active",
                  "Measures each NPC's live hand scale, palm/finger lengths & worn gauntlets automatically (MeasureHand)" },
            };
            out.push_back(std::move(e));
        }

        // 8. Neural Rendering (OculoryNR / DLSS 5), Upscaler & Community Shaders
        {
            const bool nrDll = HasDll(L"OculoryNR.dll") || std::filesystem::exists(dataDir / L"SKSE" / L"Plugins" / L"OculoryNR.dll", ec);
            const bool nrOn = v.value("nrEnabled", false);
            const auto nrStat = Neural::Status();
            const bool nrRunning = nrOn && (nrStat.find("Running") != std::string::npos || nrStat.find("Ready") != std::string::npos || nrStat.find("active") != std::string::npos);
            const bool upscaler = HasDll(L"SkyrimUpscaler.dll");
            const bool cs = HasDll(L"CommunityShaders.dll");
            const bool crispScroll = v.value("wcLiveScrollStyle", std::string("crisp")) == "crisp";

            PlugEntry e;
            e.id = "graphics";
            e.name = "DLSS 5 Neural Rendering, Upscaler & Community Shaders";
            e.role = "Visual / Graphics · Picture NR & Live Screen Clarity";
            e.light = (nrRunning || upscaler || cs) ? PlugLight::Active : (nrDll ? PlugLight::Standby : PlugLight::Off);
            e.summary = std::format("OculoryNR: {} · Upscaler: {} · Community Shaders: {}",
                nrRunning ? "Active" : (nrDll ? (nrOn ? "Starting/Check" : "Installed (Off)") : "Missing"),
                upscaler ? "Detected" : "No",
                cs ? "Detected" : "No");
            e.features = {
                { "OculoryNR.dll (Photo DLSS NR)", nrRunning ? PlugLight::Active : (nrDll ? PlugLight::Standby : PlugLight::Off),
                  nrRunning ? "Active" : (nrDll ? (nrOn ? "Standby" : "Off in settings") : "Not found"),
                  nrStat },
                { "Skyrim Upscaler / DLSS 5 (SkyrimUpscaler.dll)", upscaler ? PlugLight::Active : PlugLight::Off,
                  upscaler ? "Detected" : "Not found",
                  crispScroll ? "OnceAFrame capture sync + Crisp NR/FG live phone scroll enabled" : "OnceAFrame capture sync active (scroll style: Smooth)" },
                { "Community Shaders (CommunityShaders.dll)", cs ? PlugLight::Active : PlugLight::Off,
                  cs ? "Detected" : "Not found",
                  "Enables Community Shaders-safe hidden camera lighting & capture timing" },
            };
            out.push_back(std::move(e));
        }

        // 9. ReShade Add-on
        {
            const auto rsStat = Reshade::Status();
            const bool rsReady = rsStat.find("ready") != std::string::npos;
            const bool rsFound = rsStat.find("not found") == std::string::npos;
            const auto rsMode = v.value("wcReshadeMode", std::string("dof"));

            PlugEntry e;
            e.id = "reshade";
            e.name = "ReShade (Add-on API)";
            e.role = "Optional · Automatic DoF Pause During Captures";
            e.light = (rsReady && rsMode != "off") ? PlugLight::Active : (rsFound ? PlugLight::Standby : PlugLight::Off);
            e.summary = rsStat;
            e.features = {
                { "ReShade Add-on Runtime", (rsReady && rsMode != "off") ? PlugLight::Active : (rsFound ? PlugLight::Standby : PlugLight::Off),
                  (rsReady && rsMode != "off") ? "Active (" + rsMode + ")" : (rsFound ? "Standby" : "Not found"),
                  "Temporarily pauses Depth-of-Field / Bokeh techniques during NPC/player camera snaps (wcReshadeMode)" },
            };
            out.push_back(std::move(e));
        }

        // 10. Open Animation Replacer (OAR)
        {
            const bool oar = HasDll(L"OpenAnimationReplacer.dll");
            PlugEntry e;
            e.id = "oar";
            e.name = "Open Animation Replacer (OAR)";
            e.role = "Optional · Animation Compatibility & Pose Probe";
            e.light = oar ? PlugLight::Active : PlugLight::Off;
            e.summary = oar ? "Detected (OpenAnimationReplacer.dll)" : "Not detected (OpenAnimationReplacer.dll)";
            e.features = {
                { "OAR Animation Detection", oar ? PlugLight::Active : PlugLight::Off,
                  oar ? "Active" : "Not found",
                  "Posture safety & active clip reporting in Oculory_pose_probe.log for custom sitting/idle animations" },
            };
            out.push_back(std::move(e));
        }

        // 11. IntelEngine
        {
            const bool ie = HasModEsp("IntelEngine.esp");
            PlugEntry e;
            e.id = "intelengine";
            e.name = "IntelEngine";
            e.role = "Optional · Scheduled NPC Meetings Bridge";
            e.light = ie ? PlugLight::Active : PlugLight::Off;
            e.summary = ie ? "Detected (IntelEngine.esp) · Meeting requests bridged" : "Not detected (using native Oculory Meetings)";
            e.features = {
                { "IntelEngine Schedule Bridge", ie ? PlugLight::Active : PlugLight::Off,
                  ie ? "Active" : "Native fallback",
                  "Forwards scheduled SkyBook/Whisper meetings to IntelEngine_Schedule.RequestPlayerMeeting" },
            };
            out.push_back(std::move(e));
        }

        // 12. Fertility Mode Reloaded (FMR)
        {
            const bool fmr = FMR::Detected();
            PlugEntry e;
            e.id = "fmr";
            e.name = "Fertility Mode Reloaded";
            e.role = "Optional · Chatbox FMR Tracking Tab";
            e.light = fmr ? PlugLight::Active : PlugLight::Off;
            e.summary = fmr ? "Detected (Fertility Mode.esm)" : "Not detected (Fertility Mode.esm)";
            e.features = {
                { "FMR Papyrus Storage Reader", fmr ? PlugLight::Active : PlugLight::Off,
                  fmr ? "Active" : "Not found",
                  "Syncs tracked cycle & pregnancy statuses into the Chatbox FMR tab" },
            };
            out.push_back(std::move(e));
        }

        // 13. Ultimate Immersion Toggle (UIT)
        {
            const bool uit = Immersion::Detected();
            PlugEntry e;
            e.id = "uit";
            e.name = "Ultimate Immersion Toggle";
            e.role = "Optional · HUD Hide Synchronization";
            e.light = uit ? PlugLight::Active : PlugLight::Off;
            e.summary = uit ? "Detected (UltimateImmersionToggle.esp)" : "Not detected (UltimateImmersionToggle.esp)";
            e.features = {
                { "HUD Hide Mirror", uit ? PlugLight::Active : PlugLight::Off,
                  uit ? "Active" : "Not found",
                  "Hides and restores Oculory Chatbox automatically alongside UIT's hudHidden hotkey" },
            };
            out.push_back(std::move(e));
        }

        // 14. EnaPoser
        {
            const bool ena = HasModEsp("EnaPoser.esp");
            PlugEntry e;
            e.id = "enaposer";
            e.name = "EnaPoser";
            e.role = "Optional · Extra Selfie & Meme Poses";
            e.light = ena ? PlugLight::Active : PlugLight::Off;
            e.summary = ena ? "Detected (EnaPoser.esp)" : "Not detected (EnaPoser.esp)";
            e.features = {
                { "EnaPoser Pose Library", ena ? PlugLight::Active : PlugLight::Off,
                  ena ? "Active" : "Not found",
                  "Unlocks additional EnaPoser stances for Selfie Studio and NPC meme shoots" },
            };
            out.push_back(std::move(e));
        }

        // 15. SKSE Menu Framework
        {
            PlugEntry e;
            e.id = "smf";
            e.name = "SKSE Menu Framework";
            e.role = "Active · In-Game Settings Interface";
            e.light = PlugLight::Active;
            e.summary = "Active (rendering this Oculory configuration menu)";
            e.features = {
                { "Oculory Menu Integration", PlugLight::Active,
                  "Active",
                  std::format("Oculory v{} settings, profiles, live tools & this Supported Plugins dashboard", PLUGIN_VERSION) },
            };
            out.push_back(std::move(e));
        }

        return out;
    }

    void __stdcall PagePlugins()
    {
        Page page("##plugPage");
        const auto v = Config::Values();

        static std::vector<PlugEntry> cached;
        static std::chrono::steady_clock::time_point lastScan{};
        static bool onlyDetected = false;
        static int expandCmd = 0;   // 1 = expand all once, -1 = collapse all once

        const auto now = std::chrono::steady_clock::now();
        if (cached.empty() || now - lastScan > 2s) {
            cached = CollectSupportedPlugins(v);
            lastScan = now;
        }

        int plugDetected = 0, featActive = 0, featTotal = 0;
        for (const auto& p : cached) {
            if (p.light != PlugLight::Off) ++plugDetected;
            for (const auto& f : p.features) {
                ++featTotal;
                if (f.light == PlugLight::Active) ++featActive;
            }
        }

        Section("Supported Plugins & Active Integrations");
        TextColored(kGold, "Detected: %d / %zu supported plugins   |   Active modules: %d / %d",
            plugDetected, cached.size(), featActive, featTotal);

        // Glowing status legend + action buttons
        DrawGlowLight(PlugLight::Active, 4.6f); SameLine(0.0f, 3.0f); TextColored(LightColor(PlugLight::Active), "Active & in use");
        SameLine(0.0f, 16.0f);
        DrawGlowLight(PlugLight::Standby, 4.6f); SameLine(0.0f, 3.0f); TextColored(LightColor(PlugLight::Standby), "Detected / Standby");
        SameLine(0.0f, 16.0f);
        DrawGlowLight(PlugLight::Off, 4.6f); SameLine(0.0f, 3.0f); TextColored(LightColor(PlugLight::Off), "Not detected");

        SameLine(0.0f, 22.0f);
        if (SmallButton("Refresh##plugRef")) {
            cached = CollectSupportedPlugins(v);
            lastScan = now;
        }
        SameLine();
        if (SmallButton("Expand all##plugExp")) expandCmd = 1;
        SameLine();
        if (SmallButton("Collapse all##plugCol")) expandCmd = -1;
        SameLine();
        Checkbox("Only detected##plugOnly", &onlyDetected);

        Spacing();
        Separator();
        Spacing();

        for (const auto& p : cached) {
            if (onlyDetected && p.light == PlugLight::Off) continue;
            PushID(p.id.c_str());

            // Draw glowing LED beside the plugin header
            DrawGlowLight(p.light, 5.4f);
            SameLine(0.0f, 6.0f);

            const bool defaultOpen = (p.id == "skyrimnet" || p.id == "uihost" || p.id == "phantasm" || p.id == "severactions" || p.id == "ogaze" || p.light == PlugLight::Active);
            if (expandCmd != 0) SetNextItemOpen(expandCmd > 0, ImGuiCond_Always);
            const std::string hdr = std::format("{}   [{}]  -  {}###hdr_{}", p.name, p.role, p.summary, p.id);
            PushStyleColor(ImGuiCol_Text, p.light == PlugLight::Active ? ImVec4(0.94f, 0.99f, 0.95f, 1.0f) : (p.light == PlugLight::Standby ? ImVec4(1.0f, 0.94f, 0.80f, 1.0f) : ImVec4(0.68f, 0.71f, 0.76f, 1.0f)));
            const bool open = CollapsingHeader(hdr.c_str(), defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
            PopStyleColor();

            if (open) {
                Indent(14.0f);
                if (BeginTable(("##ptbl_" + p.id).c_str(), 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
                    TableSetupColumn("Module / Feature", ImGuiTableColumnFlags_WidthStretch, 1.15f);
                    TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 0.55f);
                    TableSetupColumn("Details", ImGuiTableColumnFlags_WidthStretch, 2.15f);
                    TableHeadersRow();
                    for (const auto& f : p.features) {
                        TableNextRow();
                        TableNextColumn();
                        DrawGlowLight(f.light, 4.4f);
                        SameLine(0.0f, 4.0f);
                        TextUnformatted(f.name.c_str());

                        TableNextColumn();
                        TextColored(LightColor(f.light), "%s", f.status.c_str());

                        TableNextColumn();
                        PushStyleColor(ImGuiCol_Text, ImVec4(0.76f, 0.79f, 0.84f, 1.0f));
                        TextWrapped("%s", f.detail.c_str());
                        PopStyleColor();
                    }
                    EndTable();
                }
                Unindent(14.0f);
                Spacing();
            }
            PopID();
        }
        expandCmd = 0;
    }


    bool __stdcall OnInput(RE::InputEvent* a_event)
    {
        if (!g_capturing.load() || !a_event || a_event->device != RE::INPUT_DEVICE::kKeyboard) {
            return false;
        }
        const auto* button = a_event->AsButtonEvent();
        if (!button || !button->IsDown()) {
            return false;
        }
        const auto code = button->GetIDCode();
        const int what = g_capturing.exchange(0);
        if (code != 1) {   // Escape cancels
            Config::Set(what == 2 ? "obKey" : "openKey", static_cast<int>(code));
        }
        return true;   // the key is not also used by the menu or the game
    }
}

namespace Menu
{
    std::string KeyName(std::uint32_t a_code) { return KeyLabel(a_code); }

    namespace
    {
        std::atomic_bool g_installed{ false };
    }

    bool WindowOpen() { return g_installed.load() && SKSEMenuFramework::IsAnyBlockingWindowOpened(); }
    bool Capturing() { return g_capturing.load() != 0; }
    void Follow(const std::string& a_key) { Hear(a_key); }

    void Register()
    {
        if (!SKSEMenuFramework::IsInstalled()) {
            logger::info("SKSE Menu Framework is not installed: no in-game settings menu (settings stay in Oculory_Settings.json)");
            return;
        }
        g_installed = true;
        SKSEMenuFramework::SetSection("Oculory");
        SKSEMenuFramework::AddSectionItem("Chatbox", PageChatbox);
        SKSEMenuFramework::AddSectionItem("Profiles", PageProfiles);   // 2.6.6
        SKSEMenuFramework::AddSectionItem("World chat", PageWorld);
        SKSEMenuFramework::AddSectionItem("Pictures", PagePictures);
        SKSEMenuFramework::AddSectionItem("Selfies and photos", PageSelfies);
        SKSEMenuFramework::AddSectionItem("Standing", PageStanding);
        SKSEMenuFramework::AddSectionItem("Plugins", PagePlugins);     // 2.10.1
        SKSEMenuFramework::AddInputEvent(OnInput);
        logger::info("Settings added to SKSE Menu Framework's menu (Oculory: Chatbox, Profiles, World chat, Pictures, Selfies and photos, Standing, Plugins)");
    }
}
