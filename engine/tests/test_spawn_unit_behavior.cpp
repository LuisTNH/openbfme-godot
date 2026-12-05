// OpenBFME tests for SpawnUnitBehavior's update (RW 0x8BC9B0) on synthetic data: the gates, the one press of SpawnOnce, a valid UnitCommand's press (no retail
// 2.01 object has one: the egg's button is commented out), its frame and its cost with and without SpawnOnce, the snapshot. The retail egg and queue are the
// retail test's (test_hud_spawn_unit_retail.cpp).

#include "doctest.h"

#include "CombatTestUtil.h"
#include "ProdTestUtil.h"

#include "Common/Player.h"
#include "Common/StateHash.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameClient/ControlBarCommands.h"
#include "Common/XferLoad.h"
#include "Common/XferSave.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpawnUnitBehavior.h"
#include "GameLogic/Module/UnportedModule.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Object/PartitionManager.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace combattest;

namespace
{
std::string spawner(const std::string &name, const std::string &fields)
{
	return "Object " + name + "\n"
		   "  KindOf = STRUCTURE SELECTABLE IMMOBILE\n"
		   "  Geometry = BOX\n"
		   "  GeometryMajorRadius = 20\n"
		   "  GeometryMinorRadius = 20\n"
		   "  GeometryHeight = 20\n"
		   "  Body = ActiveBody ModuleTag_Body\n"
		   "    MaxHealth = 100\n"
		   "  End\n"
		   "  Behavior = SpawnUnitBehavior ModuleTag_Spawn\n" + fields + "  End\n"
		   "End\n";
}

const char kMan[] =
	"Object Man\n"
	"  KindOf = INFANTRY SELECTABLE\n"
	"  Geometry = CYLINDER\n"
	"  GeometryMajorRadius = 8\n"
	"  GeometryMinorRadius = 8\n"
	"  GeometryHeight = 20\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 100\n"
	"  End\n"
	"End\n";

struct SpawnWorld : CombatWorld
{
	SpawnWorld()
	{
		combat().setAutoAcquireEnabled(false);
		logic->partition().setRegion(0.0f, 0.0f, 1000.0f, 1000.0f); // the terrain's extent (RW 0x62FCCD)
		const std::string err = w.load(spawner("Once", "    UnitName = Man\n    SpawnOnce = Yes\n") + spawner("Offer", "    UnitName = Man\n") +
				spawner("Nobody", "    UnitName = NoSuchUnit\n    SpawnOnce = Yes\n") + kMan,
			INI_LOAD_OVERWRITE, "spawnobjects.ini");
		REQUIRE_MESSAGE(err.empty(), err);
	}
	static SpawnUnitBehavior *moduleOf(Object *o)
	{
		SpawnUnitBehavior *m = dynamic_cast<SpawnUnitBehavior *>(o->findModule("SpawnUnitBehavior"));
		REQUIRE(m);
		return m;
	}
};
// a camp that builds a recruit (cost 100, 2 s = 10 frames) from its own button; SpawnUnitBehavior presses that button
std::string camp(const std::string &name, const std::string &once)
{
	return "Object " + name + "\n"
		   "  KindOf = STRUCTURE SELECTABLE IMMOBILE\n"
		   "  CommandSet = SpawnPressCampSet\n"
		   "  Geometry = BOX\n"
		   "  GeometryMajorRadius = 20\n"
		   "  GeometryMinorRadius = 20\n"
		   "  GeometryHeight = 20\n"
		   "  Body = ActiveBody ModuleTag_Body\n"
		   "    MaxHealth = 100\n"
		   "  End\n"
		   "  Behavior = ProductionUpdate ModuleTag_PU\n"
		   "    MaxQueueEntries = 3\n"
		   "  End\n"
		   "  Behavior = QueueProductionExitUpdate ModuleTag_Exit\n"
		   "    UnitCreatePoint = X:0.0 Y:-30.0 Z:0.0\n"
		   "    NaturalRallyPoint = X:0.0 Y:-60.0 Z:0.0\n"
		   "    ExitDelay = 0\n"
		   "  End\n"
		   "  Behavior = SpawnUnitBehavior ModuleTag_Spawn\n"
		   "    UnitName = SpawnPressRecruit\n"
		   "    UnitCommand = Command_SpawnPressRecruit\n" + once + "  End\n"
		   "End\n";
}

const char kRecruit[] =
	"Object SpawnPressRecruit\n"
	"  BuildCost = 100\n"
	"  BuildTime = 2.0\n"
	"  CommandPoints = 4\n"
	"  KindOf = SELECTABLE INFANTRY\n"
	"  Geometry = CYLINDER\n"
	"  GeometryMajorRadius = 8\n"
	"  GeometryMinorRadius = 8\n"
	"  GeometryHeight = 20\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 100\n"
	"  End\n"
	"  Behavior = AIUpdateInterface ModuleTag_AI\n"
	"  End\n"
	"End\n";

const char kCampCommands[] =
	"CommandButton Command_SpawnPressRecruit\n  Command = UNIT_BUILD\n  Object = SpawnPressRecruit\nEnd\n"
	"CommandSet SpawnPressCampSet\n  1 = Command_SpawnPressRecruit\nEnd\n";

struct PressWorld : CombatWorld
{
	CommandStore commands;
	CommandStore *savedStore = nullptr;

