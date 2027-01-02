// OpenBFME unit tests. GPL-3.0.
// The upgrades and the level a reinforcement team's entry names (CREATE_REINFORCEMENT_TEAM[_AT_UNIT_POSITION], RW 0x7C8657): each object gets them once it is
// complete (RW 0x7C8915 onBuildComplete, RW 0x7C892B -> 0x693A9A, RW 0x7C8935 -> 0x694FB4), a horde together with the men it has made by then.
#include "doctest.h"
#include "CombatTestUtil.h"
#include "ScriptTestUtil.h"

#include "Common/Upgrade.h"
#include "GameLogic/ExperienceLevels.h"
#include "GameLogic/ExperienceWorld.h"
#include "GameLogic/Object/Contain/HordeContainRuntime.h"
#include "GameLogic/Object/ExperienceTracker.h"
#include "GameLogic/ScriptEngine/ScriptActions.h"
#include "GameLogic/ScriptEngine/ScriptEngine.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace scripttest;

namespace
{
struct PlacingHost : ScriptEngineHost
{
	GameLogic &logic;
	explicit PlacingHost(GameLogic &l) : logic(l) {}
	Object *createObject(const ThingTemplate &tt, Team &team, const Coord3D &pos, float angle) override
	{
		Object *o = logic.newObject(&tt, &team, ObjectStatusMaskType{});
		if (o)
		{
			o->setOrientation(angle);
			o->setPosition(&pos);
		}
		return o;
	}
};

struct ReinforcementWorld
{
	ExperienceLevelSystem levels;
	ExperienceLevelSystem *savedLevels = TheExperienceLevelSystem;
	combattest::CombatWorld w;
	PlacingHost host{ *w.logic };
	ScriptList list;

	ReinforcementWorld()
	{
		TheExperienceLevelSystem = &levels;
		levels.registerBlocks(w.w.fx.env.blocks);
		std::string text;
		for (const char *kind : { "SwordHorde", "Swordsman" })
		{
			for (int rank = 1; rank <= 4; ++rank)
			{
				text += std::string("ExperienceLevel ") + kind + std::to_string(rank) + "\n TargetNames = " + kind + "\n RequiredExperience = " +
					std::to_string(rank == 1 ? 1 : 50 * (rank - 1)) + "\n Rank = " + std::to_string(rank) + "\nEnd\n";
			}
		}
		const std::string error = w.w.load(text);
		REQUIRE_MESSAGE(error.empty(), error);
		Object *spot = w.unit("Swordsman", 'B', 500.0f, 500.0f);
		ScriptEngine::SideScripts side;
		side.lists.push_back(&list);
		engine().newGame({ side }, nullptr, nullptr, false);
		spot->setName("Spot"); // after newGame, which clears the named cache
		engine().setHost(&host);
	}
	~ReinforcementWorld()
	{
		engine().setHost(nullptr);
		TheExperienceLevelSystem = savedLevels;
	}
	ScriptEngine &engine() { return w.logic->scriptEngine(); }

	// the objects of a new team with one entry; `level` 0: the entry names none
	std::vector<Object *> reinforce(const char *name, const char *unit, int count, int level, const char *upgrades)
	{
		Dict d;
		d.setAsciiString("teamName", name);
		d.setAsciiString("teamOwner", "Alice");
		d.setBool("teamIsSingleton", false);
		d.setAsciiString("teamUnitType1", unit);
		d.setInt("teamUnitMaxCount1", count);
		if (level != 0)
		{
			d.setInt("teamUnitExperienceLevel1", level);
		}
		d.setAsciiString("teamUnitUpgradeList1", upgrades);
		REQUIRE(w.players.teams().initTeam(name, w.players.findPlayerWithName("Alice"), false, &d));
		std::vector<Object *> before = all(unit);
		ScriptActions::execute(engine(), act("CREATE_REINFORCEMENT_TEAM_AT_UNIT_POSITION", { sp(3, std::string("Alice/") + name), sp(14, "Spot") }));
		std::vector<Object *> made;
		for (Object *o : all(unit))
		{
			if (std::find(before.begin(), before.end(), o) == before.end())
			{
				made.push_back(o);
			}
		}
		REQUIRE(made.size() == (size_t)count);
		return made;
	}
	std::vector<Object *> all(const std::string &unit)
	{
		std::vector<Object *> out;
		for (Object *o = w.logic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() == unit)
			{
				out.push_back(o);
			}
		}
		return out;
	}
};
} // namespace

TEST_CASE("script reinforcements: a horde gets its entry's level and upgrades together with its men (RW 0x7C892B / 0x7C8935)")
{
	ReinforcementWorld r;
	const UpgradeTemplate *first = TheUpgradeCenter->findUpgrade("Upgrade_Basic"), *second = TheUpgradeCenter->findUpgrade("Upgrade_Harvest");
	REQUIRE(first);
	REQUIRE(second);
	const size_t grants = r.w.logic->experience().pendingGrants();
	for (Object *horde : r.reinforce("veterans", "SwordHorde", 2, 3, " Upgrade_Basic Upgrade_NoSuchThing\tUpgrade_Harvest"))
	{
		CHECK(horde->getExperienceTracker()->getRank() == 3);
		const std::vector<Object *> men = r.w.membersOf(horde);
		REQUIRE(men.size() == 6);
		for (const Object *man : men)
		{
			CHECK(man->getExperienceTracker()->getRank() == 3);
			CHECK(man->hasUpgrade(first));
			CHECK(man->hasUpgrade(second));
		}
	}
	for (size_t i = grants; i < r.w.logic->experience().pendingGrants(); ++i)
	{
		CHECK_FALSE(r.w.logic->experience().pendingFeedback(i));
	}
}

TEST_CASE("script reinforcements: an entry without a level or upgrades leaves a horde as it is made, and a single unit gets its own")
{
	ReinforcementWorld r;
	const UpgradeTemplate *first = TheUpgradeCenter->findUpgrade("Upgrade_Basic");
	REQUIRE(first);
	for (const int level : { 0, 1 })
	{
		CAPTURE(level);
		Object *horde = r.reinforce(level == 0 ? "plain0" : "plain1", "SwordHorde", 1, level, "").front();
		CHECK(horde->getExperienceTracker()->getRank() == 1);
		for (const Object *man : r.w.membersOf(horde))
		{
			CHECK(man->getExperienceTracker()->getRank() == 1);
			CHECK_FALSE(man->hasUpgrade(first));
		}
	}
	const Object *man = r.reinforce("single", "Swordsman", 1, 2, "Upgrade_Basic").front();
	CHECK(man->getExperienceTracker()->getRank() == 2);
	CHECK(man->hasUpgrade(first));
}
