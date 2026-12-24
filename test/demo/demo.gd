extends Node2D

const RESOURCES_DIR := "res://resources"
const MODEL_SCALE := 0.5
const HIT_AREA_HEAD := "Head"
const HIT_AREA_BODY := "Body"
const MOTION_GROUP_IDLE := "Idle"
const MOTION_GROUP_TAP_BODY := "TapBody"

var models: Array[Live2DModelInstance] = []
var model_expressions: Array[PackedStringArray] = []
var model_motion_counts: Array[Dictionary] = []

var controller: Live2DModelController

var current_index := 0
var active_motion := StringName()
var rng := RandomNumberGenerator.new()

var mouse_dragging := false
var touch_index := -1


func _ready() -> void:
	rng.randomize()
	_create_controller()

	var model_paths := _find_models()
	if model_paths.is_empty():
		push_error("[DEMO][E] No *.model3.json found under %s" % RESOURCES_DIR)
		return

	for i in model_paths.size():
		_create_model(model_paths[i])

	if models.is_empty():
		return

	_select_model(0)


func _find_models() -> Array[String]:
	var paths: Array[String] = []
	for dir_name in DirAccess.get_directories_at(RESOURCES_DIR):
		var path := "%s/%s/%s.model3.json" % [RESOURCES_DIR, dir_name, dir_name]
		if FileAccess.file_exists(path):
			paths.append(path)
	paths.sort()
	return paths


func _create_controller() -> void:
	controller = Live2DModelController.new()
	controller.name = "ModelController"
	controller.loop_groups = PackedStringArray()
	add_child(controller)


func _create_model(p_model_entry: String) -> void:
	var packed := load(p_model_entry) as PackedScene
	if packed == null:
		push_error("[DEMO][E] Failed to load model: %s" % p_model_entry)
		return

	var model := packed.instantiate() as Live2DModelInstance
	if model == null:
		push_error("[DEMO][E] Failed to instantiate model: %s" % p_model_entry)
		return

	var setting := _read_model_setting(p_model_entry)

	model.name = p_model_entry.get_base_dir().get_file()
	model.position = get_viewport_rect().size * 0.5
	model.scale = Vector2.ONE * MODEL_SCALE
	model.visible = false
	model.set_process(false)

	var player := model.get_node_or_null("AnimationPlayer") as AnimationPlayer
	if player != null:
		player.animation_finished.connect(_on_animation_finished.bind(model))

	add_child(model)

	models.append(model)
	model_expressions.append(setting.get("expressions", PackedStringArray()))
	model_motion_counts.append(setting.get("motion_counts", {}))


func _read_model_setting(p_model_entry: String) -> Dictionary:
	var expressions := PackedStringArray()
	var motion_counts := {}

	var content := FileAccess.get_file_as_string(p_model_entry)
	if content.is_empty():
		return { "expressions": expressions, "motion_counts": motion_counts }

	var json: Variant = JSON.parse_string(content)
	if typeof(json) != TYPE_DICTIONARY:
		return { "expressions": expressions, "motion_counts": motion_counts }

	var file_references: Dictionary = json.get("FileReferences", {})
	for expression in file_references.get("Expressions", []):
		var expression_name := str(expression.get("Name", ""))
		if not expression_name.is_empty():
			expressions.append(expression_name)

	var motions: Dictionary = file_references.get("Motions", {})
	for group in [MOTION_GROUP_IDLE, MOTION_GROUP_TAP_BODY]:
		var group_motions: Array = motions.get(group, [])
		motion_counts[group] = group_motions.size()

	return { "expressions": expressions, "motion_counts": motion_counts }


func _current_model() -> Live2DModelInstance:
	if current_index < 0 or current_index >= models.size():
		return null
	return models[current_index]


