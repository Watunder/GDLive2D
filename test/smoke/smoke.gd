extends Node2D

const RESOURCES_DIR := "res://resources"
const SCREENSHOTS_DIR := "user://screenshots"
const MODEL_SCALE := 0.5


func _log(message: String) -> void:
	if message.begins_with("[SMOKE]"):
		var pos := message.find("][")
		var level := message[pos + 2]
		var color := "white"
		if level == "V":
			color = "white"
		elif level == "D":
			color = "blue"
		elif level == "I":
			color = "green"
		elif level == "W":
			color = "yellow"
		elif level == "E":
			color = "red"
		print_rich("[color=%s]%s[/color]" % [color, message])
	else:
		print(message)


func _path_to_file_url(path: String) -> String:
	var normalized := path.replace("\\", "/")
	var prefix := "file://" if normalized.begins_with("/") else "file:///"
	return prefix + normalized.uri_encode().replace("%2F", "/").replace("%3A", ":")


func _find_models() -> Array[String]:
	var models: Array[String] = []
	for dir_name in DirAccess.get_directories_at(RESOURCES_DIR):
		var model_path := "%s/%s/%s.model3.json" % [RESOURCES_DIR, dir_name, dir_name]
		if FileAccess.file_exists(model_path):
			models.append(model_path)
	return models


func _ready() -> void:
	var model_paths := _find_models()
	if model_paths.is_empty():
		_log("[SMOKE][W] no *.model3.json under res://resources/")
		return

	DirAccess.make_dir_recursive_absolute(SCREENSHOTS_DIR)

	for i in model_paths.size():
		var model_path := model_paths[i]
		if i > 0:
			print("")
		_log("[SMOKE][D] loading (%d/%d) %s" % [i + 1, model_paths.size(), model_path])

		var packed := load(model_path) as PackedScene
		if packed == null:
			_log("[SMOKE][E] failed to load scene: %s" % model_path)
			continue

		var model := packed.instantiate() as Live2DModelInstance
		model.position = get_viewport_rect().size / 2.0
		model.scale = Vector2.ONE * MODEL_SCALE
		add_child(model)

		if model.moc_file == null:
			_log("[SMOKE][E] Failed to initialize model: %s (moc_file is null)" % model.name)
		elif model.textures.is_empty():
			_log("[SMOKE][E] Failed to initialize model: %s (textures is empty)" % model.name)
		elif model.model_entry == "":
			_log("[SMOKE][E] Failed to initialize model: %s (model_entry is empty)" % model.name)
		else:
			_log("[SMOKE][I] Succeeded to initialize model: %s (textures=%d)" % [model.name, model.textures.size()])

		if DisplayServer.get_name() != "headless":
			await RenderingServer.frame_post_draw
			var img := get_viewport().get_texture().get_image()
			var path := "%s/%s(%dx%d).png" % [SCREENSHOTS_DIR, model.name, img.get_width(), img.get_height()]
			if img.save_png(path) != OK:
				_log("[SMOKE][E] failed to save screenshot: %s" % path)
			else:
				var real_path := ProjectSettings.globalize_path(path)
				var file_url := _path_to_file_url(real_path)
				_log("[SMOKE][V] screenshot saved to [url]%s[/url]" % file_url)

		model.queue_free()

	print("")
