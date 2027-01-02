// OpenBFME unit tests. GPL-3.0.
// What a map says about an object it places (MapObjectLoop): RotWK applies these settings before the object is complete (RW 0x62E147, then onBuildComplete at
// 0x62E176), so a horde makes its men and a transport its passengers by them, and gives the upgrade list once the objects stand (RW 0x62F8EA -> 0x693A9A).
#include "doctest.h"
#include "CombatTestUtil.h"
#include "HudTestUtil.h"
#include "StealthArena.h"

#include "Common/Upgrade.h"
#include "GameClient/LiveGame.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/ExperienceLevels.h"
#include "GameLogic/ExperienceWorld.h"
#include "GameLogic/MapObjectLoop.h"
#include "GameLogic/Module/StancesBehavior.h"
#include "GameLogic/Object/Contain/HordeContainRuntime.h"
#include "GameLogic/Object/ExperienceTracker.h"

#include <algorithm>
#include <deque>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace
{
// a map with a few placed objects, all of them Alice's
struct PlacedMap
{
	LoadedMap map;
	MapObjectDrawables classified;
	std::deque<MapTemplateInfo> infos; // the records point into it

	Dict &place(const std::string &name, const std::string &owner)
	{
		MapTemplateInfo &info = infos.emplace_back();
		info.name = name;
		MapObjectDrawable d;
		d.objectIndex = map.chunks.objects.size();
		d.info = &info;
		d.position = { 200.0f + 100.0f * (float)d.objectIndex, 300.0f, 0.0f };
		d.owner = owner;
		classified.drawables.push_back(d);
		return map.chunks.objects.emplace_back().m_properties;
	}
};

const char kWagon[] =
	"Object Passenger\n"
	"  KindOf = INFANTRY SELECTABLE\n"
	"  TransportSlotCount = 1\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 100\n"
	"  End\n"
	"End\n"
	"Object Wagon\n"
	"  KindOf = VEHICLE SELECTABLE\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 500\n"
	"  End\n"
	"  Behavior = TransportContain ModuleTag_Contain\n"
	"    InitialPayload = Passenger 2\n"
	"    Slots = 2\n"
	"    PassengerFilter = NONE +INFANTRY\n"
	"  End\n"
	"End\n"
	"ChildObject Sentry Swordsman\n"
	"  Behavior = StancesBehavior ModuleTag_Stances\n"
	"    StanceTemplate = SentryStances\n"
	"  End\n"
	"End\n";

struct MapWorld : combattest::CombatWorld
{
	PlacedMap placed;
	MapObjectLoopResult result;

	MapWorld() : combattest::CombatWorld(kWagon) {}

	Dict &place(const std::string &name) { return placed.place(name, "teamAlice"); }
	void load()
	{
		result = MapObjectLoop::create(*logic, placed.map, placed.classified, nullptr);
		REQUIRE(result.errors.empty());
		REQUIRE(result.ownerFallbacks.empty());
	}
	Object *object(size_t i) { return logic->findObjectByID(result.ids.at(i)); }
};
} // namespace

TEST_CASE("map settings: a horde placed with a low health starts with that share of its men")
{
	struct Case
	{
		int percent;
		size_t men; // of SwordHorde's 6
	};
	for (const Case &c : { Case{ 100, 6 }, Case{ 90, 6 }, Case{ 75, 5 }, Case{ 50, 3 }, Case{ 25, 2 }, Case{ 5, 1 }, Case{ 0, 6 }, Case{ 150, 6 } })
	{
		CAPTURE(c.percent);
		MapWorld w;
		w.place("SwordHorde").setInt("objectInitialHealth", c.percent);
		w.load();
		Object *horde = w.object(0);
		CHECK(w.membersOf(horde).size() == c.men);
		CHECK(w.result.contained == c.men);
		CHECK(horde->getBodyModule()->getHealth() == 1.0f); // the horde object keeps its own health
		w.frames(2);
		REQUIRE(w.logic->findObjectByID(horde->getID()) == horde);
		CHECK(w.membersOf(horde).size() == c.men);
		// the men left close up: the front rank (the first three slots) is filled before anybody stands in the second
		const std::vector<Object *> men = w.membersOf(horde);
		const auto inFront = std::count_if(men.begin(), men.end(), [&](const Object *man) {
			return dynamic_cast<HordeContain *>(horde->getContain())->getMemberSlot(man) < 3;
		});
		CHECK((size_t)inFront == std::min<size_t>(3, c.men));
	}
}

