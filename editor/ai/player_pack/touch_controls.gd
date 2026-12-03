extends CanvasLayer
## AIR Go – Pack Joueur : contrôles tactiles.
## Joystick à gauche (n'importe où sur la moitié gauche), boutons SAUT / COURIR / ACCROUPI à droite.
## En 3D, glisser sur la moitié droite fait tourner la caméra (signal « look »).
## COURIR et ACCROUPI sont des interrupteurs (un appui = activé, un autre = désactivé).

signal look(relative: Vector2)

const JOY_RADIUS := 110.0
const KNOB_RADIUS := 45.0
const BUTTON_RADIUS := 62.0

var run_toggled := false
var crouch_toggled := false

var _root: Control
var _joy_base: Panel
var _joy_knob: Panel
var _joy_index := -1
var _joy_center := Vector2.ZERO
var _look_index := -1
var _jump_index := -1
var _buttons := {} # name -> Panel


func _ready() -> void:
	layer = 100
	_root = Control.new()
	_root.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_root)
	_joy_base = _make_circle(JOY_RADIUS, Color(1, 1, 1, 0.12), "")
	_joy_knob = _make_circle(KNOB_RADIUS, Color(1, 1, 1, 0.35), "")
	_joy_base.visible = false
	_joy_knob.visible = false
	for button_name in ["jump", "run", "crouch"]:
		_buttons[button_name] = _make_circle(BUTTON_RADIUS, Color(1, 1, 1, 0.18), {"jump": "SAUT", "run": "COURIR", "crouch": "ACCROUPI"}[button_name])
	get_viewport().size_changed.connect(_layout)
	_layout()


func _exit_tree() -> void:
	for action in [&"move_left", &"move_right", &"move_forward", &"move_back", &"jump"]:
		if InputMap.has_action(action):
			Input.action_release(action)


func _layout() -> void:
	var size := get_viewport().get_visible_rect().size
	_place(_buttons["jump"], size + Vector2(-110, -120))
	_place(_buttons["run"], size + Vector2(-250, -80))
	_place(_buttons["crouch"], size + Vector2(-110, -260))


func _input(event: InputEvent) -> void:
	if event is InputEventScreenTouch:
		var touch := event as InputEventScreenTouch
		if touch.pressed:
			_on_touch_down(touch.index, touch.position)
		else:
			_on_touch_up(touch.index)
	elif event is InputEventScreenDrag:
		var drag := event as InputEventScreenDrag
		if drag.index == _joy_index:
			_update_joystick(drag.position)
			get_viewport().set_input_as_handled()
		elif drag.index == _look_index:
			look.emit(drag.relative)
			get_viewport().set_input_as_handled()


func _on_touch_down(index: int, pos: Vector2) -> void:
	for button_name in _buttons:
		var panel: Panel = _buttons[button_name]
		if pos.distance_to(panel.position + panel.size * 0.5) <= BUTTON_RADIUS * 1.25:
			match button_name:
				"jump":
					_jump_index = index
					Input.action_press(&"jump")
				"run":
					run_toggled = not run_toggled
				"crouch":
					crouch_toggled = not crouch_toggled
			_refresh_buttons()
			get_viewport().set_input_as_handled()
			return
	var half := get_viewport().get_visible_rect().size.x * 0.5
	if pos.x < half and _joy_index == -1:
		_joy_index = index
		_joy_center = pos
		_joy_base.visible = true
		_joy_knob.visible = true
		_place(_joy_base, pos)
		_update_joystick(pos)
		get_viewport().set_input_as_handled()
	elif pos.x >= half and _look_index == -1:
		_look_index = index
		get_viewport().set_input_as_handled()


func _on_touch_up(index: int) -> void:
	if index == _joy_index:
		_joy_index = -1
		_joy_base.visible = false
		_joy_knob.visible = false
		_set_move(Vector2.ZERO)
	elif index == _look_index:
		_look_index = -1
	elif index == _jump_index:
		_jump_index = -1
		Input.action_release(&"jump")
		_refresh_buttons()


func _update_joystick(pos: Vector2) -> void:
	var offset := (pos - _joy_center).limit_length(JOY_RADIUS)
	_place(_joy_knob, _joy_center + offset)
	_set_move(offset / JOY_RADIUS)


func _set_move(vector: Vector2) -> void:
	_set_axis(&"move_left", &"move_right", vector.x)
	_set_axis(&"move_forward", &"move_back", vector.y)


func _set_axis(negative: StringName, positive: StringName, value: float) -> void:
	if absf(value) < 0.15:
		Input.action_release(negative)
		Input.action_release(positive)
	elif value < 0.0:
		Input.action_release(positive)
		Input.action_press(negative, minf(-value, 1.0))
	else:
		Input.action_release(negative)
		Input.action_press(positive, minf(value, 1.0))


func _refresh_buttons() -> void:
	_set_active(_buttons["jump"], _jump_index != -1)
	_set_active(_buttons["run"], run_toggled)
	_set_active(_buttons["crouch"], crouch_toggled)


func _set_active(panel: Panel, active: bool) -> void:
	var style := panel.get_theme_stylebox(&"panel") as StyleBoxFlat
	style.bg_color = Color(0.3, 0.75, 1.0, 0.45) if active else Color(1, 1, 1, 0.18)


func _make_circle(radius: float, color: Color, text: String) -> Panel:
	var panel := Panel.new()
	panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	panel.size = Vector2(radius, radius) * 2.0
	var style := StyleBoxFlat.new()
	style.bg_color = color
	style.set_corner_radius_all(int(radius))
	style.border_color = Color(1, 1, 1, 0.4)
	style.set_border_width_all(2)
	panel.add_theme_stylebox_override(&"panel", style)
	if text != "":
		var label := Label.new()
		label.text = text
		label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
		label.set_anchors_preset(Control.PRESET_FULL_RECT)
		label.add_theme_font_size_override(&"font_size", 16)
		panel.add_child(label)
	_root.add_child(panel)
	return panel


func _place(panel: Control, center: Vector2) -> void:
	panel.position = center - panel.size * 0.5
