extends RefCounted
## AIR Go – Pack Joueur.
## Crée les actions de contrôle (clavier, manette) si le projet ne les a pas déjà.
## Touches physiques : WASD sur QWERTY = ZQSD sur AZERTY.

static func ensure_actions() -> void:
	_add(&"move_left", [KEY_A, KEY_LEFT], JOY_AXIS_LEFT_X, -1.0)
	_add(&"move_right", [KEY_D, KEY_RIGHT], JOY_AXIS_LEFT_X, 1.0)
	_add(&"move_forward", [KEY_W, KEY_UP], JOY_AXIS_LEFT_Y, -1.0)
	_add(&"move_back", [KEY_S, KEY_DOWN], JOY_AXIS_LEFT_Y, 1.0)
	_add(&"jump", [KEY_SPACE], -1, 0.0, JOY_BUTTON_A)
	_add(&"run", [KEY_SHIFT], -1, 0.0, JOY_BUTTON_LEFT_STICK)
	_add(&"crouch", [KEY_CTRL, KEY_C], -1, 0.0, JOY_BUTTON_B)


static func _add(action: StringName, keys: Array, axis: int = -1, axis_value: float = 0.0, button: int = -1) -> void:
	if InputMap.has_action(action):
		return
	InputMap.add_action(action, 0.2)
	for key in keys:
		var key_event := InputEventKey.new()
		key_event.physical_keycode = key
		InputMap.action_add_event(action, key_event)
	if axis >= 0:
		var motion := InputEventJoypadMotion.new()
		motion.axis = axis as JoyAxis
		motion.axis_value = axis_value
		InputMap.action_add_event(action, motion)
	if button >= 0:
		var joy_button := InputEventJoypadButton.new()
		joy_button.button_index = button as JoyButton
		InputMap.action_add_event(action, joy_button)
