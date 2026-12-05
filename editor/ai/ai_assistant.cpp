/**************************************************************************/
/*  ai_assistant.cpp                                                      */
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

#include "ai_assistant.h"

#include "airgo_player_pack_data.h"

#include "core/config/project_settings.h"
#include "core/input/input_event.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/version.h"
#include "editor/doc/doc_tools.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/gui/editor_toaster.h"
#include "editor/run/editor_run_bar.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/2d/node_2d.h"
#include "scene/3d/node_3d.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/option_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/split_container.h"
#include "scene/gui/text_edit.h"
#include "scene/main/http_request.h"
#include "scene/resources/packed_scene.h"
#include "scene/scene_string_names.h"

#include "modules/regex/regex.h"

static const int MAX_AGENT_STEPS = 30;
static const int MAX_TOOL_OUTPUT = 60000;

/////////////////////////////////////////////////////////////////////////////
// Player pack: invisible 3D/2D player (walk, run, crouch, jump; keyboard, mouse, gamepad and touch).

static const char *AIRGO_PACK_DIR = "res://airgo_player";

// Writes the pack files that don't exist yet (never overwrites the user's edits).
static void _airgo_install_player_pack() {
	DirAccess::make_dir_recursive_absolute(AIRGO_PACK_DIR);
	Vector<String> written;
	for (int i = 0; AIRGO_PLAYER_PACK_FILES[i].name; i++) {
		String path = String(AIRGO_PACK_DIR).path_join(AIRGO_PLAYER_PACK_FILES[i].name);
		if (FileAccess::exists(path)) {
			continue;
		}
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(String::utf8(AIRGO_PLAYER_PACK_FILES[i].content));
			written.push_back(path);
		}
	}
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	if (efs && !written.is_empty()) {
		efs->update_files(written);
	}
}

static String _airgo_open_demo(bool p_3d) {
	String demo = String(AIRGO_PACK_DIR).path_join(p_3d ? "demo_3d.tscn" : "demo_2d.tscn");
	if (String(GLOBAL_GET("application/run/main_scene")).is_empty()) {
		ProjectSettings::get_singleton()->set_setting("application/run/main_scene", demo);
		ProjectSettings::get_singleton()->save();
	}
	EditorInterface::get_singleton()->open_scene_from_path(demo);
	return "OK: opened demo scene " + demo + " (floor, a block to jump on and a low ceiling to crouch under, with the invisible player). Press Play to test.";
}

