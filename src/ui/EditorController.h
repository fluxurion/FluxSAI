#pragma once

#include "../core/SmartTypes.h"
#include "../core/Storage.h"
#include "../core/SqlParser.h"
#include "../db/MySqlClient.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/EventListener.h>
#include <chrono>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace Rml {
class Context;
class ElementDocument;
} // namespace Rml

namespace flux {

class EditorController {
public:
    EditorController(Rml::Context* context, std::string ui_root);
    ~EditorController();

    bool Initialize();
    void Tick();
    bool HandleGlobalKey(int sdl_keycode, bool ctrl, bool shift);

    bool IsLightTheme() const { return settings_.theme == Theme::Light; }
    bool IsWelcomeView() const { return current_entry_ == 0 && scripts_.empty(); }

    void SetFullscreenHandler(std::function<void()> toggle_cb, std::function<bool()> query_cb) {
        toggle_fullscreen_ = std::move(toggle_cb);
        is_fullscreen_ = std::move(query_cb);
    }
    void RenderTopbarPublic() { RenderTopbar(); }

    void RunSmokeExercise();

private:
    enum class SearchMode { Entry, Name, Action, Event };
    enum class ActiveTab { Editor, Templates, Sql };
    enum class ModalType { None, Db, Options, Import, ActionList, NewScript, ClearConfirm, AiWarning, SaveTemplate, SaveReview };
    enum class PopupType { None, SearchSelect, Flags, RecentMenu };
    enum class SelectKind { Event, Action, Target, Condition, ConditionTarget };

    struct DomListener;
    friend struct DomListener;

    void OnDomEvent(Rml::Event& ev);
    void HandleClick(Rml::Element* target, int mouse_button);
    void HandleInputChange(Rml::Element* target, bool from_keydown_enter = false);

    // Rendering
    void RenderAll();
    void RenderSidebar();
    void RenderTopbar();
    void RenderContent();
    void RenderWelcome();
    void RenderTemplates();
    void RenderEditor();
    void RenderSqlPreview();
    void RenderModal();
    void RenderPopup();
    void RenderToast();
    void ApplyBodyThemeClass();

    // State mutations & actions
    void ShowToast(const std::string& msg, const std::string& kind = "info");
    void PushHistory();
    void Undo();
    void Redo();
    void MarkDirtyForAutoSave();
    void FlushAutoSave();

    uint16_t NextRowId() const;
    int NextUiEventId() const;
    struct ValidationIssue { int row; bool warning; std::string message; };
    std::vector<ValidationIssue> ValidateScripts() const;
    void JumpToRow(uint16_t id);
    void ConfirmSave();
    bool MatchesReview() const;
    std::optional<ScriptSnapshot> ExistingBaseline() const;
    void SetBaseline(const ScriptSnapshot& snapshot);
    const char* L(const char* en, const char* hu) const { return settings_.lang == Lang::Hu ? hu : en; }

    void DoSearchEntry(int64_t entry, uint8_t source_type, bool keep_search = false);
    void DoSearchName(const std::string& name, uint8_t source_type);
    void DoSearchActionOrEvent(const std::string& field, int value, uint8_t source_type);
    void LoadNameSearchPage(size_t page);

    void CreateNewScript(int64_t entry, uint8_t source_type);
    void AddActionToGroup(size_t group_idx);
    void DeleteAction(size_t row_idx);
    void DuplicateAction(size_t row_idx);
    void DeleteEventGroup(size_t group_idx);
    void MoveEventGroup(size_t group_idx, int dir);
    void DeleteSelectedEvents();

    void AddConditionForRow(size_t row_idx);
    void DeleteCondition(size_t cond_idx);

    void SaveAllToDb();
    void DeleteAllFromDb();
    void ExportToSqlFile();
    void CopySqlToClipboard();
    void ClearWorkspace();

    void OpenSearchableSelect(Rml::Element* trigger, SelectKind kind, size_t index, int current_val);
    void OpenFlagsPopup(Rml::Element* trigger, size_t group_idx);
    void OpenRecentContextMenu(int x, int y, int64_t entry, uint8_t source_type);
    void OpenActionListModal(int action_list_id);

    void ApplyTemplateAsNew(const std::string& template_id, int64_t entry);
    void AppendTemplateToActive(const std::string& template_id);
    void SaveCurrentAsCustomTemplate();
    void DeleteCustomTemplate(const std::string& template_id);
    const ScriptTemplate* FindTemplateById(const std::string& template_id) const;

