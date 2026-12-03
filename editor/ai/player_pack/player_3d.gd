extends CharacterBody3D
## AIR Go – Pack Joueur : joueur invisible 3D (vue à la première personne).
## Marcher : ZQSD/WASD ou flèches · Courir : Maj · S'accroupir : Ctrl ou C · Sauter : Espace.
## Souris : regarder (clic pour capturer, Échap pour libérer). Sur téléphone : contrôles tactiles.

const TouchControls = preload("res://airgo_player/touch_controls.gd")
const PlayerInput = preload("res://airgo_player/player_input.gd")

@export var walk_speed := 5.0
@export var run_speed := 9.0
@export var crouch_speed := 2.5
@export var jump_velocity := 5.5
@export var acceleration := 12.0
@export var air_control := 0.3
@export var stand_height := 1.8
@export var crouch_height := 1.0
@export var crouch_transition_speed := 10.0
@export var mouse_sensitivity := 0.0025
@export var touch_sensitivity := 0.006

var is_crouching := false
var is_running := false

var _gravity: float = ProjectSettings.get_setting("physics/3d/default_gravity", 9.8)
var _height := 1.8
var _touch: TouchControls

@onready var _collision: CollisionShape3D = $CollisionShape3D
@onready var _head: Node3D = $Head
@onready var _camera: Camera3D = $Head/Camera3D


func _ready() -> void:
	PlayerInput.ensure_actions()
	_collision.shape = _collision.shape.duplicate()
	_height = stand_height
	_apply_height()
	_camera.current = true
	if DisplayServer.is_touchscreen_available():
		_touch = TouchControls.new()
		_touch.look.connect(_on_touch_look)
		add_child(_touch)
	else:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		_rotate_view((event as InputEventMouseMotion).relative * mouse_sensitivity)
	elif event.is_action_pressed(&"ui_cancel"):
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	elif event is InputEventMouseButton and event.pressed and _touch == null:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _physics_process(delta: float) -> void:
	if not is_on_floor():
		velocity.y -= _gravity * delta

	var wants_crouch := Input.is_action_pressed(&"crouch") or (_touch != null and _touch.crouch_toggled)
	if wants_crouch:
		is_crouching = true
	elif is_crouching and not _ceiling_blocks_standing():
		is_crouching = false
	var target_height := crouch_height if is_crouching else stand_height
	if not is_equal_approx(_height, target_height):
		_height = move_toward(_height, target_height, crouch_transition_speed * delta)
		_apply_height()

	if Input.is_action_just_pressed(&"jump") and is_on_floor() and not is_crouching:
		velocity.y = jump_velocity

	var wants_run := Input.is_action_pressed(&"run") or (_touch != null and _touch.run_toggled)
	is_running = wants_run and not is_crouching
	var speed := crouch_speed if is_crouching else (run_speed if is_running else walk_speed)

	var input_dir := Input.get_vector(&"move_left", &"move_right", &"move_forward", &"move_back")
	var direction := transform.basis * Vector3(input_dir.x, 0.0, input_dir.y)
	var weight := clampf(acceleration * delta * (1.0 if is_on_floor() else air_control), 0.0, 1.0)
	velocity.x = lerpf(velocity.x, direction.x * speed, weight)
	velocity.z = lerpf(velocity.z, direction.z * speed, weight)
	move_and_slide()


func _ceiling_blocks_standing() -> bool:
	return test_move(global_transform, Vector3.UP * (stand_height - _height))


func _apply_height() -> void:
	var capsule := _collision.shape as CapsuleShape3D
	capsule.height = maxf(_height, capsule.radius * 2.0)
	_collision.position.y = _height * 0.5
	_head.position.y = _height - 0.15


func _on_touch_look(relative: Vector2) -> void:
	_rotate_view(relative * touch_sensitivity)


func _rotate_view(amount: Vector2) -> void:
	rotate_y(-amount.x)
	_head.rotate_x(-amount.y)
	_head.rotation.x = clampf(_head.rotation.x, deg_to_rad(-89.0), deg_to_rad(89.0))