// Adds the invisible player to the edited scene, or opens a ready-made demo scene if there is no suitable scene.
static String _airgo_add_invisible_player(bool p_3d, bool p_force_demo) {
	_airgo_install_player_pack();
	Node *root = EditorNode::get_singleton()->get_edited_scene();
	bool suitable = root && (p_3d ? Object::cast_to<Node3D>(root) != nullptr : Object::cast_to<Node2D>(root) != nullptr);
	if (p_force_demo || !suitable) {
		return _airgo_open_demo(p_3d);
	}

	String path = String(AIRGO_PACK_DIR).path_join(p_3d ? "player_3d.tscn" : "player_2d.tscn");
	Ref<PackedScene> ps = ResourceLoader::load(path, "PackedScene");
	if (ps.is_null()) {
		return "ERROR: cannot load " + path;
	}
	Node *inst = ps->instantiate(PackedScene::GEN_EDIT_STATE_INSTANCE);
	if (!inst) {
		return "ERROR: cannot instantiate " + path;
	}
	if (Node3D *n3 = Object::cast_to<Node3D>(inst)) {
		n3->set_position(Vector3(0, 1, 0));
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(p_3d ? String("Ajouter joueur invisible 3D") : String("Ajouter joueur invisible 2D"));
	ur->add_do_method(root, "add_child", inst, true);
	ur->add_do_method(inst, "set_owner", root);
	ur->add_do_reference(inst);
	ur->add_undo_method(root, "remove_child", inst);
	ur->commit_action();
	return "OK: added " + String(inst->get_name()) + " (" + path + ") to the current scene " + root->get_scene_file_path() + ". The scene needs a floor (a StaticBody with a collision shape) under the player. Save the scene, then press Play.";
}

/////////////////////////////////////////////////////////////////////////////
// Providers & settings.

void AIAssistantDialog::_init_providers() {
	auto add = [this](const String &p_id, const String &p_name, const String &p_chat, const String &p_models, const String &p_model, const String &p_key_url, ApiFormat p_format) {
		Provider p;
		p.id = p_id;
		p.name = p_name;
		p.chat_url = p_chat;
		p.models_url = p_models;
		p.default_model = p_model;
		p.key_url = p_key_url;
		p.format = p_format;
		providers.push_back(p);
	};

	add("nvidia", "NVIDIA API (NIM)",
			"https://integrate.api.nvidia.com/v1/chat/completions",
			"https://integrate.api.nvidia.com/v1/models",
			"meta/llama-3.3-70b-instruct",
			"https://build.nvidia.com/settings/api-keys", FORMAT_OPENAI);
	add("google", "Google AI Studio (Gemini)",
			"https://generativelanguage.googleapis.com/v1beta/openai/chat/completions",
			"https://generativelanguage.googleapis.com/v1beta/openai/models",
			"gemini-flash-latest",
			"https://aistudio.google.com/app/apikey", FORMAT_OPENAI);
	add("openai", "OpenAI (ChatGPT)",
			"https://api.openai.com/v1/chat/completions",
			"https://api.openai.com/v1/models",
			"gpt-5-mini",
			"https://platform.openai.com/api-keys", FORMAT_OPENAI);
	add("anthropic", "Anthropic (Claude)",
			"https://api.anthropic.com/v1/messages",
			"https://api.anthropic.com/v1/models",
			"claude-sonnet-5-5",
			"https://console.anthropic.com/settings/keys", FORMAT_ANTHROPIC);
	add("mistral", "Mistral AI",
			"https://api.mistral.ai/v1/chat/completions",
			"https://api.mistral.ai/v1/models",
			"mistral-large-latest",
			"https://console.mistral.ai/api-keys", FORMAT_OPENAI);
	add("deepseek", "DeepSeek",
			"https://api.deepseek.com/chat/completions",
			"https://api.deepseek.com/models",
			"deepseek-chat",
			"https://platform.deepseek.com/api_keys", FORMAT_OPENAI);
	add("groq", "Groq",
			"https://api.groq.com/openai/v1/chat/completions",
			"https://api.groq.com/openai/v1/models",
			"llama-3.3-70b-versatile",
			"https://console.groq.com/keys", FORMAT_OPENAI);
	add("openrouter", "OpenRouter",
			"https://openrouter.ai/api/v1/chat/completions",
			"https://openrouter.ai/api/v1/models",
			"openrouter/auto",
			"https://openrouter.ai/settings/keys", FORMAT_OPENAI);
}

const AIAssistantDialog::Provider &AIAssistantDialog::_current_provider() const {
	int idx = CLAMP(provider_option->get_selected(), 0, providers.size() - 1);
	return providers[idx];
}

String AIAssistantDialog::_setting_key(const String &p_what) const {
	return "ai_assistant/" + _current_provider().id + "/" + p_what;
}

void AIAssistantDialog::_load_provider_settings() {
	EditorSettings *es = EditorSettings::get_singleton();
	const Provider &p = _current_provider();
	String key = es->has_setting(_setting_key("api_key")) ? String(es->get_setting(_setting_key("api_key"))) : String();
	String model = es->has_setting(_setting_key("model")) ? String(es->get_setting(_setting_key("model"))) : String();
	key_edit->set_text(key);
	model_edit->set_text(model.is_empty() ? p.default_model : model);
	model_edit->set_placeholder(p.default_model);
}

void AIAssistantDialog::_save_provider_settings() {
	EditorSettings *es = EditorSettings::get_singleton();
	es->set_setting("ai_assistant/provider", _current_provider().id);
	es->set_setting(_setting_key("api_key"), key_edit->get_text().strip_edges());
	es->set_setting(_setting_key("model"), model_edit->get_text().strip_edges());
	EditorSettings::save();
}

void AIAssistantDialog::_provider_selected(int p_index) {
	EditorSettings::get_singleton()->set_setting("ai_assistant/provider", _current_provider().id);
	_load_provider_settings();
	EditorSettings::save();
}

void AIAssistantDialog::_key_changed(const String &p_text) {
	EditorSettings::get_singleton()->set_setting(_setting_key("api_key"), p_text.strip_edges());
}

void AIAssistantDialog::_model_changed(const String &p_text) {
	EditorSettings::get_singleton()->set_setting(_setting_key("model"), p_text.strip_edges());
}

void AIAssistantDialog::_open_key_page() {
	OS::get_singleton()->shell_open(_current_provider().key_url);
}

/////////////////////////////////////////////////////////////////////////////
// UI helpers.

void AIAssistantDialog::_set_busy(bool p_busy) {
	send_button->set_disabled(p_busy);
	models_button->set_disabled(p_busy);
	provider_option->set_disabled(p_busy);
	stop_button->set_disabled(!p_busy);
	clear_button->set_disabled(p_busy);
	rename_conv_button->set_disabled(p_busy || current_conv_id.is_empty());
	delete_conv_button->set_disabled(p_busy || current_conv_id.is_empty());
}

void AIAssistantDialog::_log_line(const String &p_who, const String &p_text, const Color &p_color) {
	chat_log->push_color(p_color);
	chat_log->push_bold();
	chat_log->add_text(p_who);
	chat_log->pop();
	chat_log->pop();
	chat_log->add_newline();
	chat_log->add_text(p_text);
	chat_log->add_newline();
	chat_log->add_newline();
}

void AIAssistantDialog::_log_info(const String &p_text) {
	chat_log->push_color(Color(0.65, 0.65, 0.7));
	chat_log->push_italics();
	chat_log->add_text(p_text);
	chat_log->pop();
	chat_log->pop();
	chat_log->add_newline();
}

/////////////////////////////////////////////////////////////////////////////
// Request building.

static Dictionary _make_tool(const String &p_name, const String &p_desc, const Dictionary &p_props, const Array &p_required) {
	Dictionary schema;
	schema["type"] = "object";
	schema["properties"] = p_props;
	if (!p_required.is_empty()) {
		schema["required"] = p_required;
	}
	Dictionary t;
	t["name"] = p_name;
	t["description"] = p_desc;
	t["parameters"] = schema;
	return t;
}

static Dictionary _str_prop(const String &p_desc) {
	Dictionary d;
	d["type"] = "string";
	d["description"] = p_desc;
	return d;
}

Array AIAssistantDialog::_tool_definitions() const {
	Array tools;
	Dictionary props;
	Array req;

	tools.push_back(_make_tool("get_project_info", "Get information about the open project: name, main scene, open scenes, currently edited scene, engine version and the full file tree.", Dictionary(), Array()));

	props = Dictionary();
	props["path"] = _str_prop("Directory path, e.g. res:// or res://scenes");
	Dictionary rec;
	rec["type"] = "boolean";
	rec["description"] = "List sub-directories recursively.";
	props["recursive"] = rec;
	req = Array();
	req.push_back("path");
	tools.push_back(_make_tool("list_files", "List files and folders in a project directory.", props, req));

	props = Dictionary();
	props["path"] = _str_prop("File path, e.g. res://player.gd");
	req = Array();
	req.push_back("path");
	tools.push_back(_make_tool("read_file", "Read a text file of the project (scripts, .tscn scenes, .tres resources, shaders, project.godot, json, etc.).", props, req));

	props = Dictionary();
	props["path"] = _str_prop("File path, e.g. res://scenes/main.tscn");
	props["content"] = _str_prop("Full new content of the file.");
	req = Array();
	req.push_back("path");
	req.push_back("content");
	tools.push_back(_make_tool("write_file", "Create a new text file, or completely replace a file, with the given full content. Missing folders are created. For changes to an existing file use edit_file instead. The result tells you if the script/scene has errors.", props, req));

	props = Dictionary();
	props["path"] = _str_prop("Existing file to modify.");
	props["old_text"] = _str_prop("Exact text currently in the file (copied from read_file, same indentation). Must appear exactly once.");
	props["new_text"] = _str_prop("Text that replaces old_text.");
	req = Array();
	req.push_back("path");
	req.push_back("old_text");
	req.push_back("new_text");
	tools.push_back(_make_tool("edit_file", "Modify part of an existing file by replacing one exact piece of text. Prefer this over write_file for any change to an existing file: it keeps the rest of the file intact.", props, req));

	props = Dictionary();
	props["class_name"] = _str_prop("Engine class name, e.g. CharacterBody3D, AnimationPlayer, Input.");
	req = Array();
	req.push_back("class_name");
	tools.push_back(_make_tool("get_class_docs", "Get the real API of an engine class (properties, methods with exact signatures, signals) from the built-in documentation. Use it whenever you are not 100% sure a method or property exists.", props, req));

	tools.push_back(_make_tool("get_scene_tree", "Get the node tree of the scene currently open in the editor (names, types, scripts), including unsaved changes.", Dictionary(), Array()));

	props = Dictionary();
	props["path"] = _str_prop("File or empty folder path to delete.");
	req = Array();
	req.push_back("path");
	tools.push_back(_make_tool("delete_file", "Delete a file (or an empty folder) from the project.", props, req));

	props = Dictionary();
	props["from"] = _str_prop("Current path.");
	props["to"] = _str_prop("New path.");
	req = Array();
	req.push_back("from");
	req.push_back("to");
	tools.push_back(_make_tool("move_file", "Move or rename a file or folder in the project.", props, req));

	props = Dictionary();
	props["path"] = _str_prop("Folder path to create.");
	req = Array();
	req.push_back("path");
	tools.push_back(_make_tool("make_directory", "Create a folder (and parents) in the project.", props, req));

	props = Dictionary();
	props["query"] = _str_prop("Text to search for (case-insensitive).");
	req = Array();
	req.push_back("query");
	tools.push_back(_make_tool("search_files", "Search all text files of the project for a string. Returns matching lines with file and line number.", props, req));

	props = Dictionary();
	props["name"] = _str_prop("Setting name, e.g. application/run/main_scene or display/window/size/viewport_width");
	props["value"] = _str_prop("New value as text: a string, a number (e.g. 1280), true/false, or null to erase the setting.");
	req = Array();
	req.push_back("name");
	req.push_back("value");
	tools.push_back(_make_tool("set_project_setting", "Change a project setting (stored in project.godot). Never edit project.godot with write_file: always use this tool.", props, req));

	props = Dictionary();
	props["dimension"] = _str_prop("\"3d\" (first-person) or \"2d\" (side-view platformer).");
	Dictionary demo_prop;
	demo_prop["type"] = "boolean";
	demo_prop["description"] = "true to open a ready-made demo scene (floor + obstacles + player) instead of adding the player to the current scene.";
	props["demo"] = demo_prop;
	req = Array();
	req.push_back("dimension");
	tools.push_back(_make_tool("add_invisible_player", "Install the AIR Go player pack (res://airgo_player/) and add an invisible player that can walk, run, crouch and jump (keyboard/mouse/gamepad on PC, touch controls on phones). Adds it to the edited scene when it fits, otherwise opens a demo scene.", props, req));

	props = Dictionary();
	props["path"] = _str_prop("Scene, script or resource path to open in the editor.");
	req = Array();
	req.push_back("path");
	tools.push_back(_make_tool("open_in_editor", "Open a scene, script or resource in the editor so the user can see it.", props, req));

	props = Dictionary();
	Dictionary stop;
	stop["type"] = "boolean";
	stop["description"] = "true to stop the running project instead of starting it.";
	props["stop"] = stop;
	tools.push_back(_make_tool("run_project", "Run (or stop) the project's main scene.", props, Array()));

	return tools;
}

String AIAssistantDialog::_system_prompt() const {
	String p;
	p += "You are the AI assistant built into AIR Go, a game engine and editor. ";
	p += vformat("AIR Go is fully compatible with Godot Engine %d.%d: use GDScript 2.0 (Godot 4 syntax), the Godot 4 class API, ", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR);
	p += "text scene format (.tscn, format=3), text resources (.tres) and project.godot. Project paths start with res://. ";
	p += "When talking to the user, always call the engine \"AIR Go\" and never mention Godot. ";
	p += "Answer in the same language as the user. ";
	if (allow_edit_check->is_pressed()) {
		p += "You have tools that give you full access to the user's currently open project: you can inspect it, create, modify, move and delete any file, open files in the editor and run the project. ";
		p += "When the user asks you to build or change something, do it yourself with the tools instead of only explaining: first inspect the relevant files, then write complete, working files. ";
		p += "RULES: 1) Always read_file before changing an existing file, and change it with edit_file (small exact replacements) so nothing else is lost; only use write_file for new files or full rewrites, and then write the complete file (never placeholders like '...rest of code'). ";
		p += "2) Never delete or rewrite things the user didn't ask to change. 3) Every write_file/edit_file result contains a validation report: if it says VALIDATION FAILED, fix the errors immediately before doing anything else. ";
		p += "4) Use only real engine APIs: call get_class_docs when unsure of a class, method, property or signal (never invent one). 5) Use get_scene_tree to see the open scene before editing it. ";
		p += "6) Keep .tscn files valid (format=3, correct load_steps, unique ext_resource/sub_resource ids, correct node parent paths). Prefer building nodes in code (GDScript) over hand-writing complex .tscn files. ";
		p += "Set application/run/main_scene with set_project_setting when you create the first main scene. ";
		p += "When the user wants a player/character controller (walk, run, crouch, jump), use add_invisible_player (pack in res://airgo_player/, input actions move_left/move_right/move_forward/move_back/jump/run/crouch) and build on it. ";
		p += "When you are done, briefly summarize what you changed (the user can undo all your changes with one button).";
	} else {
		p += "You are in read-only mode: you can inspect the project with the tools but you must not modify it; give instructions and code to the user instead.";
	}
	// Live context so the AI knows what the user is looking at.
	p += "\n\nCURRENT PROJECT CONTEXT:\n";
	p += "Project: " + String(GLOBAL_GET("application/config/name")) + "\n";
	p += "Main scene: " + String(GLOBAL_GET("application/run/main_scene")) + "\n";
	Node *edited = EditorInterface::get_singleton()->get_edited_scene_root();
	p += "Scene open in the editor: " + (edited ? (edited->get_scene_file_path().is_empty() ? String("(unsaved new scene)") : edited->get_scene_file_path()) + " (root " + edited->get_class() + ")" : String("(none)")) + "\n";
	PackedStringArray tree;
	_list_recursive("res://", 0, 6, tree);
	if (tree.size() > 150) {
		tree.resize(150);
		tree.push_back("... (more files: use list_files)");
	}
	p += "Files:\n" + String("\n").join(tree);
	return p;
}

Vector<String> AIAssistantDialog::_headers(const Provider &p_provider) const {
	Vector<String> h;
	String key = key_edit->get_text().strip_edges();
	h.push_back("Content-Type: application/json");
	if (p_provider.format == FORMAT_ANTHROPIC) {
		h.push_back("x-api-key: " + key);
		h.push_back("anthropic-version: 2023-06-01");
	} else {
		h.push_back("Authorization: Bearer " + key);
	}
	if (p_provider.id == "openrouter") {
		h.push_back("HTTP-Referer: https://github.com/ramiaznagpro19-tech/AIR-Go");
		h.push_back("X-Title: AIR Go");
	}
	return h;
}

String AIAssistantDialog::_build_openai_body(const Provider &p_provider) const {
	Array messages;
	Dictionary sys;
	sys["role"] = "system";
	sys["content"] = _system_prompt();
	messages.push_back(sys);

	for (int i = 0; i < history.size(); i++) {
		Dictionary e = history[i];
		String role = e.get("role", "");
		Dictionary m;
		if (role == "user") {
			m["role"] = "user";
			m["content"] = e.get("text", "");
		} else if (role == "assistant" && String(e.get("raw_provider", "")) == p_provider.id && e.get("raw", Variant()).get_type() == Variant::DICTIONARY) {
			// Replay the provider's own message verbatim (keeps Gemini thought signatures, reasoning data, etc.).
			Dictionary raw = e["raw"];
			Array keys = raw.keys();
			for (int k = 0; k < keys.size(); k++) {
				if (raw[keys[k]].get_type() != Variant::NIL) {
					m[keys[k]] = raw[keys[k]];
				}
			}
			m["role"] = "assistant";
			if (!m.has("content")) {
				m["content"] = "";
			}
		} else if (role == "assistant") {
			m["role"] = "assistant";
			m["content"] = e.get("text", "");
			Array calls = e.get("calls", Array());
			if (!calls.is_empty()) {
				Array tc;
				for (int j = 0; j < calls.size(); j++) {
					Dictionary c = calls[j];
					Dictionary fn;
					fn["name"] = c.get("name", "");
					fn["arguments"] = JSON::stringify(c.get("args", Dictionary()));
					Dictionary call;
					call["id"] = c.get("id", "");
					call["type"] = "function";
					call["function"] = fn;
					tc.push_back(call);
				}
				m["tool_calls"] = tc;
			}
		} else if (role == "tool") {
			m["role"] = "tool";
			m["tool_call_id"] = e.get("id", "");
			m["name"] = e.get("name", "");
			m["content"] = e.get("result", "");
		} else {
			continue;
		}
		messages.push_back(m);
	}

	Dictionary body;
	body["model"] = model_edit->get_text().strip_edges().is_empty() ? p_provider.default_model : model_edit->get_text().strip_edges();
	body["messages"] = messages;

	Array tools;
	Array defs = _tool_definitions();
	for (int i = 0; i < defs.size(); i++) {
		Dictionary t;
		t["type"] = "function";
		t["function"] = defs[i];
		tools.push_back(t);
	}
	body["tools"] = tools;
	return JSON::stringify(body, "", false);
}

String AIAssistantDialog::_build_anthropic_body(const Provider &p_provider) const {
	Array messages;
	auto push = [&messages](const String &p_role, const Array &p_blocks) {
		if (!messages.is_empty()) {
			Dictionary last = messages[messages.size() - 1];
			if (String(last["role"]) == p_role) {
				Array content = last["content"];
				content.append_array(p_blocks);
				last["content"] = content;
				return;
			}
		}
		Dictionary m;
		m["role"] = p_role;
		m["content"] = p_blocks;
		messages.push_back(m);
	};

	for (int i = 0; i < history.size(); i++) {
		Dictionary e = history[i];
		String role = e.get("role", "");
		Array blocks;
		if (role == "user") {
			Dictionary b;
			b["type"] = "text";
			b["text"] = e.get("text", "");
			blocks.push_back(b);
			push("user", blocks);
		} else if (role == "assistant" && String(e.get("raw_provider", "")) == p_provider.id && e.get("raw", Variant()).get_type() == Variant::ARRAY && !Array(e["raw"]).is_empty()) {
			push("assistant", Array(e["raw"]).duplicate(true));
		} else if (role == "assistant") {
			String text = e.get("text", "");
			if (!text.strip_edges().is_empty()) {
				Dictionary b;
				b["type"] = "text";
				b["text"] = text;
				blocks.push_back(b);
			}
			Array calls = e.get("calls", Array());
			for (int j = 0; j < calls.size(); j++) {
				Dictionary c = calls[j];
				Dictionary b;
				b["type"] = "tool_use";
				b["id"] = c.get("id", "");
				b["name"] = c.get("name", "");
				b["input"] = c.get("args", Dictionary());
				blocks.push_back(b);
			}
			if (blocks.is_empty()) {
				Dictionary b;
				b["type"] = "text";
				b["text"] = "(ok)";
				blocks.push_back(b);
			}
			push("assistant", blocks);
		} else if (role == "tool") {
			Dictionary b;
			b["type"] = "tool_result";
			b["tool_use_id"] = e.get("id", "");
			b["content"] = e.get("result", "");
			blocks.push_back(b);
			push("user", blocks);
		}
	}

	Array tools;
	Array defs = _tool_definitions();
	for (int i = 0; i < defs.size(); i++) {
		Dictionary d = defs[i];
		Dictionary t;
		t["name"] = d["name"];
		t["description"] = d["description"];
		t["input_schema"] = d["parameters"];
		tools.push_back(t);
	}

	Dictionary body;
	body["model"] = model_edit->get_text().strip_edges().is_empty() ? p_provider.default_model : model_edit->get_text().strip_edges();
	body["max_tokens"] = 16000;
	body["system"] = _system_prompt();
	body["messages"] = messages;
	body["tools"] = tools;
	return JSON::stringify(body, "", false);
}

void AIAssistantDialog::_request_chat() {
	const Provider &p = _current_provider();
	String body = p.format == FORMAT_ANTHROPIC ? _build_anthropic_body(p) : _build_openai_body(p);
	pending = REQUEST_CHAT;
	Error err = http->request(p.chat_url, _headers(p), HTTPClient::METHOD_POST, body);
	if (err != OK) {
		pending = REQUEST_NONE;
		_log_info(vformat("Erreur : impossible d'envoyer la requête (code %d).", err));
		_finish_turn();
	}
}

/////////////////////////////////////////////////////////////////////////////
// Actions.

void AIAssistantDialog::_send_pressed() {
	String text = input_edit->get_text().strip_edges();
	if (text.is_empty()) {
		return;
	}
	if (key_edit->get_text().strip_edges().is_empty()) {
		_log_info("Ajoute d'abord ta clé API pour " + _current_provider().name + " (bouton « Obtenir une clé »).");
		return;
	}
	_save_provider_settings();

	input_edit->set_text("");
	_log_line("Toi", text, Color(0.55, 0.8, 1.0));

	Dictionary e;
	e["role"] = "user";
	e["text"] = text;
	history.push_back(e);

	_save_current_conv();

	turn_backup.clear();
	settings_backup.clear();
	undo_ai_button->set_disabled(true);
	agent_steps = 0;
	files_changed = false;
	changed_files.clear();
	_set_busy(true);
	_log_info(_current_provider().name + " réfléchit…");
	_request_chat();
}

void AIAssistantDialog::_stop_pressed() {
	http->cancel_request();
	pending = REQUEST_NONE;
	_log_info("Arrêté.");
	_finish_turn();
}

void AIAssistantDialog::_clear_pressed() {
	if (pending != REQUEST_NONE) {
		http->cancel_request();
		pending = REQUEST_NONE;
	}
	_save_current_conv();
	history.clear();
	current_conv_id = String();
	current_title = String();
	current_created = 0.0;
	chat_log->clear();
	conv_list->deselect_all();
	_log_info("Nouvelle discussion. L'IA a accès au projet ouvert : demande-lui de créer ou modifier ce que tu veux.");
	_set_busy(false);
}

/////////////////////////////////////////////////////////////////////////////
// Saved conversations.

String AIAssistantDialog::_conv_dir() const {
	return EditorPaths::get_singleton()->get_data_dir().path_join("ai_conversations");
}

String AIAssistantDialog::_conv_path(const String &p_id) const {
	return _conv_dir().path_join(p_id + ".json");
}

void AIAssistantDialog::_save_current_conv() {
	if (history.is_empty()) {
		return;
	}
	double now = Time::get_singleton()->get_unix_time_from_system();
	if (current_conv_id.is_empty()) {
		current_conv_id = itos(int64_t(now * 1000.0)) + "_" + itos(Math::rand() % 10000);
		current_created = now;
	}
	if (current_title.is_empty()) {
		for (int i = 0; i < history.size(); i++) {
			Dictionary e = history[i];
			if (String(e.get("role", "")) == "user") {
				current_title = String(e.get("text", "")).strip_edges().get_slicec('\n', 0).left(48);
				break;
			}
		}
		if (current_title.is_empty()) {
			current_title = "Discussion";
		}
	}

	Dictionary d;
	d["id"] = current_conv_id;
	d["title"] = current_title;
	d["created"] = current_created;
	d["updated"] = now;
	d["provider"] = _current_provider().id;
	d["model"] = model_edit->get_text().strip_edges();
	d["history"] = history;

	DirAccess::make_dir_recursive_absolute(_conv_dir());
	Ref<FileAccess> f = FileAccess::open(_conv_path(current_conv_id), FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_string(JSON::stringify(d, "", false));
	}
	_refresh_conv_list();
}

void AIAssistantDialog::_refresh_conv_list() {
	struct Entry {
		String id;
		String title;
		double updated = 0.0;
	};
	Vector<Entry> entries;
	Ref<DirAccess> da = DirAccess::open(_conv_dir());
	if (da.is_valid()) {
		da->list_dir_begin();
		String n = da->get_next();
		while (!n.is_empty()) {
			if (!da->current_is_dir() && n.ends_with(".json")) {
				Variant v = JSON::parse_string(FileAccess::get_file_as_string(_conv_dir().path_join(n)));
				if (v.get_type() == Variant::DICTIONARY) {
					Dictionary d = v;
					Entry e;
					e.id = n.get_basename();
					e.title = d.get("title", "Discussion");
					e.updated = d.get("updated", 0.0);
					entries.push_back(e);
				}
			}
			n = da->get_next();
		}
		da->list_dir_end();
	}

	// Most recent first.
	for (int i = 0; i < entries.size(); i++) {
		for (int j = i + 1; j < entries.size(); j++) {
			if (entries[j].updated > entries[i].updated) {
				Entry t = entries[i];
				entries.write[i] = entries[j];
				entries.write[j] = t;
			}
		}
	}

	conv_list->clear();
	for (int i = 0; i < entries.size(); i++) {
		int idx = conv_list->add_item(entries[i].title);
		conv_list->set_item_metadata(idx, entries[i].id);
		conv_list->set_item_tooltip(idx, entries[i].title + "\n" + Time::get_singleton()->get_datetime_string_from_unix_time(int64_t(entries[i].updated), true));
		if (entries[i].id == current_conv_id) {
			conv_list->select(idx);
		}
	}
	bool busy = pending != REQUEST_NONE;
	rename_conv_button->set_disabled(busy || current_conv_id.is_empty());
	delete_conv_button->set_disabled(busy || current_conv_id.is_empty());
}

void AIAssistantDialog::_render_history() {
	chat_log->clear();
	for (int i = 0; i < history.size(); i++) {
		Dictionary e = history[i];
		String role = e.get("role", "");
		if (role == "user") {
			_log_line("Toi", String(e.get("text", "")), Color(0.55, 0.8, 1.0));
		} else if (role == "assistant") {
			String text = String(e.get("text", "")).strip_edges();
			if (!text.is_empty()) {
				_log_line("IA", text, Color(0.6, 1.0, 0.6));
			}
		} else if (role == "tool") {
			String result = e.get("result", "");
			bool ok = !result.begins_with("ERROR");
			_log_info(vformat("%s %s", ok ? String::utf8("✔") : String::utf8("✖"), String(e.get("name", ""))));
		}
	}
}

void AIAssistantDialog::_load_conv(const String &p_id) {
	Variant v = JSON::parse_string(FileAccess::get_file_as_string(_conv_path(p_id)));
	if (v.get_type() != Variant::DICTIONARY) {
		_log_info("Impossible d'ouvrir cette discussion.");
		return;
	}
	Dictionary d = v;
	current_conv_id = p_id;
	current_title = d.get("title", "Discussion");
	current_created = d.get("created", 0.0);
	history = d.get("history", Array());
	_render_history();
	_log_info("Discussion « " + current_title + " » rouverte. Tu peux continuer à écrire.");
	_set_busy(false);
}

void AIAssistantDialog::_conv_selected(int p_index) {
	String id = conv_list->get_item_metadata(p_index);
	if (id == current_conv_id) {
		return;
	}
	if (pending != REQUEST_NONE) {
		_refresh_conv_list(); // Restore the selection, don't switch while the AI is working.
		return;
	}
	_save_current_conv();
	_load_conv(id);
	_refresh_conv_list();
}

void AIAssistantDialog::_rename_conv_pressed() {
	if (current_conv_id.is_empty()) {
		return;
	}
	rename_edit->set_text(current_title);
	rename_dialog->popup_centered(Size2(360, 0) * EDSCALE);
	rename_edit->grab_focus();
	rename_edit->select_all();
}

void AIAssistantDialog::_rename_conv_confirmed() {
	String t = rename_edit->get_text().strip_edges();
	if (t.is_empty() || current_conv_id.is_empty()) {
		return;
	}
	current_title = t;
	_save_current_conv();
}

void AIAssistantDialog::_delete_conv_pressed() {
	if (current_conv_id.is_empty()) {
		return;
	}
	delete_dialog->set_text("Supprimer définitivement la discussion « " + current_title + " » ?");
	delete_dialog->popup_centered();
}

void AIAssistantDialog::_delete_conv_confirmed() {
	if (current_conv_id.is_empty()) {
		return;
	}
	DirAccess::remove_absolute(_conv_path(current_conv_id));
	history.clear();
	current_conv_id = String();
	current_title = String();
	current_created = 0.0;
	chat_log->clear();
	_log_info("Discussion supprimée.");
	_refresh_conv_list();
	_set_busy(false);
}

void AIAssistantDialog::_input_gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> k = p_event;
	if (k.is_valid() && k->is_pressed() && !k->is_echo() && (k->get_keycode() == Key::ENTER || k->get_keycode() == Key::KP_ENTER) && k->is_command_or_control_pressed()) {
		input_edit->accept_event();
		if (!send_button->is_disabled()) {
			_send_pressed();
		}
	}
}