func _select_model(p_index: int) -> void:
	if p_index < 0 or p_index >= models.size():
		return

	current_index = p_index

	controller.stop_expression()
	controller.stop_motion()

	for i in models.size():
		var active := i == p_index
		models[i].visible = active
		models[i].set_process(active)
		if not active:
			models[i].drag_position = Vector2.ZERO

	controller.model_path = controller.get_path_to(models[p_index])
	active_motion = StringName()
	_play_motion(_random_motion_name(MOTION_GROUP_IDLE))

	print("[DEMO][I] Selected model: %s" % models[p_index].name)


func _on_gear_pressed() -> void:
	if models.is_empty():
		return
	_select_model((current_index + 1) % models.size())


func _on_close_pressed() -> void:
	get_tree().quit()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton:
		_handle_mouse_button(event)
	elif event is InputEventMouseMotion:
		_handle_mouse_motion(event)
	elif event is InputEventScreenTouch:
		_handle_screen_touch(event)
	elif event is InputEventScreenDrag:
		_handle_screen_drag(event)


func _handle_mouse_button(event: InputEventMouseButton) -> void:
	if event.button_index != MOUSE_BUTTON_LEFT:
		return

	if event.pressed:
		mouse_dragging = true
		return

	if not mouse_dragging:
		return

	mouse_dragging = false
	_end_drag()
	_tap(event.position)


func _handle_mouse_motion(event: InputEventMouseMotion) -> void:
	if mouse_dragging:
		_apply_drag(event.position)


func _handle_screen_touch(event: InputEventScreenTouch) -> void:
	if event.pressed:
		if touch_index == -1:
			touch_index = event.index
		return

	if event.index != touch_index:
		return

	touch_index = -1
	_end_drag()
	_tap(event.position)


func _handle_screen_drag(event: InputEventScreenDrag) -> void:
	if event.index == touch_index:
		_apply_drag(event.position)


func _apply_drag(viewport_position: Vector2) -> void:
	var model := _current_model()
	var screen_size := get_viewport_rect().size
	if model == null or screen_size.x <= 0.0 or screen_size.y <= 0.0:
		return

	model.drag_position = Vector2(
		viewport_position.x / screen_size.x * 2.0 - 1.0,
		1.0 - viewport_position.y / screen_size.y * 2.0
	).clamp(Vector2(-1.0, -1.0), Vector2(1.0, 1.0))


func _end_drag() -> void:
	var model := _current_model()
	if model != null:
		model.drag_position = Vector2.ZERO


func _tap(viewport_position: Vector2) -> void:
	var model := _current_model()
	if model == null:
		return

	var local_position := model.get_global_transform_with_canvas().affine_inverse() * viewport_position
	if model.hit_test(HIT_AREA_HEAD, local_position):
		_play_random_expression()
	elif model.hit_test(HIT_AREA_BODY, local_position):
		_play_motion(_random_motion_name(MOTION_GROUP_TAP_BODY))


func _play_random_expression() -> void:
	var names := model_expressions[current_index]
	if names.is_empty():
		return
	controller.play_expression(names[rng.randi() % names.size()])


func _random_motion_name(group: String) -> StringName:
	var count := int(model_motion_counts[current_index].get(group, 0))
	if count <= 0:
		return StringName()
	return StringName("%s_%d" % [group, rng.randi() % count])


func _on_animation_finished(_animation_name: StringName, model: Live2DModelInstance) -> void:
	if model != _current_model():
		return
	_play_motion(_random_motion_name(MOTION_GROUP_IDLE))


func _play_motion(motion_name: StringName) -> void:
	var model := _current_model()
	if model == null or motion_name.is_empty():
		return

	var player := model.get_node_or_null("AnimationPlayer") as AnimationPlayer
	if player == null:
		return

	var motion := player.get_animation(motion_name) as Live2DMotion
	if motion == null:
		return

	var blend := motion.get_fade_in_time()
	if is_zero_approx(blend) and not active_motion.is_empty():
		var previous := player.get_animation(active_motion) as Live2DMotion
		if previous != null:
			blend = previous.get_fade_out_time()

	active_motion = motion_name
	controller.play_motion(motion_name, blend)