	PressWorld()
	{
		savedStore = TheCommandStore;
		TheCommandStore = &commands;
		commands.setThingFactory(&w.things);
		w.fx.env.blocks.registerBlock("CommandButton", [](INI *ini) { CommandStore::parseCommandButtonDefinitionGlobal(ini); });
		w.fx.env.blocks.registerBlock("CommandSet", [](INI *ini) { CommandStore::parseCommandSetDefinitionGlobal(ini); });
		combat().setAutoAcquireEnabled(false);
		logic->productionSettings() = prodtest::defaultSettings();
		logic->partition().setRegion(0.0f, 0.0f, 1000.0f, 1000.0f); // the terrain's extent (RW 0x62FCCD)
		std::string err = w.load(camp("SpawnPressOnce", "    SpawnOnce = Yes\n") + camp("SpawnPressAgain", "") + kRecruit, INI_LOAD_OVERWRITE, "spawnpress.ini");
		REQUIRE_MESSAGE(err.empty(), err);
		err = w.load(kCampCommands, INI_LOAD_OVERWRITE, "spawnpresscommands.ini");
		REQUIRE_MESSAGE(err.empty(), err);
		playerOf('A')->getMoney()->init();
		playerOf('A')->getMoney()->deposit(1000, false);
	}
	~PressWorld() { TheCommandStore = savedStore; }
	int recruits()
	{
		int n = 0;
		for (Object *o = logic->getFirstObject(); o; o = o->getNextObject())
		{
			n += o->getTemplate()->getName() == "SpawnPressRecruit" && !o->isEffectivelyDead();
		}
		return n;
	}
	// the camp, built, its first update done; the frame its press queues the recruit
	int firstPress(Object *c)
	{
		c->friend_onBuildComplete();
		ProductionUpdateInterface *q = c->getProductionUpdate();
		REQUIRE(q);
		return runUntil([q] { return q->getProductionCount() == 1; }, 40);
	}
};
} // namespace