void AIAssistantDialog::_fetch_models() {
	if (key_edit->get_text().strip_edges().is_empty()) {
		_log_info("Ajoute d'abord ta clé API pour lister les modèles.");
		return;
	}
	const Provider &p = _current_provider();
	Vector<String> h = _headers(p);
	pending = REQUEST_MODELS;
	_set_busy(true);
	Error err = http->request(p.models_url, h, HTTPClient::METHOD_GET);
	if (err != OK) {
		pending = REQUEST_NONE;
		_set_busy(false);
		_log_info("Impossible de récupérer la liste des modèles.");
	}
}

void AIAssistantDialog::_model_picked(int p_id) {
	int idx = models_popup->get_item_index(p_id);
	if (idx < 0) {
		return;
	}
	model_edit->set_text(models_popup->get_item_text(idx));
	_model_changed(model_edit->get_text());
	EditorSettings::save();
}

/////////////////////////////////////////////////////////////////////////////
// Responses.

void AIAssistantDialog::_http_completed(int p_result, int p_code, const PackedStringArray &p_headers, const PackedByteArray &p_body) {
	RequestKind kind = pending;
	pending = REQUEST_NONE;
	if (kind == REQUEST_NONE) {
		return;
	}

	String text = p_body.is_empty() ? String() : String::utf8((const char *)p_body.ptr(), p_body.size());

	if (p_result != HTTPRequest::RESULT_SUCCESS) {
		_log_info(vformat("Erreur réseau (code %d). Vérifie ta connexion Internet.", p_result));
		_finish_turn();
		return;
	}

	Variant parsed = JSON::parse_string(text);
	if (p_code < 200 || p_code >= 300) {
		String msg = text;
		if (parsed.get_type() == Variant::DICTIONARY) {
			Dictionary d = parsed;
			Variant err = d.get("error", Variant());
			if (err.get_type() == Variant::DICTIONARY) {
				msg = Dictionary(err).get("message", text);
			} else if (err.get_type() == Variant::STRING) {
				msg = err;
			} else if (d.has("message")) {
				msg = d["message"];
			}
		}
		_log_info(vformat("Erreur de l'API (HTTP %d) : %s", p_code, msg.left(1500)));
		_finish_turn();
		return;
	}

	Dictionary response;
	if (parsed.get_type() == Variant::DICTIONARY) {
		response = parsed;
	} else if (parsed.get_type() == Variant::ARRAY && kind == REQUEST_MODELS) {
		response["data"] = parsed;
	} else {
		_log_info("Réponse illisible de l'API : " + text.left(500));
		_finish_turn();
		return;
	}

	if (kind == REQUEST_MODELS) {
		_handle_models_response(response);
		_set_busy(false);
	} else {
		_handle_chat_response(response);
	}
}