TEST_CASE("map settings: a horde placed without a health has all its men, and another object takes the health itself")
{
	MapWorld w;
	w.place("SwordHorde");
	w.place("Swordsman").setInt("objectInitialHealth", 50);
	w.load();
	CHECK(w.membersOf(w.object(0)).size() == 6);
	const BodyModuleInterface *body = w.object(1)->getBodyModule();
	CHECK(body->getHealth() == body->getMaxHealth() * 0.5f);
}

TEST_CASE("map settings: the men of a horde the map makes indestructible are indestructible")
{
	MapWorld w;
	w.place("SwordHorde").setBool("objectIndestructible", true);
	w.place("SwordHorde");
	w.load();
	for (size_t i = 0; i < 2; ++i)
	{
		for (const Object *man : w.membersOf(w.object(i)))
		{
			CHECK(man->getBodyModule()->isIndestructible() == (i == 0));
		}
	}
}

TEST_CASE("map settings: the passengers of a transport the map makes indestructible are indestructible, and a transport is filled once it is complete")
{
	MapWorld w;
	w.place("Wagon").setBool("objectIndestructible", true);
	w.place("Wagon");
	w.load();
	for (size_t i = 0; i < 2; ++i)
	{
		const std::vector<Object *> riders = w.membersOf(w.object(i));
		REQUIRE(riders.size() == 2);
		for (const Object *rider : riders)
		{
			CHECK(rider->getBodyModule()->isIndestructible() == (i == 0));
		}
	}
	Object *wagon = w.logic->newObject(w.w.things.findTemplate("Wagon"), w.teamA(), ObjectStatusMaskType{});
	REQUIRE(wagon);
	CHECK(w.membersOf(wagon).empty()); // RW 0x869ED4: nobody is aboard before onBuildComplete
	wagon->friend_onBuildComplete();
	wagon->friend_onBuildComplete();
	CHECK(w.membersOf(wagon).size() == 2);
}

TEST_CASE("map settings: every man of a horde gets the upgrades the map lists for it, unless one of them has the upgrade already")
{
	MapWorld w;
	const UpgradeTemplate *first = TheUpgradeCenter->findUpgrade("Upgrade_Basic"), *second = TheUpgradeCenter->findUpgrade("Upgrade_Harvest");
	REQUIRE(first);
	REQUIRE(second);
	w.place("SwordHorde").setAsciiString("objectUpgradesList", "Upgrade_Basic\tUpgrade_NoSuchThing  Upgrade_Harvest ");
	w.place("Swordsman").setAsciiString("objectUpgradesList", "Upgrade_Harvest");
	w.load();
	CHECK(w.result.upgradesGranted == 3);
	const std::vector<Object *> men = w.membersOf(w.object(0));
	REQUIRE(men.size() == 6);
	for (const Object *man : men)
	{
		CHECK(man->hasUpgrade(first));
		CHECK(man->hasUpgrade(second));
	}
	CHECK_FALSE(w.object(1)->hasUpgrade(first));
	CHECK(w.object(1)->hasUpgrade(second));

	Object *other = w.unit("SwordHorde", 'A', 300, 600);
	HordeContain &horde = *dynamic_cast<HordeContain *>(other->getContain());
	other->giveUpgradeSelf(first);
	CHECK_FALSE(horde.hasMemberWithUpgrade(*first)); // the horde object's own upgrade is not one of its men's
	w.membersOf(other).back()->giveUpgradeSelf(first);
	CHECK(horde.hasMemberWithUpgrade(*first));
}