namespace
{
// a structure with a production queue whose UnitCommand names a real UNIT_BUILD button: once (SpawnOnce) and again whenever its queue is empty
std::string producer(const std::string &name, const std::string &once)
{
	return "Object " + name + "\n"
		   "  KindOf = STRUCTURE SELECTABLE IMMOBILE\n"
		   "  CommandSet = SpawnMakerSet\n"
		   "  Geometry = BOX\n"
		   "  GeometryMajorRadius = 20\n"
		   "  GeometryMinorRadius = 20\n"
		   "  GeometryHeight = 20\n"
		   "  Behavior = ProductionUpdate ModuleTag_PU\n"
		   "  End\n"
		   "  Behavior = QueueProductionExitUpdate ModuleTag_Q\n"
		   "    UnitCreatePoint = X:0.0 Y:-30.0 Z:0.0\n"
		   "    NaturalRallyPoint = X:0.0 Y:-60.0 Z:0.0\n"
		   "    ExitDelay = 0\n"
		   "  End\n"
		   "  Body = ActiveBody ModuleTag_Body\n"
		   "    MaxHealth = 1000\n"
		   "  End\n"
		   "  Behavior = SpawnUnitBehavior ModuleTag_Spawn\n"
		   "    UnitName = Man\n"
		   "    UnitCommand = Command_SpawnBuildMan\n"
		   "    SpawnOnce = " + once + "\n"
		   "  End\n"
		   "End\n";
}

const char kSpawnCommands[] = "CommandButton Command_SpawnBuildMan\n  Command = UNIT_BUILD\n  Object = Man\nEnd\n"
							   "CommandSet SpawnMakerSet\n  1 = Command_SpawnBuildMan\nEnd\n";

// the combat world with a CommandStore (the update finds its button in TheCommandStore, RW 0x71D6EA; as test_invul1.cpp's InvulProdWorld)
struct SpawnProdWorld : CombatWorld
{
	CommandStore commands;
	CommandStore *savedStore = nullptr;
	SpawnProdWorld()
		: CombatWorld((producer("MakerOnce", "Yes") + producer("MakerAgain", "No") + kMan).c_str())
	{
		combat().setAutoAcquireEnabled(false);
		logic->partition().setRegion(0.0f, 0.0f, 1000.0f, 1000.0f); // the terrain's extent (RW 0x62FCCD)
		savedStore = TheCommandStore;
		TheCommandStore = &commands;
		commands.setThingFactory(&w.things);
		w.fx.env.blocks.registerBlock("CommandButton", [](INI *ini) { CommandStore::parseCommandButtonDefinitionGlobal(ini); });
		w.fx.env.blocks.registerBlock("CommandSet", [](INI *ini) { CommandStore::parseCommandSetDefinitionGlobal(ini); });
		const std::string err = w.load(kSpawnCommands, INI_LOAD_OVERWRITE, "spawn_commands.ini");
		REQUIRE_MESSAGE(err.empty(), err);
		logic->productionSettings() = prodtest::defaultSettings();
	}
	~SpawnProdWorld() { TheCommandStore = savedStore; }
	int made(const Object *by) const
	{
		int n = 0;
		for (Object *o = logic->getFirstObject(); o; o = o->getNextObject())
		{
			n += o->getProducerID() == by->getID() && o->getTemplate()->getName() == "Man";
		}
		return n;
	}
};
} // namespace

TEST_CASE("SpawnUnitBehavior: a valid UnitCommand is pressed (RW 0x696FD2 from RW 0x8BCAE9): SpawnOnce queues the unit once, without it the empty queue is refilled")
{
	SpawnProdWorld e;
	REQUIRE(TheCommandStore->findCommandButton("Command_SpawnBuildMan") != nullptr);
	Object *once = e.unit("MakerOnce", 'A', 300, 300);
	Object *again = e.unit("MakerAgain", 'A', 600, 300);
	SpawnUnitBehavior *m = SpawnWorld::moduleOf(once);
	ProductionUpdateInterface *queue = once->getProductionUpdate();
	REQUIRE(queue);
	while (e.logic->getFrame() < (UnsignedInt)LOGICFRAMES_PER_SECOND)
	{
		e.frames(1);
	}
	CHECK(queue->getProductionCount() == 0); // nothing before logic frame 5
	CHECK(m->oncePressPending());
	e.frames((int)LOGICFRAMES_PER_SECOND + 1); // the next update: the press
	CHECK_FALSE(m->oncePressPending());
	CHECK(queue->getProductionCount() + e.made(once) == 1); // the button queued one Man (it may be out already)
	e.frames(400);
	CHECK(queue->getProductionCount() == 0);
	CHECK(e.made(once) == 1); // SpawnOnce: one press only
	CHECK(e.made(again) > 1); // tolerance: the empty queue is refilled every 5 frames; the count depends on the default build time
}

