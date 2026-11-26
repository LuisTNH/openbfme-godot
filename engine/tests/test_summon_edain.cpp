// OpenBFME. GPL-3.0. Local check of PR #372 (PORT-117) with the Edain 4.8.5.4 data: the dwarves' start horde DwarvenGuardianHorde_StartUnit replaces
// itself after the kingdom choice (Upgrade_Clan* + Upgrade_TrebuchetTurret -> DoCommandUpgrade -> SummonReplacementSpecialAbilityUpdate, MountedTemplate
// DwarvenGuardianFeuerbarteHorde). RotWK builds the replacement with BuildAssistant::buildObjectNow (RW 0x8B2302 -> RW 0x797796), which completes a
// KindOf HORDE object without its producer (RW 0x7979D4 .. 0x797A02), so its HordeContain makes the whole InitialPayload (RW 0x871B9B). Before the fix
// the new horde stood empty: selectable, no model, no health bar.
//
// SKIP unless ROTWK_INSTALL, BFME2_INSTALL and OPENBFME_SUMMON_MOD_INSTALL (Edain's install folder) are set.
#include "doctest.h"
#include "CampaignTestUtil.h"
#include "HordeCompleteTestUtil.h"
#include "StartTestUtil.h"

#include "Common/ModMount.h"
#include "Common/Player.h"
#include "Common/RetailArchivePolicy.h"
#include "GameClient/GUI/Skirmish/IniSkirmishSetupSource.h"
#include "GameClient/MapCreationHooks.h"
#include "GameLogic/NewGame/NewGame.h"
#include "GameLogic/Object/Contain/HordeContainRuntime.h"
#include "GameLogic/Object/Object.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{
std::string env(const char *name)
{
	const char *v = std::getenv(name);
	return v ? v : "";
}

// RotWK 2.01 + BFME2 1.06 with Edain's install folder over them (the factionswap survey's mount, test_start_retail.cpp)
struct EdainWorld
{
	std::unique_ptr<retailtest::Mount> mount;
	std::unique_ptr<starttest::Shared> shared;

	bool load(const std::string &mod)
	{
		RetailInstall rotwk, bfme2;
		rotwk.label = "rotwk";
		rotwk.root = env("ROTWK_INSTALL");
		bfme2.label = "bfme2";
		bfme2.root = env("BFME2_INSTALL");
		std::string error;
		REQUIRE_MESSAGE(RetailArchivePolicy::loadBuiltin("rotwk-201", rotwk.policy, &error), error);
		REQUIRE_MESSAGE(RetailArchivePolicy::loadBuiltin("bfme2-106", bfme2.policy, &error), error);
		auto base = std::make_unique<Win32BIGFileSystem>();
		RetailMountOptions retailOptions;
		retailOptions.md5CachePath = (std::filesystem::temp_directory_path() / "summonedain-retail-md5.tsv").string();
		const RetailMountReport retail = MountRetailArchives(*base, { rotwk, bfme2 }, retailOptions);
		REQUIRE_MESSAGE(retail.ok, "retail mount: " << (retail.errors.empty() ? "" : retail.errors.front()));
		mount = std::make_unique<retailtest::Mount>();
		mount->fs = std::make_unique<Win32BIGFileSystem>();
		ModMountOptions modOptions;
		modOptions.rotwkInstallRoot = rotwk.root;
		modOptions.md5CachePath = (std::filesystem::temp_directory_path() / "summonedain-mod-md5.tsv").string();
		const ModMountReport mounted = MountInstallOverlay(*mount->fs, retail, { mod }, modOptions);
		REQUIRE_MESSAGE(mounted.ok, "mod mount: " << (mounted.errors.empty() ? "" : mounted.errors.front()));
		shared = std::make_unique<starttest::Shared>();
		shared->mount = mount.get();
		shared->world = std::make_unique<RetailObjectWorld>(*mount->fs);
		REQUIRE_MESSAGE(shared->world->load(&error), error);
		REQUIRE_MESSAGE(MapObjectGameData::load(*mount->fs, shared->options, &error), error);
		REQUIRE_MESSAGE(MapObjectGameData::loadPlayerTemplates(*mount->fs, shared->options, &error), error);
		REQUIRE_MESSAGE(MapCreationHooks::load(*mount->fs, shared->options.creationScripts, &error), error);
		REQUIRE_MESSAGE(GameLogicSettingsLoader::load(*mount->fs, shared->settings, &error), error);
		return true;
	}
};

// a two-player skirmish (dwarves against Mordor) on a retail map, as test_banner1_retail.cpp starts its game
struct DwarfGame : campaigntest::Mission
{
	Player *owner = nullptr;
	Coord3D position{ 0.0f, 0.0f, 0.0f };

