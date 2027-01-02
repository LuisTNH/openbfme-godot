## Which retail models Enhanced mode gives a lamp (W3DInstancer's emissive light hints). River foam is drawn additive like a flame; taken for one, every
## piece of it lit the banks at midday and a map with a river filled the pool of 64 lights with it.
##
##   ROTWK_INSTALL=... BFME2_INSTALL=... godot --headless --path godot --script res://tests/enhanced_model_lamps_test.gd
extends SceneTree

const EXIT_PASS := 0
const EXIT_FAIL := 1
const EXIT_SKIP := 77
const WATER := ["RiverFoam", "EXOceanRipples2", "WaterCoast"]
const LAMPS := ["GBFortress", "PCampFire_N", "BB_Torch"]

var _failures := 0


func _initialize() -> void:
	_run.call_deferred()


func _check(ok: bool, what: String) -> void:
	print(("  ok   " if ok else "  FAIL ") + what)
	if not ok:
		_failures += 1


func _run() -> void:
	if OS.get_environment("ROTWK_INSTALL").is_empty() or OS.get_environment("BFME2_INSTALL").is_empty():
		print("SKIP: set ROTWK_INSTALL and BFME2_INSTALL")
		quit(EXIT_SKIP)
		return
	var fs: RefCounted = ClassDB.instantiate("RetailFileSystem")
	var mount: Dictionary = fs.mount_retail()
	_check(mount.ok, "mount: %s" % [mount.get("errors", [])])
	var inst: Node3D = ClassDB.instantiate("W3DInstancer")
	root.add_child(inst)
	inst.set_auto_update(false)
	_check(inst.setup(fs).ok, "setup")
	for model in WATER + LAMPS:
		var id: int = inst.add_model(model)
		_check(id >= 0, "%s loads" % model)
		var lights: int = inst.get_model_report(id).get("emissive_lights", -1)
		_check(lights == 0 if model in WATER else lights > 0, "%s has %d lamps" % [model, lights])
	print("PASS" if _failures == 0 else "FAIL %d" % _failures)
	quit(EXIT_PASS if _failures == 0 else EXIT_FAIL)