TEST_CASE("SpawnUnitBehavior: the module data's fields (RW 0xC6FEF0) and the constructor's SpawnOnce (RW 0x8BC924); the module is ported")
{
	SpawnWorld e;
	Object *once = e.unit("Once", 'A', 300, 300);
	Object *offer = e.unit("Offer", 'A', 400, 300);
	SpawnUnitBehavior *m = e.moduleOf(once);
	CHECK_FALSE(m->isUnported());
	CHECK(m->spawnData()->m_unitName == "Man");
	CHECK(m->spawnData()->m_unitCommand.empty());
	CHECK(m->spawnData()->m_spawnOnce);
	CHECK(m->oncePressPending());
	CHECK(m->getUnitName() == "Man"); // RW 0x8BC992, the build assistant's offer (S-207)
	REQUIRE(once->findModule("SpawnUnitBehavior")->getSpawnUnitBehaviorInterface() == m);
	CHECK_FALSE(e.moduleOf(offer)->spawnData()->m_spawnOnce);
	CHECK_FALSE(e.moduleOf(offer)->oncePressPending());
}

TEST_CASE("SpawnUnitBehavior: nothing before logic frame 5; then, with the unit's template and its command points, the press of SpawnOnce is made, every 5 frames")
{
	SpawnWorld e;
	Object *once = e.unit("Once", 'A', 300, 300);
	SpawnUnitBehavior *m = e.moduleOf(once);
	e.frames(1); // frame 0: before logic frame 5 (TheGameLogic + 0x40)
	CHECK(m->oncePressPending());
	CHECK(m->friend_getNextCallFrame() == e.logic->getFrame() + (UnsignedInt)LOGICFRAMES_PER_SECOND);
	while (e.logic->getFrame() <= (UnsignedInt)LOGICFRAMES_PER_SECOND)
	{
		e.frames(1);
	}
	CHECK_FALSE(m->oncePressPending()); // no UnitCommand: no button, the press counts all the same (RW 0x8BCAF7)
	const UnsignedInt next = m->friend_getNextCallFrame();
	CHECK(next == e.logic->getFrame() + (UnsignedInt)LOGICFRAMES_PER_SECOND);
}

TEST_CASE("SpawnUnitBehavior: an unknown UnitName or a structure awaiting or under construction (model conditions 67 / 69) presses nothing")
{
	SpawnWorld e;
	Object *nobody = e.unit("Nobody", 'A', 300, 300);
	Object *site = e.unit("Once", 'A', 400, 300);
	Object *built = e.unit("Once", 'A', 500, 300);
	site->setModelConditionState(CombatNames::modelCondition("AWAITING_CONSTRUCTION"), true);
	built->setModelConditionState(CombatNames::modelCondition("ACTIVELY_BEING_CONSTRUCTED"), true);
	e.frames(12);
	CHECK(e.moduleOf(nobody)->oncePressPending());
	CHECK(e.moduleOf(site)->oncePressPending());
	CHECK(e.moduleOf(built)->oncePressPending());
	site->setModelConditionState(CombatNames::modelCondition("AWAITING_CONSTRUCTION"), false);
	e.frames(6);
	CHECK_FALSE(e.moduleOf(site)->oncePressPending());
	CHECK(e.moduleOf(built)->oncePressPending());
}

TEST_CASE("SpawnUnitBehavior: the snapshot keeps the next call and the press of SpawnOnce (RW 0x8BC8E4), the hash takes the press")
{
	SpawnWorld e;
	Object *once = e.unit("Once", 'A', 300, 300);
	SpawnUnitBehavior *m = e.moduleOf(once);
	e.frames(1);
	XferSave pending;
	m->xfer(pending);
	CHECK(pending.data().front() == 2);
	StateHasher before;
	m->crc(before);
	e.frames(8);
	REQUIRE_FALSE(m->oncePressPending());
	StateHasher after;
	m->crc(after);
	CHECK(before.value() != after.value());
	XferSave pressed;
	m->xfer(pressed);
	const UnsignedInt next = m->friend_getNextCallFrame();
	XferLoad back(pending.data());
	m->xfer(back);
	CHECK(back.atEnd());
	CHECK(m->oncePressPending());
	XferLoad again(pressed.data());
	m->xfer(again);
	CHECK_FALSE(m->oncePressPending());
	CHECK(m->friend_getNextCallFrame() == next);
	std::vector<std::uint8_t> truncated = pressed.data();
	truncated.pop_back();
	XferLoad shortLoad(truncated);
	CHECK_THROWS_AS(m->xfer(shortLoad), XferException);
}