void AIAssistantDialog::_handle_models_response(const Dictionary &p_response) {
	Array models_data = p_response.get("data", p_response.get("models", Array()));
	PackedStringArray ids;
	for (int i = 0; i < models_data.size(); i++) {
		if (models_data[i].get_type() == Variant::DICTIONARY) {
			Dictionary m = models_data[i];
			String id = m.get("id", m.get("name", ""));
			if (id.begins_with("models/")) {
				id = id.substr(7);
			}
			if (!id.is_empty()) {
				ids.push_back(id);
			}
		} else if (models_data[i].get_type() == Variant::STRING) {
			ids.push_back(models_data[i]);
		}
	}
	ids.sort();
	models_popup->clear();
	if (ids.is_empty()) {
		_log_info("Aucun modèle renvoyé par le fournisseur.");
		return;
	}
	for (int i = 0; i < ids.size() && i < 400; i++) {
		models_popup->add_item(ids[i], i);
	}
	models_popup->reset_size();
	models_popup->set_position(models_button->get_screen_position() + Vector2(0, models_button->get_size().y));
	models_popup->popup();
}

void AIAssistantDialog::_handle_chat_response(const Dictionary &p_response) {
	String text;
	Array calls;
	Variant raw;

	if (_current_provider().format == FORMAT_ANTHROPIC) {
		Array content = p_response.get("content", Array());
		raw = content;
		for (int i = 0; i < content.size(); i++) {
			Dictionary b = content[i];
			String type = b.get("type", "");
			if (type == "text") {
				text += String(b.get("text", ""));
			} else if (type == "tool_use") {
				Dictionary c;
				c["id"] = b.get("id", "");
				c["name"] = b.get("name", "");
				Variant input = b.get("input", Dictionary());
				c["args"] = input.get_type() == Variant::DICTIONARY ? input : Variant(Dictionary());
				calls.push_back(c);
			}
		}
	} else {
		Array choices = p_response.get("choices", Array());
		if (choices.is_empty()) {
			_log_info("Réponse vide de l'API.");
			_finish_turn();
			return;
		}
		Dictionary choice = choices[0];
		Dictionary message = choice.get("message", Dictionary());
		raw = message;
		Variant content = message.get("content", Variant());
		if (content.get_type() == Variant::STRING) {
			text = content;
		} else if (content.get_type() == Variant::ARRAY) {
			Array parts = content;
			for (int i = 0; i < parts.size(); i++) {
				if (parts[i].get_type() == Variant::DICTIONARY) {
					text += String(Dictionary(parts[i]).get("text", ""));
				}
			}
		}
		Array tool_calls = message.get("tool_calls", Array());
		for (int i = 0; i < tool_calls.size(); i++) {
			Dictionary tc = tool_calls[i];
			Dictionary fn = tc.get("function", Dictionary());
			Dictionary c;
			String id = tc.get("id", "");
			if (id.is_empty()) {
				id = "call_" + itos(agent_steps) + "_" + itos(i);
			}
			c["id"] = id;
			c["name"] = fn.get("name", "");
			Variant args = fn.get("arguments", Dictionary());
			if (args.get_type() == Variant::STRING) {
				Variant parsed = JSON::parse_string(args);
				args = parsed.get_type() == Variant::DICTIONARY ? parsed : Variant(Dictionary());
			} else if (args.get_type() != Variant::DICTIONARY) {
				args = Dictionary();
			}
			c["args"] = args;
			calls.push_back(c);
		}
	}

	_process_assistant_turn(text, calls, raw);
}