TEST_CASE("map settings: an object starts at the experience level its map names, and the men of a horde join at it (RW 0x695B30 -> 0x694FB4)")
{
	struct LevelsScope
	{
		ExperienceLevelSystem levels;
		ExperienceLevelSystem *saved = TheExperienceLevelSystem;
		LevelsScope() { TheExperienceLevelSystem = &levels; }
		~LevelsScope() { TheExperienceLevelSystem = saved; }
	} xp;
	MapWorld w;
	xp.levels.registerBlocks(w.w.fx.env.blocks);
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

	const int named[] = { 3, 1, 0, 9 }, rank[] = { 3, 1, 1, 4 }; // below the level it has: nothing; above the last: the last
	for (const int level : named)
	{
		w.place("SwordHorde").setInt("objectExperienceLevel", level);
		w.place("Swordsman").setInt("objectExperienceLevel", level);
	}
	w.place("SwordHorde");
	const size_t grants = w.logic->experience().pendingGrants();
	w.load();
	CHECK(w.result.experienceLevelsApplied == 8);
	CHECK(w.result.unportedKeys.count("objectExperienceLevel") == 0);
	for (size_t i = 0; i < 4; ++i)
	{
		CAPTURE(named[i]);
		CHECK(w.object(2 * i)->getExperienceTracker()->getRank() == rank[i]);
		const std::vector<Object *> men = w.membersOf(w.object(2 * i));
		REQUIRE(men.size() == 6);
		for (const Object *man : men)
		{
			CHECK(man->getExperienceTracker()->getRank() == rank[i]);
		}
		const ExperienceTracker &own = *w.object(2 * i + 1)->getExperienceTracker();
		CHECK(own.getRank() == rank[i]);
		CHECK(own.getExperience() == (rank[i] == 1 ? 1.0f : 50.0f * (float)(rank[i] - 1)));
	}
	CHECK(w.object(8)->getExperienceTracker()->getRank() == 1);
	for (size_t i = grants; i < w.logic->experience().pendingGrants(); ++i)
	{
		CHECK_FALSE(w.logic->experience().pendingFeedback(i)); // no level up effect at the start of a mission
	}

	// with its men already there, each of them gains the levels with the horde (contain slot 0xC4, once per level)
	Object *const horde = w.object(8);
	horde->raiseToLevel(3);
	CHECK(horde->getExperienceTracker()->getRank() == 3);
	for (const Object *man : w.membersOf(horde))
	{
		CHECK(man->getExperienceTracker()->getRank() == 3);
	}
	horde->raiseToLevel(2);
	CHECK(horde->getExperienceTracker()->getRank() == 3);
}

TEST_CASE("map settings: an object starts in the stance its map names and keeps it, another takes Battle with its first update (RW 0x695B93 -> 0x8620DD)")
{
	struct StancesScope
	{
		StanceTemplateStore store;
		StanceTemplateStore *saved = TheStanceTemplateStore;
		StancesScope() { TheStanceTemplateStore = &store; }
		~StancesScope() { TheStanceTemplateStore = saved; }
	} stances;
	MapWorld w;
	stances.store.registerBlock(w.w.fx.env.blocks);
	const std::string error = w.w.load("StanceTemplate SentryStances\nEnd\n");
	REQUIRE_MESSAGE(error.empty(), error);
	struct Case
	{
		int value;
		StanceType loaded, later;
	};
	const Case cases[] = { { 0, STANCE_UNINITIALIZED, STANCE_BATTLE }, { 1, STANCE_BATTLE, STANCE_BATTLE }, { 2, STANCE_AGGRESSIVE, STANCE_AGGRESSIVE },
		{ 3, STANCE_HOLD_GROUND, STANCE_HOLD_GROUND }, { 4, STANCE_PORCUPINE, STANCE_PORCUPINE }, { 6, STANCE_UNINITIALIZED, STANCE_BATTLE },
		{ -1, STANCE_UNINITIALIZED, STANCE_BATTLE } };
	for (const Case &c : cases)
	{
		w.place("Sentry").setInt("objectInitialStance", c.value);
	}
	w.place("Sentry");
	w.place("Swordsman").setInt("objectInitialStance", 2); // no stances module: nothing
	w.load();
	CHECK(w.result.initialStancesApplied == 4);
	CHECK(w.result.unportedKeys.count("objectInitialStance") == 0);
	// a number that is no stance is named, once for each object that could have taken it
	const std::vector<std::string> errors = w.logic->report().errors;
	for (const char *text : { "map object Sentry: objectInitialStance 6 is no stance (0 .. 5)", "map object Sentry: objectInitialStance -1 is no stance (0 .. 5)" })
	{
		CAPTURE(text);
		CHECK(std::count(errors.begin(), errors.end(), text) == 1);
	}
	CHECK(std::count_if(errors.begin(), errors.end(), [](const std::string &e) { return e.find("objectInitialStance") != std::string::npos; }) == 2);
	for (size_t i = 0; i < std::size(cases); ++i)
	{
		CAPTURE(cases[i].value);
		CHECK(StancesBehavior::of(*w.object(i))->getStance() == cases[i].loaded);
	}
	CHECK(StancesBehavior::of(*w.object(std::size(cases)))->getStance() == STANCE_UNINITIALIZED);
	w.frames(3);
	for (size_t i = 0; i < std::size(cases); ++i)
	{
		CAPTURE(cases[i].value);
		CHECK(StancesBehavior::of(*w.object(i))->getStance() == cases[i].later);
	}
	CHECK(StancesBehavior::of(*w.object(std::size(cases)))->getStance() == STANCE_BATTLE);
}

