extends SceneTree
## Automatic check of the AIR Go player pack: walk, run, crouch, jump (3D and 2D).

var failures := 0


func _initialize() -> void:
	_run.call_deferred()


func check(condition: bool, message: String) -> void:
	print(("PASS  " if condition else "FAIL  ") + message)
	if not condition:
		failures += 1


func frames(count: int) -> void:
	for i in count:
		await physics_frame


func hold(actions: Array, count: int) -> void:
	for a in actions:
		Input.action_press(a)
	await frames(count)
	for a in actions:
		Input.action_release(a)


func _run() -> void:
	await _test_3d()
	await _test_2d()
	print("RESULT: %s (%d failure(s))" % ["OK" if failures == 0 else "FAILED", failures])
	quit(1 if failures > 0 else 0)


func _test_3d() -> void:
	var demo: Node = load("res://airgo_player/demo_3d.tscn").instantiate()
	root.add_child(demo)
	var p: CharacterBody3D = demo.get_node("InvisiblePlayer3D")
	var shape := p.get_node("CollisionShape3D").shape as CapsuleShape3D
	await frames(60)
	check(p.is_on_floor(), "3D: lands on the floor")
	check(InputMap.has_action(&"jump") and InputMap.has_action(&"crouch") and InputMap.has_action(&"run"), "3D: input actions created")

	var start := p.global_position
	await hold([&"move_forward"], 60)
	var walked := start.distance_to(p.global_position)
	check(walked > 2.5, "3D: walks forward (%.2f m in 1 s)" % walked)
	await frames(40)

	start = p.global_position
	await hold([&"run", &"move_forward"], 60)
	var ran := start.distance_to(p.global_position)
	check(ran > walked * 1.4, "3D: runs faster than walking (%.2f m)" % ran)
	await frames(40)

	var y0 := p.global_position.y
	await hold([&"jump"], 2)
	await frames(15)
	check(p.global_position.y > y0 + 0.4, "3D: jumps (%.2f m up)" % (p.global_position.y - y0))
	await frames(90)
	check(p.is_on_floor(), "3D: lands after the jump")

	Input.action_press(&"crouch")
	await frames(40)
	check(p.is_crouching and shape.height < 1.2, "3D: crouches (height %.2f)" % shape.height)
	start = p.global_position
	await hold([&"move_forward"], 60)
	var crouched := start.distance_to(p.global_position)
	check(crouched < walked * 0.7 and crouched > 0.5, "3D: moves slower when crouched (%.2f m)" % crouched)
	await hold([&"jump"], 2)
	await frames(10)
	check(p.is_on_floor(), "3D: no jump while crouched")

	# Under the low tunnel: must stay crouched after releasing the key.
	p.global_position = Vector3(-4, 0.05, -6)
	p.velocity = Vector3.ZERO
	await frames(20)
	Input.action_release(&"crouch")
	await frames(40)
	check(p.is_crouching, "3D: stays crouched under a low ceiling")
	p.global_position = Vector3(0, 0.05, 3)
	await frames(60)
	check(not p.is_crouching and shape.height > 1.7, "3D: stands up again in the open (height %.2f)" % shape.height)

	# 3D model without any collision: must be solid automatically.
	var model: MeshInstance3D = demo.get_node("ModelWithoutCollision")
	check(model.get_node_or_null("AutoCollision") is StaticBody3D, "3D: collision added to a model without collision")
	p.global_position = Vector3(8, 0.05, 3)
	p.velocity = Vector3.ZERO
	await frames(20)
	await hold([&"run", &"move_forward"], 90)
	check(p.global_position.z > 0.75, "3D: touches the model without going inside (z = %.2f, model face at 0.5)" % p.global_position.z)

	# Model added while the game is running.
	var late := MeshInstance3D.new()
	var late_mesh := BoxMesh.new()
	late_mesh.size = Vector3(3, 2, 1)
	late.mesh = late_mesh
	late.position = Vector3(-10, 1, 0)
	demo.add_child(late)
	await frames(5)
	check(late.get_node_or_null("AutoCollision") is StaticBody3D, "3D: collision added to a model spawned at runtime")
	p.global_position = Vector3(-10, 0.05, 3)
	p.velocity = Vector3.ZERO
	await frames(20)
	await hold([&"run", &"move_forward"], 90)
	check(p.global_position.z > 0.75, "3D: touches the runtime model without going inside (z = %.2f)" % p.global_position.z)

	# A model that already has its own collision is left untouched.
	var block: StaticBody3D = demo.get_node("JumpBlock")
	check(block.get_node("MeshInstance3D").get_node_or_null("AutoCollision") == null, "3D: existing collisions are not duplicated")
	demo.queue_free()
	await frames(5)


func _test_2d() -> void:
	var demo: Node = load("res://airgo_player/demo_2d.tscn").instantiate()
	root.add_child(demo)
	var p: CharacterBody2D = demo.get_node("InvisiblePlayer2D")
	var shape := p.get_node("CollisionShape2D").shape as RectangleShape2D
	await frames(60)
	check(p.is_on_floor(), "2D: lands on the floor")

	var start := p.global_position
	await hold([&"move_right"], 60)
	var walked := p.global_position.x - start.x
	check(walked > 120.0, "2D: walks right (%.0f px in 1 s)" % walked)
	await frames(40)

	start = p.global_position
	await hold([&"run", &"move_right"], 60)
	var ran := p.global_position.x - start.x
	check(ran > walked * 1.4, "2D: runs faster than walking (%.0f px)" % ran)
	await frames(40)

	var y0 := p.global_position.y
	await hold([&"jump"], 12)
	await frames(10)
	check(p.global_position.y < y0 - 60.0, "2D: jumps (%.0f px up)" % (y0 - p.global_position.y))
	await frames(90)
	check(p.is_on_floor(), "2D: lands after the jump")

	Input.action_press(&"crouch")
	await frames(20)
	check(p.is_crouching and shape.size.y < 40.0, "2D: crouches (height %.0f)" % shape.size.y)
	p.global_position = Vector2(-320, 0)
	p.velocity = Vector2.ZERO
	await frames(20)
	Input.action_release(&"crouch")
	await frames(30)
	check(p.is_crouching, "2D: stays crouched under a low ceiling")
	p.global_position = Vector2(0, 0)
	await frames(40)
	check(not p.is_crouching and shape.size.y > 60.0, "2D: stands up again in the open")
	demo.queue_free()
	await frames(5)
