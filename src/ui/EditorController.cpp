#include "EditorController.h"
#include "../core/I18n.h"
#include "../core/ScriptTemplates.h"
#include "../core/SmartMetadata.h"
#include "../core/SqlGenerator.h"
#include "../platform/WinPlatform.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Input.h>
#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <unordered_set>

namespace flux {

namespace {

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

int ParseInt(const std::string& s, int def = 0) {
    if (s.empty()) return def;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    return (end == s.c_str()) ? def : static_cast<int>(v);
}

int64_t ParseI64(const std::string& s, int64_t def = 0) {
    if (s.empty()) return def;
    char* end = nullptr;
    long long v = std::strtoll(s.c_str(), &end, 10);
    return (end == s.c_str()) ? def : static_cast<int64_t>(v);
}

uint32_t ParseU32(const std::string& s, uint32_t def = 0) {
    if (s.empty()) return def;
    char* end = nullptr;
    unsigned long v = std::strtoul(s.c_str(), &end, 10);
    return (end == s.c_str()) ? def : static_cast<uint32_t>(v);
}

float ParseF32(const std::string& s, float def = 0.0f) {
    if (s.empty()) return def;
    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    return (end == s.c_str()) ? def : v;
}

std::string FormatFloat(float v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

Rml::Element* FindAncestorWithAttr(Rml::Element* el, const char* attr, Rml::String& out_val) {
    while (el) {
        if (el->HasAttribute(attr)) {
            out_val = el->GetAttribute<Rml::String>(attr, "");
            return el;
        }
        el = el->GetParentNode();
    }
    return nullptr;
}

void GetElementScreenRect(Rml::Element* el, int& out_x, int& out_y, int& out_bottom) {
    auto pos = el->GetAbsoluteOffset(Rml::BoxArea::Border);
    auto sz = el->GetBox().GetSize(Rml::BoxArea::Border);
    out_x = static_cast<int>(pos.x);
    out_y = static_cast<int>(pos.y);
    out_bottom = static_cast<int>(pos.y + sz.y);
}

} // namespace

struct EditorController::DomListener : public Rml::EventListener {
    EditorController* owner = nullptr;
    explicit DomListener(EditorController* o) : owner(o) {}
    void ProcessEvent(Rml::Event& ev) override {
        if (owner) owner->OnDomEvent(ev);
    }
};

EditorController::EditorController(Rml::Context* context, std::string ui_root)
    : context_(context),
      ui_root_(std::move(ui_root)),
      storage_(GetAppDataDir()) {
    listener_ = std::make_unique<DomListener>(this);
    settings_ = storage_.LoadSettings();
    modal_db_ = settings_.db;
    recent_scripts_ = storage_.LoadRecentScripts();
    custom_templates_ = storage_.LoadCustomTemplates();
}

EditorController::~EditorController() {
    if (doc_) {
        if (auto* body = doc_->GetElementById("app-body")) {
            body->RemoveEventListener(Rml::EventId::Click, listener_.get());
            body->RemoveEventListener(Rml::EventId::Change, listener_.get());
            body->RemoveEventListener(Rml::EventId::Keydown, listener_.get());
            body->RemoveEventListener(Rml::EventId::Mousedown, listener_.get());
        }
        doc_->Close();
        doc_ = nullptr;
    }
}

std::string EditorController::T(const std::string& key) const {
    return Tr(settings_.lang, key);
}

bool EditorController::Initialize() {
    std::string rml_path = (std::filesystem::path(ui_root_) / "main.rml").string();
    doc_ = context_->LoadDocument(rml_path);
    if (!doc_) return false;

    if (auto* body = doc_->GetElementById("app-body")) {
        body->AddEventListener(Rml::EventId::Click, listener_.get());
        body->AddEventListener(Rml::EventId::Change, listener_.get());
        body->AddEventListener(Rml::EventId::Keydown, listener_.get());
        body->AddEventListener(Rml::EventId::Mousedown, listener_.get());
    }

    ApplyBodyThemeClass();
    RenderAll();
    doc_->Show();
    return true;
}

void EditorController::Tick() {
    // Poll async DB tasks
    for (auto it = pending_tasks_.begin(); it != pending_tasks_.end();) {
        if (it->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto cb = it->get();
            it = pending_tasks_.erase(it);
            if (cb) cb();
        } else {
            ++it;
        }
    }

    auto now = std::chrono::steady_clock::now();
    if (autosave_pending_ && now >= autosave_deadline_) {
        autosave_pending_ = false;
        FlushAutoSave();
    }
    if (!toast_msg_.empty() && now >= toast_until_) {
        toast_msg_.clear();
        RenderToast();
    }
}

bool EditorController::HandleGlobalKey(int sdl_keycode, bool ctrl, bool shift) {
    if (active_modal_ == ModalType::SaveReview && review_busy_) return true;
    if (sdl_keycode == SDLK_ESCAPE) {
        if (active_popup_ != PopupType::None) {
            active_popup_ = PopupType::None;
            RenderPopup();
            return true;
        }
        if (active_modal_ != ModalType::None) {
            active_modal_ = ModalType::None;
            RenderModal();
            return true;
        }
        return false;
    }

    if (ctrl && sdl_keycode == SDLK_s) {
        if (connected_) SaveAllToDb();
        else {
            FlushAutoSave();
            ShowToast("Saved to cache", "success");
        }
        return true;
    }
    if (ctrl && sdl_keycode == SDLK_e) {
        ExportToSqlFile();
        return true;
    }
    if (ctrl && sdl_keycode == SDLK_n) {
        if (current_entry_ == 0) {
            active_modal_ = ModalType::NewScript;
            RenderModal();
        } else {
            CreateNewScript(current_entry_, current_source_type_);
        }
        return true;
    }
    if (ctrl && sdl_keycode == SDLK_z && !shift) {
        Undo();
        return true;
    }
    if ((ctrl && sdl_keycode == SDLK_y) || (ctrl && shift && sdl_keycode == SDLK_z)) {
        Redo();
        return true;
    }
    return false;
}

void EditorController::RunAsyncDb(std::function<std::function<void()>()> work) {
    pending_tasks_.push_back(std::async(std::launch::async, std::move(work)));
}

void EditorController::ShowToast(const std::string& msg, const std::string& kind) {
    toast_msg_ = msg;
    toast_kind_ = kind;
    toast_until_ = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    RenderToast();
}

void EditorController::PushHistory() {
    if (history_idx_ + 1 < static_cast<int>(history_.size())) {
        history_.resize(history_idx_ + 1);
    }
    history_.push_back(scripts_);
    if (history_.size() > 50) {
        history_.erase(history_.begin());
    }
    history_idx_ = static_cast<int>(history_.size()) - 1;
}

void EditorController::Undo() {
    if (history_idx_ > 0) {
        --history_idx_;
        scripts_ = history_[history_idx_];
        RenderContent();
        RenderTopbar();
        ShowToast("Undo", "info");
    }
}

void EditorController::Redo() {
    if (history_idx_ + 1 < static_cast<int>(history_.size())) {
        ++history_idx_;
        scripts_ = history_[history_idx_];
        RenderContent();
        RenderTopbar();
        ShowToast("Redo", "info");
    }
}

void EditorController::MarkDirtyForAutoSave() {
    if (settings_.save_mode != SaveMode::Auto || current_entry_ == 0) return;
    autosave_pending_ = true;
    autosave_deadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
}

void EditorController::FlushAutoSave() {
    if (current_entry_ == 0 || scripts_.empty()) return;
    storage_.SaveCachedScript(settings_.core_profile, current_entry_, current_source_type_, scripts_, conditions_, current_is_online_);
    recent_scripts_ = storage_.LoadRecentScripts();
}

uint16_t EditorController::NextRowId() const {
    uint16_t max_id = 0;
    bool any = false;
    for (const auto& r : scripts_) {
        if (!any || r.id >= max_id) {
            max_id = r.id;
            any = true;
        }
    }
    return any ? static_cast<uint16_t>(max_id + 1) : 0;
}

int EditorController::NextUiEventId() const {
    int max_id = -1;
    for (const auto& r : scripts_) {
        if (r.ui_event_id > max_id) max_id = r.ui_event_id;
    }
    return max_id + 1;
}

std::vector<EditorController::ValidationIssue> EditorController::ValidateScripts() const {
    std::vector<ValidationIssue> issues;
    const auto report = [&](int row, const char* en, const char* hu, bool warning = false) {
        issues.push_back({row, warning, L(en, hu)});
    };
    const auto profile = settings_.core_profile;
    const auto has = [](const auto& options, int value) {
        return std::any_of(options.begin(), options.end(), [value](const auto& o) { return o.value == value; });
    };
    if (!current_entry_ || !has(GetSourceTypes(profile), current_source_type_))
        report(-1, "Invalid Entry/GUID or unsupported source type.", "Érvénytelen Entry/GUID vagy nem támogatott forrástípus.");
    std::map<uint16_t, const SmartScriptRow*> ids;
    for (const auto& r : scripts_) {
        if (!ids.emplace(r.id, &r).second) report(r.id, "Duplicate row ID.", "Ismétlődő sorazonosító.");
        if (r.entryorguid != current_entry_ || r.source_type != current_source_type_)
            report(r.id, "Row belongs to a different entry/source.", "A sor másik bejegyzéshez vagy forráshoz tartozik.");
        if (r.event_chance > 100) report(r.id, "Event chance must be 0–100.", "Az esemény esélye 0–100 lehet.");
        if (!has(GetEvents(profile), r.event_type)) report(r.id, "Unsupported event.", "Nem támogatott esemény.");
        if (!r.action_type || !has(GetActions(profile), r.action_type)) report(r.id, "Missing or unsupported action.", "Hiányzó vagy nem támogatott művelet.");
        if (!has(GetTargets(profile), r.target_type)) report(r.id, "Unsupported target.", "Nem támogatott célpont.");
        if (r.action_type == 80 && r.action_param1 <= 0)
            report(r.id, "Timed Actionlist ID should be positive.", "A Timed Actionlist azonosítója legyen pozitív.", true);
    }
    for (const auto& r : scripts_) {
        if (!r.link) continue;
        const auto dest = ids.find(r.link);
        if (dest == ids.end()) report(r.id, "Missing link destination.", "Hiányzik a link célja.");
        else if (dest->second->event_type != 61) report(r.id, "Link destination does not use the LINK event.", "A link célja nem LINK esemény.");
    }
    std::unordered_set<uint16_t> done;
    for (const auto& [id, row] : ids) {
        if (done.count(id)) continue;
        std::unordered_set<uint16_t> path;
        auto current = row;
        while (current && !done.count(current->id)) {
            if (!path.insert(current->id).second) {
                report(current->id, "Circular link chain.", "Körkörös linklánc.");
                break;
            }
            auto next = current->link ? ids.find(current->link) : ids.end();
            current = next == ids.end() ? nullptr : next->second;
        }
        done.insert(path.begin(), path.end());
    }
    for (const auto& c : conditions_) {
        const int row = c.source_group && c.source_group <= 65536 ? static_cast<int>(c.source_group - 1) : -1;
        if (c.source_type_or_reference_id != 22 || c.source_entry != current_entry_ || c.source_id != current_source_type_)
            report(row, "Condition belongs to a different entry/source.", "A feltétel másik bejegyzéshez vagy forráshoz tartozik.");
        if (row < 0 || !ids.count(static_cast<uint16_t>(row)))
            report(-1, "Condition has no matching script row.", "A feltételhez nem tartozik scriptsor.");
        if (c.condition_type_or_reference >= 0 && !has(GetConditionTypes(profile), c.condition_type_or_reference))
            report(row, "Unsupported condition type.", "Nem támogatott feltételtípus.");
    }
    return issues;
}

void EditorController::JumpToRow(uint16_t id) {
    auto groups = GroupByEvent(scripts_);
    for (const auto& group : groups) {
        for (size_t i : group.rows) {
            if (scripts_[i].id != id) continue;
            active_modal_ = ModalType::None;
            active_tab_ = ActiveTab::Editor;
            expanded_groups_.insert(group.event_id);
            RenderAll();
            if (auto* row = doc_->GetElementById("script-row-" + std::to_string(i))) row->ScrollIntoView();
            return;
        }
    }
    ShowToast(L("Row not found.", "A sor nem található."), "error");
}

void EditorController::ApplyBodyThemeClass() {
    if (!doc_) return;
    if (auto* body = doc_->GetElementById("app-body")) {
        body->SetClass("theme-light", settings_.theme == Theme::Light);
    }
}

void EditorController::RenderAll() {
    RenderSidebar();
    RenderTopbar();
    RenderContent();
    RenderModal();
    RenderPopup();
    RenderToast();
}

void EditorController::RenderSidebar() {
    if (!doc_) return;
    auto* el = doc_->GetElementById("sidebar");
    if (!el) return;

    el->SetClass("hidden", sidebar_collapsed_);
    if (sidebar_collapsed_) return;

    const auto& src_types = GetSourceTypes(settings_.core_profile);
    const auto& events = GetEvents(settings_.core_profile);
    const auto& actions = GetActions(settings_.core_profile);
    bool is_hc = settings_.core_profile == CoreProfile::HeronCore;

    std::ostringstream html;
    html << "<div class=\"sidebar-header\">"
         << "<div class=\"brand-wrap\">"
         << "<span class=\"logo-flux\">Flux</span><span class=\"logo-sai\">SAI</span>"
         << "<span class=\"logo-ver\">" << (is_hc ? "HC" : "TC") << "</span>"
         << "</div>"
         << "<div class=\"header-buttons\">"
         << "<button class=\"icon-square-btn\" data-action=\"toggle-theme\" title=\"" << EscapeXml(T("theme")) << "\">"
         << (settings_.theme == Theme::Dark ? "D" : "L") << "</button>"
         << "<button class=\"icon-square-btn\" data-action=\"toggle-lang\" title=\"" << EscapeXml(T("language")) << "\">"
         << (settings_.lang == Lang::En ? "EN" : "HU") << "</button>"
         << "<button class=\"icon-square-btn\" data-action=\"open-options\" title=\"" << EscapeXml(T("options")) << "\">*</button>"
         << "<button class=\"icon-square-btn\" data-action=\"collapse-sidebar\" title=\"" << EscapeXml(T("close")) << "\">&lt;</button>"
         << "</div></div>";

    html << "<div class=\"sidebar-scroll\">";

    // Database section
    html << "<div class=\"sidebar-section\">"
         << "<div class=\"section-title\">" << EscapeXml(T("database")) << "</div>"
         << "<div class=\"db-row\">"
         << "<button class=\"db-status-btn" << (connected_ ? " connected" : "") << "\" data-action=\"open-db\">"
         << "<span class=\"db-dot" << (connected_ ? " connected" : "") << "\"></span>"
         << "<span>" << EscapeXml(connected_ ? (T("connected") + " (" + settings_.db.database + ")") : T("disconnected")) << "</span>"
         << "</button></div>";
    if (!connected_) {
        html << "<button class=\"btn-primary sidebar-btn\" style=\"margin-top:6dp;\" data-action=\"quick-connect\">"
             << EscapeXml(T("connect")) << "</button>";
    }
    html << "</div>";

    // Unified Search section
    html << "<div class=\"sidebar-section\">"
         << "<div class=\"section-title\">" << EscapeXml(T("searchScripts")) << "</div>"
         << "<div class=\"search-mode-grid\">"
         << "<div class=\"search-mode-row\">"
         << "<button class=\"mode-btn" << (sidebar_search_mode_ == SearchMode::Entry ? " active" : "") << "\" data-action=\"sb-mode\" data-val=\"entry\">" << EscapeXml(T("entry")) << "</button>"
         << "<button class=\"mode-btn" << (sidebar_search_mode_ == SearchMode::Name ? " active" : "") << "\" data-action=\"sb-mode\" data-val=\"name\">" << EscapeXml(T("searchByName")) << "</button>"
         << "</div><div class=\"search-mode-row\">"
         << "<button class=\"mode-btn" << (sidebar_search_mode_ == SearchMode::Action ? " active" : "") << "\" data-action=\"sb-mode\" data-val=\"action\">Action</button>"
         << "<button class=\"mode-btn" << (sidebar_search_mode_ == SearchMode::Event ? " active" : "") << "\" data-action=\"sb-mode\" data-val=\"event\">Event</button>"
         << "</div></div>";

    if (sidebar_search_mode_ == SearchMode::Entry) {
        html << "<input type=\"text\" class=\"text sidebar-field\" data-input=\"sb-entry\" placeholder=\"" << EscapeXml(T("entryGuid"))
             << "\" value=\"" << EscapeXml(sidebar_search_entry_) << "\" />";
    } else if (sidebar_search_mode_ == SearchMode::Name) {
        html << "<input type=\"text\" class=\"text sidebar-field\" data-input=\"sb-name\" placeholder=\"" << EscapeXml(T("namePlaceholder"))
             << "\" value=\"" << EscapeXml(sidebar_search_name_) << "\" />";
    } else {
        const auto& opts = (sidebar_search_mode_ == SearchMode::Action) ? actions : events;
        html << "<select class=\"sidebar-field\" data-input=\"sb-ae-val\">";
        for (const auto& o : opts) {
            html << "<option value=\"" << o.value << "\"" << (o.value == sidebar_search_ae_val_ ? " selected" : "") << ">"
                 << o.value << ": " << EscapeXml(o.label) << "</option>";
        }
        html << "</select>";
    }

    html << "<select class=\"sidebar-field\" data-input=\"sb-type\">";
    for (const auto& st : src_types) {
        if (sidebar_search_mode_ == SearchMode::Name && st.value > 1) continue;
        html << "<option value=\"" << st.value << "\"" << (st.value == sidebar_search_type_ ? " selected" : "") << ">"
             << EscapeXml(st.label) << "</option>";
    }
    html << "</select>";

    html << "<button class=\"btn-primary sidebar-btn\" data-action=\"sb-search\">" << EscapeXml(T("search")) << "</button>";

    // Inline Search Results List
    if (search_result_.has_value() && !search_entry_pages_.empty()) {
        html << "<div class=\"section-title\" style=\"margin-top:6dp;\">" << EscapeXml(T("searchResults"))
             << " (" << search_entry_pages_.size() << ")</div>"
             << "<div class=\"sidebar-results-list\">";
        size_t lim = std::min<size_t>(search_entry_pages_.size(), 30);
        for (size_t i = 0; i < lim; ++i) {
            int64_t e = search_entry_pages_[i];
            std::string ename;
            for (const auto& te : search_result_->entries) {
                if (te.entry == e) { ename = te.name; break; }
            }
            bool act = (i == search_page_ && current_entry_ == e);
            html << "<div class=\"sidebar-result-item" << (act ? " active" : "") << "\" data-action=\"pick-search-page\" data-page=\"" << i << "\">"
                 << "<span style=\"font-weight:bold;color:#58a6ff;\">" << e << "</span>"
                 << "<span style=\"color:#8b949e;margin-left:6dp;overflow:hidden;\">" << EscapeXml(ename) << "</span>"
                 << "</div>";
        }
        html << "</div>";
    }
    html << "</div>";

    // Quick Create & Templates
    auto all_tpls = GetAllTemplatesSorted(custom_templates_);
    html << "<div class=\"sidebar-section\">"
         << "<div class=\"section-title\">Workspace</div>"
         << "<button class=\"btn-new-script sidebar-btn\" data-action=\"new-script\">+ " << EscapeXml(T("newScript")) << "</button>"
         << "<div class=\"sidebar-action-row\">"
         << "<button class=\"btn-cyan\" style=\"margin-right:6dp;\" data-action=\"tab-templates\">" << EscapeXml(T("templates")) << " (" << all_tpls.size() << ")</button>"
         << "<button class=\"btn-green\" data-action=\"open-import\">" << EscapeXml(T("import")) << "</button>"
         << "</div></div>";

    // Compact Recent list when editing
    if (!IsWelcomeView() && !recent_scripts_.empty()) {
        html << "<div class=\"sidebar-section\">"
             << "<div class=\"section-title\">" << EscapeXml(T("recentScripts")) << "</div>";
        size_t lim = std::min<size_t>(recent_scripts_.size(), 5);
        for (size_t i = 0; i < lim; ++i) {
            const auto& cs = recent_scripts_[i];
            bool act = (cs.entryorguid == current_entry_ && cs.source_type == current_source_type_);
            html << "<div class=\"sidebar-result-item" << (act ? " active" : "") << "\" data-action=\"open-recent\" data-entry=\"" << cs.entryorguid
                 << "\" data-type=\"" << static_cast<int>(cs.source_type) << "\">"
                 << "<span style=\"font-weight:bold;color:#58a6ff;\">" << cs.entryorguid << "</span>"
                 << "<span style=\"color:#8b949e;\">" << EscapeXml(GetSourceTypeLabel(settings_.core_profile, cs.source_type)) << "</span>"
                 << "</div>";
        }
        html << "</div>";
    }

    html << "</div>"; // end sidebar-scroll

    // Footer + Core Profile Pill (always visible, unclipped)
    html << "<div class=\"sidebar-footer\">"
         << "<button class=\"core-pill-btn" << (is_hc ? "" : " tc") << "\" data-action=\"toggle-core\" title=\"Switch Core Compatibility\">"
         << (is_hc ? "HeronCore (BFA) : ON" : "TrinityCore / BfaCore")
         << "</button></div>";

    el->SetInnerRML(html.str());
}

void EditorController::RenderTopbar() {
    if (!doc_) return;
    auto* el = doc_->GetElementById("topbar");
    if (!el) return;

    auto groups = GroupByEvent(scripts_);
    bool has_scripts = !scripts_.empty();
    std::ostringstream html;

    html << "<div class=\"topbar-left\">";
    if (sidebar_collapsed_) {
        html << "<button class=\"icon-square-btn\" style=\"margin-left:0;margin-right:6dp;\" data-action=\"expand-sidebar\" title=\"Show Sidebar\">&gt;</button>";
    }
    if (current_entry_ != 0 || has_scripts) {
        html << "<span class=\"badge badge-blue\">#" << current_entry_ << "</span>"
             << "<span class=\"badge badge-purple\">" << EscapeXml(GetSourceTypeLabel(settings_.core_profile, current_source_type_)) << "</span>"
             << "<span class=\"badge badge-green\">" << groups.size() << " " << EscapeXml(T("events")) << "</span>"
             << "<span class=\"db-dot" << (current_is_online_ ? " connected" : "") << "\" title=\""
             << (current_is_online_ ? "Synced with DB" : "Local / Offline") << "\"></span>";

        if (search_result_.has_value() && search_entry_pages_.size() > 1) {
            html << "<div class=\"pager-bar\">"
                 << "<button class=\"pager-btn\" data-action=\"page-prev\">&lt;</button>"
                 << "<span class=\"pager-label\">" << (search_page_ + 1) << " / " << search_entry_pages_.size() << "</span>"
                 << "<button class=\"pager-btn\" data-action=\"page-next\">&gt;</button>"
                 << "</div>";
        }
    } else {
        html << "<span class=\"topbar-hint\">" << EscapeXml(T("readyHint")) << "</span>";
    }
    html << "</div>";

    // Center 3-tab switcher
    html << "<div class=\"topbar-center\">"
         << "<div class=\"segmented-toggle\">"
         << "<button class=\"seg-btn" << (active_tab_ == ActiveTab::Editor ? " active" : "") << "\" data-action=\"tab-editor\">" << EscapeXml(T("editor")) << "</button>"
         << "<button class=\"seg-btn" << (active_tab_ == ActiveTab::Templates ? " active" : "") << "\" data-action=\"tab-templates\">" << EscapeXml(T("templates")) << "</button>"
         << "<button class=\"seg-btn" << (active_tab_ == ActiveTab::Sql ? " active" : "") << "\" data-action=\"tab-sql\">" << EscapeXml(T("sql")) << "</button>"
         << "</div></div>";

    bool can_undo = history_idx_ > 0;
    bool can_redo = history_idx_ >= 0 && static_cast<size_t>(history_idx_ + 1) < history_.size();
    bool fs = is_fullscreen_ ? is_fullscreen_() : false;

    html << "<div class=\"topbar-right\">"
         << "<button class=\"btn-ghost" << (!can_undo ? " disabled" : "") << "\" data-action=\"undo\" title=\"Ctrl+Z\">" << EscapeXml(T("undo")) << "</button>"
         << "<button class=\"btn-ghost" << (!can_redo ? " disabled" : "") << "\" data-action=\"redo\" title=\"Ctrl+Y\">" << EscapeXml(T("redo")) << "</button>"
         << "<button class=\"btn-green" << ((!connected_ || current_entry_ == 0) ? " disabled" : "") << "\" data-action=\"save-db\">" << EscapeXml(T("saveToDb")) << "</button>"
         << "<button class=\"btn-blue" << (!has_scripts ? " disabled" : "") << "\" data-action=\"export-sql\">" << EscapeXml(T("export")) << "</button>"
         << "<button class=\"btn-danger" << ((!connected_ || !has_scripts) ? " disabled" : "") << "\" data-action=\"delete-db\">" << EscapeXml(T("delete")) << "</button>"
         << "<button class=\"btn-orange" << (!has_scripts ? " disabled" : "") << "\" data-action=\"clear-workspace\">" << EscapeXml(T("close")) << "</button>"
         << "<button class=\"btn-ghost\" data-action=\"toggle-fullscreen\" title=\"" << EscapeXml(T("fullscreen")) << "\">" << (fs ? "Win" : "F11") << "</button>"
         << "</div>";

    el->SetInnerRML(html.str());
}

void EditorController::RenderContent() {
    if (!doc_) return;
    if (active_tab_ == ActiveTab::Templates) {
        RenderTemplates();
    } else if (active_tab_ == ActiveTab::Sql) {
        RenderSqlPreview();
    } else if (IsWelcomeView()) {
        RenderWelcome();
    } else {
        RenderEditor();
    }
}

void EditorController::RenderWelcome() {
    auto* el = doc_->GetElementById("content-body");
    if (!el) return;

    bool is_hc = settings_.core_profile == CoreProfile::HeronCore;
    auto all_tpls = GetAllTemplatesSorted(custom_templates_);

    std::ostringstream html;
    html << "<div class=\"welcome-container\">"
         << "<div class=\"hero-brand\">"
         << "<span class=\"hero-flux\">Flux</span><span class=\"hero-sai\">SAI</span>"
         << "<span class=\"hero-badge\">" << (is_hc ? "HeronCore BFA" : "TrinityCore") << "</span>"
         << "</div>"
         << "<div class=\"welcome-title\">" << EscapeXml(T("welcomeTitle")) << "</div>"
         << "<div class=\"welcome-subtitle\">" << EscapeXml(T("welcomeText")) << "</div>";

    // 3 Quick-Start Cards (No redundant search box!)
    html << "<div class=\"quick-grid\">"
         << "<div class=\"quick-card\" data-action=\"new-script\">"
         << "<div><span class=\"badge badge-blue\">+ New</span></div>"
         << "<div class=\"quick-card-title\">" << EscapeXml(T("blankScript")) << "</div>"
         << "<div class=\"quick-card-desc\">" << EscapeXml(T("blankScriptDesc")) << "</div>"
         << "</div>"
         << "<div class=\"quick-card\" data-action=\"tab-templates\">"
         << "<div><span class=\"badge badge-cyan\">" << all_tpls.size() << " Templates</span></div>"
         << "<div class=\"quick-card-title\">" << EscapeXml(T("browseTemplates")) << "</div>"
         << "<div class=\"quick-card-desc\">" << EscapeXml(T("browseTemplatesDesc")) << "</div>"
         << "</div>"
         << "<div class=\"quick-card\" data-action=\"open-import\">"
         << "<div><span class=\"badge badge-green\">.SQL</span></div>"
         << "<div class=\"quick-card-title\">" << EscapeXml(T("import")) << " SQL</div>"
         << "<div class=\"quick-card-desc\">" << EscapeXml(T("importSqlCardDesc")) << "</div>"
         << "</div></div>";

    // Popular bfa_world Templates Strip (Top 6)
    html << "<div class=\"dashboard-section\">"
         << "<div class=\"dashboard-section-header\">"
         << "<div class=\"section-title\" style=\"margin-bottom:0;\">" << EscapeXml(T("popularTemplates")) << "</div>"
         << "<button class=\"btn-ghost\" style=\"padding:3dp 10dp;font-size:11dp;\" data-action=\"tab-templates\">" << EscapeXml(T("allCategories")) << " (" << all_tpls.size() << ") &gt;</button>"
         << "</div>"
         << "<div class=\"popular-grid\">";
    size_t pop_n = std::min<size_t>(all_tpls.size(), 6);
    for (size_t i = 0; i < pop_n; ++i) {
        const auto& tpl = all_tpls[i];
        const std::string& tname = (settings_.lang == Lang::Hu) ? tpl.name_hu : tpl.name_en;
        const std::string& tdesc = (settings_.lang == Lang::Hu) ? tpl.description_hu : tpl.description_en;
        html << "<div class=\"popular-tpl-card\" data-action=\"use-template\" data-tpl=\"" << EscapeXml(tpl.id) << "\">"
             << "<div style=\"display:flex;flex-direction:row;justify-content:space-between;align-items:center;margin-bottom:6dp;\">"
             << "<span class=\"badge badge-cyan\">#" << (i + 1) << " · " << tpl.usage_count << "x</span>"
             << "<span class=\"badge badge-purple\">" << EscapeXml(tpl.category) << "</span>"
             << "</div>"
             << "<div style=\"font-weight:bold;font-size:13dp;margin-bottom:4dp;\">" << EscapeXml(tname) << "</div>"
             << "<div style=\"font-size:11dp;color:#8b949e;\">" << EscapeXml(tdesc) << "</div>"
             << "</div>";
    }
    html << "</div></div>";

    // Recent scripts
    html << "<div class=\"dashboard-section\">"
         << "<div class=\"dashboard-section-header\">"
         << "<div class=\"section-title\" style=\"margin-bottom:0;\">" << EscapeXml(T("recentScripts")) << "</div>"
         << "<input type=\"text\" class=\"text\" style=\"width:220dp;\" data-input=\"recent-filter\" placeholder=\""
         << EscapeXml(T("filter")) << "\" value=\"" << EscapeXml(recent_filter_) << "\" />"
         << "</div>";

    std::string filt = ToLower(recent_filter_);
    int shown = 0;
    for (const auto& cs : recent_scripts_) {
        std::string type_lbl = GetSourceTypeLabel(settings_.core_profile, cs.source_type);
        if (!filt.empty()) {
            std::string hay = ToLower(std::to_string(cs.entryorguid) + " " + type_lbl + " " + cs.first_event_label + " " + cs.first_action_label);
            if (hay.find(filt) == std::string::npos) continue;
        }
        ++shown;
        html << "<div class=\"recent-item\" data-action=\"open-recent\" data-entry=\"" << cs.entryorguid << "\" data-type=\"" << static_cast<int>(cs.source_type) << "\">"
             << "<div class=\"recent-left\">"
             << "<span class=\"recent-entry\">" << cs.entryorguid << "</span>"
             << "<span class=\"badge badge-purple\">" << EscapeXml(type_lbl) << "</span>"
             << "<span class=\"db-dot" << (cs.is_online ? " connected" : "") << "\"></span>";
        if (!cs.first_event_label.empty()) {
            html << "<span class=\"badge badge-green\">" << EscapeXml(cs.first_event_label) << "</span>";
        }
        if (!cs.first_action_label.empty()) {
            html << "<span class=\"badge badge-orange\">" << EscapeXml(cs.first_action_label) << "</span>";
        }
        html << "<span class=\"recent-meta\">" << cs.event_count << " ev · " << cs.row_count << " rows · " << cs.condition_count << " cond</span>"
             << "</div>"
             << "<button class=\"recent-del\" data-action=\"del-recent\" data-entry=\"" << cs.entryorguid << "\" data-type=\"" << static_cast<int>(cs.source_type) << "\">X</button>"
             << "</div>";
    }
    if (shown == 0) {
        html << "<div class=\"welcome-conn-note\" style=\"margin-top:8dp;text-align:center;\">" << EscapeXml(T("noRecentScripts")) << "</div>";
    }

    html << "</div></div>";
    el->SetInnerRML(html.str());
}

void EditorController::RenderTemplates() {
    auto* el = doc_->GetElementById("content-body");
    if (!el) return;

    auto all_tpls = GetAllTemplatesSorted(custom_templates_);
    static const char* categories[] = {
        "All", "Combat", "Quest", "GameObject", "Actionlist", "RP & Emote", "Waypoint", "Phasing", "Custom"
    };

    std::ostringstream html;
    html << "<div class=\"glass-card templates-toolbar\">"
         << "<div class=\"templates-top-row\">"
         << "<div>"
         << "<div style=\"font-size:17dp;font-weight:bold;\">" << EscapeXml(T("templatesTitle")) << "</div>"
         << "<div style=\"font-size:12dp;color:#8b949e;\">" << EscapeXml(T("templatesSubtitle")) << "</div>"
         << "</div>"
         << "<div class=\"topbar-right\">"
         << "<input type=\"text\" class=\"text\" style=\"width:220dp;\" data-input=\"tpl-filter\" placeholder=\"" << EscapeXml(T("filter"))
         << "\" value=\"" << EscapeXml(template_filter_) << "\" />";
    if (!scripts_.empty()) {
        html << "<button class=\"btn-cyan\" data-action=\"open-save-tpl\">+ " << EscapeXml(T("saveAsTemplate")) << "</button>";
    }
    html << "</div></div>"
         << "<div class=\"cat-pills-row\">";
    for (const char* cat : categories) {
        bool active = (template_category_ == cat);
        html << "<button class=\"cat-pill" << (active ? " active" : "") << "\" data-action=\"tpl-cat\" data-val=\"" << cat << "\">"
             << (std::string(cat) == "All" ? EscapeXml(T("allCategories")) : EscapeXml(cat))
             << "</button>";
    }
    html << "</div></div>";

    std::string filt = ToLower(template_filter_);
    html << "<div class=\"templates-grid\">";
    int rank = 0;
    for (const auto& tpl : all_tpls) {
        ++rank;
        if (template_category_ != "All" && tpl.category != template_category_) continue;
        const std::string& tname = (settings_.lang == Lang::Hu) ? tpl.name_hu : tpl.name_en;
        const std::string& tdesc = (settings_.lang == Lang::Hu) ? tpl.description_hu : tpl.description_en;
        if (!filt.empty()) {
            std::string hay = ToLower(tname + " " + tdesc + " " + tpl.category);
            if (hay.find(filt) == std::string::npos) continue;
        }

        html << "<div class=\"glass-card template-card\">"
             << "<div>"
             << "<div class=\"template-card-head\">"
             << "<div style=\"display:flex;flex-direction:row;align-items:center;\">"
             << (tpl.is_custom
                 ? "<span class=\"badge badge-purple\" style=\"margin-right:6dp;\">Custom</span>"
                 : ("<span class=\"badge badge-cyan\" style=\"margin-right:6dp;\">#" + std::to_string(rank) + " · " + std::to_string(tpl.usage_count) + "x</span>"))
             << "<span class=\"badge badge-blue\" style=\"margin-right:6dp;\">" << EscapeXml(tpl.category) << "</span>"
             << "<span class=\"badge badge-green\">" << EscapeXml(GetSourceTypeLabel(settings_.core_profile, tpl.source_type)) << "</span>"
             << "</div>"
             << "<span style=\"font-size:11dp;color:#8b949e;\">" << tpl.rows.size() << " " << EscapeXml(T("rows")) << "</span>"
             << "</div>"
             << "<div class=\"template-card-title\">" << EscapeXml(tname) << "</div>"
             << "<div class=\"template-card-desc\">" << EscapeXml(tdesc) << "</div>"
             << "<div class=\"template-preview-row\">";
        size_t max_prev = std::min<size_t>(tpl.rows.size(), 4);
        for (size_t ri = 0; ri < max_prev; ++ri) {
            const auto& r = tpl.rows[ri];
            html << "<span class=\"badge badge-orange\">"
                 << EscapeXml(GetEventLabel(settings_.core_profile, r.event_type))
                 << " -&gt; "
                 << EscapeXml(GetActionLabel(settings_.core_profile, r.action_type))
                 << "</span>";
        }
        if (tpl.rows.size() > max_prev) {
            html << "<span class=\"badge badge-blue\">+" << (tpl.rows.size() - max_prev) << " more</span>";
        }
        html << "</div></div>"
             << "<div class=\"template-card-actions\">";
        if (tpl.is_custom) {
            html << "<button class=\"btn-danger\" data-action=\"del-tpl\" data-tpl=\"" << EscapeXml(tpl.id) << "\">" << EscapeXml(T("delete")) << "</button>";
        }
        if (!scripts_.empty()) {
            html << "<button class=\"btn-blue\" data-action=\"append-template\" data-tpl=\"" << EscapeXml(tpl.id) << "\">" << EscapeXml(T("appendToScript")) << "</button>";
        }
        html << "<button class=\"btn-primary\" data-action=\"use-template\" data-tpl=\"" << EscapeXml(tpl.id) << "\">" << EscapeXml(T("useAsNew")) << "</button>"
             << "</div></div>";
    }
    html << "</div>";
    el->SetInnerRML(html.str());
}

void EditorController::RenderEditor() {
    auto* el = doc_->GetElementById("content-body");
    if (!el) return;

    auto groups = GroupByEvent(scripts_);
    const auto& src_types = GetSourceTypes(settings_.core_profile);
    bool is_compact = (settings_.ui_style == UiStyle::Compact);
    bool is_hc = (settings_.core_profile == CoreProfile::HeronCore);

    std::ostringstream html;

    // Script Header Card
    html << "<div class=\"glass-card script-header-card\">"
         << "<div class=\"script-header-left\">"
         << "<div class=\"field-col\">"
         << "<div class=\"field-label\">" << EscapeXml(T("entryGuid")) << "</div>"
         << "<input type=\"text\" class=\"text\" style=\"width:140dp;\" data-input=\"main-entry\" value=\"" << current_entry_ << "\" />"
         << "</div>"
         << "<div class=\"field-col\">"
         << "<div class=\"field-label\">Source Type</div>"
         << "<select style=\"width:170dp;\" data-input=\"main-source-type\">";
    for (const auto& st : src_types) {
        html << "<option value=\"" << st.value << "\"" << (st.value == current_source_type_ ? " selected" : "") << ">"
             << EscapeXml(st.label) << "</option>";
    }
    html << "</select></div></div>";

    html << "<div class=\"script-header-right\">"
         << "<span class=\"badge badge-green\">" << groups.size() << " " << EscapeXml(T("events")) << "</span>"
         << "<button class=\"btn-cyan\" data-action=\"tab-templates\">+ " << EscapeXml(T("fromTemplate")) << "</button>"
         << "<button class=\"btn-ghost\" data-action=\"toggle-uistyle\">" << EscapeXml(is_compact ? T("compact") : T("classic")) << "</button>"
         << "<button class=\"btn-ghost\" data-action=\"expand-all\">" << EscapeXml(T("expandAll")) << "</button>"
         << "<button class=\"btn-ghost\" data-action=\"collapse-all\">" << EscapeXml(T("collapseAll")) << "</button>"
         << "<button class=\"btn-ghost\" data-action=\"select-all\">" << EscapeXml(T("selectAll")) << "</button>"
         << "<button class=\"btn-ghost\" data-action=\"deselect-all\">" << EscapeXml(T("deselectAll")) << "</button>";
    if (!selected_groups_.empty()) {
        html << "<button class=\"btn-danger\" data-action=\"delete-selected\">" << EscapeXml(T("deleteSelected"))
             << " (" << selected_groups_.size() << ")</button>";
    }
    html << "</div></div>";

    // Event Groups
    for (size_t gi = 0; gi < groups.size(); ++gi) {
        const auto& g = groups[gi];
        bool is_exp = expanded_groups_.count(g.event_id) > 0;
        bool is_sel = selected_groups_.count(g.event_id) > 0;
        bool show_conds = show_conditions_groups_.count(g.event_id) > 0;
        bool show_adv = show_advanced_groups_.count(g.event_id) > 0;

        const SmartScriptRow& first_row = scripts_[g.rows[0]];
        std::vector<size_t> ev_cond_indices;
        for (size_t ci = 0; ci < conditions_.size(); ++ci) {
            const auto& c = conditions_[ci];
            if (c.source_group == static_cast<uint32_t>(first_row.id) + 1 &&
                c.source_id == first_row.source_type &&
                c.source_entry == static_cast<int32_t>(first_row.entryorguid)) {
                ev_cond_indices.push_back(ci);
            }
        }

        html << "<div class=\"glass-event event-group-card" << (is_sel ? " selected" : "") << "\">";

        // Group Header
        html << "<div class=\"event-header\" data-action=\"toggle-group\" data-group=\"" << gi << "\">"
             << "<div class=\"event-header-left\">"
             << "<input type=\"checkbox\" class=\"checkbox\" data-action=\"select-group\" data-group=\"" << gi << "\""
             << (is_sel ? " checked=\"checked\"" : "") << " />"
             << "<span class=\"chevron\">" << (is_exp ? "v" : "&gt;") << "</span>"
             << "<span class=\"badge badge-blue\">" << EscapeXml(GetEventLabel(settings_.core_profile, g.event_type)) << "</span>";

        for (size_t ri : g.rows) {
            html << "<span class=\"badge badge-purple\">" << EscapeXml(GetActionLabel(settings_.core_profile, scripts_[ri].action_type)) << "</span>";
        }

        html << "<span class=\"group-info-text\">" << g.rows.size() << " actions</span>"
             << "<span class=\"badge badge-green\">" << static_cast<int>(g.event_chance) << "%</span>";
        if (g.event_phase_mask > 0) {
            html << "<span class=\"badge badge-orange\">P:" << static_cast<int>(g.event_phase_mask) << "</span>";
        }
        if (is_hc && !g.difficulties.empty()) {
            html << "<span class=\"badge badge-cyan\">D:" << EscapeXml(g.difficulties) << "</span>";
        }
        html << "</div>";

        html << "<div class=\"event-header-right\">";
        if (!ev_cond_indices.empty()) {
            html << "<button class=\"badge badge-cyan\" data-action=\"toggle-conds\" data-group=\"" << gi << "\">COND (" << ev_cond_indices.size() << ")</button>";
        } else if (is_compact) {
            html << "<button class=\"badge badge-cyan\" data-action=\"toggle-conds\" data-group=\"" << gi << "\">+ COND</button>";
        }
        if (gi > 0) {
            html << "<button class=\"hdr-icon-btn\" data-action=\"move-group-up\" data-group=\"" << gi << "\" title=\"Move Up\">^</button>";
        }
        if (gi + 1 < groups.size()) {
            html << "<button class=\"hdr-icon-btn\" data-action=\"move-group-down\" data-group=\"" << gi << "\" title=\"Move Down\">v</button>";
        }
        html << "<button class=\"hdr-icon-btn\" data-action=\"add-action\" data-group=\"" << gi << "\" title=\"" << EscapeXml(T("addAction")) << "\">+</button>"
             << "<button class=\"hdr-icon-btn danger\" data-action=\"del-group\" data-group=\"" << gi << "\" title=\"" << EscapeXml(T("delete")) << "\">X</button>"
             << "</div></div>";

        if (is_exp) {
            auto ev_params = GetEventParams(settings_.core_profile, g.event_type);
            std::string ev_tooltip = GetEventTooltip(settings_.core_profile, g.event_type);
            bool has_str = EventHasParamString(settings_.core_profile, g.event_type);

            html << "<div class=\"event-body\">";

            if (is_compact) {
                html << "<div class=\"action-top-row\">"
                     << "<button class=\"searchable-trigger flex1\" data-action=\"open-select\" data-kind=\"event\" data-idx=\"" << gi << "\" data-val=\"" << static_cast<int>(g.event_type) << "\">"
                     << "<span>" << static_cast<int>(g.event_type) << ": " << EscapeXml(GetEventLabel(settings_.core_profile, g.event_type)) << "</span>"
                     << "<span class=\"searchable-arrow\">v</span></button>";
                if (!ev_tooltip.empty()) {
                    html << "<span class=\"info-icon\" title=\"" << EscapeXml(ev_tooltip) << "\">(i)</span>";
                }
                html << "<button class=\"advanced-btn\" data-action=\"toggle-adv\" data-group=\"" << gi << "\">"
                     << EscapeXml(T("advanced")) << (show_adv ? " ^" : " v") << "</button>"
                     << "</div>";

                if (!ev_params.empty() || has_str) {
                    html << "<div class=\"compact-row\">";
                    for (const auto& p : ev_params) {
                        uint32_t v = (p.index == 1) ? g.event_param1 : (p.index == 2) ? g.event_param2 : (p.index == 3) ? g.event_param3 : (p.index == 4) ? g.event_param4 : g.event_param5;
                        html << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(p.label) << "</span>"
                             << "<input type=\"text\" class=\"text pill-input\" data-input=\"ev-param\" data-group=\"" << gi << "\" data-pidx=\"" << p.index << "\" value=\"" << v << "\" /></span>";
                    }
                    if (has_str) {
                        html << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(T("paramString")) << "</span>"
                             << "<input type=\"text\" class=\"text pill-input pill-input-wide\" data-input=\"ev-str\" data-group=\"" << gi << "\" value=\"" << EscapeXml(g.event_param_string) << "\" /></span>";
                    }
                    html << "</div>";
                }

                if (show_adv) {
                    html << "<div class=\"advanced-panel\">"
                         << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(T("chance")) << "</span>"
                         << "<input type=\"text\" class=\"text pill-input\" data-input=\"ev-chance\" data-group=\"" << gi << "\" value=\"" << static_cast<int>(g.event_chance) << "\" /></span>"
                         << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(T("phaseMask")) << "</span>"
                         << "<input type=\"text\" class=\"text pill-input\" data-input=\"ev-phase\" data-group=\"" << gi << "\" value=\"" << static_cast<int>(g.event_phase_mask) << "\" /></span>";
                    if (is_hc) {
                        html << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(T("difficulties")) << "</span>"
                             << "<input type=\"text\" class=\"text pill-input pill-input-wide\" data-input=\"ev-diffs\" data-group=\"" << gi << "\" placeholder=\"" << EscapeXml(T("difficultiesHint")) << "\" value=\"" << EscapeXml(g.difficulties) << "\" /></span>";
                    }
                    html << "<button class=\"btn-ghost\" data-action=\"open-flags\" data-group=\"" << gi << "\">"
                         << EscapeXml(T("flags")) << (g.event_flags > 0 ? " (" + std::to_string(g.event_flags) + ")" : "") << "</button>"
                         << "</div>";
                }
            } else {
                // Classic Event Section
                html << "<div class=\"action-top-row\">"
                     << "<button class=\"searchable-trigger flex1\" data-action=\"open-select\" data-kind=\"event\" data-idx=\"" << gi << "\" data-val=\"" << static_cast<int>(g.event_type) << "\">"
                     << "<span>" << static_cast<int>(g.event_type) << ": " << EscapeXml(GetEventLabel(settings_.core_profile, g.event_type)) << "</span>"
                     << "<span class=\"searchable-arrow\">v</span></button>"
                     << "<button class=\"btn-ghost\" data-action=\"open-flags\" data-group=\"" << gi << "\">"
                     << EscapeXml(T("flags")) << (g.event_flags > 0 ? " (" + std::to_string(g.event_flags) + ")" : "") << "</button>"
                     << "</div>";
                if (!ev_tooltip.empty()) {
                    html << "<div class=\"tooltip-box\">" << EscapeXml(ev_tooltip) << "</div>";
                }
                html << "<div class=\"classic-grid\">";
                for (const auto& p : ev_params) {
                    uint32_t v = (p.index == 1) ? g.event_param1 : (p.index == 2) ? g.event_param2 : (p.index == 3) ? g.event_param3 : (p.index == 4) ? g.event_param4 : g.event_param5;
                    html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(p.label) << "</div>"
                         << "<input type=\"text\" class=\"text\" data-input=\"ev-param\" data-group=\"" << gi << "\" data-pidx=\"" << p.index << "\" value=\"" << v << "\" /></div>";
                }
                html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(T("phaseMask")) << "</div>"
                     << "<input type=\"text\" class=\"text\" data-input=\"ev-phase\" data-group=\"" << gi << "\" value=\"" << static_cast<int>(g.event_phase_mask) << "\" /></div>"
                     << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(T("chance")) << "</div>"
                     << "<input type=\"text\" class=\"text\" data-input=\"ev-chance\" data-group=\"" << gi << "\" value=\"" << static_cast<int>(g.event_chance) << "\" /></div>";
                if (is_hc) {
                    html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(T("difficulties")) << "</div>"
                         << "<input type=\"text\" class=\"text\" data-input=\"ev-diffs\" data-group=\"" << gi << "\" placeholder=\"" << EscapeXml(T("difficultiesHint")) << "\" value=\"" << EscapeXml(g.difficulties) << "\" /></div>";
                }
                if (has_str) {
                    html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(T("paramString")) << "</div>"
                         << "<input type=\"text\" class=\"text\" data-input=\"ev-str\" data-group=\"" << gi << "\" value=\"" << EscapeXml(g.event_param_string) << "\" /></div>";
                }
                html << "</div>";
            }

            // Conditions Section
            if (show_conds || !ev_cond_indices.empty() || !is_compact) {
                html << "<div class=\"section-divider\">" << EscapeXml(T("conditions")) << " (" << ev_cond_indices.size() << ")</div>";
                for (size_t ci : ev_cond_indices) {
                    const auto& c = conditions_[ci];
                    auto meta = GetConditionMeta(settings_.core_profile, c.condition_type_or_reference);
                    std::string c_tip = GetConditionTooltip(settings_.core_profile, c.condition_type_or_reference);
                    std::string c_lbl = GetConditionLabel(settings_.core_profile, c.condition_type_or_reference);

                    html << "<div class=\"glass-action cond-card\">"
                         << "<div class=\"action-top-row\">"
                         << "<span class=\"badge badge-orange\">G:" << c.else_group << "</span>"
                         << "<span style=\"font-weight:bold;\">" << EscapeXml(c_lbl) << "</span>";
                    if (c.negative_condition) html << "<span class=\"badge badge-red\">NOT</span>";
                    if (c.condition_target > 0) html << "<span class=\"badge badge-blue\">T:" << static_cast<int>(c.condition_target) << "</span>";
                    html << "<div class=\"card-right-actions\">"
                         << "<button class=\"hdr-icon-btn danger\" data-action=\"del-cond\" data-cidx=\"" << ci << "\">X</button>"
                         << "</div></div>";

                    html << "<div class=\"action-top-row\" style=\"margin-top:6dp;\">"
                         << "<button class=\"searchable-trigger flex1\" data-action=\"open-select\" data-kind=\"condition\" data-idx=\"" << ci << "\" data-val=\"" << c.condition_type_or_reference << "\">"
                         << "<span>" << c.condition_type_or_reference << ": " << EscapeXml(c_lbl) << "</span>"
                         << "<span class=\"searchable-arrow\">v</span></button>"
                         << "</div>";
                    if (!c_tip.empty()) {
                        html << "<div class=\"tooltip-box\">" << EscapeXml(c_tip) << "</div>";
                    }

                    html << "<div class=\"classic-grid\">";
                    if (meta.has_target) {
                        std::string tgt_lbl = c.condition_target == 0 ? "0 - Actor (self)" : (c.condition_target == 1 ? "1 - Invoker" : "2 - Extra target");
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(T("conditionTarget")) << "</div>"
                             << "<button class=\"searchable-trigger\" style=\"min-width:120dp;\" data-action=\"open-select\" data-kind=\"cond_target\" data-idx=\"" << ci << "\" data-val=\"" << static_cast<int>(c.condition_target) << "\">"
                             << "<span>" << EscapeXml(tgt_lbl) << "</span><span class=\"searchable-arrow\">v</span></button></div>";
                    }
                    auto field_lbl = [&](const ConditionFieldMeta& fm, const char* fb) {
                        const std::string& s = (settings_.lang == Lang::Hu) ? fm.label_hu : fm.label_en;
                        return s.empty() ? std::string(fb) : s;
                    };
                    if (meta.has_value1) {
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(field_lbl(meta.value1, "Value 1")) << "</div>"
                             << "<input type=\"text\" class=\"text\" data-input=\"cond-val\" data-cidx=\"" << ci << "\" data-vidx=\"1\" value=\"" << c.condition_value1 << "\" /></div>";
                    }
                    if (meta.has_value2) {
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(field_lbl(meta.value2, "Value 2")) << "</div>"
                             << "<input type=\"text\" class=\"text\" data-input=\"cond-val\" data-cidx=\"" << ci << "\" data-vidx=\"2\" value=\"" << c.condition_value2 << "\" /></div>";
                    }
                    if (meta.has_value3) {
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(field_lbl(meta.value3, "Value 3")) << "</div>"
                             << "<input type=\"text\" class=\"text\" data-input=\"cond-val\" data-cidx=\"" << ci << "\" data-vidx=\"3\" value=\"" << c.condition_value3 << "\" /></div>";
                    }
                    html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(T("elseGroup")) << "</div>"
                         << "<input type=\"text\" class=\"text\" data-input=\"cond-else\" data-cidx=\"" << ci << "\" value=\"" << c.else_group << "\" /></div>"
                         << "<div class=\"classic-cell\" style=\"justify-content:center;\"><div class=\"field-label\">" << EscapeXml(T("negativeCondition")) << "</div>"
                         << "<input type=\"checkbox\" class=\"checkbox\" data-action=\"toggle-cond-neg\" data-cidx=\"" << ci << "\"" << (c.negative_condition ? " checked=\"checked\"" : "") << " /></div>"
                         << "</div>";
                    if (settings_.save_mode == SaveMode::Auto) {
                        html << "<div class=\"auto-saved-lbl\">Auto-saved</div>";
                    } else {
                        html << "<button class=\"btn-primary\" style=\"width:100%;margin-top:4dp;\" data-action=\"save-cond\" data-cidx=\"" << ci << "\">" << EscapeXml(T("save")) << "</button>";
                    }
                    html << "</div>";
                }
                html << "<button class=\"full-dashed-btn\" data-action=\"add-cond\" data-ridx=\"" << g.rows[0] << "\">+ " << EscapeXml(T("addCondition")) << "</button>";
            }

            // Actions Section
            html << "<div class=\"section-divider\">" << EscapeXml(T("actions")) << " (" << g.rows.size() << ")</div>";
            for (size_t ri : g.rows) {
                const auto& r = scripts_[ri];
                auto act_params = GetActionParams(settings_.core_profile, r.action_type);
                auto tgt_params = GetTargetParams(settings_.core_profile, r.target_type);
                bool has_coords = TargetHasCoords(settings_.core_profile, r.target_type);
                std::string act_tip = GetActionTooltip(settings_.core_profile, r.action_type);
                std::string tgt_tip = GetTargetTooltip(settings_.core_profile, r.target_type);

                html << "<div class=\"glass-action action-card\" id=\"script-row-" << ri << "\">"
                     << "<div class=\"action-top-row\">"
                     << "<span class=\"badge badge-purple\">#" << r.id << "</span>";
                if (r.link) html << "<button class=\"btn-ghost\" data-action=\"follow-link\" data-from=\"" << r.id << "\" data-id=\"" << r.link << "\">LINK #" << r.link << "</button>";
                if (!row_back_.empty() && row_back_.back() != r.id)
                    html << "<button class=\"btn-ghost\" data-action=\"row-back\">" << L("Back", "Vissza") << "</button>";

                if (!is_compact) {
                    html << "<span class=\"pill-label\" style=\"margin-left:4dp;\">LINK:</span>"
                         << "<input type=\"text\" class=\"text\" style=\"width:52dp;padding:2dp 5dp;\" data-input=\"act-link\" data-ridx=\"" << ri << "\" value=\"" << r.link << "\" />";
                }

                html << "<button class=\"searchable-trigger flex1\" data-action=\"open-select\" data-kind=\"action\" data-idx=\"" << ri << "\" data-val=\"" << r.action_type << "\">"
                     << "<span>" << r.action_type << ": " << EscapeXml(GetActionLabel(settings_.core_profile, r.action_type)) << "</span>"
                     << "<span class=\"searchable-arrow\">v</span></button>"
                     << "<span style=\"color:#6e7681;\">-&gt;</span>"
                     << "<button class=\"searchable-trigger flex1\" data-action=\"open-select\" data-kind=\"target\" data-idx=\"" << ri << "\" data-val=\"" << static_cast<int>(r.target_type) << "\">"
                     << "<span>" << static_cast<int>(r.target_type) << ": " << EscapeXml(GetTargetLabel(settings_.core_profile, r.target_type)) << "</span>"
                     << "<span class=\"searchable-arrow\">v</span></button>";

                if (is_compact && (!act_tip.empty() || !tgt_tip.empty())) {
                    std::string tip = act_tip + ((!act_tip.empty() && !tgt_tip.empty()) ? " -> " : "") + tgt_tip;
                    html << "<span class=\"info-icon\" title=\"" << EscapeXml(tip) << "\">(i)</span>";
                }
                if (r.action_type == 80 && r.action_param1 > 0 && connected_) {
                    html << "<button class=\"btn-blue\" style=\"padding:3dp 8dp;font-size:11dp;\" data-action=\"open-actionlist\" data-from=\"" << r.id << "\" data-alid=\"" << r.action_param1 << "\">Actionlist #" << r.action_param1 << "</button>";
                }

                html << "<div class=\"card-right-actions\">"
                     << "<button class=\"hdr-icon-btn\" data-action=\"dup-action\" data-ridx=\"" << ri << "\" title=\"" << EscapeXml(T("duplicate")) << "\">D</button>"
                     << "<button class=\"hdr-icon-btn danger\" data-action=\"del-action\" data-ridx=\"" << ri << "\" title=\"" << EscapeXml(T("delete")) << "\">X</button>"
                     << "</div></div>";

                if (!is_compact && (!act_tip.empty() || !tgt_tip.empty())) {
                    std::string tip = act_tip + ((!act_tip.empty() && !tgt_tip.empty()) ? " -> " : "") + tgt_tip;
                    html << "<div class=\"tooltip-box\">" << EscapeXml(tip) << "</div>";
                }

                if (is_compact) {
                    if (!act_params.empty() || !tgt_params.empty() || has_coords) {
                        html << "<div class=\"compact-row\">";
                        for (const auto& p : act_params) {
                            int32_t v = (p.index == 1) ? r.action_param1 : (p.index == 2) ? r.action_param2 : (p.index == 3) ? r.action_param3 : (p.index == 4) ? r.action_param4 : (p.index == 5) ? r.action_param5 : r.action_param6;
                            html << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(p.label) << "</span>"
                                 << "<input type=\"text\" class=\"text pill-input\" data-input=\"act-param\" data-ridx=\"" << ri << "\" data-pidx=\"" << p.index << "\" value=\"" << v << "\" /></span>";
                        }
                        for (const auto& p : tgt_params) {
                            uint32_t v = (p.index == 1) ? r.target_param1 : (p.index == 2) ? r.target_param2 : (p.index == 3) ? r.target_param3 : r.target_param4;
                            html << "<span class=\"param-pill\"><span class=\"pill-label\">" << EscapeXml(p.label) << "</span>"
                                 << "<input type=\"text\" class=\"text pill-input\" data-input=\"tgt-param\" data-ridx=\"" << ri << "\" data-pidx=\"" << p.index << "\" value=\"" << v << "\" /></span>";
                        }
                        if (has_coords) {
                            html << "<span class=\"param-pill\"><span class=\"pill-label\">X</span><input type=\"text\" class=\"text pill-input\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"x\" value=\"" << FormatFloat(r.target_x) << "\" /></span>"
                                 << "<span class=\"param-pill\"><span class=\"pill-label\">Y</span><input type=\"text\" class=\"text pill-input\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"y\" value=\"" << FormatFloat(r.target_y) << "\" /></span>"
                                 << "<span class=\"param-pill\"><span class=\"pill-label\">Z</span><input type=\"text\" class=\"text pill-input\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"z\" value=\"" << FormatFloat(r.target_z) << "\" /></span>"
                                 << "<span class=\"param-pill\"><span class=\"pill-label\">O</span><input type=\"text\" class=\"text pill-input\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"o\" value=\"" << FormatFloat(r.target_o) << "\" /></span>";
                        }
                        html << "</div>";
                    }
                } else {
                    html << "<div class=\"classic-grid\">";
                    for (const auto& p : act_params) {
                        int32_t v = (p.index == 1) ? r.action_param1 : (p.index == 2) ? r.action_param2 : (p.index == 3) ? r.action_param3 : (p.index == 4) ? r.action_param4 : (p.index == 5) ? r.action_param5 : r.action_param6;
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(p.label) << "</div>"
                             << "<input type=\"text\" class=\"text\" data-input=\"act-param\" data-ridx=\"" << ri << "\" data-pidx=\"" << p.index << "\" value=\"" << v << "\" /></div>";
                    }
                    for (const auto& p : tgt_params) {
                        uint32_t v = (p.index == 1) ? r.target_param1 : (p.index == 2) ? r.target_param2 : (p.index == 3) ? r.target_param3 : r.target_param4;
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">" << EscapeXml(p.label) << "</div>"
                             << "<input type=\"text\" class=\"text\" data-input=\"tgt-param\" data-ridx=\"" << ri << "\" data-pidx=\"" << p.index << "\" value=\"" << v << "\" /></div>";
                    }
                    if (has_coords) {
                        html << "<div class=\"classic-cell\"><div class=\"field-label\">Target X</div><input type=\"text\" class=\"text\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"x\" value=\"" << FormatFloat(r.target_x) << "\" /></div>"
                             << "<div class=\"classic-cell\"><div class=\"field-label\">Target Y</div><input type=\"text\" class=\"text\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"y\" value=\"" << FormatFloat(r.target_y) << "\" /></div>"
                             << "<div class=\"classic-cell\"><div class=\"field-label\">Target Z</div><input type=\"text\" class=\"text\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"z\" value=\"" << FormatFloat(r.target_z) << "\" /></div>"
                             << "<div class=\"classic-cell\"><div class=\"field-label\">Target O</div><input type=\"text\" class=\"text\" data-input=\"tgt-coord\" data-ridx=\"" << ri << "\" data-axis=\"o\" value=\"" << FormatFloat(r.target_o) << "\" /></div>";
                    }
                    html << "<div class=\"classic-cell\" style=\"width:48%;\"><div class=\"field-label\">" << EscapeXml(T("comment")) << "</div>"
                         << "<input type=\"text\" class=\"text\" data-input=\"act-comment\" data-ridx=\"" << ri << "\" value=\"" << EscapeXml(r.comment) << "\" /></div>"
                         << "</div>";
                }

                if (settings_.save_mode == SaveMode::Auto) {
                    html << "<div class=\"auto-saved-lbl\">Auto-saved</div>";
                } else {
                    html << "<button class=\"btn-primary\" style=\"width:100%;margin-top:4dp;\" data-action=\"save-action\" data-ridx=\"" << ri << "\">" << EscapeXml(T("save")) << "</button>";
                }
                html << "</div>";
            }

            html << "<button class=\"full-dashed-btn\" data-action=\"add-action\" data-group=\"" << gi << "\">+ " << EscapeXml(T("addAction")) << "</button>"
                 << "</div>";
        }
        html << "</div>";
    }

    html << "<button class=\"full-dashed-btn\" style=\"padding:11dp;margin-top:10dp;\" data-action=\"add-new-event\">+ " << EscapeXml(T("newEvent")) << "</button>";

    el->SetInnerRML(html.str());
}

void EditorController::RenderSqlPreview() {
    auto* el = doc_->GetElementById("content-body");
    if (!el) return;

    std::string sql = GenerateFullExportSQL(settings_.core_profile, scripts_, conditions_, false);
    std::ostringstream html;
    html << "<div class=\"glass-card sql-panel\">"
         << "<div class=\"sql-header\">"
         << "<div class=\"topbar-left\">"
         << "<span class=\"badge badge-green\">SQL</span>"
         << "<span style=\"color:#8b949e;font-size:12dp;\">" << scripts_.size() << " rows";
    if (!conditions_.empty()) html << " + " << conditions_.size() << " conditions";
    html << " (" << (settings_.core_profile == CoreProfile::HeronCore ? "HeronCore" : "TrinityCore") << ")</span>"
         << "</div>"
         << "<div class=\"topbar-right\">"
         << "<button class=\"btn-ghost\" data-action=\"copy-sql\">" << EscapeXml(T("copy")) << "</button>"
         << "<button class=\"btn-primary\" data-action=\"export-sql\">" << EscapeXml(T("exportFile")) << "</button>"
         << "</div></div>"
         << "<div class=\"sql-code-box\">";

    if (scripts_.empty()) {
        html << "<div style=\"text-align:center;color:#6e7681;padding-top:40dp;\">No scripts loaded.</div>";
    } else {
        html << HighlightSqlToRml(sql);
    }

    html << "</div></div>";
    el->SetInnerRML(html.str());
}

void EditorController::RenderModal() {
    if (!doc_) return;
    auto* root = doc_->GetElementById("modal-root");
    if (!root) return;

    if (active_modal_ == ModalType::None) {
        root->SetInnerRML("");
        return;
    }

    std::ostringstream html;
    html << "<div class=\"modal-overlay\" data-action=\"close-modal\">";

    if (active_modal_ == ModalType::SaveReview) {
        html << "<div class=\"modal-box wide\" data-action=\"stop-prop\"><div class=\"modal-header\"><div class=\"modal-title\">"
             << L("Review database save", "Adatbázismentés ellenőrzése") << "</div></div><div class=\"modal-body\">";
        for (const auto& issue : review_issues_) {
            html << "<div class=\"msg-banner" << (issue.warning ? "" : " error") << "\">";
            if (issue.row >= 0) html << "<button class=\"btn-ghost\" data-action=\"jump-row\" data-id=\"" << issue.row << "\">#" << issue.row << "</button> ";
            html << (issue.warning ? L("Warning: ", "Figyelmeztetés: ") : L("Error: ", "Hiba: ")) << EscapeXml(issue.message) << "</div>";
        }
        if (review_busy_) html << "<p>" << L("Working…", "Folyamatban…") << "</p>";
        if (!review_error_.empty()) html << "<div class=\"msg-banner error\">" << EscapeXml(review_error_) << "</div>";
        if (review_) {
            if (review_->conflict) html << "<div class=\"msg-banner error\">" << L("Database changed since loading. Reload and reconcile your edits before saving.", "Az adatbázis megváltozott a betöltés óta. Mentés előtt töltsd újra az adatokat és egyeztesd a módosításaidat.") << "</div>";
            if (review_->changes.empty()) html << "<p>" << L("No database changes.", "Nincs adatbázis-változás.") << "</p>";
            for (const auto& c : review_->changes) {
                html << "<div class=\"glass-action action-card\"><strong>" << (c.kind == '+' ? L("Added", "Hozzáadva") : c.kind == '-' ? L("Deleted", "Törölve") : L("Modified", "Módosítva")) << "</strong>";
                if (!c.before.empty()) html << "<div style=\"white-space:pre-wrap;\">- " << EscapeXml(c.before) << "</div>";
                if (!c.after.empty()) html << "<div style=\"white-space:pre-wrap;\">+ " << EscapeXml(c.after) << "</div>";
                html << "</div>";
            }
        }
        html << "</div><div class=\"modal-footer\"><button class=\"btn-ghost\" data-action=\"close-modal\">" << EscapeXml(T("close")) << "</button>";
        if (!review_busy_ && MatchesReview() && !review_->conflict && !review_->changes.empty())
            html << "<button class=\"btn-green\" data-action=\"confirm-save\">" << EscapeXml(T("saveToDb")) << "</button>";
        html << "</div></div>";
    } else if (active_modal_ == ModalType::Options) {
        bool is_hc = settings_.core_profile == CoreProfile::HeronCore;
        html << "<div class=\"modal-box\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-purple\">*</span><span>" << EscapeXml(T("options")) << "</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">"
             << "<div class=\"opt-section\"><div class=\"field-label\">" << EscapeXml(T("coreProfile")) << "</div>"
             << "<div class=\"toggle-group\">"
             << "<button class=\"toggle-btn" << (is_hc ? " active" : "") << "\" data-action=\"set-core\" data-val=\"heroncore\">" << EscapeXml(T("heronCore")) << "</button>"
             << "<button class=\"toggle-btn" << (!is_hc ? " active" : "") << "\" data-action=\"set-core\" data-val=\"trinitycore\">" << EscapeXml(T("trinityCore")) << "</button>"
             << "</div></div>"
             << "<div class=\"opt-section\"><div class=\"field-label\">" << EscapeXml(T("saveMode")) << "</div>"
             << "<div class=\"toggle-group\">"
             << "<button class=\"toggle-btn" << (settings_.save_mode == SaveMode::Manual ? " active" : "") << "\" data-action=\"set-savemode\" data-val=\"manual\">" << EscapeXml(T("manual")) << "</button>"
             << "<button class=\"toggle-btn" << (settings_.save_mode == SaveMode::Auto ? " active" : "") << "\" data-action=\"set-savemode\" data-val=\"auto\">" << EscapeXml(T("auto")) << "</button>"
             << "</div></div>"
             << "<div class=\"opt-section\"><div class=\"field-label\">" << EscapeXml(T("uiStyle")) << "</div>"
             << "<div class=\"toggle-group\">"
             << "<button class=\"toggle-btn" << (settings_.ui_style == UiStyle::Compact ? " active" : "") << "\" data-action=\"set-uistyle\" data-val=\"compact\">" << EscapeXml(T("compact")) << "</button>"
             << "<button class=\"toggle-btn" << (settings_.ui_style == UiStyle::Classic ? " active" : "") << "\" data-action=\"set-uistyle\" data-val=\"classic\">" << EscapeXml(T("classic")) << "</button>"
             << "</div></div>"
             << "<div class=\"opt-section\"><div class=\"field-label\">" << EscapeXml(T("theme")) << "</div>"
             << "<div class=\"toggle-group\">"
             << "<button class=\"toggle-btn" << (settings_.theme == Theme::Dark ? " active" : "") << "\" data-action=\"set-theme\" data-val=\"dark\">" << EscapeXml(T("dark")) << "</button>"
             << "<button class=\"toggle-btn" << (settings_.theme == Theme::Light ? " active" : "") << "\" data-action=\"set-theme\" data-val=\"light\">" << EscapeXml(T("light")) << "</button>"
             << "</div></div>"
             << "<div class=\"opt-section\"><div class=\"field-label\">" << EscapeXml(T("language")) << "</div>"
             << "<div class=\"toggle-group\">"
             << "<button class=\"toggle-btn" << (settings_.lang == Lang::En ? " active" : "") << "\" data-action=\"set-lang\" data-val=\"en\">EN</button>"
             << "<button class=\"toggle-btn" << (settings_.lang == Lang::Hu ? " active" : "") << "\" data-action=\"set-lang\" data-val=\"hu\">HU</button>"
             << "</div></div></div>"
             << "<div class=\"modal-footer\"><button class=\"btn-primary\" data-action=\"close-modal\">" << EscapeXml(T("close")) << "</button></div>"
             << "</div>";
    } else if (active_modal_ == ModalType::Db) {
        html << "<div class=\"modal-box\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-blue\">DB</span><span>" << EscapeXml(T("dbConnection")) << "</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">"
             << "<div class=\"form-row-2\">"
             << "<div class=\"field-col\"><div class=\"field-label\">" << EscapeXml(T("host")) << "</div><input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"db-host\" value=\"" << EscapeXml(modal_db_.host) << "\" /></div>"
             << "<div class=\"field-col\" style=\"margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("port")) << "</div><input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"db-port\" value=\"" << modal_db_.port << "\" /></div>"
             << "</div><div class=\"form-row-2\">"
             << "<div class=\"field-col\"><div class=\"field-label\">" << EscapeXml(T("user")) << "</div><input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"db-user\" value=\"" << EscapeXml(modal_db_.user) << "\" /></div>"
             << "<div class=\"field-col\" style=\"margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("password")) << "</div><input type=\"password\" class=\"password\" style=\"width:100%;\" data-input=\"db-pass\" value=\"" << EscapeXml(modal_db_.password) << "\" /></div>"
             << "</div>"
             << "<div class=\"field-col\" style=\"margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("dbName")) << "</div><input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"db-name\" value=\"" << EscapeXml(modal_db_.database) << "\" /></div>";
        if (!modal_db_msg_.empty()) {
            html << "<div class=\"msg-banner " << (modal_db_ok_ ? "success" : "error") << "\">" << EscapeXml(modal_db_msg_) << "</div>";
        }
        html << "</div><div class=\"modal-footer\">"
             << "<button class=\"btn-ghost\" data-action=\"close-modal\">" << EscapeXml(T("cancel")) << "</button>"
             << "<button class=\"btn-ghost\" data-action=\"db-test\">" << (modal_db_busy_ ? "..." : "Test") << "</button>"
             << "<button class=\"btn-primary\" data-action=\"db-connect\">" << (modal_db_busy_ ? "..." : EscapeXml(T("connect"))) << "</button>"
             << "</div></div>";
    } else if (active_modal_ == ModalType::NewScript) {
        const auto& src_types = GetSourceTypes(settings_.core_profile);
        const ScriptTemplate* pending_tpl = pending_template_id_.empty() ? nullptr : FindTemplateById(pending_template_id_);
        std::string title = pending_tpl
            ? (settings_.lang == Lang::Hu ? pending_tpl->name_hu : pending_tpl->name_en)
            : T("newScript");
        html << "<div class=\"modal-box\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-purple\">+</span><span>" << EscapeXml(title) << "</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">"
             << "<div class=\"field-col\" style=\"margin-bottom:12dp;margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("entryGuid")) << "</div>"
             << "<input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"new-entry\" value=\"" << EscapeXml(new_script_entry_) << "\" /></div>";
        if (!pending_tpl) {
            html << "<div class=\"field-col\" style=\"margin-right:0;\"><div class=\"field-label\">Source Type</div>"
                 << "<select style=\"width:100%;\" data-input=\"new-type\">";
            for (const auto& st : src_types) {
                html << "<option value=\"" << st.value << "\"" << (st.value == new_script_type_ ? " selected" : "") << ">" << EscapeXml(st.label) << "</option>";
            }
            html << "</select></div>";
        } else {
            html << "<div class=\"msg-banner success\">" << pending_tpl->rows.size() << " " << EscapeXml(T("rows"))
                 << " · " << EscapeXml(GetSourceTypeLabel(settings_.core_profile, pending_tpl->source_type)) << "</div>";
        }
        html << "</div>"
             << "<div class=\"modal-footer\">"
             << "<button class=\"btn-ghost\" data-action=\"close-modal\">" << EscapeXml(T("cancel")) << "</button>"
             << "<button class=\"btn-primary\" data-action=\"confirm-new-script\">" << EscapeXml(T("create")) << "</button>"
             << "</div></div>";
    } else if (active_modal_ == ModalType::SaveTemplate) {
        html << "<div class=\"modal-box\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-cyan\">+</span><span>" << EscapeXml(T("saveAsTemplate")) << "</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">"
             << "<div class=\"field-col\" style=\"margin-bottom:10dp;margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("templateName")) << "</div>"
             << "<input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"save-tpl-name\" value=\"" << EscapeXml(save_tpl_name_) << "\" /></div>"
             << "<div class=\"field-col\" style=\"margin-bottom:10dp;margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("templateCategory")) << "</div>"
             << "<select style=\"width:100%;\" data-input=\"save-tpl-cat\">";
        static const char* cats[] = {"Custom", "Combat", "Quest", "GameObject", "Actionlist", "RP & Emote", "Waypoint", "Phasing"};
        for (const char* c : cats) {
            html << "<option value=\"" << c << "\"" << (save_tpl_cat_ == c ? " selected" : "") << ">" << c << "</option>";
        }
        html << "</select></div>"
             << "<div class=\"field-col\" style=\"margin-right:0;\"><div class=\"field-label\">" << EscapeXml(T("templateDesc")) << "</div>"
             << "<input type=\"text\" class=\"text\" style=\"width:100%;\" data-input=\"save-tpl-desc\" value=\"" << EscapeXml(save_tpl_desc_) << "\" /></div>"
             << "</div><div class=\"modal-footer\">"
             << "<button class=\"btn-ghost\" data-action=\"close-modal\">" << EscapeXml(T("cancel")) << "</button>"
             << "<button class=\"btn-primary\" data-action=\"confirm-save-tpl\">" << EscapeXml(T("save")) << "</button>"
             << "</div></div>";
    } else if (active_modal_ == ModalType::Import) {
        html << "<div class=\"modal-box wide\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-green\">Import</span><span>Import SQL Script</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">"
             << "<div class=\"field-label\">SQL Input</div>"
             << "<textarea rows=\"9\" style=\"width:100%;height:170dp;font-family:Consolas;font-size:12dp;margin-bottom:8dp;\" data-input=\"import-sql\">" << EscapeXml(import_sql_) << "</textarea>"
             << "<div class=\"topbar-left\" style=\"margin-bottom:8dp;\">"
             << "<button class=\"btn-blue\" data-action=\"import-browse\">Browse .sql</button>"
             << "<button class=\"btn-ghost\" data-action=\"import-parse\">Parse SQL</button>";
        if (!import_parsed_.scripts.empty() && connected_) {
            html << "<button class=\"btn-ghost\" data-action=\"import-compare\">Compare with Existing</button>";
        }
        html << "</div>";
        if (!import_msg_.empty()) {
            html << "<div class=\"msg-banner " << (import_ok_ ? "success" : "error") << "\">" << EscapeXml(import_msg_) << "</div>";
        }
        if (!import_parsed_.scripts.empty()) {
            html << "<div class=\"glass-action\" style=\"padding:10dp;margin-top:10dp;\">"
                 << "<b>Parsed:</b> " << import_parsed_.scripts.size() << " rows, " << import_parsed_.conditions.size()
                 << " conditions (Entry: " << import_parsed_.scripts[0].entryorguid << ", Type: " << static_cast<int>(import_parsed_.scripts[0].source_type) << ")";
            if (import_show_compare_) {
                html << "<br/><b>Existing in DB:</b> " << import_existing_scripts_.size() << " rows, " << import_existing_conds_.size() << " conditions";
            }
            html << "</div>";
        }
        html << "</div><div class=\"modal-footer\">"
             << "<button class=\"btn-ghost\" data-action=\"close-modal\">" << EscapeXml(T("cancel")) << "</button>";
        if (!import_parsed_.scripts.empty()) {
            html << "<button class=\"btn-primary\" data-action=\"import-apply\">" << EscapeXml(T("import")) << "</button>";
        }
        html << "</div></div>";
    } else if (active_modal_ == ModalType::ActionList) {
        html << "<div class=\"modal-box wide\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-purple\">*</span><span>" << EscapeXml(T("timedActionlist")) << " #" << action_list_id_ << "</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">";
        if (action_list_loading_) {
            html << "<div style=\"padding:20dp;text-align:center;color:#8b949e;\">Loading...</div>";
        } else if (!action_list_err_.empty()) {
            html << "<div class=\"msg-banner error\">" << EscapeXml(action_list_err_) << "</div>";
        } else if (action_list_rows_.empty()) {
            html << "<div style=\"padding:20dp;text-align:center;color:#8b949e;\">" << EscapeXml(T("noActionsInList")) << "</div>";
        } else {
            for (size_t i = 0; i < action_list_rows_.size(); ++i) {
                const auto& r = action_list_rows_[i];
                html << "<div class=\"glass-action action-card\">"
                     << "<div class=\"action-top-row\">"
                     << "<span class=\"badge badge-purple\">#" << r.id << "</span>"
                     << "<span class=\"badge badge-blue\">" << EscapeXml(GetActionLabel(settings_.core_profile, r.action_type)) << "</span>"
                     << "<span style=\"color:#6e7681;\">-&gt;</span>"
                     << "<span class=\"badge badge-green\">" << EscapeXml(GetTargetLabel(settings_.core_profile, r.target_type)) << "</span>"
                     << "<span style=\"color:#8b949e;font-size:11dp;\">Init: " << r.event_param1 << "-" << r.event_param2 << "ms | P1=" << r.action_param1 << "</span>"
                     << "</div></div>";
            }
        }
        html << "</div><div class=\"modal-footer\">"
             << "<button class=\"btn-blue\" data-action=\"open-al-in-editor\" data-alid=\"" << action_list_id_ << "\">Open in Main Editor</button>"
             << "<button class=\"btn-primary\" data-action=\"close-modal\">" << EscapeXml(T("close")) << "</button>"
             << "</div></div>";
    } else if (active_modal_ == ModalType::ClearConfirm) {
        html << "<div class=\"modal-box\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-orange\">!</span><span>" << EscapeXml(T("clear")) << "</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\"><p>" << EscapeXml(T("clearConfirm")) << "</p></div>"
             << "<div class=\"modal-footer\">"
             << "<button class=\"btn-ghost\" data-action=\"close-modal\">" << EscapeXml(T("clearCancel")) << "</button>"
             << "<button class=\"btn-blue\" data-action=\"clear-export\">" << EscapeXml(T("clearExportSql")) << "</button>"
             << (connected_ ? "<button class=\"btn-green\" data-action=\"clear-save\">" + EscapeXml(T("clearSaveDb")) + "</button>" : "")
             << "<button class=\"btn-danger\" data-action=\"clear-discard\">" << EscapeXml(T("discard")) << "</button>"
             << "</div></div>";
    } else if (active_modal_ == ModalType::AiWarning) {
        html << "<div class=\"modal-box\" data-action=\"stop-prop\">"
             << "<div class=\"modal-header\"><div class=\"modal-title\"><span class=\"badge badge-orange\">AIName</span><span>Creature AIName Warning</span></div>"
             << "<button class=\"hdr-icon-btn\" data-action=\"close-modal\">X</button></div>"
             << "<div class=\"modal-body\">"
             << "<p>Creature <b>" << EscapeXml(ai_warn_info_.name) << "</b> (Entry " << ai_warn_info_.entry << ") currently has AIName = \""
             << EscapeXml(ai_warn_info_.ainame) << "\" (expected \"SmartAI\").</p>"
             << "</div><div class=\"modal-footer\">"
             << "<button class=\"btn-primary\" data-action=\"dismiss-ai-warn\">OK</button>"
             << "</div></div>";
    }

    html << "</div>";
    root->SetInnerRML(html.str());
}

void EditorController::RenderPopup() {
    if (!doc_) return;
    auto* root = doc_->GetElementById("popup-root");
    if (!root) return;

    if (active_popup_ == PopupType::None) {
        root->SetInnerRML("");
        return;
    }

    std::ostringstream html;
    html << "<div class=\"popup-backdrop\" data-action=\"close-popup\">";

    if (active_popup_ == PopupType::SearchSelect) {
        std::vector<EnumOption> opts;
        std::function<std::string(int)> get_tip;
        if (select_kind_ == SelectKind::Event) {
            opts = GetEvents(settings_.core_profile);
            get_tip = [&](int v) { return GetEventTooltip(settings_.core_profile, v); };
        } else if (select_kind_ == SelectKind::Action) {
            opts = GetActions(settings_.core_profile);
            get_tip = [&](int v) { return GetActionTooltip(settings_.core_profile, v); };
        } else if (select_kind_ == SelectKind::Target) {
            opts = GetTargets(settings_.core_profile);
            get_tip = [&](int v) { return GetTargetTooltip(settings_.core_profile, v); };
        } else if (select_kind_ == SelectKind::Condition) {
            opts = GetConditionTypes(settings_.core_profile);
            get_tip = [&](int v) { return GetConditionTooltip(settings_.core_profile, v); };
        } else {
            opts = {
                {0, "Actor (self)", "The creature or gameobject running the SmartAI script"},
                {1, "Invoker", "The unit or player that triggered the event"},
                {2, "Extra target", "Third target slot"},
            };
            get_tip = [&](int v) {
                for (const auto& o : opts) if (o.value == v) return o.comment;
                return std::string{};
            };
        }

        std::string f = ToLower(select_filter_);
        html << "<div class=\"floating-popup\" style=\"left:" << popup_x_ << "dp;top:" << popup_y_ << "dp;\" data-action=\"stop-prop\">"
             << "<input type=\"text\" id=\"popup-search-input\" class=\"text\" style=\"width:100%;\" data-input=\"popup-filter\" placeholder=\"Search...\" value=\"" << EscapeXml(select_filter_) << "\" />"
             << "<div class=\"popup-list\">";

        for (const auto& o : opts) {
            std::string title = std::to_string(o.value) + ": " + o.label;
            std::string tip = get_tip(o.value);
            if (!f.empty()) {
                std::string hay = ToLower(title + " " + tip + " " + o.comment);
                if (hay.find(f) == std::string::npos) continue;
            }
            html << "<div class=\"popup-item" << (o.value == select_current_val_ ? " selected" : "") << "\" data-action=\"pick-select\" data-val=\"" << o.value << "\">"
                 << "<div class=\"popup-item-title\">" << EscapeXml(title) << "</div>";
            if (!tip.empty()) {
                html << "<div class=\"popup-item-sub\">" << EscapeXml(tip) << "</div>";
            }
            html << "</div>";
        }
        html << "</div></div>";
    } else if (active_popup_ == PopupType::Flags) {
        auto groups = GroupByEvent(scripts_);
        uint32_t cur_flags = (flags_group_idx_ < groups.size()) ? groups[flags_group_idx_].event_flags : 0;
        const auto& flags = GetEventFlags(settings_.core_profile);

        html << "<div class=\"floating-popup\" style=\"left:" << popup_x_ << "dp;top:" << popup_y_ << "dp;width:360dp;\" data-action=\"stop-prop\">"
             << "<div class=\"field-label\" style=\"margin-bottom:6dp;\">" << EscapeXml(T("flags")) << " (" << cur_flags << ")</div>"
             << "<div class=\"flags-grid\">";
        for (const auto& fl : flags) {
            bool active = (cur_flags & static_cast<uint32_t>(fl.value)) != 0;
            html << "<button class=\"flag-chip" << (active ? " active" : "") << "\" data-action=\"toggle-flag\" data-val=\"" << fl.value
                 << "\" title=\"" << EscapeXml(fl.comment) << "\">" << EscapeXml(fl.label) << "</button>";
        }
        html << "</div></div>";
    } else if (active_popup_ == PopupType::RecentMenu) {
        html << "<div class=\"floating-popup\" style=\"left:" << popup_x_ << "dp;top:" << popup_y_ << "dp;width:160dp;\" data-action=\"stop-prop\">"
             << "<div class=\"popup-item\" data-action=\"ctx-open\"><div class=\"popup-item-title\">" << EscapeXml(T("open")) << "</div></div>"
             << "<div class=\"popup-item\" data-action=\"ctx-remove\"><div class=\"popup-item-title\" style=\"color:#f85149;\">" << EscapeXml(T("remove")) << "</div></div>"
             << "</div>";
    }

    html << "</div>";
    root->SetInnerRML(html.str());

    if (active_popup_ == PopupType::SearchSelect) {
        if (auto* inp = doc_->GetElementById("popup-search-input")) {
            inp->Focus();
        }
    }
}

void EditorController::RenderToast() {
    if (!doc_) return;
    auto* root = doc_->GetElementById("toast-root");
    if (!root) return;
    if (toast_msg_.empty()) {
        root->SetInnerRML("");
        return;
    }
    root->SetInnerRML("<div class=\"toast " + EscapeXml(toast_kind_) + "\">" + EscapeXml(toast_msg_) + "</div>");
}

void EditorController::OnDomEvent(Rml::Event& ev) {
    auto* target = ev.GetTargetElement();
    if (!target) return;

    if (ev.GetId() == Rml::EventId::Mousedown) {
        int btn = ev.GetParameter<int>("button", 0);
        if (btn == 1) { // right-click on recent item
            Rml::String act;
            if (auto* el = FindAncestorWithAttr(target, "data-action", act)) {
                if (act == "open-recent") {
                    int64_t e = ParseI64(el->GetAttribute<Rml::String>("data-entry", "0"));
                    uint8_t st = static_cast<uint8_t>(ParseInt(el->GetAttribute<Rml::String>("data-type", "0")));
                    int mx = ev.GetParameter<int>("mouse_x", 100);
                    int my = ev.GetParameter<int>("mouse_y", 100);
                    OpenRecentContextMenu(mx, my, e, st);
                    ev.StopPropagation();
                }
            }
        }
        return;
    }

    if (ev.GetId() == Rml::EventId::Click) {
        HandleClick(target, ev.GetParameter<int>("button", 0));
        return;
    }

    if (ev.GetId() == Rml::EventId::Change) {
        HandleInputChange(target, false);
        return;
    }

    if (ev.GetId() == Rml::EventId::Keydown) {
        int key = ev.GetParameter<int>("key_identifier", 0);
        if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER) {
            HandleInputChange(target, true);
        }
    }
}

void EditorController::HandleClick(Rml::Element* target, int /*mouse_button*/) {
    Rml::String action;
    Rml::Element* el = FindAncestorWithAttr(target, "data-action", action);
    if (!el) return;

    if (action == "confirm-save") { ConfirmSave(); return; }
    if (action == "jump-row" || action == "follow-link") {
        if (action == "follow-link") row_back_.push_back(static_cast<uint16_t>(ParseInt(el->GetAttribute<Rml::String>("data-from", "0"))));
        JumpToRow(static_cast<uint16_t>(ParseInt(el->GetAttribute<Rml::String>("data-id", "0"))));
        return;
    }
    if (action == "row-back" && !row_back_.empty()) {
        auto id = row_back_.back();
        row_back_.pop_back();
        JumpToRow(id);
        return;
    }
    if (action == "stop-prop") return;
    if (action == "close-modal") {
        if (active_modal_ == ModalType::SaveReview && review_busy_) return;
        if (active_modal_ == ModalType::ActionList && action_list_origin_) { JumpToRow(*action_list_origin_); return; }
        active_modal_ = ModalType::None; RenderModal(); return;
    }
    if (action == "close-popup") { active_popup_ = PopupType::None; RenderPopup(); return; }

    // Sidebar / Options / DB
    if (action == "open-options") { active_modal_ = ModalType::Options; RenderModal(); return; }
    if (action == "collapse-sidebar") { sidebar_collapsed_ = true; RenderSidebar(); RenderTopbar(); return; }
    if (action == "expand-sidebar") { sidebar_collapsed_ = false; RenderSidebar(); RenderTopbar(); return; }
    if (action == "open-db") {
        modal_db_ = settings_.db;
        modal_db_msg_.clear();
        active_modal_ = ModalType::Db;
        RenderModal();
        return;
    }
    if (action == "quick-connect") {
        if (!settings_.has_saved_db) {
            active_modal_ = ModalType::Db;
            RenderModal();
            return;
        }
        DbConfig cfg = settings_.db;
        RunAsyncDb([this, cfg]() {
            std::string msg;
            bool ok = db_.Connect(cfg, msg);
            return [this, ok, msg, cfg]() {
                connected_ = ok;
                ShowToast(msg, ok ? "success" : "error");
                RenderSidebar();
                RenderTopbar();
                if (IsWelcomeView()) RenderWelcome();
            };
        });
        return;
    }
    if (action == "toggle-core") {
        settings_.core_profile = (settings_.core_profile == CoreProfile::HeronCore)
            ? CoreProfile::TrinityCore : CoreProfile::HeronCore;
        storage_.SaveSettings(settings_);
        RenderAll();
        ShowToast(settings_.core_profile == CoreProfile::HeronCore
            ? "Switched to HeronCore Compatibility mode"
            : "Switched to TrinityCore / BfaCore mode", "info");
        return;
    }
    if (action == "toggle-theme") {
        settings_.theme = (settings_.theme == Theme::Dark) ? Theme::Light : Theme::Dark;
        storage_.SaveSettings(settings_);
        ApplyBodyThemeClass();
        RenderSidebar();
        return;
    }
    if (action == "toggle-lang") {
        settings_.lang = (settings_.lang == Lang::En) ? Lang::Hu : Lang::En;
        storage_.SaveSettings(settings_);
        RenderAll();
        return;
    }
    if (action == "toggle-uistyle") {
        settings_.ui_style = (settings_.ui_style == UiStyle::Compact) ? UiStyle::Classic : UiStyle::Compact;
        storage_.SaveSettings(settings_);
        RenderEditor();
        return;
    }
    if (action == "toggle-fullscreen") {
        if (toggle_fullscreen_) toggle_fullscreen_();
        RenderTopbar();
        return;
    }
    if (action == "undo") { Undo(); return; }
    if (action == "redo") { Redo(); return; }

    // Options modal toggles
    if (action == "set-core") {
        settings_.core_profile = CoreProfileFromString(el->GetAttribute<Rml::String>("data-val", "heroncore"));
        storage_.SaveSettings(settings_);
        RenderAll();
        return;
    }
    if (action == "set-savemode") {
        settings_.save_mode = (el->GetAttribute<Rml::String>("data-val", "auto") == "manual") ? SaveMode::Manual : SaveMode::Auto;
        storage_.SaveSettings(settings_);
        RenderContent();
        RenderModal();
        return;
    }
    if (action == "set-uistyle") {
        settings_.ui_style = (el->GetAttribute<Rml::String>("data-val", "compact") == "classic") ? UiStyle::Classic : UiStyle::Compact;
        storage_.SaveSettings(settings_);
        RenderContent();
        RenderModal();
        return;
    }
    if (action == "set-theme") {
        settings_.theme = (el->GetAttribute<Rml::String>("data-val", "dark") == "light") ? Theme::Light : Theme::Dark;
        storage_.SaveSettings(settings_);
        ApplyBodyThemeClass();
        RenderModal();
        return;
    }
    if (action == "set-lang") {
        settings_.lang = (el->GetAttribute<Rml::String>("data-val", "en") == "hu") ? Lang::Hu : Lang::En;
        storage_.SaveSettings(settings_);
        RenderAll();
        return;
    }

    // DB modal actions
    if (action == "db-test") {
        DbConfig cfg = modal_db_;
        modal_db_busy_ = true;
        RenderModal();
        RunAsyncDb([this, cfg]() {
            std::string msg;
            bool ok = db_.TestConnection(cfg, msg);
            return [this, ok, msg]() {
                modal_db_busy_ = false;
                modal_db_ok_ = ok;
                modal_db_msg_ = msg;
                RenderModal();
            };
        });
        return;
    }
    if (action == "db-connect") {
        DbConfig cfg = modal_db_;
        modal_db_busy_ = true;
        RenderModal();
        RunAsyncDb([this, cfg]() {
            std::string msg;
            bool ok = db_.Connect(cfg, msg);
            return [this, ok, msg, cfg]() {
                modal_db_busy_ = false;
                modal_db_ok_ = ok;
                modal_db_msg_ = msg;
                if (ok) {
                    connected_ = true;
                    settings_.db = cfg;
                    settings_.has_saved_db = true;
                    storage_.SaveSettings(settings_);
                    active_modal_ = ModalType::None;
                    ShowToast(msg, "success");
                    RenderAll();
                } else {
                    RenderModal();
                }
            };
        });
        return;
    }

    // Search modes & triggers
    auto parse_mode = [](const std::string& m) {
        if (m == "name") return SearchMode::Name;
        if (m == "action") return SearchMode::Action;
        if (m == "event") return SearchMode::Event;
        return SearchMode::Entry;
    };
    if (action == "sb-mode") {
        sidebar_search_mode_ = parse_mode(el->GetAttribute<Rml::String>("data-val", "entry"));
        if (sidebar_search_mode_ == SearchMode::Name && sidebar_search_type_ > 1) sidebar_search_type_ = 0;
        RenderSidebar();
        return;
    }
    if (action == "sb-search") {
        if (sidebar_search_mode_ == SearchMode::Name && !sidebar_search_name_.empty()) {
            DoSearchName(sidebar_search_name_, sidebar_search_type_);
        } else if (sidebar_search_mode_ == SearchMode::Action) {
            DoSearchActionOrEvent("action", sidebar_search_ae_val_, sidebar_search_type_);
        } else if (sidebar_search_mode_ == SearchMode::Event) {
            DoSearchActionOrEvent("event", sidebar_search_ae_val_, sidebar_search_type_);
        } else {
            int64_t e = ParseI64(sidebar_search_entry_, 0);
            if (e != 0) DoSearchEntry(e, sidebar_search_type_);
        }
        return;
    }
    if (action == "pick-search-page") {
        size_t pg = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-page", "0")));
        LoadNameSearchPage(pg);
        return;
    }

    // Templates actions
    if (action == "tpl-cat") {
        template_category_ = el->GetAttribute<Rml::String>("data-val", "All");
        RenderTemplates();
        return;
    }
    if (action == "use-template") {
        std::string tid = el->GetAttribute<Rml::String>("data-tpl", "");
        if (const auto* tpl = FindTemplateById(tid)) {
            if (current_entry_ != 0 && scripts_.empty()) {
                ApplyTemplateAsNew(tid, current_entry_);
            } else {
                pending_template_id_ = tid;
                new_script_entry_ = current_entry_ != 0 ? std::to_string(current_entry_) : "90001";
                new_script_type_ = tpl->source_type;
                active_modal_ = ModalType::NewScript;
                RenderModal();
            }
        }
        return;
    }
    if (action == "append-template") {
        AppendTemplateToActive(el->GetAttribute<Rml::String>("data-tpl", ""));
        return;
    }
    if (action == "open-save-tpl") {
        save_tpl_name_ = "Custom Script " + std::to_string(current_entry_);
        save_tpl_desc_.clear();
        save_tpl_cat_ = "Custom";
        active_modal_ = ModalType::SaveTemplate;
        RenderModal();
        return;
    }
    if (action == "confirm-save-tpl") {
        SaveCurrentAsCustomTemplate();
        return;
    }
    if (action == "del-tpl") {
        DeleteCustomTemplate(el->GetAttribute<Rml::String>("data-tpl", ""));
        return;
    }

    // Recent scripts
    if (action == "open-recent") {
        int64_t e = ParseI64(el->GetAttribute<Rml::String>("data-entry", "0"));
        uint8_t st = static_cast<uint8_t>(ParseInt(el->GetAttribute<Rml::String>("data-type", "0")));
        DoSearchEntry(e, st);
        return;
    }
    if (action == "del-recent") {
        int64_t e = ParseI64(el->GetAttribute<Rml::String>("data-entry", "0"));
        uint8_t st = static_cast<uint8_t>(ParseInt(el->GetAttribute<Rml::String>("data-type", "0")));
        storage_.RemoveCachedScript(e, st);
        recent_scripts_ = storage_.LoadRecentScripts();
        RenderWelcome();
        return;
    }
    if (action == "ctx-open") {
        active_popup_ = PopupType::None;
        DoSearchEntry(ctx_entry_, ctx_source_type_);
        RenderPopup();
        return;
    }
    if (action == "ctx-remove") {
        storage_.RemoveCachedScript(ctx_entry_, ctx_source_type_);
        recent_scripts_ = storage_.LoadRecentScripts();
        active_popup_ = PopupType::None;
        RenderPopup();
        RenderWelcome();
        return;
    }

    // New Script
    if (action == "new-script") {
        if (current_entry_ == 0) {
            pending_template_id_.clear();
            new_script_entry_.clear();
            new_script_type_ = 0;
            active_modal_ = ModalType::NewScript;
            RenderModal();
        } else {
            CreateNewScript(current_entry_, current_source_type_);
        }
        return;
    }
    if (action == "confirm-new-script") {
        int64_t e = ParseI64(new_script_entry_, 0);
        if (e != 0) {
            active_modal_ = ModalType::None;
            if (!pending_template_id_.empty()) {
                std::string tid = pending_template_id_;
                pending_template_id_.clear();
                ApplyTemplateAsNew(tid, e);
            } else {
                CreateNewScript(e, new_script_type_);
            }
            RenderModal();
        } else {
            ShowToast("Enter a valid Entry / GUID", "error");
        }
        return;
    }

    // Topbar
    if (action == "tab-editor") { active_tab_ = ActiveTab::Editor; RenderTopbar(); RenderContent(); return; }
    if (action == "tab-templates") { active_tab_ = ActiveTab::Templates; RenderTopbar(); RenderContent(); return; }
    if (action == "tab-sql") { active_tab_ = ActiveTab::Sql; RenderTopbar(); RenderContent(); return; }
    if (action == "save-db") { if (connected_ && current_entry_ != 0) SaveAllToDb(); return; }
    if (action == "export-sql") { if (!scripts_.empty()) ExportToSqlFile(); return; }
    if (action == "copy-sql") { CopySqlToClipboard(); return; }
    if (action == "delete-db") { if (connected_ && !scripts_.empty()) DeleteAllFromDb(); return; }
    if (action == "clear-workspace") {
        if (!scripts_.empty()) {
            active_modal_ = ModalType::ClearConfirm;
            RenderModal();
        } else {
            ClearWorkspace();
        }
        return;
    }
    if (action == "clear-export") { active_modal_ = ModalType::None; ExportToSqlFile(); ClearWorkspace(); return; }
    if (action == "clear-save") { SaveAllToDb(); if (active_modal_ == ModalType::SaveReview) clear_after_review_ = true; return; }
    if (action == "clear-discard") { active_modal_ = ModalType::None; ClearWorkspace(); return; }

    // Search Pager
    if (action == "page-prev" && search_page_ > 0) { LoadNameSearchPage(search_page_ - 1); return; }
    if (action == "page-next" && search_page_ + 1 < search_entry_pages_.size()) { LoadNameSearchPage(search_page_ + 1); return; }

    // Import modal
    if (action == "open-import") {
        import_msg_.clear();
        import_show_compare_ = false;
        active_modal_ = ModalType::Import;
        RenderModal();
        return;
    }
    if (action == "import-browse") {
        std::string path = OpenFileDialogSql("Import SQL Script");
        if (!path.empty()) {
            std::string content, err;
            if (ReadTextFileUtf8(path, content, err)) {
                import_sql_ = content;
                import_parsed_ = ParseSqlScript(import_sql_, settings_.core_profile);
                import_ok_ = !import_parsed_.scripts.empty();
                import_msg_ = import_ok_
                    ? "Parsed " + std::to_string(import_parsed_.scripts.size()) + " scripts and " + std::to_string(import_parsed_.conditions.size()) + " conditions"
                    : "No smart_scripts INSERT statements found";
            } else {
                import_ok_ = false;
                import_msg_ = err;
            }
            RenderModal();
        }
        return;
    }
    if (action == "import-parse") {
        import_parsed_ = ParseSqlScript(import_sql_, settings_.core_profile);
        import_ok_ = !import_parsed_.scripts.empty();
        import_msg_ = import_ok_
            ? "Parsed " + std::to_string(import_parsed_.scripts.size()) + " scripts and " + std::to_string(import_parsed_.conditions.size()) + " conditions"
            : "No smart_scripts INSERT statements found";
        RenderModal();
        return;
    }
    if (action == "import-compare") {
        if (!connected_ || import_parsed_.scripts.empty()) return;
        int64_t entry = import_parsed_.scripts[0].entryorguid;
        uint8_t st = import_parsed_.scripts[0].source_type;
        CoreProfile prof = settings_.core_profile;
        RunAsyncDb([this, entry, st, prof]() {
            std::vector<SmartScriptRow> ex_s;
            std::vector<ConditionRow> ex_c;
            std::string err;
            bool ok = db_.FetchScripts(entry, st, prof, ex_s, err);
            if (ok) db_.FetchAllConditionsForEntry(static_cast<int32_t>(entry), prof, ex_c, err);
            return [this, ok, ex_s, ex_c, err]() {
                if (ok) {
                    import_existing_scripts_ = ex_s;
                    import_existing_conds_ = ex_c;
                    import_show_compare_ = true;
                    import_ok_ = true;
                    import_msg_ = "Found " + std::to_string(ex_s.size()) + " existing scripts";
                } else {
                    import_ok_ = false;
                    import_msg_ = err;
                }
                RenderModal();
            };
        });
        return;
    }
    if (action == "import-apply") {
        if (import_parsed_.scripts.empty()) return;
        PushHistory();
        scripts_ = import_parsed_.scripts;
        conditions_ = import_parsed_.conditions;
        current_entry_ = scripts_[0].entryorguid;
        current_source_type_ = scripts_[0].source_type;
        current_is_online_ = false;
        sidebar_collapsed_ = true;
        expanded_groups_.clear();
        auto groups = GroupByEvent(scripts_);
        if (groups.size() <= 5) {
            for (const auto& g : groups) expanded_groups_.insert(g.event_id);
        }
        active_modal_ = ModalType::None;
        active_tab_ = ActiveTab::Editor;
        FlushAutoSave();
        RenderAll();
        ShowToast("Imported " + std::to_string(scripts_.size()) + " rows", "success");
        return;
    }

    // Editor Header Actions
    if (action == "expand-all") {
        for (const auto& g : GroupByEvent(scripts_)) expanded_groups_.insert(g.event_id);
        RenderEditor();
        return;
    }
    if (action == "collapse-all") {
        expanded_groups_.clear();
        RenderEditor();
        return;
    }
    if (action == "select-all") {
        for (const auto& g : GroupByEvent(scripts_)) selected_groups_.insert(g.event_id);
        RenderEditor();
        return;
    }
    if (action == "deselect-all") {
        selected_groups_.clear();
        RenderEditor();
        return;
    }
    if (action == "delete-selected") { DeleteSelectedEvents(); return; }
    if (action == "add-new-event") { CreateNewScript(current_entry_, current_source_type_); return; }

    // EventGroup Actions
    if (action == "toggle-group") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        auto groups = GroupByEvent(scripts_);
        if (gi < groups.size()) {
            const auto& eid = groups[gi].event_id;
            if (expanded_groups_.count(eid)) expanded_groups_.erase(eid);
            else expanded_groups_.insert(eid);
            RenderEditor();
        }
        return;
    }
    if (action == "select-group") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        auto groups = GroupByEvent(scripts_);
        if (gi < groups.size()) {
            const auto& eid = groups[gi].event_id;
            if (selected_groups_.count(eid)) selected_groups_.erase(eid);
            else selected_groups_.insert(eid);
            RenderEditor();
        }
        return;
    }
    if (action == "toggle-conds") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        auto groups = GroupByEvent(scripts_);
        if (gi < groups.size()) {
            const auto& eid = groups[gi].event_id;
            if (show_conditions_groups_.count(eid)) show_conditions_groups_.erase(eid);
            else show_conditions_groups_.insert(eid);
            expanded_groups_.insert(eid);
            RenderEditor();
        }
        return;
    }
    if (action == "toggle-adv") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        auto groups = GroupByEvent(scripts_);
        if (gi < groups.size()) {
            const auto& eid = groups[gi].event_id;
            if (show_advanced_groups_.count(eid)) show_advanced_groups_.erase(eid);
            else show_advanced_groups_.insert(eid);
            RenderEditor();
        }
        return;
    }
    if (action == "add-action") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        AddActionToGroup(gi);
        return;
    }
    if (action == "del-group") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        DeleteEventGroup(gi);
        return;
    }
    if (action == "move-group-up") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        MoveEventGroup(gi, -1);
        return;
    }
    if (action == "move-group-down") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        MoveEventGroup(gi, +1);
        return;
    }

    // ActionCard / ConditionCard
    if (action == "dup-action") {
        DuplicateAction(static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-ridx", "0"))));
        return;
    }
    if (action == "del-action") {
        DeleteAction(static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-ridx", "0"))));
        return;
    }
    if (action == "save-action") {
        size_t ri = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-ridx", "0")));
        if (ri < scripts_.size()) {
            if (connected_) {
                SmartScriptRow row = scripts_[ri];
                CoreProfile prof = settings_.core_profile;
                RunAsyncDb([this, row, prof]() {
                    std::string err;
                    bool ok = db_.InsertScript(row, prof, err);
                    return [this, ok, err]() { ShowToast(ok ? "Action saved to DB" : err, ok ? "success" : "error"); };
                });
            } else {
                FlushAutoSave();
                ShowToast("Saved to cache", "success");
            }
        }
        return;
    }
    if (action == "add-cond") {
        AddConditionForRow(static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-ridx", "0"))));
        return;
    }
    if (action == "del-cond") {
        DeleteCondition(static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-cidx", "0"))));
        return;
    }
    if (action == "toggle-cond-neg") {
        size_t ci = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-cidx", "0")));
        if (ci < conditions_.size()) {
            conditions_[ci].negative_condition = !conditions_[ci].negative_condition;
            MarkDirtyForAutoSave();
            RenderEditor();
        }
        return;
    }
    if (action == "save-cond") {
        size_t ci = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-cidx", "0")));
        if (ci < conditions_.size()) {
            if (connected_) {
                ConditionRow c = conditions_[ci];
                CoreProfile prof = settings_.core_profile;
                RunAsyncDb([this, c, prof]() {
                    std::string err;
                    bool ok = db_.InsertCondition(c, prof, err);
                    return [this, ok, err]() { ShowToast(ok ? "Condition saved to DB" : err, ok ? "success" : "error"); };
                });
            } else {
                FlushAutoSave();
                ShowToast("Saved to cache", "success");
            }
        }
        return;
    }

    // Popups
    if (action == "open-select") {
        Rml::String kind_s = el->GetAttribute<Rml::String>("data-kind", "event");
        size_t idx = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-idx", "0")));
        int val = ParseInt(el->GetAttribute<Rml::String>("data-val", "0"));
        SelectKind kind = SelectKind::Event;
        if (kind_s == "action") kind = SelectKind::Action;
        else if (kind_s == "target") kind = SelectKind::Target;
        else if (kind_s == "condition") kind = SelectKind::Condition;
        else if (kind_s == "cond_target") kind = SelectKind::ConditionTarget;
        OpenSearchableSelect(el, kind, idx, val);
        return;
    }
    if (action == "pick-select") {
        int val = ParseInt(el->GetAttribute<Rml::String>("data-val", "0"));
        PushHistory();
        if (select_kind_ == SelectKind::Event) {
            auto groups = GroupByEvent(scripts_);
            if (select_index_ < groups.size()) {
                for (size_t ri : groups[select_index_].rows) {
                    scripts_[ri].event_type = static_cast<uint8_t>(val);
                    scripts_[ri].comment = GenerateScriptComment(settings_.core_profile, scripts_[ri]);
                }
            }
        } else if (select_kind_ == SelectKind::Action && select_index_ < scripts_.size()) {
            scripts_[select_index_].action_type = static_cast<uint16_t>(val);
            scripts_[select_index_].comment = GenerateScriptComment(settings_.core_profile, scripts_[select_index_]);
        } else if (select_kind_ == SelectKind::Target && select_index_ < scripts_.size()) {
            scripts_[select_index_].target_type = static_cast<uint8_t>(val);
            scripts_[select_index_].comment = GenerateScriptComment(settings_.core_profile, scripts_[select_index_]);
        } else if (select_kind_ == SelectKind::Condition && select_index_ < conditions_.size()) {
            conditions_[select_index_].condition_type_or_reference = val;
        } else if (select_kind_ == SelectKind::ConditionTarget && select_index_ < conditions_.size()) {
            conditions_[select_index_].condition_target = static_cast<uint8_t>(val);
        }
        active_popup_ = PopupType::None;
        MarkDirtyForAutoSave();
        RenderPopup();
        RenderEditor();
        return;
    }
    if (action == "open-flags") {
        OpenFlagsPopup(el, static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0"))));
        return;
    }
    if (action == "toggle-flag") {
        uint32_t bit = ParseU32(el->GetAttribute<Rml::String>("data-val", "0"));
        auto groups = GroupByEvent(scripts_);
        if (flags_group_idx_ < groups.size()) {
            PushHistory();
            for (size_t ri : groups[flags_group_idx_].rows) {
                scripts_[ri].event_flags ^= bit;
            }
            MarkDirtyForAutoSave();
            RenderPopup();
            RenderEditor();
        }
        return;
    }
    if (action == "open-actionlist") {
        const auto origin = static_cast<uint16_t>(ParseInt(el->GetAttribute<Rml::String>("data-from", "0")));
        OpenActionListModal(ParseInt(el->GetAttribute<Rml::String>("data-alid", "0")));
        action_list_origin_ = origin;
        return;
    }
    if (action == "open-al-in-editor") {
        int alid = ParseInt(el->GetAttribute<Rml::String>("data-alid", "0"));
        active_modal_ = ModalType::None;
        RenderModal();
        if (alid > 0) DoSearchEntry(alid, 9);
        return;
    }
    if (action == "dismiss-ai-warn") {
        dismissed_ai_warnings_.insert(ai_warn_info_.entry);
        active_modal_ = ModalType::None;
        RenderModal();
        return;
    }
}

void EditorController::HandleInputChange(Rml::Element* target, bool from_keydown_enter) {
    Rml::String input_id;
    Rml::Element* el = FindAncestorWithAttr(target, "data-input", input_id);
    if (!el) return;

    auto* ctrl = rmlui_dynamic_cast<Rml::ElementFormControl*>(el);
    if (!ctrl) return;
    std::string val = ctrl->GetValue();

    // Search & filter inputs
    if (input_id == "sb-entry") { sidebar_search_entry_ = val; if (from_keydown_enter && !val.empty()) DoSearchEntry(ParseI64(val), sidebar_search_type_); return; }
    if (input_id == "sb-name") { sidebar_search_name_ = val; if (from_keydown_enter && !val.empty()) DoSearchName(val, sidebar_search_type_); return; }
    if (input_id == "sb-type") { sidebar_search_type_ = static_cast<uint8_t>(ParseInt(val)); return; }
    if (input_id == "sb-ae-val") { sidebar_search_ae_val_ = ParseInt(val); return; }

    if (input_id == "tpl-filter") { template_filter_ = val; if (from_keydown_enter) RenderTemplates(); return; }
    if (input_id == "save-tpl-name") { save_tpl_name_ = val; return; }
    if (input_id == "save-tpl-desc") { save_tpl_desc_ = val; return; }
    if (input_id == "save-tpl-cat") { save_tpl_cat_ = val; return; }

    if (input_id == "recent-filter") { recent_filter_ = val; if (from_keydown_enter) RenderWelcome(); return; }
    if (input_id == "popup-filter") { select_filter_ = val; RenderPopup(); return; }

    // Modal inputs
    if (input_id == "db-host") { modal_db_.host = val; return; }
    if (input_id == "db-port") { modal_db_.port = static_cast<uint16_t>(ParseInt(val, 3306)); return; }
    if (input_id == "db-user") { modal_db_.user = val; return; }
    if (input_id == "db-pass") { modal_db_.password = val; return; }
    if (input_id == "db-name") { modal_db_.database = val; return; }
    if (input_id == "new-entry") { new_script_entry_ = val; return; }
    if (input_id == "new-type") { new_script_type_ = static_cast<uint8_t>(ParseInt(val)); return; }
    if (input_id == "import-sql") { import_sql_ = val; return; }

    // Main header entry / type
    if (input_id == "main-entry") {
        int64_t ne = ParseI64(val, current_entry_);
        current_entry_ = ne;
        for (auto& r : scripts_) r.entryorguid = ne;
        for (auto& c : conditions_) c.source_entry = static_cast<int32_t>(ne);
        MarkDirtyForAutoSave();
        RenderTopbar();
        return;
    }
    if (input_id == "main-source-type") {
        uint8_t st = static_cast<uint8_t>(ParseInt(val, current_source_type_));
        current_source_type_ = st;
        for (auto& r : scripts_) r.source_type = st;
        for (auto& c : conditions_) c.source_id = st;
        MarkDirtyForAutoSave();
        RenderTopbar();
        return;
    }

    // Event params (update in-place without rebuilding DOM!)
    if (input_id == "ev-param" || input_id == "ev-chance" || input_id == "ev-phase" || input_id == "ev-diffs" || input_id == "ev-str") {
        size_t gi = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-group", "0")));
        auto groups = GroupByEvent(scripts_);
        if (gi >= groups.size()) return;
        for (size_t ri : groups[gi].rows) {
            auto& r = scripts_[ri];
            if (input_id == "ev-param") {
                int pidx = ParseInt(el->GetAttribute<Rml::String>("data-pidx", "1"));
                uint32_t v = ParseU32(val);
                if (pidx == 1) r.event_param1 = v;
                else if (pidx == 2) r.event_param2 = v;
                else if (pidx == 3) r.event_param3 = v;
                else if (pidx == 4) r.event_param4 = v;
                else if (pidx == 5) r.event_param5 = v;
            } else if (input_id == "ev-chance") {
                r.event_chance = static_cast<uint8_t>(std::clamp(ParseInt(val, 100), 0, 100));
            } else if (input_id == "ev-phase") {
                r.event_phase_mask = static_cast<uint16_t>(ParseU32(val));
            } else if (input_id == "ev-diffs") {
                r.difficulties = val;
            } else if (input_id == "ev-str") {
                r.event_param_string = val;
            }
            r.comment = GenerateScriptComment(settings_.core_profile, r);
        }
        MarkDirtyForAutoSave();
        return;
    }

    // Action & Target params
    if (input_id == "act-param" || input_id == "tgt-param" || input_id == "tgt-coord" || input_id == "act-link" || input_id == "act-comment") {
        size_t ri = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-ridx", "0")));
        if (ri >= scripts_.size()) return;
        auto& r = scripts_[ri];
        if (input_id == "act-param") {
            int pidx = ParseInt(el->GetAttribute<Rml::String>("data-pidx", "1"));
            int32_t v = static_cast<int32_t>(ParseI64(val));
            if (pidx == 1) r.action_param1 = v;
            else if (pidx == 2) r.action_param2 = v;
            else if (pidx == 3) r.action_param3 = v;
            else if (pidx == 4) r.action_param4 = v;
            else if (pidx == 5) r.action_param5 = v;
            else if (pidx == 6) r.action_param6 = v;
        } else if (input_id == "tgt-param") {
            int pidx = ParseInt(el->GetAttribute<Rml::String>("data-pidx", "1"));
            uint32_t v = ParseU32(val);
            if (pidx == 1) r.target_param1 = v;
            else if (pidx == 2) r.target_param2 = v;
            else if (pidx == 3) r.target_param3 = v;
            else if (pidx == 4) r.target_param4 = v;
        } else if (input_id == "tgt-coord") {
            std::string axis = el->GetAttribute<Rml::String>("data-axis", "x");
            float fv = ParseF32(val);
            if (axis == "x") r.target_x = fv;
            else if (axis == "y") r.target_y = fv;
            else if (axis == "z") r.target_z = fv;
            else if (axis == "o") r.target_o = fv;
        } else if (input_id == "act-link") {
            r.link = static_cast<uint16_t>(ParseU32(val));
        } else if (input_id == "act-comment") {
            r.comment = val;
        }
        if (input_id != "act-comment") {
            r.comment = GenerateScriptComment(settings_.core_profile, r);
        }
        MarkDirtyForAutoSave();
        return;
    }

    // Condition params
    if (input_id == "cond-val" || input_id == "cond-else") {
        size_t ci = static_cast<size_t>(ParseInt(el->GetAttribute<Rml::String>("data-cidx", "0")));
        if (ci >= conditions_.size()) return;
        auto& c = conditions_[ci];
        if (input_id == "cond-val") {
            int vidx = ParseInt(el->GetAttribute<Rml::String>("data-vidx", "1"));
            uint32_t v = ParseU32(val);
            if (vidx == 1) c.condition_value1 = v;
            else if (vidx == 2) c.condition_value2 = v;
            else if (vidx == 3) c.condition_value3 = v;
        } else {
            c.else_group = ParseU32(val);
        }
        c.script_name = "SAI Entry " + std::to_string(c.source_entry) + " Event " + std::to_string(c.source_id) + " - " + GenerateConditionDescription(settings_.core_profile, c);
        MarkDirtyForAutoSave();
    }
}

void EditorController::DoSearchEntry(int64_t entry, uint8_t source_type, bool keep_search) {
    current_entry_ = entry;
    current_source_type_ = source_type;
    if (!connected_) {
        baseline_.reset();
        row_back_.clear();
        std::vector<SmartScriptRow> cached_rows;
        std::vector<ConditionRow> cached_conds;
        if (storage_.LoadCachedRows(entry, source_type, cached_rows, cached_conds)) {
            scripts_ = std::move(cached_rows);
            conditions_ = std::move(cached_conds);
            current_is_online_ = false;
            search_result_.reset();
            history_ = {scripts_};
            history_idx_ = 0;
            expanded_groups_.clear();
            auto groups = GroupByEvent(scripts_);
            if (groups.size() <= 5) {
                for (const auto& g : groups) expanded_groups_.insert(g.event_id);
            }
            active_tab_ = ActiveTab::Editor;
            RenderAll();
            ShowToast(T("loaded") + " " + std::to_string(scripts_.size()) + " " + T("scriptsForEntry") + " " + std::to_string(entry) + " (cached)", "success");
            return;
        }
        ShowToast(T("notConnected"), "error");
        return;
    }

    CoreProfile prof = settings_.core_profile;
    RunAsyncDb([this, entry, source_type, prof, keep_search]() {
        ScriptSnapshot snapshot;
        std::string err;
        bool ok = db_.FetchSnapshot(entry, source_type, prof, snapshot, err);
        std::optional<CreatureTemplateInfo> tmpl;
        if (ok) {
            if (source_type == 0 && entry > 0) {
                std::string terr;
                db_.FetchCreatureTemplateInfo(static_cast<uint32_t>(entry), prof, tmpl, terr);
            }
        }
        return [this, ok, err, snapshot, tmpl, entry, source_type, prof, keep_search]() mutable {
            if (current_entry_ != entry || current_source_type_ != source_type || settings_.core_profile != prof) return;
            if (!ok) {
                ShowToast(err, "error");
                return;
            }
            SetBaseline(snapshot);
            row_back_.clear();
            scripts_ = std::move(snapshot.rows);
            conditions_ = std::move(snapshot.conditions);
            current_is_online_ = true;
            if (!keep_search) search_result_.reset();
            history_ = {scripts_};
            history_idx_ = 0;
            expanded_groups_.clear();
            auto groups = GroupByEvent(scripts_);
            if (groups.size() <= 5) {
                for (const auto& g : groups) expanded_groups_.insert(g.event_id);
            }
            storage_.SaveCachedScript(settings_.core_profile, entry, source_type, scripts_, conditions_, true);
            recent_scripts_ = storage_.LoadRecentScripts();
            active_tab_ = ActiveTab::Editor;
            if (tmpl.has_value() && ToLower(tmpl->ainame) != "smartai" && !dismissed_ai_warnings_.count(tmpl->entry)) {
                ai_warn_info_ = *tmpl;
                active_modal_ = ModalType::AiWarning;
            }
            RenderAll();
            ShowToast(T("loaded") + " " + std::to_string(scripts_.size()) + " " + T("scriptsForEntry") + " " + std::to_string(entry), "success");
        };
    });
}

void EditorController::DoSearchName(const std::string& name, uint8_t source_type) {
    if (!connected_) { ShowToast(T("notConnected"), "error"); return; }
    CoreProfile prof = settings_.core_profile;
    RunAsyncDb([this, name, source_type, prof]() {
        NameSearchResult res;
        std::string err;
        bool ok = db_.SearchScriptsByName(name, source_type, prof, res, err);
        return [this, ok, err, res, name, source_type]() mutable {
            if (!ok) { ShowToast(err, "error"); return; }
            if (res.scripts.empty()) { ShowToast(T("nameSearchNoResults") + " \"" + name + "\"", "error"); return; }
            search_result_ = std::move(res);
            current_source_type_ = source_type;
            search_entry_pages_.clear();
            std::unordered_set<int64_t> seen;
            for (const auto& s : search_result_->scripts) {
                if (seen.insert(s.entryorguid).second) search_entry_pages_.push_back(s.entryorguid);
            }
            LoadNameSearchPage(0);
            ShowToast(T("nameSearchFound") + " " + std::to_string(search_entry_pages_.size()) + " " + T("nameSearchEntries"), "success");
        };
    });
}

void EditorController::DoSearchActionOrEvent(const std::string& field, int value, uint8_t source_type) {
    if (!connected_) { ShowToast(T("notConnected"), "error"); return; }
    CoreProfile prof = settings_.core_profile;
    RunAsyncDb([this, field, value, source_type, prof]() {
        NameSearchResult res;
        std::string err;
        bool ok = db_.SearchScriptsByActionOrEvent(field, value, source_type, prof, res, err);
        return [this, ok, err, res, source_type]() mutable {
            if (!ok) { ShowToast(err, "error"); return; }
            if (res.scripts.empty()) { ShowToast(T("nameSearchNoResults"), "error"); return; }
            search_result_ = std::move(res);
            current_source_type_ = source_type;
            search_entry_pages_.clear();
            std::unordered_set<int64_t> seen;
            for (const auto& s : search_result_->scripts) {
                if (seen.insert(s.entryorguid).second) search_entry_pages_.push_back(s.entryorguid);
            }
            LoadNameSearchPage(0);
            ShowToast(T("nameSearchFound") + " " + std::to_string(search_entry_pages_.size()) + " " + T("nameSearchEntries"), "success");
        };
    });
}

void EditorController::LoadNameSearchPage(size_t page) {
    if (!search_result_.has_value() || search_entry_pages_.empty()) return;
    search_page_ = std::min(page, search_entry_pages_.size() - 1);
    int64_t target_entry = search_entry_pages_[search_page_];
    DoSearchEntry(target_entry, current_source_type_, true);
}

void EditorController::CreateNewScript(int64_t entry, uint8_t source_type) {
    PushHistory();
    current_entry_ = entry;
    current_source_type_ = source_type;
    SmartScriptRow r = CreateEmptyScriptRow(entry, source_type);
    r.id = NextRowId();
    r.ui_event_id = NextUiEventId();
    r.comment = GenerateScriptComment(settings_.core_profile, r);
    scripts_.push_back(std::move(r));
    auto groups = GroupByEvent(scripts_);
    if (!groups.empty()) expanded_groups_.insert(groups.back().event_id);
    sidebar_collapsed_ = true;
    active_tab_ = ActiveTab::Editor;
    FlushAutoSave();
    RenderAll();
    ShowToast(T("newEventAdded"), "success");
}

void EditorController::AddActionToGroup(size_t group_idx) {
    auto groups = GroupByEvent(scripts_);
    if (group_idx >= groups.size()) return;
    PushHistory();
    const auto& tmpl = scripts_[groups[group_idx].rows[0]];
    SmartScriptRow r = CreateEmptyScriptRow(current_entry_, current_source_type_);
    r.id = NextRowId();
    r.ui_event_id = tmpl.ui_event_id;
    r.difficulties = tmpl.difficulties;
    r.event_type = tmpl.event_type;
    r.event_phase_mask = tmpl.event_phase_mask;
    r.event_chance = tmpl.event_chance;
    r.event_flags = tmpl.event_flags;
    r.event_param1 = tmpl.event_param1;
    r.event_param2 = tmpl.event_param2;
    r.event_param3 = tmpl.event_param3;
    r.event_param4 = tmpl.event_param4;
    r.event_param5 = tmpl.event_param5;
    r.event_param_string = tmpl.event_param_string;
    r.comment = GenerateScriptComment(settings_.core_profile, r);

    size_t insert_pos = groups[group_idx].rows.back() + 1;
    scripts_.insert(scripts_.begin() + static_cast<ptrdiff_t>(insert_pos), std::move(r));
    MarkDirtyForAutoSave();
    RenderTopbar();
    RenderEditor();
    ShowToast(T("actionAdded"), "success");
}

void EditorController::DeleteAction(size_t row_idx) {
    if (row_idx >= scripts_.size()) return;
    PushHistory();
    SmartScriptRow removed = scripts_[row_idx];
    scripts_.erase(scripts_.begin() + static_cast<ptrdiff_t>(row_idx));
    if (connected_) {
        RunAsyncDb([this, removed]() {
            std::string err;
            db_.DeleteScript(removed.entryorguid, removed.source_type, removed.id, err);
            return []() {};
        });
    }
    MarkDirtyForAutoSave();
    RenderTopbar();
    RenderEditor();
    ShowToast(T("actionRemoved"), "info");
}

void EditorController::DuplicateAction(size_t row_idx) {
    if (row_idx >= scripts_.size()) return;
    PushHistory();
    SmartScriptRow copy = scripts_[row_idx];
    copy.id = NextRowId();
    scripts_.insert(scripts_.begin() + static_cast<ptrdiff_t>(row_idx + 1), std::move(copy));
    MarkDirtyForAutoSave();
    RenderTopbar();
    RenderEditor();
    ShowToast(T("actionDuplicated"), "success");
}

void EditorController::DeleteEventGroup(size_t group_idx) {
    auto groups = GroupByEvent(scripts_);
    if (group_idx >= groups.size()) return;
    PushHistory();
    std::unordered_set<size_t> to_del(groups[group_idx].rows.begin(), groups[group_idx].rows.end());
    std::vector<SmartScriptRow> kept;
    for (size_t i = 0; i < scripts_.size(); ++i) {
        if (to_del.count(i)) {
            if (connected_) {
                SmartScriptRow rem = scripts_[i];
                RunAsyncDb([this, rem]() {
                    std::string err;
                    db_.DeleteScript(rem.entryorguid, rem.source_type, rem.id, err);
                    return []() {};
                });
            }
        } else {
            kept.push_back(std::move(scripts_[i]));
        }
    }
    scripts_ = std::move(kept);
    MarkDirtyForAutoSave();
    RenderAll();
    ShowToast(T("actionRemoved"), "info");
}

void EditorController::MoveEventGroup(size_t group_idx, int dir) {
    auto groups = GroupByEvent(scripts_);
    if (group_idx >= groups.size()) return;
    int target_idx = static_cast<int>(group_idx) + dir;
    if (target_idx < 0 || target_idx >= static_cast<int>(groups.size())) return;

    PushHistory();
    std::swap(groups[group_idx], groups[static_cast<size_t>(target_idx)]);
    std::vector<SmartScriptRow> reordered;
    reordered.reserve(scripts_.size());
    for (const auto& g : groups) {
        for (size_t ri : g.rows) reordered.push_back(scripts_[ri]);
    }
    for (size_t i = 0; i < reordered.size(); ++i) {
        reordered[i].id = static_cast<uint16_t>(i);
    }
    scripts_ = std::move(reordered);
    MarkDirtyForAutoSave();
    RenderEditor();
}

void EditorController::DeleteSelectedEvents() {
    if (selected_groups_.empty()) return;
    auto groups = GroupByEvent(scripts_);
    PushHistory();
    std::unordered_set<size_t> del_rows;
    for (const auto& g : groups) {
        if (selected_groups_.count(g.event_id)) {
            for (size_t ri : g.rows) del_rows.insert(ri);
        }
    }
    std::vector<SmartScriptRow> kept;
    for (size_t i = 0; i < scripts_.size(); ++i) {
        if (!del_rows.count(i)) kept.push_back(std::move(scripts_[i]));
    }
    scripts_ = std::move(kept);
    selected_groups_.clear();
    MarkDirtyForAutoSave();
    RenderAll();
}

void EditorController::AddConditionForRow(size_t row_idx) {
    if (row_idx >= scripts_.size()) return;
    const auto& r = scripts_[row_idx];
    ConditionRow c = CreateEmptyConditionRow();
    c.source_entry = static_cast<int32_t>(r.entryorguid);
    c.source_id = r.source_type;
    c.source_group = static_cast<uint32_t>(r.id) + 1;
    uint32_t cnt = 0;
    for (const auto& existing : conditions_) {
        if (existing.source_group == c.source_group && existing.source_id == c.source_id && existing.source_entry == c.source_entry) ++cnt;
    }
    c.else_group = cnt;
    c.script_name = GetSourceTypeLabel(settings_.core_profile, r.source_type) + " " + std::to_string(r.entryorguid) + " SAI";
    conditions_.push_back(std::move(c));
    MarkDirtyForAutoSave();
    RenderEditor();
}

void EditorController::DeleteCondition(size_t cond_idx) {
    if (cond_idx >= conditions_.size()) return;
    conditions_.erase(conditions_.begin() + static_cast<ptrdiff_t>(cond_idx));
    MarkDirtyForAutoSave();
    RenderEditor();
}

std::optional<ScriptSnapshot> EditorController::ExistingBaseline() const {
    if (baseline_ && baseline_->entry == current_entry_ && baseline_->source == current_source_type_ &&
        baseline_->profile == settings_.core_profile && baseline_->config == settings_.db) return baseline_->db;
    return std::nullopt;
}

void EditorController::SetBaseline(const ScriptSnapshot& snapshot) {
    baseline_ = Review{current_entry_, current_source_type_, settings_.core_profile, settings_.db, snapshot};
}

bool EditorController::MatchesReview() const {
    return connected_ && review_ && review_->entry == current_entry_ && review_->source == current_source_type_ &&
        review_->profile == settings_.core_profile && review_->config == settings_.db &&
        SameSnapshot(review_->desired, {scripts_, conditions_}, review_->profile);
}

void EditorController::SaveAllToDb() {
    if (!connected_ || review_busy_ || !pending_tasks_.empty()) return;
    clear_after_review_ = false;
    review_issues_ = ValidateScripts();
    review_error_.clear();
    review_.reset();
    active_modal_ = ModalType::SaveReview;
    const bool invalid = std::any_of(review_issues_.begin(), review_issues_.end(), [](const auto& issue) { return !issue.warning; });
    if (invalid) { RenderModal(); return; }
    Review request{current_entry_, current_source_type_, settings_.core_profile, settings_.db, {}, {scripts_, conditions_}};
    auto baseline = ExistingBaseline();
    review_busy_ = true;
    RenderModal();
    RunAsyncDb([this, request = std::move(request), baseline = std::move(baseline)]() mutable -> std::function<void()> {
        std::string err;
        if (db_.FetchSnapshot(request.entry, request.source, request.profile, request.db, err)) {
            const auto prof = request.profile;
            request.conflict = baseline && !SameSnapshot(*baseline, request.db, prof);
            const auto before = NormalizeSnapshot(request.db, prof), after = NormalizeSnapshot(request.desired, prof);
            DiffRows(before.rows, after.rows, [](const auto& row) { return row.id; },
                [prof](const auto& row) { return GenerateInsertSQL(prof, row); }, request.changes);
            DiffRows(before.conditions, after.conditions, ConditionKey,
                [prof](const auto& row) { return GenerateConditionInsertSQL(prof, row); }, request.changes);
        } else if (err.empty()) err = "Could not fetch database snapshot.";
        return [this, request = std::move(request), err]() mutable {
            review_busy_ = false;
            review_error_ = err;
            if (err.empty()) review_ = std::move(request);
            RenderModal();
        };
    });
}

void EditorController::ConfirmSave() {
    if (review_busy_ || !pending_tasks_.empty() || !MatchesReview() || review_->conflict || review_->changes.empty()) return;
    review_busy_ = true;
    RenderModal();
    RunAsyncDb([this, request = *review_]() -> std::function<void()> {
        std::string err;
        const bool ok = db_.SaveSnapshot(request.entry, request.source, request.profile, request.db, request.desired, err);
        return [this, request, ok, err]() {
            review_busy_ = false;
            if (!ok) { review_error_ = err; review_.reset(); RenderModal(); return; }
            if (MatchesReview()) {
                SetBaseline(request.desired);
                current_is_online_ = true;
                FlushAutoSave();
            }
            active_modal_ = ModalType::None;
            if (clear_after_review_ && MatchesReview()) ClearWorkspace();
            else RenderAll();
            ShowToast(T("savedToDb"), "success");
        };
    });
}

void EditorController::DeleteAllFromDb() {
    if (!connected_ || scripts_.empty()) return;
    auto rows = scripts_;
    RunAsyncDb([this, rows]() -> std::function<void()> {
        std::string err;
        for (const auto& r : rows) {
            if (!db_.DeleteScript(r.entryorguid, r.source_type, r.id, err)) {
                return [this, err]() { ShowToast(err, "error"); };
            }
        }
        return [this, rows]() {
            ShowToast(std::to_string(rows.size()) + " rows deleted from DB", "success");
            ClearWorkspace();
        };
    });
}

void EditorController::ExportToSqlFile() {
    if (scripts_.empty()) { ShowToast(T("noScriptsExport"), "error"); return; }
    std::string prefix = (current_source_type_ == 0) ? "creature" : (current_source_type_ == 1) ? "gameobject" : ("source" + std::to_string(current_source_type_));
    std::string def_name = prefix + "_" + std::to_string(current_entry_) + "_sai.sql";
    std::string path = SaveFileDialogSql(def_name);
    if (path.empty()) return;

    std::string sql = GenerateFullExportSQL(settings_.core_profile, scripts_, conditions_, true);
    std::string err;
    if (WriteTextFileUtf8(path, sql, err)) {
        ShowToast(T("sqlExported") + " -> " + path, "success");
    } else {
        ShowToast(err, "error");
    }
}

void EditorController::CopySqlToClipboard() {
    std::string sql = GenerateFullExportSQL(settings_.core_profile, scripts_, conditions_, false);
    if (SetClipboardTextUtf8(sql)) {
        ShowToast(T("copied"), "success");
    }
}

void EditorController::ClearWorkspace() {
    baseline_.reset();
    row_back_.clear();
    scripts_.clear();
    conditions_.clear();
    current_entry_ = 0;
    current_source_type_ = 0;
    current_is_online_ = false;
    search_result_.reset();
    expanded_groups_.clear();
    selected_groups_.clear();
    sidebar_collapsed_ = false;
    active_tab_ = ActiveTab::Editor;
    RenderAll();
}

void EditorController::OpenSearchableSelect(Rml::Element* trigger, SelectKind kind, size_t index, int current_val) {
    int x = 100, y = 100, bottom = 130;
    GetElementScreenRect(trigger, x, y, bottom);
    int win_h = context_->GetDimensions().y;
    int win_w = context_->GetDimensions().x;
    popup_x_ = std::min(x, std::max(10, win_w - 360));
    popup_y_ = (bottom + 360 > win_h) ? std::max(10, y - 360) : (bottom + 4);
    select_kind_ = kind;
    select_index_ = index;
    select_current_val_ = current_val;
    select_filter_.clear();
    active_popup_ = PopupType::SearchSelect;
    RenderPopup();
}

void EditorController::OpenFlagsPopup(Rml::Element* trigger, size_t group_idx) {
    int x = 100, y = 100, bottom = 130;
    GetElementScreenRect(trigger, x, y, bottom);
    int win_w = context_->GetDimensions().x;
    popup_x_ = std::min(x, std::max(10, win_w - 380));
    popup_y_ = bottom + 4;
    flags_group_idx_ = group_idx;
    active_popup_ = PopupType::Flags;
    RenderPopup();
}

void EditorController::OpenRecentContextMenu(int x, int y, int64_t entry, uint8_t source_type) {
    popup_x_ = x;
    popup_y_ = y;
    ctx_entry_ = entry;
    ctx_source_type_ = source_type;
    active_popup_ = PopupType::RecentMenu;
    RenderPopup();
}

void EditorController::OpenActionListModal(int action_list_id) {
    action_list_origin_.reset();
    action_list_rows_.clear();
    action_list_err_.clear();
    action_list_loading_ = true;
    active_modal_ = ModalType::ActionList;
    RenderModal();

    CoreProfile prof = settings_.core_profile;
    RunAsyncDb([this, action_list_id, prof]() {
        std::vector<SmartScriptRow> rows;
        std::string err;
        bool ok = db_.FetchScripts(action_list_id, 9, prof, rows, err);
        return [this, ok, rows, err]() {
            action_list_loading_ = false;
            if (ok) action_list_rows_ = rows;
            else action_list_err_ = err;
            RenderModal();
        };
    });
}

const ScriptTemplate* EditorController::FindTemplateById(const std::string& template_id) const {
    for (const auto& t : GetBuiltinTemplates()) {
        if (t.id == template_id) return &t;
    }
    for (const auto& t : custom_templates_) {
        if (t.id == template_id) return &t;
    }
    return nullptr;
}

void EditorController::ApplyTemplateAsNew(const std::string& template_id, int64_t entry) {
    const auto* tpl = FindTemplateById(template_id);
    if (!tpl) return;
    PushHistory();
    current_entry_ = entry;
    current_source_type_ = tpl->source_type;
    current_is_online_ = false;
    search_result_.reset();
    InstantiateTemplate(*tpl, settings_.core_profile, entry, scripts_, conditions_);
    expanded_groups_.clear();
    for (const auto& g : GroupByEvent(scripts_)) {
        expanded_groups_.insert(g.event_id);
    }
    active_tab_ = ActiveTab::Editor;
    FlushAutoSave();
    RenderAll();
    ShowToast(T("templateApplied"), "success");
}

void EditorController::AppendTemplateToActive(const std::string& template_id) {
    const auto* tpl = FindTemplateById(template_id);
    if (!tpl) return;
    PushHistory();
    if (current_entry_ == 0) current_entry_ = 90001;
    AppendTemplateToScript(*tpl, settings_.core_profile, current_entry_, current_source_type_, scripts_, conditions_);
    expanded_groups_.clear();
    for (const auto& g : GroupByEvent(scripts_)) {
        expanded_groups_.insert(g.event_id);
    }
    active_tab_ = ActiveTab::Editor;
    MarkDirtyForAutoSave();
    RenderAll();
    ShowToast(T("templateAppended"), "success");
}

void EditorController::SaveCurrentAsCustomTemplate() {
    if (scripts_.empty()) return;
    std::string name = save_tpl_name_.empty() ? ("Custom " + std::to_string(current_entry_)) : save_tpl_name_;
    ScriptTemplate t;
    t.id = "custom_" + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    t.name_en = name;
    t.name_hu = name;
    t.description_en = save_tpl_desc_.empty() ? ("Saved from entry " + std::to_string(current_entry_)) : save_tpl_desc_;
    t.description_hu = t.description_en;
    t.category = save_tpl_cat_.empty() ? "Custom" : save_tpl_cat_;
    t.source_type = current_source_type_;
    t.usage_count = 1;
    t.rows = scripts_;
    t.conditions = conditions_;
    t.is_custom = true;
    custom_templates_.push_back(std::move(t));
    storage_.SaveCustomTemplates(custom_templates_);
    active_modal_ = ModalType::None;
    RenderModal();
    if (active_tab_ == ActiveTab::Templates) RenderTemplates();
    ShowToast(T("templateSaved"), "success");
}

void EditorController::DeleteCustomTemplate(const std::string& template_id) {
    auto it = std::remove_if(custom_templates_.begin(), custom_templates_.end(), [&](const ScriptTemplate& t) {
        return t.id == template_id;
    });
    if (it != custom_templates_.end()) {
        custom_templates_.erase(it, custom_templates_.end());
        storage_.SaveCustomTemplates(custom_templates_);
        RenderTemplates();
        ShowToast("Template removed", "info");
    }
}

void EditorController::RunSmokeExercise() {
    // 1. Welcome view already rendered; open Templates browser
    active_tab_ = ActiveTab::Templates;
    RenderAll();

    // 2. Apply top bfa_world template as a new script in HeronCore Compact Dark mode
    ApplyTemplateAsNew("tpl_ranged_caster_mana", 66254);
    AddConditionForRow(0);

    // 3. Toggle to SQL preview
    active_tab_ = ActiveTab::Sql;
    RenderAll();

    // 4. Toggle to Classic Light TrinityCore mode
    settings_.core_profile = CoreProfile::TrinityCore;
    settings_.ui_style = UiStyle::Classic;
    settings_.theme = Theme::Light;
    active_tab_ = ActiveTab::Editor;
    ApplyBodyThemeClass();
    RenderAll();

    // 5. Open Options modal and return cleanly
    active_modal_ = ModalType::Options;
    RenderModal();
}

} // namespace flux