TEST_CASE("map settings retail: the hordes of Amon Sul start with the men, the upgrades, the level and the stance their map gives them")
{
	if (!hudtest::haveWorld("map settings"))
	{
		return;
	}
	hudtest::SharedWorld &s = hudtest::shared();
	auto context = s.world->enterContext();
	ArchiveW3DFileSource source(*s.mount->fs);
	WW3DAssetManager assets(source);
	LiveGame game(*s.world, *s.mount->fs, assets, s.options);
	LiveGame::Options options;
	options.mapName = "map ang amon sul";
	options.seed = 7;
	std::string error;
	REQUIRE_MESSAGE(game.load(options, &error), error);
	const MapObjectLoopResult loop = game.report().loop;
	std::vector<size_t> weakened; // the men of each horde placed with less than its full health
	size_t upgraded = 0, veterans = 0, inStance = 0;
	for (size_t i = 0; i < loop.ids.size(); ++i)
	{
		Object *horde = game.logic().findObjectByID(loop.ids[i]);
		if (!horde || !dynamic_cast<HordeContain *>(horde->getContain()))
		{
			continue;
		}
		std::vector<Object *> men = stealthtest::membersOf(*horde);
		// a horde above BannerCarrierMinLevel gets its banner carrier with its first update (RW 0x8719E4), after the map's upgrades were handed out
		men.erase(std::remove_if(men.begin(), men.end(), [&](const Object *man) {
			return man->getID() == dynamic_cast<HordeContain *>(horde->getContain())->bannerCarrier();
		}), men.end());
		const Dict &properties = game.map().chunks.objects.at(loop.objectIndices[i]).m_properties;
		CAPTURE(horde->getTemplate()->getName());
		if (properties.getInt("objectInitialHealth") != 100)
		{
			weakened.push_back(stealthtest::membersOf(*horde).size());
		}
		bool exists = false;
		const int level = properties.getInt("objectExperienceLevel", &exists);
		if (exists && level > 1)
		{
			++veterans;
			CHECK(horde->getExperienceTracker()->getRank() == level);
			for (const Object *man : men)
			{
				CHECK(man->getExperienceTracker()->getRank() == level);
			}
		}
		const int stance = properties.getInt("objectInitialStance", &exists);
		if (exists && stance > 0)
		{
			++inStance;
			REQUIRE(StancesBehavior::of(*horde) != nullptr);
			CHECK(StancesBehavior::of(*horde)->getStance() == (StanceType)stance);
		}
		std::istringstream names(properties.getAsciiString("objectUpgradesList"));
		size_t listed = 0;
		for (std::string name; names >> name; ++listed)
		{
			const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgrade(name);
			REQUIRE_MESSAGE(upgrade, name);
			for (const Object *man : men)
			{
				CHECK_MESSAGE(man->hasUpgrade(upgrade), name);
			}
		}
		upgraded += listed > 0 ? 1 : 0;
	}
	CHECK(weakened == std::vector<size_t>{ 5, 5, 4 }); // hillmen at 25 %: two hordes of 20 spearmen and one of 15 slingers
	CHECK(upgraded == 22);
	CHECK(veterans == 22);
	CHECK(inStance == 3);
}