	void start(starttest::Shared &s)
	{
		source = std::make_unique<ArchiveW3DFileSource>(*s.mount->fs);
		assets = std::make_unique<WW3DAssetManager>(*source);
		game = std::make_unique<LiveGame>(*s.world, *s.mount->fs, *assets, s.options);
		std::string error;
		std::vector<MapCacheEntry> maps;
		REQUIRE_MESSAGE(IniSkirmishSetupSource::loadMapCache(*s.mount->fs, maps, &error), error);
		NewGameMessage message;
		message.game.mapName = "maps/map mp evendim/map mp evendim.map";
		message.game.seed = 2;
		const char *factions[] = { "FactionDwarves", "FactionMordor" };
		for (int i = 0; i < 2; ++i)
		{
			auto &slot = message.game.slots[i];
			slot.state = SLOT_PLAYER;
			slot.name = i == 0 ? u"A" : u"B";
			slot.startPos = i;
			slot.color = i;
			slot.teamNumber = i;
			for (int t = 0; t < s.world->playerTemplates().getPlayerTemplateCount(); ++t)
			{
				if (s.world->playerTemplates().getNthPlayerTemplate(t)->getName() == factions[i])
				{
					slot.playerTemplate = t;
				}
			}
		}
		NewGameStart start(RandomAlgorithm::ZH_CarryChain);
		REQUIRE_MESSAGE(NewGame::prepareNewGame(message, s.world->playerTemplates(), s.settings, maps, RandomAlgorithm::ZH_CarryChain, start, &error), error);
		LiveGame::Options options;
		options.start = &start;
		REQUIRE_MESSAGE(game->load(options, &error), error);
		owner = logic().players().findPlayerWithName(game->report().startSlotPlayers[0]);
		REQUIRE(owner);
		position = waypoint("Player_1_Start");
		position.x += 400.0f;
	}

	Object *make(const std::string &name)
	{
		const ThingTemplate *tt = logic().things().findTemplate(name);
		REQUIRE_MESSAGE(tt, name);
		Object *o = logic().newObject(tt, owner->getDefaultTeam(), ObjectStatusMaskType{});
		REQUIRE(o);
		place(*o, position);
		return testutil::completeHorde(o);
	}

	std::vector<Object *> allOf(const std::string &name)
	{
		std::vector<Object *> out;
		for (Object *o = logic().getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() == name && !o->isEffectivelyDead())
			{
				out.push_back(o);
			}
		}
		return out;
	}

	static std::vector<Object *> members(Object &horde)
	{
		std::vector<Object *> out;
		auto *c = dynamic_cast<HordeContain *>(horde.getContain());
		REQUIRE(c);
		for (Object *o : *c->getContainedItemsList())
		{
			if (o->getID() != c->bannerCarrier() && !o->isEffectivelyDead())
			{
				out.push_back(o);
			}
		}
		return out;
	}
};
} // namespace

TEST_CASE("summonhorde edain: the dwarves' start horde replaced after the kingdom choice stands with its ten members (RW 0x8B2302 -> RW 0x7979D4 .. 0x797A02)")
{
	const std::string mod = env("OPENBFME_SUMMON_MOD_INSTALL");
	if (mod.empty() || env("ROTWK_INSTALL").empty() || env("BFME2_INSTALL").empty())
	{
		retailtest::printSkip("summonhorde edain (OPENBFME_SUMMON_MOD_INSTALL)");
		return;
	}
	EdainWorld w;
	REQUIRE(w.load(mod));
	auto context = w.shared->world->enterContext();
	DwarfGame g;
	g.start(*w.shared);
	g.step(2);

	Object *start = g.make("DwarvenGuardianHorde_StartUnit");
	const ObjectID startId = start->getID();
	REQUIRE(DwarfGame::members(*start).size() == 10u); // InitialPayload = DwarvenGuardian 10
	const std::vector<Object *> before = g.allOf("DwarvenGuardianFeuerbarteHorde");
	g.step(2);

	// the kingdom choice: Upgrade_ClanFeuerbarte is a PLAYER upgrade; Upgrade_TrebuchetTurret comes to the start unit from its ObjectCreationUpgrade
	// (Upgrade_AllFactionUpgrade, Delay 3000) and is given here at once. DoCommandUpgrade ModuleTag_UpgradeEisenberge needs both (RequiresAllTriggers)
	g.owner->addCompletedUpgrade("Upgrade_ClanFeuerbarte");
	start->giveUpgrade("Upgrade_TrebuchetTurret");

	Object *horde = nullptr;
	int took = 0;
	for (took = 1; took <= 100 && !horde; ++took)
	{
		g.step();
		for (Object *o : g.allOf("DwarvenGuardianFeuerbarteHorde"))
		{
			if (std::find(before.begin(), before.end(), o) == before.end() && o->getControllingPlayer() == g.owner)
			{
				horde = o;
			}
		}
	}
	REQUIRE_MESSAGE(horde, "no DwarvenGuardianFeuerbarteHorde was summoned within 100 frames");
	MESSAGE("summonhorde edain: the clan horde appeared " << took << " frames after the upgrades");
	const ObjectID hordeId = horde->getID();

	std::vector<Object *> soldiers = DwarfGame::members(*horde);
	CHECK(soldiers.size() == 10u); // InitialPayload = DwarvenGuardianFeuerbarte 10
	for (Object *m : soldiers)
	{
		CHECK(m->getTemplate()->getName() == "DwarvenGuardianFeuerbarte");
		CHECK(m->getContainedBy() == horde);
	}

	// the start unit is gone after its packing (RW 0x8B1E9A), the clan horde keeps its members
	g.step(30);
	Object *old = g.logic().findObjectByID(startId);
	CHECK((old == nullptr || old->isEffectivelyDead()));
	REQUIRE(g.logic().findObjectByID(hordeId) == horde);
	CHECK(DwarfGame::members(*horde).size() == 10u);
}
