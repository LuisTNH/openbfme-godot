// OpenBFME unit tests. GPL-3.0.
// The script actions that aim a special power by a team: FIRE_SPECIAL_POWER_ON_TEAM (RW 0x7C4BDB), FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE (RW 0x7C6170) and
// its _BY_PLAYER form (RW 0x7C6040). The caster's power makes a marker where it lands.
#include "doctest.h"
#include "CombatTestUtil.h"
#include "ScriptTestUtil.h"

#include "Common/SpecialPower.h"
#include "GameLogic/Module/SpecialPowerModules.h"
#include "GameLogic/Object/PartitionManager.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/ScriptEngine/ScriptActions.h"
#include "GameLogic/ScriptEngine/ScriptEngine.h"

#include <string>
#include <vector>

using namespace scripttest;

namespace
{
const char kCaster[] =
	"Object Marker\n"
	"  KindOf = SELECTABLE\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 1\n"
	"  End\n"
	"End\n"
	"ObjectCreationList OCL_Marker\n"
	"  CreateObject\n"
	"    ObjectNames = Marker\n"
	"  End\n"
	"End\n"
	"SpecialPower SP_Mark\n"
	"  Enum = SPECIAL_SPELL_BOOK_ROHAN_ALLIES\n"
	"  ReloadTime = 1000\n"
	"End\n"
	"SpecialPower SP_Nobody\n"
	"  Enum = SPECIAL_SPELL_BOOK_BALROG_ALLY\n"
	"  ReloadTime = 1000\n"
	"End\n"
	"Object Caster\n"
	"  KindOf = STRUCTURE IMMOBILE\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 1000\n"
	"  End\n"
	"  Behavior = OCLSpecialPower ModuleTag_Mark\n"
	"    SpecialPowerTemplate = SP_Mark\n"
	"    OCL = OCL_Marker\n"
	"    CreateLocation = CREATE_AT_LOCATION\n"
	"  End\n"
	"End\n";

struct PowerWorld : combattest::CombatWorld
{
	SpecialPowerStore powers;
	SpecialPowerStore *savedPowers = TheSpecialPowerStore;
	ObjectCreationListStore ocls;
	ObjectCreationListStore *savedOcls = TheObjectCreationListStore;
	ScriptList list;

	PowerWorld()
		: ocls(w.keys)
	{
		TheSpecialPowerStore = &powers;
		TheObjectCreationListStore = &ocls;
		w.fx.env.blocks.registerBlock("SpecialPower", [](INI *ini) { SpecialPowerStore::parseSpecialPowerDefinitionGlobal(ini); });
		w.fx.env.blocks.registerBlock("ObjectCreationList", [](INI *ini) { ObjectCreationListStore::parseObjectCreationListDefinitionGlobal(ini); });
		SpecialPowerModules::registerAll(w.modules);
		const std::string err = w.load(kCaster, INI_LOAD_OVERWRITE, "caster.ini");
		REQUIRE_MESSAGE(err.empty(), err);
		logic->partition().setRegion(0.0f, 0.0f, 1000.0f, 1000.0f); // the closest-object searches walk it
		ScriptEngine::SideScripts side;
		side.lists.push_back(&list);
		engine().newGame({ side }, nullptr, nullptr, false);
		unit("Caster", 'A', 900.0f, 900.0f);
	}
	~PowerWorld()
	{
		TheObjectCreationListStore = savedOcls;
		TheSpecialPowerStore = savedPowers;
	}
	ScriptEngine &engine() { return logic->scriptEngine(); }
	// a team of Bob's with Swordsmen at the points
	std::vector<Object *> squad(const char *name, const std::vector<Coord3D> &at)
	{
		TeamFactory &teams = logic->players().teams();
		Team *t = teams.createTeam(teams.initTeam(name, playerOf('B'), true), true);
		REQUIRE(t);
		std::vector<Object *> out;
		for (const Coord3D &p : at)
		{
			out.push_back(unit("Swordsman", 'B', p.x, p.y));
			out.back()->setTeam(t);
		}
		return out;
	}
	// where the action's markers stand; they are removed again
	std::vector<std::pair<float, float>> cast(const ScriptActionRec &a)
	{
		ScriptActions::execute(engine(), a);
		CHECK(engine().stats().unportedActions.empty());
		std::vector<std::pair<float, float>> at;
		for (Object *o = logic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() == "Marker" && !o->isDestroyed())
			{
				at.emplace_back(o->getPosition()->x, o->getPosition()->y);
				logic->destroyObject(o);
			}
		}
		return at;
	}
	using Points = std::vector<std::pair<float, float>>;
};
} // namespace

