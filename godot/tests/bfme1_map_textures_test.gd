extends SceneTree
## BFME1's roads, footprints, cloud shadows and ground noise find their textures in the flat art\textures. The maps below use, between them, every texture that
## the roads and grounds of BFME1 1.03's own maps name; each must reach the material that draws it. Needs BFME1_INSTALL, no GPU.

## a map, and the textures it is here for
const MAPS := {
	"map mp anfalas": ["trdirtroad", "trdirtroad8", "trdirtroad9", "trfootprintdark02", "trfootprintdarksing", "trftprntdrksing", "trftprntdrksing02",
		"trftprntgrss02", "trftprntgrsssing", "tscloudmed", "tsnoise2knogreen"],
	"map sps evil pelargir": ["trdirtroad11", "trsidewalk8", "trsidewalk10", "trsidewalk13", "trsidewalk15", "trsidewalk17", "tscloudmed", "tsnoiseurb"],
	"map evil minas tirith": ["trsidewalk9", "trwagontraveled", "tscracks02"],
	"map evil isengard": ["trgravelroad2", "trgravelroad4"],
	"map good isengard": ["trdirtpath", "trdirtroad10"],
	"map mp dunharrow": ["trdirtroad4"],
	"map mp harlond": ["trdirtroad6"],
	"map mp southern ithilien": ["tsinthecrack"],
	"map evil helms deep": ["trdirtroad2"],
	"map evil amon hen": ["tramonhenstairs"],
	"map evil shelobslair": ["tsshelobslairdm"],
	"map good shelobslair": ["tsshelobslairgooddm"],
}
## kept as a colour JPEG with the opacity in a PNG beside it
const WITH_ALPHA := "trwagontraveled"
var _failures: Array[String] = []


func _initialize() -> void:
	call_deferred("_run")


func _check(ok: bool, reason: String) -> bool:
	if not ok:
		_failures.append(reason)
		printerr("FAIL: ", reason)
	return ok


## The textures the map's ground and roads draw with: file name without extension -> texture.
func _drawn(node: Node, found: Dictionary) -> void:
	var materials: Array[Material] = []
	if node is GeometryInstance3D:
		materials.append(node.material_override)
	if node is MeshInstance3D and node.mesh:
		for i in node.mesh.get_surface_count():
			materials.append(node.mesh.surface_get_material(i))
	for material in materials:
		if material is ShaderMaterial:
			for uniform: String in ["road_tex", "cloud_tex", "macro_tex"]:
				var texture: Variant = material.get_shader_parameter(uniform)
				if texture is Texture2D and texture.has_meta("retail_path"):
					found[String(texture.get_meta("retail_path")).replace("\\", "/").get_file().get_slice(".", 0)] = texture
	for child in node.get_children():
		_drawn(child, found)


func _check_map(fs: RefCounted, map_name: String) -> void:
	var builder = ClassDB.instantiate("MapTerrainBuilder")
	var map: Node3D = builder.build_map(fs, map_name, {})
	if not _check(map != null, map_name + ": builds"):
		return
	for line: String in builder.get_report().errors:
		_check(not line.contains("texture"), map_name + ": " + line)
	var found := {}
	_drawn(map, found)
	for stem: String in MAPS[map_name]:
		_check(found.has(stem), map_name + ": draws " + stem)
	if found.has(WITH_ALPHA):
		_check(found[WITH_ALPHA].get_image().detect_alpha() != Image.ALPHA_NONE, WITH_ALPHA + ": its opacity")
	map.free()


func _run() -> void:
	var install := OS.get_environment("BFME1_INSTALL")
	if install.is_empty():
		print("BFME1 MAP TEXTURES SKIP: set BFME1_INSTALL")
		quit(77)
		return
	var fs = ClassDB.instantiate("RetailFileSystem")
	if _check(fs.mount_bfme1_path(install).ok, "BFME1 mount"):
		for map_name: String in MAPS:
			_check_map(fs, map_name)
	if _failures.is_empty():
		print("BFME1 MAP TEXTURES PASS")
		quit()
		return
	printerr(_failures.size(), " check(s) failed")
	quit(1)