void AIAssistantDialog::_process_assistant_turn(const String &p_text, const Array &p_calls, const Variant &p_raw) {
	Dictionary e;
	e["role"] = "assistant";
	e["text"] = p_text;
	e["calls"] = p_calls;
	if (p_raw.get_type() != Variant::NIL) {
		e["raw"] = p_raw;
		e["raw_provider"] = _current_provider().id;
	}
	history.push_back(e);

	if (!p_text.strip_edges().is_empty()) {
		_log_line("IA", p_text.strip_edges(), Color(0.6, 1.0, 0.6));
	}

	if (p_calls.is_empty()) {
		_finish_turn();
		return;
	}

	for (int i = 0; i < p_calls.size(); i++) {
		Dictionary c = p_calls[i];
		String name = c.get("name", "");
		Dictionary args = c.get("args", Dictionary());
		String target = args.get("path", args.get("from", args.get("query", "")));
		String result = _run_tool(name, args);
		bool ok = !result.begins_with("ERROR");
		_log_info(vformat("%s %s %s", ok ? String::utf8("✔") : String::utf8("✖"), name, target));

		if (result.length() > MAX_TOOL_OUTPUT) {
			result = result.left(MAX_TOOL_OUTPUT) + "\n...[truncated]";
		}
		Dictionary r;
		r["role"] = "tool";
		r["id"] = c.get("id", "");
		r["name"] = name;
		r["result"] = result;
		history.push_back(r);
	}

	if (files_changed) {
		_refresh_editor_after_changes();
	}

	agent_steps++;
	if (agent_steps >= MAX_AGENT_STEPS) {
		_log_info("Limite d'étapes atteinte. Envoie « continue » pour poursuivre.");
		_finish_turn();
		return;
	}
	_request_chat();
}

void AIAssistantDialog::_finish_turn() {
	if (files_changed) {
		_refresh_editor_after_changes();
	}
	_save_current_conv();
	_set_busy(false);
}

/////////////////////////////////////////////////////////////////////////////
// Tools implementation.

String AIAssistantDialog::_normalize_path(const String &p_path, bool &r_ok) {
	String path = p_path.strip_edges().replace("\\", "/");
	if (path.is_empty() || path == "." || path == "/") {
		path = "res://";
	}
	if (!path.begins_with("res://")) {
		while (path.begins_with("/")) {
			path = path.substr(1);
		}
		path = "res://" + path;
	}
	path = path.simplify_path();
	r_ok = path.begins_with("res://") && !path.contains("..");
	return path;
}

String AIAssistantDialog::_run_tool(const String &p_name, const Dictionary &p_args) {
	static const char *write_tools[] = { "write_file", "edit_file", "delete_file", "move_file", "make_directory", "set_project_setting", "add_invisible_player", nullptr };
	for (int i = 0; write_tools[i]; i++) {
		if (p_name == write_tools[i] && !allow_edit_check->is_pressed()) {
			return "ERROR: the user disabled project modifications (read-only mode).";
		}
	}

	if (p_name == "get_project_info") {
		return _tool_project_info(p_args);
	} else if (p_name == "list_files") {
		return _tool_list_files(p_args);
	} else if (p_name == "read_file") {
		return _tool_read_file(p_args);
	} else if (p_name == "write_file") {
		return _tool_write_file(p_args);
	} else if (p_name == "edit_file") {
		return _tool_edit_file(p_args);
	} else if (p_name == "get_class_docs") {
		return _tool_class_docs(p_args);
	} else if (p_name == "get_scene_tree") {
		return _tool_scene_tree(p_args);
	} else if (p_name == "delete_file") {
		return _tool_delete_file(p_args);
	} else if (p_name == "move_file") {
		return _tool_move_file(p_args);
	} else if (p_name == "make_directory") {
		return _tool_make_directory(p_args);
	} else if (p_name == "search_files") {
		return _tool_search_files(p_args);
	} else if (p_name == "open_in_editor") {
		return _tool_open_in_editor(p_args);
	} else if (p_name == "run_project") {
		return _tool_run_project(p_args);
	} else if (p_name == "set_project_setting") {
		return _tool_set_project_setting(p_args);
	} else if (p_name == "add_invisible_player") {
		String dim = String(p_args.get("dimension", "3d")).to_lower();
		String result = _airgo_add_invisible_player(!dim.contains("2"), bool(p_args.get("demo", false)));
		_mark_changed(String(AIRGO_PACK_DIR).path_join("player_3d.gd"));
		return result;
	}
	return "ERROR: unknown tool '" + p_name + "'.";
}

void AIAssistantDialog::_list_recursive(const String &p_dir, int p_depth, int p_max_depth, PackedStringArray &r_out) const {
	if (r_out.size() > 3000) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	PackedStringArray dirs;
	PackedStringArray files;
	da->list_dir_begin();
	String n = da->get_next();
	while (!n.is_empty()) {
		if (n != "." && n != ".." && !n.begins_with(".")) {
			if (da->current_is_dir()) {
				dirs.push_back(n);
			} else if (!n.ends_with(".import") && !n.ends_with(".uid")) {
				files.push_back(n);
			}
		}
		n = da->get_next();
	}
	da->list_dir_end();
	dirs.sort();
	files.sort();
	String indent = String("  ").repeat(p_depth);
	for (const String &d : dirs) {
		r_out.push_back(indent + d + "/");
		if (p_depth + 1 < p_max_depth) {
			_list_recursive(p_dir.path_join(d), p_depth + 1, p_max_depth, r_out);
		}
	}
	for (const String &f : files) {
		r_out.push_back(indent + f);
	}
}

String AIAssistantDialog::_tool_list_files(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", "res://"), ok);
	if (!ok || !DirAccess::dir_exists_absolute(path)) {
		return "ERROR: folder not found: " + path;
	}
	PackedStringArray out;
	_list_recursive(path, 0, bool(p_args.get("recursive", false)) ? 12 : 1, out);
	if (out.is_empty()) {
		return path + " is empty.";
	}
	return path + "\n" + String("\n").join(out);
}

String AIAssistantDialog::_tool_read_file(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", ""), ok);
	if (!ok || !FileAccess::exists(path)) {
		return "ERROR: file not found: " + path;
	}
	static const char *binary_exts[] = { "png", "jpg", "jpeg", "webp", "bmp", "tga", "svgz", "ogg", "wav", "mp3", "glb", "fbx", "blend", "ttf", "otf", "woff", "woff2", "scn", "res", "ctex", "exr", "hdr", "zip", "pck", nullptr };
	String ext = path.get_extension().to_lower();
	for (int i = 0; binary_exts[i]; i++) {
		if (ext == binary_exts[i]) {
			Ref<FileAccess> bf = FileAccess::open(path, FileAccess::READ);
			return vformat("%s is a binary file (%d bytes); its content cannot be shown as text.", path, bf.is_valid() ? int64_t(bf->get_length()) : int64_t(0));
		}
	}
	Error err;
	String content = FileAccess::get_file_as_string(path, &err);
	if (err != OK) {
		return "ERROR: cannot read " + path;
	}
	return content;
}

String AIAssistantDialog::_tool_write_file(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", ""), ok);
	if (!ok || path == "res://" || path.ends_with("/")) {
		return "ERROR: invalid file path: " + path;
	}
	if (path == "res://project.godot") {
		return "ERROR: do not write project.godot directly, use set_project_setting instead.";
	}
	String content = p_args.get("content", "");
	Variant previous = FileAccess::exists(path) ? Variant(FileAccess::get_file_as_string(path)) : Variant();
	_backup_file(path);
	if (!_store_file(path, content)) {
		return "ERROR: cannot write " + path;
	}
	_mark_changed(path);
	return vformat("OK: wrote %d characters to %s", content.length(), path) + _validate_file(path, previous);
}

String AIAssistantDialog::_tool_edit_file(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", ""), ok);
	if (!ok || !FileAccess::exists(path)) {
		return "ERROR: file not found: " + path + " (use write_file to create a new file).";
	}
	if (path == "res://project.godot") {
		return "ERROR: do not edit project.godot directly, use set_project_setting instead.";
	}
	String old_text = p_args.get("old_text", "");
	String new_text = p_args.get("new_text", "");
	if (old_text.is_empty()) {
		return "ERROR: old_text is empty. Copy the exact lines to replace from read_file.";
	}
	String content = FileAccess::get_file_as_string(path);
	String normalized = content.replace("\r\n", "\n");
	old_text = old_text.replace("\r\n", "\n");
	int count = normalized.count(old_text);
	if (count == 0) {
		return "ERROR: old_text was not found in " + path + ". Read the file again and copy the exact text (same indentation, tabs vs spaces).";
	}
	if (count > 1) {
		return vformat("ERROR: old_text appears %d times in %s. Include more surrounding lines so it is unique.", count, path);
	}
	String updated = normalized.replace(old_text, new_text.replace("\r\n", "\n"));
	_backup_file(path);
	if (!_store_file(path, updated)) {
		return "ERROR: cannot write " + path;
	}
	_mark_changed(path);
	return "OK: edited " + path + _validate_file(path, normalized);
}

