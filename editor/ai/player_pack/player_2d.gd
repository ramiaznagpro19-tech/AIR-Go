extends CharacterBody2D
## AIR Go – Pack Joueur : joueur invisible 2D (plateforme, vue de côté).
## Marcher : Q/D, A/D ou flèches · Courir : Maj · S'accroupir : Ctrl ou C · Sauter : Espace.
## Maintenir le saut pour sauter plus haut. Sur téléphone : contrôles tactiles.

const TouchControls = preload("res://airgo_player/touch_controls.gd")
const PlayerInput = preload("res://airgo_player/player_input.gd")

@export var walk_speed := 220.0
@export var run_speed := 400.0
@export var crouch_speed := 110.0
@export var jump_velocity := -520.0
@export var acceleration := 2000.0
@export var friction := 2400.0
@export var stand_size := Vector2(32, 64)
@export var crouch_size := Vector2(32, 36)

var is_crouching := false
var is_running := false

var _gravity: float = ProjectSettings.get_setting("physics/2d/default_gravity", 980.0)
var _touch: TouchControls

@onready var _collision: CollisionShape2D = $CollisionShape2D


func _ready() -> void:
	PlayerInput.ensure_actions()
	_collision.shape = _collision.shape.duplicate()
	_apply_size(stand_size)
	if DisplayServer.is_touchscreen_available():
		_touch = TouchControls.new()
		add_child(_touch)


func _physics_process(delta: float) -> void:
	if not is_on_floor():
		velocity.y += _gravity * delta

	var wants_crouch := Input.is_action_pressed(&"crouch") or (_touch != null and _touch.crouch_toggled)
	if wants_crouch and not is_crouching:
		is_crouching = true
		_apply_size(crouch_size)
	elif not wants_crouch and is_crouching and not _ceiling_blocks_standing():
		is_crouching = false
		_apply_size(stand_size)

	if Input.is_action_just_pressed(&"jump") and is_on_floor() and not is_crouching:
		velocity.y = jump_velocity
	elif Input.is_action_just_released(&"jump") and velocity.y < 0.0:
		velocity.y *= 0.5

	var wants_run := Input.is_action_pressed(&"run") or (_touch != null and _touch.run_toggled)
	is_running = wants_run and not is_crouching
	var speed := crouch_speed if is_crouching else (run_speed if is_running else walk_speed)

	var direction := Input.get_axis(&"move_left", &"move_right")
	if absf(direction) > 0.01:
		velocity.x = move_toward(velocity.x, direction * speed, acceleration * delta)
	else:
		velocity.x = move_toward(velocity.x, 0.0, friction * delta)
	move_and_slide()


func _ceiling_blocks_standing() -> bool:
	return test_move(global_transform, Vector2.UP * (stand_size.y - crouch_size.y))


func _apply_size(new_size: Vector2) -> void:
	var rect := _collision.shape as RectangleShape2D
	rect.size = new_size
	_collision.position = Vector2(0.0, -new_size.y * 0.5)
