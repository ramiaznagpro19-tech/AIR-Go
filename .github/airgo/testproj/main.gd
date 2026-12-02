extends Node2D

func _ready() -> void:
	print("AIRGO_GAME_STARTED_OK renderer=", RenderingServer.get_current_rendering_method())

func _process(_delta: float) -> void:
	if Engine.get_process_frames() == 120:
		print("AIRGO_GAME_FRAMES_OK")