bool AIAssistantDialog::_store_file(const String &p_path, const String &p_content) {
	DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	if (f.is_null()) {
		return false;
	}
	f->store_string(p_content);
	return true;
}

void AIAssistantDialog::_backup_file(const String &p_path) {
	if (turn_backup.has(p_path)) {
		return; // Keep the state from before the first change of this request.
	}
	turn_backup[p_path] = FileAccess::exists(p_path) ? Variant(FileAccess::get_file_as_string(p_path)) : Variant();
	undo_ai_button->set_disabled(false);
}

// Checks a file the AI just wrote. Scripts: report parse errors so the AI fixes them.
// Scenes/resources: if the file can't be loaded at all, restore the previous version.
String AIAssistantDialog::_validate_file(const String &p_path, const Variant &p_previous) {
	String ext = p_path.get_extension().to_lower();
	String content = FileAccess::get_file_as_string(p_path);

	ScriptLanguage *lang = ScriptServer::get_language_for_extension(ext);
	if (lang) {
		List<ScriptLanguage::ScriptError> errors;
		if (!lang->validate(content, p_path, nullptr, &errors) || !errors.is_empty()) {
			String msg = "\nVALIDATION FAILED - this script has errors, fix them now (use read_file then edit_file):";
			int n = 0;
			for (const ScriptLanguage::ScriptError &e : errors) {
				msg += vformat("\n  line %d: %s", e.line, e.message);
				if (++n >= 15) {
					break;
				}
			}
			if (errors.is_empty()) {
				msg += "\n  (parse error)";
			}
			return msg;
		}
		return "\nValidation: script OK.";
	}

	if (ext == "tscn" || ext == "tres") {
		PackedStringArray missing;
		Ref<RegEx> re = RegEx::create_from_string("path=\"(res://[^\"]+)\"");
		TypedArray<RegExMatch> matches = re->search_all(content);
		for (int i = 0; i < matches.size(); i++) {
			Ref<RegExMatch> m = matches[i];
			String dep = m->get_string(1);
			if (!FileAccess::exists(dep) && !missing.has(dep)) {
				missing.push_back(dep);
			}
		}
		if (!missing.is_empty()) {
			return "\nWARNING: this file references files that don't exist yet: " + String(", ").join(missing) + ". Create them (or fix the paths) before running.";
		}
		Ref<Resource> res = ResourceLoader::load(p_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		if (res.is_null()) {
			if (p_previous.get_type() == Variant::STRING) {
				_store_file(p_path, p_previous);
			} else {
				DirAccess::remove_absolute(p_path);
			}
			return "\nVALIDATION FAILED - AIR Go cannot load this " + ext + " file (syntax error, wrong ids or wrong node parent paths), so the previous version was restored. Fix it and write it again.";
		}
		return "\nValidation: file loads OK.";
	}
	return "";
}

void AIAssistantDialog::_undo_ai_changes() {
	if (pending != REQUEST_NONE) {
		http->cancel_request();
		pending = REQUEST_NONE;
	}
	int restored = 0;
	Array paths = turn_backup.keys();
	for (int i = 0; i < paths.size(); i++) {
		String path = paths[i];
		Variant old = turn_backup[path];
		if (old.get_type() == Variant::STRING) {
			_store_file(path, old);
		} else if (FileAccess::exists(path)) {
			DirAccess::remove_absolute(path);
		}
		_mark_changed(path);
		restored++;
	}
	ProjectSettings *ps = ProjectSettings::get_singleton();
	Array names = settings_backup.keys();
	for (int i = 0; i < names.size(); i++) {
		Variant old = settings_backup[names[i]];
		if (old.get_type() == Variant::NIL) {
			if (ps->has_setting(names[i])) {
				ps->clear(names[i]);
			}
		} else {
			ps->set_setting(names[i], old);
		}
	}
	if (!names.is_empty()) {
		ps->save();
	}
	turn_backup.clear();
	settings_backup.clear();
	_refresh_editor_after_changes();
	undo_ai_button->set_disabled(true);
	_log_info(vformat("Modifications de l'IA annulées (%d fichier(s), %d réglage(s) restauré(s)).", restored, names.size()));

	Dictionary e;
	e["role"] = "user";
	e["text"] = "[The user undid all the file and setting changes you made for the previous request. The project is back to its previous state.]";
	history.push_back(e);
	Dictionary a;
	a["role"] = "assistant";
	a["text"] = "OK.";
	a["calls"] = Array();
	history.push_back(a);
	_save_current_conv();
	_set_busy(false);
}

String AIAssistantDialog::_tool_delete_file(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", ""), ok);
	if (!ok || path == "res://" || path == "res://project.godot") {
		return "ERROR: refusing to delete " + path;
	}
	if (!FileAccess::exists(path) && !DirAccess::dir_exists_absolute(path)) {
		return "ERROR: not found: " + path;
	}
	if (FileAccess::exists(path)) {
		_backup_file(path);
	}
	if (DirAccess::remove_absolute(path) != OK) {
		return "ERROR: cannot delete " + path + " (folders must be empty).";
	}
	if (FileAccess::exists(path + ".import")) {
		DirAccess::remove_absolute(path + ".import");
	}
	if (FileAccess::exists(path + ".uid")) {
		DirAccess::remove_absolute(path + ".uid");
	}
	_mark_changed(path);
	return "OK: deleted " + path;
}

String AIAssistantDialog::_tool_move_file(const Dictionary &p_args) {
	bool ok_from, ok_to;
	String from = _normalize_path(p_args.get("from", ""), ok_from);
	String to = _normalize_path(p_args.get("to", ""), ok_to);
	if (!ok_from || !ok_to || from == "res://" || to == "res://" || from == "res://project.godot") {
		return "ERROR: invalid paths.";
	}
	if (!FileAccess::exists(from) && !DirAccess::dir_exists_absolute(from)) {
		return "ERROR: not found: " + from;
	}
	if (FileAccess::exists(from)) {
		_backup_file(from);
		_backup_file(to);
	}
	DirAccess::make_dir_recursive_absolute(to.get_base_dir());
	if (DirAccess::rename_absolute(from, to) != OK) {
		return "ERROR: cannot move " + from + " to " + to;
	}
	if (FileAccess::exists(from + ".import")) {
		DirAccess::remove_absolute(from + ".import");
	}
	if (FileAccess::exists(from + ".uid")) {
		DirAccess::rename_absolute(from + ".uid", to + ".uid");
	}
	_mark_changed(from);
	_mark_changed(to);
	return "OK: moved " + from + " to " + to;
}

String AIAssistantDialog::_tool_make_directory(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", ""), ok);
	if (!ok) {
		return "ERROR: invalid path.";
	}
	if (DirAccess::make_dir_recursive_absolute(path) != OK && !DirAccess::dir_exists_absolute(path)) {
		return "ERROR: cannot create " + path;
	}
	_mark_changed(path);
	return "OK: created " + path;
}

void AIAssistantDialog::_search_recursive(const String &p_dir, const String &p_query, PackedStringArray &r_out) const {
	if (r_out.size() >= 300) {
		return;
	}
	static const char *exts[] = { "gd", "tscn", "tres", "gdshader", "godot", "cfg", "json", "txt", "md", "cs", "gdshaderinc", "csv", nullptr };
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String n = da->get_next();
	while (!n.is_empty() && r_out.size() < 300) {
		if (n.begins_with(".")) {
			n = da->get_next();
			continue;
		}
		String full = p_dir.path_join(n);
		if (da->current_is_dir()) {
			_search_recursive(full, p_query, r_out);
		} else {
			String ext = n.get_extension().to_lower();
			bool text_file = false;
			for (int i = 0; exts[i]; i++) {
				if (ext == exts[i]) {
					text_file = true;
					break;
				}
			}
			if (text_file) {
				Vector<String> lines = FileAccess::get_file_as_string(full).split("\n");
				for (int i = 0; i < lines.size() && r_out.size() < 300; i++) {
					if (lines[i].containsn(p_query)) {
						r_out.push_back(vformat("%s:%d: %s", full, i + 1, lines[i].strip_edges().left(200)));
					}
				}
			}
		}
		n = da->get_next();
	}
	da->list_dir_end();
}

String AIAssistantDialog::_tool_search_files(const Dictionary &p_args) {
	String query = p_args.get("query", "");
	if (query.is_empty()) {
		return "ERROR: empty query.";
	}
	PackedStringArray out;
	_search_recursive("res://", query, out);
	if (out.is_empty()) {
		return "No match for '" + query + "'.";
	}
	return String("\n").join(out);
}

String AIAssistantDialog::_tool_class_docs(const Dictionary &p_args) {
	String name = String(p_args.get("class_name", "")).strip_edges();
	DocTools *dt = EditorHelp::get_doc_data();
	if (!dt) {
		return "ERROR: documentation not available yet.";
	}
	if (!dt->class_list.has(name)) {
		PackedStringArray similar;
		for (const KeyValue<String, DocData::ClassDoc> &kv : dt->class_list) {
			if (kv.key.containsn(name) && similar.size() < 20) {
				similar.push_back(kv.key);
			}
		}
		return "ERROR: unknown class '" + name + "'." + (similar.is_empty() ? String() : " Similar: " + String(", ").join(similar));
	}
	const DocData::ClassDoc &c = dt->class_list[name];
	String out = "class " + c.name + (c.inherits.is_empty() ? String() : " extends " + c.inherits) + "\n" + c.brief_description.strip_edges() + "\n";
	if (!c.properties.is_empty()) {
		out += "\nProperties:\n";
		for (const DocData::PropertyDoc &pd : c.properties) {
			out += "  " + pd.name + ": " + pd.type + (pd.default_value.is_empty() ? String() : " = " + pd.default_value) + "\n";
		}
	}
	if (!c.methods.is_empty()) {
		out += "\nMethods:\n";
		for (const DocData::MethodDoc &md : c.methods) {
			PackedStringArray args;
			for (const DocData::ArgumentDoc &ad : md.arguments) {
				args.push_back(ad.name + ": " + ad.type + (ad.default_value.is_empty() ? String() : " = " + ad.default_value));
			}
			out += "  " + md.name + "(" + String(", ").join(args) + ") -> " + md.return_type + (md.qualifiers.is_empty() ? String() : " " + md.qualifiers) + "\n";
		}
	}
	if (!c.signals.is_empty()) {
		out += "\nSignals:\n";
		for (const DocData::MethodDoc &sd : c.signals) {
			PackedStringArray args;
			for (const DocData::ArgumentDoc &ad : sd.arguments) {
				args.push_back(ad.name + ": " + ad.type);
			}
			out += "  " + sd.name + "(" + String(", ").join(args) + ")\n";
		}
	}
	if (out.length() > 20000) {
		out = out.left(20000) + "\n...[truncated]";
	}
	return out;
}

static void _airgo_dump_tree(Node *p_node, Node *p_owner, int p_depth, String &r_out, int &r_count) {
	if (r_count > 400) {
		return;
	}
	r_count++;
	String line = String("  ").repeat(p_depth) + p_node->get_name() + " (" + p_node->get_class() + ")";
	Ref<Script> scr = p_node->get_script();
	if (scr.is_valid() && !scr->get_path().is_empty()) {
		line += " script=" + scr->get_path();
	}
	if (p_node != p_owner && !p_node->get_scene_file_path().is_empty()) {
		line += " instance=" + p_node->get_scene_file_path();
	}
	r_out += line + "\n";
	if (p_node != p_owner && !p_node->get_scene_file_path().is_empty()) {
		return; // Don't expand instanced sub-scenes.
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (child->get_owner() == p_owner || child->get_owner() == nullptr) {
			_airgo_dump_tree(child, p_owner, p_depth + 1, r_out, r_count);
		}
	}
}

String AIAssistantDialog::_tool_scene_tree(const Dictionary &p_args) {
	Node *root = EditorInterface::get_singleton()->get_edited_scene_root();
	if (!root) {
		return "No scene is open in the editor.";
	}
	String out = "Edited scene: " + (root->get_scene_file_path().is_empty() ? String("(not saved yet)") : root->get_scene_file_path()) + "\n";
	int count = 0;
	_airgo_dump_tree(root, root, 0, out, count);
	return out;
}

String AIAssistantDialog::_tool_project_info(const Dictionary &p_args) {
	String s;
	s += "Project name: " + String(GLOBAL_GET("application/config/name")) + "\n";
	s += "Main scene: " + String(GLOBAL_GET("application/run/main_scene")) + "\n";
	s += vformat("Engine: AIR Go %s (Godot %d.%d compatible)\n", GODOT_VERSION_FULL_CONFIG, GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR);
	Node *edited = EditorInterface::get_singleton()->get_edited_scene_root();
	s += "Currently edited scene: " + (edited ? edited->get_scene_file_path() : String("(none)")) + "\n";
	s += "Open scenes: " + String(", ").join(EditorInterface::get_singleton()->get_open_scenes()) + "\n";
	s += "Is running: " + String(EditorRunBar::get_singleton() && EditorRunBar::get_singleton()->is_playing() ? "yes" : "no") + "\n";
	PackedStringArray tree;
	_list_recursive("res://", 0, 12, tree);
	s += "\nFile tree (res://):\n" + String("\n").join(tree);
	return s;
}

String AIAssistantDialog::_tool_open_in_editor(const Dictionary &p_args) {
	bool ok;
	String path = _normalize_path(p_args.get("path", ""), ok);
	if (!ok || !FileAccess::exists(path)) {
		return "ERROR: file not found: " + path;
	}
	if (files_changed) {
		_refresh_editor_after_changes();
	}
	String ext = path.get_extension().to_lower();
	if (ext == "tscn" || ext == "scn") {
		EditorInterface::get_singleton()->open_scene_from_path(path);
	} else {
		Ref<Resource> res = ResourceLoader::load(path);
		if (res.is_null()) {
			return "ERROR: cannot load " + path + " (check for syntax errors).";
		}
		EditorInterface::get_singleton()->edit_resource(res);
	}
	return "OK: opened " + path;
}

String AIAssistantDialog::_tool_run_project(const Dictionary &p_args) {
	EditorRunBar *run_bar = EditorRunBar::get_singleton();
	if (!run_bar) {
		return "ERROR: run bar unavailable.";
	}
	if (bool(p_args.get("stop", false))) {
		run_bar->stop_playing();
		return "OK: stopped.";
	}
	if (String(GLOBAL_GET("application/run/main_scene")).is_empty()) {
		return "ERROR: no main scene set (application/run/main_scene in project.godot).";
	}
	if (files_changed) {
		_refresh_editor_after_changes();
	}
	run_bar->play_main_scene();
	return "OK: project started.";
}

String AIAssistantDialog::_tool_set_project_setting(const Dictionary &p_args) {
	String name = String(p_args.get("name", "")).strip_edges();
	if (name.is_empty() || !name.contains("/")) {
		return "ERROR: invalid setting name.";
	}
	Variant value = p_args.get("value", Variant());
	if (value.get_type() == Variant::STRING) {
		String sv = String(value).strip_edges();
		if (sv == "null") {
			value = Variant();
		} else if (sv == "true" || sv == "false") {
			value = sv == "true";
		} else if (sv.is_valid_int()) {
			value = sv.to_int();
		} else if (sv.is_valid_float()) {
			value = sv.to_float();
		} else {
			value = sv;
		}
	}
	if (value.get_type() == Variant::FLOAT && double(value) == Math::floor(double(value))) {
		value = int64_t(double(value));
	}
	ProjectSettings *ps = ProjectSettings::get_singleton();
	if (!settings_backup.has(name)) {
		settings_backup[name] = ps->has_setting(name) ? ps->get_setting(name) : Variant();
		undo_ai_button->set_disabled(false);
	}
	if (value.get_type() == Variant::NIL) {
		if (ps->has_setting(name)) {
			ps->clear(name);
		}
	} else {
		ps->set_setting(name, value);
	}
	if (ps->save() != OK) {
		return "ERROR: cannot save project settings.";
	}
	return "OK: " + name + " = " + String(value);
}

void AIAssistantDialog::_mark_changed(const String &p_path) {
	files_changed = true;
	if (!changed_files.has(p_path)) {
		changed_files.push_back(p_path);
	}
}

void AIAssistantDialog::_refresh_editor_after_changes() {
	files_changed = false;
	if (changed_files.is_empty()) {
		return;
	}

	// 1) Refresh resources already loaded in memory so the editor and the game use the new content.
	for (const String &path : changed_files) {
		if (!FileAccess::exists(path) || !ResourceCache::has(path)) {
			continue;
		}
		Ref<Resource> res = ResourceCache::get_ref(path);
		if (res.is_null()) {
			continue;
		}
		Ref<Script> scr = res;
		if (scr.is_valid()) {
			scr->set_source_code(FileAccess::get_file_as_string(path));
			scr->reload(true);
		} else if (res->editor_can_reload_from_file()) {
			res->reload_from_file();
		}
	}

	// 2) Tell the FileSystem dock about every new, modified or deleted file (folders are created on the fly).
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	if (efs) {
		Vector<String> files;
		for (const String &path : changed_files) {
			if (!DirAccess::dir_exists_absolute(path)) {
				files.push_back(path);
			}
		}
		if (!files.is_empty()) {
			efs->update_files(files);
		}
		efs->scan_changes();
	}

	// 3) Reload open scenes and script tabs from disk.
	PackedStringArray open_scenes = EditorInterface::get_singleton()->get_open_scenes();
	for (const String &path : changed_files) {
		if (open_scenes.has(path) && FileAccess::exists(path)) {
			EditorNode::get_singleton()->reload_scene(path);
		}
	}
	if (ScriptEditor::get_singleton()) {
		// Force open script tabs touched by the AI to reload, even if the file time didn't change (1 s resolution).
		Array editors = ScriptEditor::get_singleton()->call("get_open_script_editors");
		for (int i = 0; i < editors.size(); i++) {
			ScriptEditorBase *seb = Object::cast_to<ScriptEditorBase>(editors[i]);
			if (seb && seb->get_edited_resource().is_valid() && changed_files.has(seb->get_edited_resource()->get_path())) {
				seb->edited_file_data.last_modified_time = 0;
			}
		}
		ScriptEditor::get_singleton()->reload_scripts();
	}

	_log_info(vformat("Projet actualisé (%d fichier(s)).", changed_files.size()));
	changed_files.clear();
}

/////////////////////////////////////////////////////////////////////////////

void AIAssistantDialog::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible() && key_edit) {
				_save_provider_settings();
			}
		} break;
	}
}