TEST_CASE("script FIRE_SPECIAL_POWER_ON_TEAM casts at the centre of a team that still has a live unit (RW 0x7C4BDB)")
{
	PowerWorld w;
	const std::vector<Object *> men = w.squad("Squad", { { 100.0f, 200.0f, 0.0f }, { 300.0f, 400.0f, 0.0f } });
	w.squad("Nobody", {});
	w.frames(2);
	auto at = [&](const char *player, const char *power, const char *team) {
		return w.cast(act("FIRE_SPECIAL_POWER_ON_TEAM", { sp(11, player), sp(31, power), sp(3, team) }));
	};
	CHECK(at("Alice", "SP_Mark", "Bob/Squad") == PowerWorld::Points{ { 200.0f, 300.0f } });
	CHECK(at("Bob", "SP_Mark", "Bob/Squad").empty()); // Bob has no caster
	CHECK(at("Alice", "SP_Nobody", "Bob/Squad").empty());
	CHECK(at("Alice", "SP_NoSuchPower", "Bob/Squad").empty());
	CHECK(at("Alice", "SP_Mark", "Bob/Nobody").empty());
	CHECK(at("Alice", "SP_Mark", "Bob/NoSuchTeam").empty());
	// a dead man still counts for the centre, a team of dead men is no target
	men[0]->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	REQUIRE(men[0]->isEffectivelyDead());
	CHECK(at("Alice", "SP_Mark", "Bob/Squad") == PowerWorld::Points{ { 200.0f, 300.0f } });
	men[1]->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
	CHECK(at("Alice", "SP_Mark", "Bob/Squad").empty());
}

TEST_CASE("script FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE[_BY_PLAYER] casts at the object of the type nearest the team (RW 0x7C6170 / 0x7C6040)")
{
	PowerWorld w;
	w.squad("Squad", { { 400.0f, 500.0f, 0.0f }, { 600.0f, 500.0f, 0.0f } }); // centre (500, 500)
	w.unit("Dummy", 'A', 500.0f, 700.0f);
	w.unit("Dummy", 'B', 500.0f, 600.0f);
	w.unit("Dummy", 'B', 500.0f, 200.0f);
	w.unit("Block", 'A', 450.0f, 500.0f);
	w.frames(2);
	auto nearest = [&](const char *type, const char *team) {
		return w.cast(act("FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE", { sp(11, "Alice"), sp(31, "SP_Mark"), sp(61, type), sp(3, team) }));
	};
	auto byPlayer = [&](const char *type, const char *owner) {
		return w.cast(act("FIRE_SPECIAL_POWER_ON_NEAREST_OBJECTTYPE_BY_PLAYER",
			{ sp(11, "Alice"), sp(31, "SP_Mark"), sp(61, type), sp(3, "Bob/Squad"), sp(11, owner) }));
	};
	CHECK(nearest("Dummy", "Bob/Squad") == PowerWorld::Points{ { 500.0f, 600.0f } });
	CHECK(nearest("NoSuchType", "Bob/Squad").empty());
	w.engine().objectListAdd("Targets", "Dummy", true); // the nearest of any type in the list
	w.engine().objectListAdd("Targets", "Block", true);
	CHECK(nearest("Targets", "Bob/Squad") == PowerWorld::Points{ { 450.0f, 500.0f } });
	CHECK(nearest("Dummy", "Bob/NoSuchTeam").empty());
	CHECK(byPlayer("Dummy", "Alice") == PowerWorld::Points{ { 500.0f, 700.0f } });
	CHECK(byPlayer("Dummy", "Bob") == PowerWorld::Points{ { 500.0f, 600.0f } });
	CHECK(byPlayer("Block", "Bob").empty());
	// every player: the first one (in index order) who has such an object decides, though Bob's stands nearer
	CHECK(w.playerOf('A')->getPlayerIndex() < w.playerOf('B')->getPlayerIndex()); // tolerance: an order between two indices, not a measured value
	CHECK(byPlayer("Dummy", "<All Players>") == PowerWorld::Points{ { 500.0f, 700.0f } });
}
