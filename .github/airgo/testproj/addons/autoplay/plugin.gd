@tool
extends EditorPlugin

func _enter_tree() -> void:
	_autoplay.call_deferred()

func _autoplay() -> void:
	await get_tree().create_timer(25.0).timeout
	print("AIRGO_AUTOPLAY_TRIGGER")
	EditorInterface.play_main_scene()