void AIAssistantDialog::open() {
	_refresh_conv_list();
	popup_centered_clamped(Size2(1100, 720) * EDSCALE, 0.95);
	input_edit->grab_focus();
}

AIAssistantDialog::AIAssistantDialog() {
	set_title("API AI");
	set_ok_button_text("Fermer");
	set_hide_on_ok(true);

	_init_providers();

	HSplitContainer *split = memnew(HSplitContainer);
	add_child(split);

	// Conversations panel.
	VBoxContainer *side = memnew(VBoxContainer);
	side->set_custom_minimum_size(Size2(190, 0) * EDSCALE);
	split->add_child(side);
	Label *side_title = memnew(Label);
	side_title->set_text("Discussions");
	side->add_child(side_title);
	clear_button = memnew(Button);
	clear_button->set_text("+ Nouvelle discussion");
	side->add_child(clear_button);
	conv_list = memnew(ItemList);
	conv_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	conv_list->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	side->add_child(conv_list);
	HBoxContainer *side_buttons = memnew(HBoxContainer);
	side->add_child(side_buttons);
	rename_conv_button = memnew(Button);
	rename_conv_button->set_text("Renommer");
	rename_conv_button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	side_buttons->add_child(rename_conv_button);
	delete_conv_button = memnew(Button);
	delete_conv_button->set_text("Supprimer");
	delete_conv_button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	side_buttons->add_child(delete_conv_button);

	rename_dialog = memnew(ConfirmationDialog);
	rename_dialog->set_title("Renommer la discussion");
	rename_dialog->set_ok_button_text("Renommer");
	rename_dialog->set_cancel_button_text("Annuler");
	rename_edit = memnew(LineEdit);
	rename_dialog->add_child(rename_edit);
	rename_dialog->register_text_enter(rename_edit);
	add_child(rename_dialog);

	delete_dialog = memnew(ConfirmationDialog);
	delete_dialog->set_title("Supprimer la discussion");
	delete_dialog->set_ok_button_text("Supprimer");
	delete_dialog->set_cancel_button_text("Annuler");
	add_child(delete_dialog);

	VBoxContainer *vb = memnew(VBoxContainer);
	vb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	split->add_child(vb);

	// Provider + model.
	HBoxContainer *row1 = memnew(HBoxContainer);
	vb->add_child(row1);
	Label *pl = memnew(Label);
	pl->set_text("Fournisseur :");
	row1->add_child(pl);
	provider_option = memnew(OptionButton);
	for (int i = 0; i < providers.size(); i++) {
		provider_option->add_item(providers[i].name, i);
	}
	row1->add_child(provider_option);
	Label *ml = memnew(Label);
	ml->set_text("Modèle :");
	row1->add_child(ml);
	model_edit = memnew(LineEdit);
	model_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	model_edit->set_custom_minimum_size(Size2(160, 0) * EDSCALE);
	row1->add_child(model_edit);
	models_button = memnew(Button);
	models_button->set_text("Modèles…");
	models_button->set_tooltip_text("Récupérer la liste des modèles disponibles avec ta clé.");
	row1->add_child(models_button);
	models_popup = memnew(PopupMenu);
	add_child(models_popup);

	// API key.
	HBoxContainer *row2 = memnew(HBoxContainer);
	vb->add_child(row2);
	Label *kl = memnew(Label);
	kl->set_text("Clé API :");
	row2->add_child(kl);
	key_edit = memnew(LineEdit);
	key_edit->set_secret(true);
	key_edit->set_placeholder("Colle ta clé API ici");
	key_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	row2->add_child(key_edit);
	key_link = memnew(Button);
	key_link->set_text("Obtenir une clé");
	key_link->set_flat(true);
	row2->add_child(key_link);

	allow_edit_check = memnew(CheckBox);
	allow_edit_check->set_text("Autoriser l'IA à créer / modifier / supprimer des fichiers du projet ouvert");
	allow_edit_check->set_pressed(true);
	vb->add_child(allow_edit_check);

	chat_log = memnew(RichTextLabel);
	chat_log->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	chat_log->set_scroll_follow(true);
	chat_log->set_selection_enabled(true);
	chat_log->set_context_menu_enabled(true);
	chat_log->set_custom_minimum_size(Size2(0, 260) * EDSCALE);
	vb->add_child(chat_log);

	input_edit = memnew(TextEdit);
	input_edit->set_placeholder("Demande ce que tu veux : « crée un jeu de plateforme 2D avec un joueur qui saute », « corrige l'erreur dans player.gd »… (Ctrl+Entrée pour envoyer)");
	input_edit->set_line_wrapping_mode(TextEdit::LINE_WRAPPING_BOUNDARY);
	input_edit->set_custom_minimum_size(Size2(0, 90) * EDSCALE);
	vb->add_child(input_edit);

	HBoxContainer *row3 = memnew(HBoxContainer);
	vb->add_child(row3);
	Control *spacer = memnew(Control);
	spacer->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	row3->add_child(spacer);
	undo_ai_button = memnew(Button);
	undo_ai_button->set_text("Annuler les modifs de l'IA");
	undo_ai_button->set_tooltip_text("Remet le projet exactement comme avant la dernière demande (fichiers et réglages).");
	undo_ai_button->set_disabled(true);
	row3->add_child(undo_ai_button);
	stop_button = memnew(Button);
	stop_button->set_text("Stop");
	stop_button->set_disabled(true);
	row3->add_child(stop_button);
	send_button = memnew(Button);
	send_button->set_text("Envoyer");
	send_button->set_custom_minimum_size(Size2(120, 0) * EDSCALE);
	row3->add_child(send_button);

	http = memnew(HTTPRequest);
	http->set_timeout(300);
	http->set_use_threads(true);
	add_child(http);

	// Restore last provider.
	String last = EditorSettings::get_singleton()->has_setting("ai_assistant/provider") ? String(EditorSettings::get_singleton()->get_setting("ai_assistant/provider")) : String();
	for (int i = 0; i < providers.size(); i++) {
		if (providers[i].id == last) {
			provider_option->select(i);
			break;
		}
	}
	_load_provider_settings();

	provider_option->connect(SceneStringName(item_selected), callable_mp(this, &AIAssistantDialog::_provider_selected));
	key_edit->connect(SceneStringName(text_changed), callable_mp(this, &AIAssistantDialog::_key_changed));
	model_edit->connect(SceneStringName(text_changed), callable_mp(this, &AIAssistantDialog::_model_changed));
	key_link->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_open_key_page));
	models_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_fetch_models));
	models_popup->connect(SceneStringName(id_pressed), callable_mp(this, &AIAssistantDialog::_model_picked));
	send_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_send_pressed));
	stop_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_stop_pressed));
	clear_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_clear_pressed));
	undo_ai_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_undo_ai_changes));
	conv_list->connect(SceneStringName(item_selected), callable_mp(this, &AIAssistantDialog::_conv_selected));
	rename_conv_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_rename_conv_pressed));
	delete_conv_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantDialog::_delete_conv_pressed));
	rename_dialog->connect(SceneStringName(confirmed), callable_mp(this, &AIAssistantDialog::_rename_conv_confirmed));
	delete_dialog->connect(SceneStringName(confirmed), callable_mp(this, &AIAssistantDialog::_delete_conv_confirmed));
	input_edit->connect(SceneStringName(gui_input), callable_mp(this, &AIAssistantDialog::_input_gui_input));
	http->connect("request_completed", callable_mp(this, &AIAssistantDialog::_http_completed));

	_log_info("Choisis un fournisseur, colle ta clé API, puis demande ce que tu veux. L'IA a accès au projet ouvert et peut créer, modifier ou supprimer n'importe quel fichier si tu le lui demandes.");
}

