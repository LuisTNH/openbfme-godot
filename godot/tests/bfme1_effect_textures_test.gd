extends SceneTree
## BFME1's particle systems find their textures in the flat art\textures. Every system is played; a texture may only be missing when the installation has no
## file of its name. Needs BFME1_INSTALL, no GPU.

## what fire, smoke, dust, magic and scorch marks draw with
const USED := ["exfire01", "exscorch01", "excloud01", "exdirt", "excracks", "exgandalfglow", "exheal"]
const AT_ONCE := 40
var _failures: Array[String] = []


func _initialize() -> void:
	call_deferred("_run")


func _check(ok: bool, reason: String) -> bool:
	if not ok:
		_failures.append(reason)
		printerr("FAIL: ", reason)
	return ok


func _has_file(fs: RefCounted, stem: String) -> bool:
	return ["dds", "tga", "jpg"].any(func(ext: String) -> bool: return fs.file_exists("art/textures/" + stem + "." + ext))


## The textures the systems asked for and did not get, as FXPlayer reports them.
func _missing_after_playing(player: Node) -> Array[String]:
	var missing: Array[String] = []
	var systems: PackedStringArray = player.list_particle_systems()
	_check(not systems.is_empty(), "particle systems loaded")
	for first in range(0, systems.size(), AT_ONCE):
		for name in systems.slice(first, first + AT_ONCE):
			player.play_particle_system(name, Vector3.ZERO)
		for step in 3:
			player.step_once()
			player.rebuild()
		player.clear()
	for line: String in player.get_stats().missing_textures:
		missing.append(line)
	return missing


func _run() -> void:
	var install := OS.get_environment("BFME1_INSTALL")
	if install.is_empty():
		print("BFME1 EFFECT TEXTURES SKIP: set BFME1_INSTALL")
		quit(77)
		return
	var fs = ClassDB.instantiate("RetailFileSystem")
	var player = ClassDB.instantiate("FXPlayer")
	root.add_child(player)
	if _check(fs.mount_bfme1_path(install).ok, "BFME1 mount") and _check(player.setup(fs).ok, "effects setup"):
		for stem: String in USED:
			_check(_has_file(fs, stem), stem + ": in this installation")
		var missing := _missing_after_playing(player)
		for line in missing:
			_check(not line.contains("could not decode"), line)
			_check(not _has_file(fs, line.get_slice(" ", 0).get_basename().to_lower()), line + ": the installation has it")
		print("BFME1 effect textures the installation does not have: ", missing.size())
	if _failures.is_empty():
		print("BFME1 EFFECT TEXTURES PASS")
		quit()
		return
	printerr(_failures.size(), " check(s) failed")
	quit(1)