TEST_CASE("SpawnUnitBehavior: a save from before the port (the class's version 1 byte and the unported shell's block) still loads, asleep, the press still to come; a version 3 is refused")
{
	SpawnWorld e;
	Object *once = e.unit("Once", 'A', 300, 300);
	e.frames(1);
	SpawnUnitBehavior *m = e.moduleOf(once);
	REQUIRE(m->friend_getNextCallFrame() != (UnsignedInt)UPDATE_SLEEP_FOREVER);
	// the block the old SpawnUnitBehavior::xfer wrote: its version 1, then UnportedUpdateModule::xfer (version 1, the UpdateModule block asleep for good, the
	// call count)
	UnportedUpdateModule shell(once, m->getModuleData(), MODULEINTERFACE_UPDATE);
	shell.update();
	REQUIRE(shell.calls() == 1u);
	XferSave old;
	XferVersion own{ 1, 1 };
	old.xferVersion(own);
	shell.xfer(old);
	REQUIRE(old.data().front() == 1);
	XferLoad load(old.data());
	m->xfer(load);
	CHECK(load.atEnd()); // the call count is read, nothing is left over
	CHECK(m->friend_getNextCallFrame() == (UnsignedInt)UPDATE_SLEEP_FOREVER);
	CHECK(m->oncePressPending()); // the shell never pressed
	XferSave now;
	m->xfer(now);
	std::vector<std::uint8_t> future = now.data();
	future.front() = 3;
	XferLoad bad(future);
	CHECK_THROWS_AS(m->xfer(bad), XferException);
}

TEST_CASE("SpawnUnitBehavior: the press of UnitCommand's button (CMD_FROM_AI, RW 0x8BCB0D) queues UnitName and pays for it; with SpawnOnce the camp presses once")
{
	PressWorld e;
	Object *c = e.unit("SpawnPressOnce", 'A', 300, 300);
	SpawnUnitBehavior *m = SpawnWorld::moduleOf(c);
	REQUIRE(TheCommandStore->findCommandButton("Command_SpawnPressRecruit"));
	ProductionUpdateInterface *q = c->getProductionUpdate();
	CHECK(e.firstPress(c) == 6); // the update of frame 6, the first at logic frame 5 or later (updates at 1, 6, 11 ...)
	CHECK(e.logic->getFrame() == 6u);
	REQUIRE(q->getProductionCount() == 1);
	CHECK(q->firstProduction()->objectToProduce->getName() == "SpawnPressRecruit");
	CHECK(e.cash('A') == 900);
	CHECK_FALSE(m->oncePressPending());
	CHECK(e.runUntil([&e] { return e.recruits() == 1; }, 60) == 10); // BuildTime 2 s
	CHECK(q->getProductionCount() == 0);
	e.frames(40); // eight more updates, the queue empty
	CHECK(q->getProductionCount() == 0);
	CHECK(e.recruits() == 1);
	CHECK(e.cash('A') == 900);
}

TEST_CASE("SpawnUnitBehavior: without SpawnOnce the camp presses again at its first update after the queue has emptied")
{
	PressWorld e;
	Object *c = e.unit("SpawnPressAgain", 'A', 300, 300);
	ProductionUpdateInterface *q = c->getProductionUpdate();
	CHECK(e.firstPress(c) == 6);
	REQUIRE(q->getProductionCount() == 1);
	// the recruit leaves the queue in frame 16 and the update of that frame (6 + 5 + 5) finds the queue empty and presses again
	CHECK(e.runUntil([&e] { return e.recruits() == 1; }, 60) == 10);
	CHECK(e.logic->getFrame() == 16u);
	REQUIRE(q->getProductionCount() == 1);
	CHECK(e.recruits() == 1);
	CHECK(e.cash('A') == 800);
}