/////////////////////////////////////////////////////////////////////////////

void AIAssistantEditorPlugin::_toolbar_pressed() {
	dialog->open();
}

void AIAssistantEditorPlugin::_pack_menu_pressed(int p_id) {
	String msg = _airgo_add_invisible_player(p_id == 0 || p_id == 2, p_id >= 2);
	bool ok = msg.begins_with("OK");
	String fr;
	if (!ok) {
		fr = "Pack Joueur : " + msg;
	} else if (msg.contains("demo scene")) {
		fr = "Scène de démo ouverte avec le joueur invisible. Appuie sur Play pour tester.";
	} else {
		fr = "Joueur invisible ajouté à la scène. Il lui faut un sol (StaticBody + collision). Enregistre puis appuie sur Play.";
	}
	EditorToaster::get_singleton()->popup_str(fr, ok ? EditorToaster::SEVERITY_INFO : EditorToaster::SEVERITY_ERROR);
}

AIAssistantEditorPlugin::AIAssistantEditorPlugin() {
	dialog = memnew(AIAssistantDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);

	toolbar_button = memnew(Button);
	toolbar_button->set_text("API AI");
	toolbar_button->set_tooltip_text("Assistant IA connecté (NVIDIA, Google AI Studio, OpenAI, Claude, Mistral, DeepSeek, Groq, OpenRouter) avec accès au projet ouvert.");
	toolbar_button->set_focus_mode(Control::FOCUS_NONE);
	toolbar_button->connect(SceneStringName(pressed), callable_mp(this, &AIAssistantEditorPlugin::_toolbar_pressed));
	add_control_to_container(CONTAINER_TOOLBAR, toolbar_button);

	pack_button = memnew(MenuButton);
	pack_button->set_text("Pack Joueur");
	pack_button->set_flat(false);
	pack_button->set_tooltip_text("Ajoute un joueur invisible qui marche, court, s'accroupit et saute (clavier/souris/manette sur PC, contrôles tactiles sur téléphone).");
	PopupMenu *pm = pack_button->get_popup();
	pm->add_item("Ajouter un joueur invisible 3D à la scène", 0);
	pm->add_item("Ajouter un joueur invisible 2D à la scène", 1);
	pm->add_separator();
	pm->add_item("Ouvrir une scène de démo 3D", 2);
	pm->add_item("Ouvrir une scène de démo 2D", 3);
	pm->connect(SceneStringName(id_pressed), callable_mp(this, &AIAssistantEditorPlugin::_pack_menu_pressed));
	add_control_to_container(CONTAINER_TOOLBAR, pack_button);
}