    void RunAsyncDb(std::function<std::function<void()>()> work);

    std::string T(const std::string& key) const;

    Rml::Context* context_ = nullptr;
    Rml::ElementDocument* doc_ = nullptr;
    std::string ui_root_;
    std::unique_ptr<DomListener> listener_;

    Storage storage_;
    AppSettings settings_;
    MySqlClient db_;

    // Editor state
    std::vector<SmartScriptRow> scripts_;
    std::vector<ConditionRow> conditions_;
    int64_t current_entry_ = 0;
    uint8_t current_source_type_ = 0;
    bool current_is_online_ = false;
    bool connected_ = false;
    bool sidebar_collapsed_ = false;
    ActiveTab active_tab_ = ActiveTab::Editor;

    // Search state
    SearchMode sidebar_search_mode_ = SearchMode::Entry;
    std::string sidebar_search_entry_;
    std::string sidebar_search_name_;
    uint8_t sidebar_search_type_ = 0;
    int sidebar_search_ae_val_ = 0;

    std::optional<NameSearchResult> search_result_;
    std::vector<int64_t> search_entry_pages_;
    size_t search_page_ = 0;

    // Templates
    std::vector<ScriptTemplate> custom_templates_;
    std::string template_filter_;
    std::string template_category_ = "All";
    std::string pending_template_id_;
    std::string save_tpl_name_;
    std::string save_tpl_desc_;
    std::string save_tpl_cat_ = "Custom";

    // Fullscreen callback
    std::function<void()> toggle_fullscreen_;
    std::function<bool()> is_fullscreen_;

    // Recent scripts
    std::vector<CachedScript> recent_scripts_;
    std::string recent_filter_;

    // Expansion / selection
    std::set<std::string> expanded_groups_;
    std::set<std::string> show_conditions_groups_;
    std::set<std::string> show_advanced_groups_;
    std::set<std::string> selected_groups_;
    bool default_expanded_ = true;

    // Undo / Redo
    std::vector<std::vector<SmartScriptRow>> history_;
    int history_idx_ = -1;

    // Auto-save debounce
    bool autosave_pending_ = false;
    std::chrono::steady_clock::time_point autosave_deadline_;

    // Toast
    std::string toast_msg_;
    std::string toast_kind_ = "info";
    std::chrono::steady_clock::time_point toast_until_;

    // Modals
    ModalType active_modal_ = ModalType::None;
    DbConfig modal_db_;
    std::string modal_db_msg_;
    bool modal_db_ok_ = false;
    bool modal_db_busy_ = false;

    std::string new_script_entry_;
    uint8_t new_script_type_ = 0;

    std::string import_sql_;
    ParseResult import_parsed_;
    std::vector<SmartScriptRow> import_existing_scripts_;
    std::vector<ConditionRow> import_existing_conds_;
    bool import_show_compare_ = false;
    std::string import_msg_;
    bool import_ok_ = false;

    struct Review {
        int64_t entry;
        uint8_t source;
        CoreProfile profile;
        DbConfig config;
        ScriptSnapshot db, desired;
        std::vector<ScriptChange> changes;
        bool conflict = false;
    };
    std::optional<Review> review_, baseline_;
    std::vector<ValidationIssue> review_issues_;
    bool review_busy_ = false;
    bool clear_after_review_ = false;
    std::string review_error_;
    std::vector<uint16_t> row_back_;

    int action_list_id_ = 0;
    std::optional<uint16_t> action_list_origin_;
    std::vector<SmartScriptRow> action_list_rows_;
    std::string action_list_err_;
    bool action_list_loading_ = false;

    CreatureTemplateInfo ai_warn_info_;
    std::set<uint32_t> dismissed_ai_warnings_;

    // Floating Popups
    PopupType active_popup_ = PopupType::None;
    int popup_x_ = 100;
    int popup_y_ = 100;
    SelectKind select_kind_ = SelectKind::Event;
    size_t select_index_ = 0;
    int select_current_val_ = 0;
    std::string select_filter_;
    size_t flags_group_idx_ = 0;
    int64_t ctx_entry_ = 0;
    uint8_t ctx_source_type_ = 0;

    // Async DB futures
    std::vector<std::future<std::function<void()>>> pending_tasks_;
};

} // namespace flux
