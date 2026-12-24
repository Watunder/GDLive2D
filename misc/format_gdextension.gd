extends SceneTree

# Rewrites the GDExtension config files through ConfigFile, which drops comments and reorders keys.
# Run from the repository root: godot --headless --script misc/format_gdextension.gd

const CONFIGS: Array[String] = [
	"live2d.static.gdextension",
	"live2d.shared.gdextension",
]


func _init() -> void:
	var dir: String = get_script().get_path().get_base_dir()

	for name in CONFIGS:
		var path: String = dir.path_join(name)
		var config := ConfigFile.new()
		var err := config.load(path)
		if err == OK:
			err = config.save(path)
		print("%s: %s" % [path, error_string(err)])

	quit()
