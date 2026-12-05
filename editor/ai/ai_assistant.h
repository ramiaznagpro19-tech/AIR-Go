/**************************************************************************/
/*  ai_assistant.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                                 AIR Go                                 */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "scene/gui/dialogs.h"

class Button;
class CheckBox;
class ConfirmationDialog;
class ItemList;
class HTTPRequest;
class LineEdit;
class MenuButton;
class OptionButton;
class PopupMenu;
class RichTextLabel;
class TextEdit;

// Chat + agent window that lets a cloud AI provider read and edit the open project.
class AIAssistantDialog : public AcceptDialog {
	GDCLASS(AIAssistantDialog, AcceptDialog);

public:
	enum ApiFormat {
		FORMAT_OPENAI,
		FORMAT_ANTHROPIC,
	};

	struct Provider {
		String id;
		String name;
		String chat_url;
		String models_url;
		String default_model;
		String key_url;
		ApiFormat format = FORMAT_OPENAI;
	};

private:
	enum RequestKind {
		REQUEST_NONE,
		REQUEST_CHAT,
		REQUEST_MODELS,
	};

	Vector<Provider> providers;

	OptionButton *provider_option = nullptr;
	LineEdit *model_edit = nullptr;
	Button *models_button = nullptr;
	PopupMenu *models_popup = nullptr;
	LineEdit *key_edit = nullptr;
	Button *key_link = nullptr;
	CheckBox *allow_edit_check = nullptr;
	RichTextLabel *chat_log = nullptr;
	TextEdit *input_edit = nullptr;
	Button *send_button = nullptr;
	Button *stop_button = nullptr;
	Button *clear_button = nullptr;
	HTTPRequest *http = nullptr;
	Button *undo_ai_button = nullptr;

	// State of files/settings before the AI touched them during the current request (for undo).
	Dictionary turn_backup;
	Dictionary settings_backup;

	// Saved conversations.
	ItemList *conv_list = nullptr;
	Button *rename_conv_button = nullptr;
	Button *delete_conv_button = nullptr;
	ConfirmationDialog *rename_dialog = nullptr;
	LineEdit *rename_edit = nullptr;
	ConfirmationDialog *delete_dialog = nullptr;
	String current_conv_id;
	String current_title;
	double current_created = 0.0;

	RequestKind pending = REQUEST_NONE;
	int agent_steps = 0;
	bool files_changed = false;
	Vector<String> changed_files;

	// Provider-neutral conversation history.
	// user:      { role: "user", text }
	// assistant: { role: "assistant", text, calls: [ { id, name, args } ] }
	// tool:      { role: "tool", id, name, result }
	Array history;

	void _init_providers();
	const Provider &_current_provider() const;
	String _setting_key(const String &p_what) const;
	void _load_provider_settings();
	void _save_provider_settings();

	void _provider_selected(int p_index);
	void _key_changed(const String &p_text);
	void _model_changed(const String &p_text);
	void _open_key_page();
	void _fetch_models();
	void _model_picked(int p_id);

	void _send_pressed();
	void _stop_pressed();
	void _clear_pressed();

	String _conv_dir() const;
	String _conv_path(const String &p_id) const;
	void _refresh_conv_list();
	void _save_current_conv();
	void _load_conv(const String &p_id);
	void _render_history();
	void _conv_selected(int p_index);
	void _rename_conv_pressed();
	void _rename_conv_confirmed();
	void _delete_conv_pressed();
	void _delete_conv_confirmed();
	void _input_gui_input(const Ref<InputEvent> &p_event);

	void _set_busy(bool p_busy);
	void _log_line(const String &p_who, const String &p_text, const Color &p_color);
	void _log_info(const String &p_text);

	Array _tool_definitions() const;
	String _system_prompt() const;
	Vector<String> _headers(const Provider &p_provider) const;
	String _build_openai_body(const Provider &p_provider) const;
	String _build_anthropic_body(const Provider &p_provider) const;
	void _request_chat();
	void _http_completed(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body);
	void _handle_chat_response(const Dictionary &p_response);
	void _handle_models_response(const Dictionary &p_response);
	void _process_assistant_turn(const String &p_text, const Array &p_calls, const Variant &p_raw = Variant());
	void _finish_turn();

	// Tools.
	static String _normalize_path(const String &p_path, bool &r_ok);
	String _run_tool(const String &p_name, const Dictionary &p_args);
	String _tool_list_files(const Dictionary &p_args);
	String _tool_read_file(const Dictionary &p_args);
	String _tool_write_file(const Dictionary &p_args);
	String _tool_edit_file(const Dictionary &p_args);
	String _tool_class_docs(const Dictionary &p_args);
	String _tool_scene_tree(const Dictionary &p_args);
	bool _store_file(const String &p_path, const String &p_content);
	void _backup_file(const String &p_path);
	String _validate_file(const String &p_path, const Variant &p_previous);
	void _undo_ai_changes();
	String _tool_delete_file(const Dictionary &p_args);
	String _tool_move_file(const Dictionary &p_args);
	String _tool_make_directory(const Dictionary &p_args);
	String _tool_search_files(const Dictionary &p_args);
	String _tool_project_info(const Dictionary &p_args);
	String _tool_open_in_editor(const Dictionary &p_args);
	String _tool_run_project(const Dictionary &p_args);
	String _tool_set_project_setting(const Dictionary &p_args);
	void _list_recursive(const String &p_dir, int p_depth, int p_max_depth, PackedStringArray &r_out) const;
	void _search_recursive(const String &p_dir, const String &p_query, PackedStringArray &r_out) const;
	void _mark_changed(const String &p_path);
	void _refresh_editor_after_changes();

protected:
	void _notification(int p_what);

public:
	void open();

	AIAssistantDialog();
};

class AIAssistantEditorPlugin : public EditorPlugin {
	GDCLASS(AIAssistantEditorPlugin, EditorPlugin);

	Button *toolbar_button = nullptr;
	MenuButton *pack_button = nullptr;
	AIAssistantDialog *dialog = nullptr;

	void _toolbar_pressed();
	void _pack_menu_pressed(int p_id);

public:
	virtual String get_plugin_name() const override { return "AIAssistant"; }

	AIAssistantEditorPlugin();
};
