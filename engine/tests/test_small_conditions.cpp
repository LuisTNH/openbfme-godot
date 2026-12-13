// OpenBFME unit tests: three small map script conditions of RotWK 2.01 (GPL-3.0). Synthetic data, no retail files.
//   * SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED (condition 93, RW 0x7EC9FA -> RW 0x7E8168)
//   * HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS (condition 186, RW 0x7ED316 -> RW 0x7E6017) with TheEva's played record (RW 0x5DCD4F, written by
//     RW 0x5DCF17) and the music scripts' copy of the condition
//   * PLAYER_ISSUED_FORMATION_ORDER (condition 194, RW 0x7EC620: TheFormationAssistant + 0x34, set at RW 0x69E6EC)
// Expected values follow those RotWK functions, never the engine's own output.

#include "doctest.h"

#include "CombatTestUtil.h"
#include "IniTestUtil.h"
#include "LogicTestUtil.h"
#include "ScriptTestUtil.h"

#include "Common/Audio/AudioAssetCache.h"
#include "Common/Audio/AudioIni.h"
#include "Common/Audio/GameAudio.h"
#include "Common/Audio/SimulatedAudioDevice.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "GameClient/Eva.h"
#include "GameClient/FormationAssistant.h"
#include "GameClient/FormationPlacement.h"
#include "GameClient/HudInput.h"
#include "GameClient/MusicScripts.h"
#include "GameLogic/Economy.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Object/PartitionManager.h"
#include "GameLogic/ScriptEngine/ScriptConditions.h"
#include "GameLogic/ScriptEngine/ScriptEngine.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace
{

// ---- the script host: what the live game publishes for the logic (formation flag, TheEva's played record) ----
struct SmallHost : ScriptEngineHost
{
	bool formation = false;
	std::map<std::string, UnsignedInt> played;
	int evaAsked = 0;
	Object *createObject(const ThingTemplate &, Team &, const Coord3D &, float) override { return nullptr; }
	bool formationOrderIssued() override { return formation; }
	bool evaEventPlayedFrame(const std::string &name, UnsignedInt &frame) override
	{
		++evaAsked;
		const auto it = played.find(name);
		frame = it == played.end() ? 0 : it->second;
		return it != played.end();
	}
};

bool evalCond(ScriptEngine &e, const ScriptCondition &c)
{
	return ScriptConditions::evaluate(e, c);
}

void setMultiplayer(GameLogic &logic, int which)
{
	EconomyContext &context = logic.economy().context();
	context.gameMode = EconomyContext::MODE_SKIRMISH;
	context.multiplayerSession = false;
	if (which == 1)
	{
		context.gameMode = EconomyContext::MODE_LAN;
	}
	else if (which == 2)
	{
		context.gameMode = EconomyContext::MODE_INTERNET;
	}
	else if (which == 3)
	{
		context.multiplayerSession = true;
	}
}

// ---- garrisons ----
const char kTowers[] = "Object GTower\n"
					   "  KindOf = STRUCTURE SELECTABLE IMMOBILE\n"
					   "  Geometry = BOX\n"
					   "  GeometryMajorRadius = 20\n"
					   "  GeometryMinorRadius = 20\n"
					   "  GeometryHeight = 60\n"
					   "  Body = ActiveBody ModuleTag_Body\n"
					   "    MaxHealth = 1000\n"
					   "  End\n"
					   "  Behavior = GarrisonContain ModuleTag_Contain\n"
					   "    ContainMax = 10\n"
					   "  End\n"
					   "End\n";

struct GarrisonWorld : combattest::CombatWorld
{
	GarrisonWorld()
	{
		combat().setAutoAcquireEnabled(false);
		const std::string err = w.load(kTowers, INI_LOAD_OVERWRITE, "smallcond_towers.ini");
		REQUIRE_MESSAGE(err.empty(), err);
		logic->partition().setRegion(0.0f, 0.0f, 2000.0f, 2000.0f);
		ScriptEngine::SideScripts side;
		side.sideName = "";
		static ScriptList empty;
		side.lists.push_back(&empty);
		logic->scriptEngine().newGame({ side }, nullptr, nullptr, false);
	}
	bool garrisoned(const std::string &player, int op, int count)
	{
		using namespace scripttest;
		return evalCond(logic->scriptEngine(), cond("SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED", { sp(11, player), ip(6, op), ip(0, count) }));
	}
	Object *tower(char side, float x, float y, std::vector<Object *> inside)
	{
		Object *t = unit("GTower", side, x, y);
		REQUIRE(t);
		ContainModuleInterface *c = t->getContain();
		REQUIRE(c);
		REQUIRE(c->isGarrisonable());
		for (Object *o : inside)
		{
			REQUIRE(c->addToContain(o));
		}
		REQUIRE(c->getContainCount() == inside.size());
		return t;
	}
};

// ---- Eva ----
const char kEvaAudio[] =
	"AudioSettings\n  AudioRoot = Data\\Audio\n  SoundsFolder = Sounds\n  MusicFolder = Tracks\n  StreamingFolder = Speech\n  AmbientStreamFolder = AmbientStreams\n  SoundsExtension = wav\n"
	"  SampleCount2D = 4\n  SampleCount3D = 4\n  StreamCount = 3\n  MinSampleVolume = 2%\n  DefaultSoundVolume = 100%\n  DefaultVoiceVolume = 100%\n  DefaultMusicVolume = 100%\n  DefaultAmbientVolume = 100%\n  DefaultMovieVolume = 100%\nEnd\n"
	"AudioEvent DefaultSoundEffect\n  Volume = 100\n  Priority = high\n  Limit = 0\n  MinRange = 160\n  MaxRange = 640\n  PlayPercent = 100\n  Type = ui everyone\n  Type = +DEFAULT\nEnd\n"
	"MusicTrack DefaultMusicTrack\n  Filename = NoFilename\n  Volume = 100\n  Type = DEFAULT\n  SubmixSlider = music\nEnd\n"
	"DialogEvent DefaultDialog\n  Volume = 100\n  Type = ui everyone\n  Type = +DEFAULT\nEnd\n"
	"AmbientStream DefaultAmbientStream\n  Filename = NoFilename\n  Volume = 100\n  Type = DEFAULT\n  MinRange = 100\n  MaxRange = 1000\n  SubmixSlider = ambient\nEnd\n"
	"MiscEvaData\n  MaxMillisecondsToKeepJumpToEvents = 60000\n  MaxMillisecondsBeforeResettingLastJumpTo = 5000\n  MinDistanceBetweenJumpToEvents = 100\nEnd\n"
	"PredefinedEvaEvent DefaultEvaEvent\n  Priority = 5\n  TimeBetweenEventsMS = 20000\n  ExpirationTimeMS = 1500\nEnd\n"
	// no SideSound: Eva consumes the event without a sound (RW 0x5DD74D on, after the record is written)
	"NewEvaEvent Horn\n  Priority = 6\n  TimeBetweenEventsMS = 100\n  ExpirationTimeMS = 5000\nEnd\n"
	"NewEvaEvent Slow\n  Priority = 4\n  MillisecondsToWaitBeforePlaying = 600\n  ExpirationTimeMS = 3000\nEnd\n"
	"NewEvaEvent Ring\n  Priority = 1\n  ExpirationTimeMS = 5000\nEnd\n"
	"NewEvaEvent HeroDie\n  Priority = 9\n  OtherEvaEventsToBlock = Ring\nEnd\n";

struct EvaWorld
{
	initest::Fixture fx;
	AudioIniState ini;
	std::unique_ptr<AudioAssetCache> cache;
	std::unique_ptr<SimulatedAudioDevice> device;
	std::unique_ptr<AudioManager> audio;
	std::unique_ptr<Eva> eva;
	double t = 0.0;
	EvaWorld()
	{
		fx.mount({ { "data\\audio\\sounds\\unused.wav", std::string() } });
		ini.registerBlocks(fx.env.blocks);
		const std::string err = initest::loadError(fx.env, "smallcond_audio.ini", kEvaAudio);
		REQUIRE_MESSAGE(err.empty(), err);
		cache = std::make_unique<AudioAssetCache>(&fx.fsys, 4u << 20);
		device = std::make_unique<SimulatedAudioDevice>(cache.get());
		audio = std::make_unique<AudioManager>(ini, *cache, *device, RandomAlgorithm::ZH_CarryChain, 3);
		eva = std::make_unique<Eva>(ini, *audio);
		eva->setLocalSide("Elves");
		audio->update(0.0);
	}
	int index(const char *name) const { return ini.eva.findIndex(name, false); }
	// `ms` of client time in 10 ms steps
	void run(double ms)
	{
		const double end = t + ms;
		while (t < end)
		{
			t += 10.0;
			device->setTime(t);
			audio->update(t);
			eva->update(t);
		}
	}
};

// ---- formations (the HUD's chord, as test_formation_placement.cpp's rig) ----
ClientMessage mouse(int type, int x, int y, int time)
{
	ClientMessage m(type);
	m.appendPixel({ x, y });
	m.appendInteger(123);
	m.appendInteger(time);
	return m;
}
struct FlatView : TacticalView
{
	ICoord2D size() const override { return { 1280, 720 }; }
	bool worldToScreen(const Coord3D &p, ICoord2D &out) const override
	{
		out = { (int)p.x, (int)p.y };
		return true;
	}
	bool screenToRay(const ICoord2D &p, Coord3D &o, Coord3D &d) const override
	{
		o = { (float)p.x, (float)p.y, 1000 };
		d = { 0, 0, -1 };
		return true;
	}
	Coord3D position() const override { return {}; }
	void lookAt(const Coord3D &) override {}
};
struct FormationRig
{
	combattest::CombatWorld world;
	FlatView view;
	InGameUI ui;
	MessageStream stream;
	HudContext ctx{ *world.logic, world.ai.get(), view, ui, stream, nullptr, {} };
	FormationAssistant formations;
	FormationPlacement placement{ ctx };
	FormationRig()
	{
		std::string error;
		REQUIRE(formations.scan("FormationAssistant\n UnitDefinition Unit\n ObjectFilter = ALL\n End\n FormationTemplate Line\n Rows\n Row = Unit\n End\n "
								"End\n FormationSelection Line\n MaxDragLength = 400\n MaxUnitsSelected = 10\n End\nEnd\n",
			&error));
		ctx.formations = &formations;
		Object *unit = world.unit("Slasher", 'A', 100, 100);
		world.logic->players().setLocalPlayer(unit->getControllingPlayer());
		ui.selectObject(unit->getID());
		stream.attachTranslator(&placement, 35);
	}
	std::vector<ClientMessage> send(const ClientMessage &m)
	{
		stream.append(m.type()) = m;
		return stream.propagate();
	}
};

} // namespace

// ================================================================================================================================================
// SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED
// ================================================================================================================================================

TEST_CASE("SMALLCOND garrisoned: the player's team members whose garrisonable contain holds anything, compared by each op (RW 0x7E8168)")
{
	GarrisonWorld g;
	g.tower('A', 300, 300, {});                                                                         // empty: not counted
	g.tower('A', 500, 300, { g.unit("Archer", 'A', 520, 300) });                                       // one occupant: 1
	g.tower('A', 700, 300, { g.unit("Archer", 'A', 720, 300), g.unit("Archer", 'A', 720, 340) });     // two occupants: still 1
	g.tower('B', 300, 900, { g.unit("Archer", 'B', 320, 900) });                                       // Bob's: 1
	// Alice: 2. The ops (RW 0x7E8240 .. 0x7E8297), count op parameter: 0 <, 1 <=, 2 ==, 3 >=, 4 >, 5 !=
	CHECK(g.garrisoned("Alice", 0, 3));
	CHECK_FALSE(g.garrisoned("Alice", 0, 2));
	CHECK(g.garrisoned("Alice", 1, 2));
	CHECK_FALSE(g.garrisoned("Alice", 1, 1));
	CHECK(g.garrisoned("Alice", 2, 2));
	CHECK_FALSE(g.garrisoned("Alice", 2, 1));
	CHECK_FALSE(g.garrisoned("Alice", 2, 3));
	CHECK(g.garrisoned("Alice", 3, 2));
	CHECK_FALSE(g.garrisoned("Alice", 3, 3));
	CHECK(g.garrisoned("Alice", 4, 1));
	CHECK_FALSE(g.garrisoned("Alice", 4, 2));
	CHECK(g.garrisoned("Alice", 5, 1));
	CHECK_FALSE(g.garrisoned("Alice", 5, 2));
	// any other op is false (RW 0x7E8258: `jne` to the next player)
	CHECK_FALSE(g.garrisoned("Alice", 6, 2));
	CHECK_FALSE(g.garrisoned("Alice", -1, 2));
	// Bob: 1, his own count (the count restarts per player, RW 0x7E81AE)
	CHECK(g.garrisoned("Bob", 2, 1));
	CHECK_FALSE(g.garrisoned("Bob", 2, 2));
	CHECK(g.logic->scriptEngine().stats().unportedConditions.count("SKIRMISH_PLAYER_HAS_COMPARISON_GARRISONED") == 0);
}

TEST_CASE("SMALLCOND garrisoned: a mask of players answers for the first player that passes; an unknown player is an empty mask: false")
{
	GarrisonWorld g;
	g.tower('A', 500, 300, { g.unit("Archer", 'A', 520, 300) });
	g.tower('A', 700, 300, { g.unit("Archer", 'A', 720, 300) });
	g.tower('B', 300, 900, { g.unit("Archer", 'B', 320, 900) });
	// "<All Players>": Alice has 2, Bob 1, nobody 3
	CHECK(g.garrisoned("<All Players>", 2, 2));
	CHECK(g.garrisoned("<All Players>", 2, 1));
	CHECK_FALSE(g.garrisoned("<All Players>", 2, 3));
	CHECK_FALSE(g.garrisoned("<All Players>", 4, 2));
	// no such player: the mask is empty (RW 0x7E8184 `je` false), even for an op that a count of 0 would pass
	CHECK_FALSE(g.garrisoned("Nobody", 5, 7));
	CHECK_FALSE(g.garrisoned("Nobody", 1, 0));
}

TEST_CASE("SMALLCOND garrisoned: no alive test (a dead tower with occupants counts), a contain that is not garrisonable never counts, leaving uncounts")
{
	GarrisonWorld g;
	Object *archer = g.unit("Archer", 'A', 520, 300);
	Object *t = g.tower('A', 500, 300, { archer });
	CHECK(g.garrisoned("Alice", 2, 1));
	// the member walk has no alive or status test (RW 0x7E81E9 .. 0x7E8211)
	t->friend_setEffectivelyDead(true);
	CHECK(g.garrisoned("Alice", 2, 1));
	t->friend_setEffectivelyDead(false);
	// a horde holds its members but its contain is not garrisonable (contain vslot 0x10 false): not counted
	Object *horde = g.unit("SwordHorde", 'A', 300, 600);
	REQUIRE(horde->getContain());
	REQUIRE(horde->getContain()->getContainCount() > 0); // tolerance: a precondition (the horde holds members), not the value tested
	REQUIRE_FALSE(horde->getContain()->isGarrisonable());
	CHECK(g.garrisoned("Alice", 2, 1));
	// the occupant leaves: the count (vslot 0x114(0), the contained count) is 0 again
	t->getContain()->removeFromContain(archer);
	REQUIRE(t->getContain()->getContainCount() == 0);
	CHECK(g.garrisoned("Alice", 2, 0));
	CHECK_FALSE(g.garrisoned("Alice", 4, 0));
}

// ================================================================================================================================================
// HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS
// ================================================================================================================================================

TEST_CASE("SMALLCOND eva window: ceil(5 * seconds) frames under PC24, compared unsigned (RW 0x7E601C .. 0x7E6076)")
{
	const std::uint32_t now = 1000;
	// 1.5 s: 7.5 -> 8 frames
	CHECK(ScriptConditions::evaPlayedWithin(now, now, 1.5f));
	CHECK(ScriptConditions::evaPlayedWithin(now - 8, now, 1.5f));
	CHECK_FALSE(ScriptConditions::evaPlayedWithin(now - 9, now, 1.5f));
	// 0 s: only the frame of the play
	CHECK(ScriptConditions::evaPlayedWithin(now, now, 0.0f));
	CHECK_FALSE(ScriptConditions::evaPlayedWithin(now - 1, now, 0.0f));
	// 0.2f is 0.200000003; 5 times it is 1.0000000149 in a double (ceil 2) but 1.0 in the PC24 register (ceil 1)
	CHECK(ScriptConditions::evaPlayedWithin(now - 1, now, 0.2f));
	CHECK_FALSE(ScriptConditions::evaPlayedWithin(now - 2, now, 0.2f));
	// 2 s: exactly 10 frames
	CHECK(ScriptConditions::evaPlayedWithin(now - 10, now, 2.0f));
	CHECK_FALSE(ScriptConditions::evaPlayedWithin(now - 11, now, 2.0f));
	// unsigned: a play "after" now is a huge distance (false); a negative window is a huge window (true)
	CHECK_FALSE(ScriptConditions::evaPlayedWithin(now + 1, now, 1.5f));
	CHECK(ScriptConditions::evaPlayedWithin(0, now, -1.0f));
	// out of the int32 range: fistp's integer indefinite 0x80000000, also huge as unsigned
	CHECK(ScriptConditions::evaPlayedWithin(0, 0x7FFFFFFFu, 1.0e9f));
	CHECK_FALSE(ScriptConditions::evaPlayedWithin(0, 0x80000001u, 1.0e9f));
}

TEST_CASE("SMALLCOND eva record: only a play writes the logic frame (RW 0x5DCF17); unknown, waiting and blocked events have none (RW 0x5DCD4F)")
{
	EvaWorld r;
	std::uint32_t frame = 77;
	// -1 (an unknown name) and an index past the list: false, the frame zeroed (RW 0x5DCD53)
	CHECK_FALSE(r.eva->lastPlayedFrame(-1, &frame));
	CHECK(frame == 0);
	frame = 77;
	CHECK_FALSE(r.eva->lastPlayedFrame(100000, &frame));
	CHECK(frame == 0);
	const int horn = r.index("Horn"), slow = r.index("Slow"), ring = r.index("Ring"), heroDie = r.index("HeroDie");
	REQUIRE(horn >= 0); // tolerance: a precondition (the event exists; -1 is unknown), the index itself is not tested
	REQUIRE(slow >= 0); // tolerance: as above
	CHECK_FALSE(r.eva->lastPlayedFrame(horn, &frame));
	const std::uint64_t v0 = r.eva->playedVersion();
	// Horn plays at once at logic frame 40 (it has no side sound: the record is written before the sound is looked up, RW 0x5DD748)
	r.eva->setLogicFrame(40);
	REQUIRE(r.eva->reportEventByName("Horn", nullptr, r.t));
	r.run(20.0);
	CHECK(r.eva->counters().noSideSound == 1);
	CHECK(r.eva->lastPlayedFrame(horn, &frame));
	CHECK(frame == 40);
	CHECK(r.eva->playedVersion() != v0);
	// Slow waits 600 ms in the queue: reported is not played
	r.eva->setLogicFrame(41);
	REQUIRE(r.eva->reportEventByName("Slow", nullptr, r.t));
	r.run(300.0);
	CHECK_FALSE(r.eva->lastPlayedFrame(slow, &frame));
	r.eva->setLogicFrame(45);
	r.run(400.0);
	CHECK(r.eva->lastPlayedFrame(slow, &frame));
	CHECK(frame == 45);
	// Horn again (past its 100 ms): the newer frame
	r.eva->setLogicFrame(50);
	REQUIRE(r.eva->reportEventByName("Horn", nullptr, r.t));
	r.run(20.0);
	CHECK(r.eva->lastPlayedFrame(horn, &frame));
	CHECK(frame == 50);
	// HeroDie blocks Ring (RW 0x5DCC2E resets Ring's timers only): Ring has no played record, though playedRecently counts it as played
	r.eva->setLogicFrame(60);
	REQUIRE(r.eva->reportEventByName("Ring", nullptr, r.t));
	REQUIRE(r.eva->reportEventByName("HeroDie", nullptr, r.t));
	r.run(20.0);
	CHECK(r.eva->lastPlayedFrame(heroDie, &frame));
	CHECK(frame == 60);
	CHECK(r.eva->counters().droppedBlocked == 1);
	CHECK_FALSE(r.eva->lastPlayedFrame(ring, &frame));
	CHECK(r.eva->playedRecently(ring, 5000.0, r.t));
	// the copy the live game publishes: the played events by name
	std::map<std::string, std::uint32_t> all;
	r.eva->playedFrames(all);
	CHECK(all == std::map<std::string, std::uint32_t>{ { "Horn", 50u }, { "Slow", 45u }, { "HeroDie", 60u } });
	// reset (a new game) forgets every play
	const std::uint64_t v1 = r.eva->playedVersion();
	r.eva->reset();
	CHECK_FALSE(r.eva->lastPlayedFrame(horn, &frame));
	CHECK(frame == 0);
	r.eva->playedFrames(all);
	CHECK(all.empty());
	CHECK(r.eva->playedVersion() != v1);
}

TEST_CASE("SMALLCOND eva condition: the host's record against the window at the logic frame; unknown event, no host and multiplayer false")
{
	using namespace scripttest;
	ScriptGame g;
	g.start();
	SmallHost host;
	g.engine().setHost(&host);
	for (int i = 0; i < 20; ++i)
	{
		g.frame();
	}
	const UnsignedInt now = g.lw.logic->getFrame();
	REQUIRE(now >= 12); // tolerance: a precondition (now - 9 does not wrap), the frame itself is not tested
	auto has = [&](const char *name, float seconds) {
		return evalCond(g.engine(), cond("HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS", { sp(76, name), rp(seconds) }));
	};
	host.played["Horn"] = now - 8;
	CHECK(has("Horn", 1.5f));
	host.played["Horn"] = now - 9;
	CHECK_FALSE(has("Horn", 1.5f));
	host.played["Horn"] = now - 1;
	CHECK(has("Horn", 0.2f));
	host.played["Horn"] = now - 2;
	CHECK_FALSE(has("Horn", 0.2f));
	host.played["Horn"] = now;
	CHECK(has("Horn", 0.0f));
	// an event the Eva does not know or that never played: false (RW 0x7E6049 / 0x7E6060)
	CHECK_FALSE(has("NoSuchEvent", 100.0f));
	// multiplayer: false without asking the host (S-7790)
	for (int mode = 1; mode <= 3; ++mode)
	{
		setMultiplayer(*g.lw.logic, mode);
		const int asked = host.evaAsked;
		CHECK_FALSE(has("Horn", 100.0f));
		CHECK(host.evaAsked == asked);
	}
	setMultiplayer(*g.lw.logic, 0);
	CHECK(has("Horn", 100.0f));
	// no host (a headless game): false
	g.engine().setHost(nullptr);
	CHECK_FALSE(has("Horn", 100.0f));
	CHECK(g.engine().stats().unportedConditions.count("HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS") == 0);
}

TEST_CASE("SMALLCOND eva music scripts: the music map's copy of the condition reads the same record in logic frames (9 frames for 1.5 s), "
		  "never an event another one blocked")
{
	EvaWorld r;
	logictest::LogicWorld f;
	// one script: every frame Horn played within 1.5 s increments "Heard", Ring within 100 s "RingHeard" (ordinals 186, 15)
	auto param = [](const std::string &s, int i = 0, float real = 0.0f) {
		ScriptParameter p;
		p.stringValue = s;
		p.intValue = i;
		p.realValue = real;
		return p;
	};
	auto scriptOf = [&](const std::string &name, const std::string &event, float seconds, const std::string &counter) {
		ScriptItem it;
		it.script = std::make_unique<Script>();
		it.script->name = name;
		it.script->isActive = true;
		it.script->easy = it.script->normal = it.script->hard = true;
		ScriptCondition c;
		c.type = 186;
		c.params = { param(event), param("", 0, seconds) };
		OrCondition orc;
		orc.conditions.push_back(c);
		it.script->orConditions.push_back(std::move(orc));
		ScriptActionRec a;
		a.type = 15;
		a.params = { param("", 1), param(counter) };
		it.script->actions.push_back(a);
		return it;
	};
	PlayerScriptsList psl;
	psl.lists.resize(1);
	psl.lists[0].items.push_back(scriptOf("HornHeard", "Horn", 1.5f, "Heard"));
	psl.lists[0].items.push_back(scriptOf("RingHeard", "Ring", 100.0f, "RingHeard"));
	MusicScripts m(*r.audio, *f.logic, f.players, r.eva.get());
	m.loadScripts(psl);
	REQUIRE(m.scriptCount() == 2);
	// a logic frame: the live game sets the Eva's logic frame (LiveGameAudio::update), the Eva updates, the music scripts run
	auto frame = [&] {
		f.logic->runLogicFrame();
		r.eva->setLogicFrame(f.logic->getFrame());
		r.run(200.0);
		m.update(f.logic->getFrame());
	};
	for (int i = 0; i < 3; ++i)
	{
		frame();
	}
	CHECK(m.counter("Heard") == 0);
	REQUIRE(r.eva->reportEventByName("Horn", nullptr, r.t));
	REQUIRE(r.eva->reportEventByName("Ring", nullptr, r.t));
	REQUIRE(r.eva->reportEventByName("HeroDie", nullptr, r.t));
	for (int i = 0; i < 20; ++i)
	{
		frame();
	}
	// played at frame F: true at F .. F + 8
	CHECK(m.counter("Heard") == 9);
	// Ring was blocked by HeroDie: never played
	CHECK(m.counter("RingHeard") == 0);
}

// ================================================================================================================================================
// PLAYER_ISSUED_FORMATION_ORDER
// ================================================================================================================================================

TEST_CASE("SMALLCOND formation flag: set when the chord sends MSG_DO_MOVETO_FORMATION (RW 0x69E6EC), not by a failed chord; it stays set")
{
	{
		FormationRig r;
		CHECK_FALSE(r.ui.formationOrderIssued());
		CHECK(r.send(mouse(CMSG_RAW_MOUSE_LEFT_BUTTON_DOWN, 200, 200, 1000)).empty());
		CHECK(r.send(mouse(CMSG_RAW_MOUSE_RIGHT_BUTTON_DOWN, 204, 204, 1020)).empty());
		REQUIRE(r.ui.formationActive);
		CHECK_FALSE(r.ui.formationOrderIssued()); // dragging is not issuing
		const auto out = r.send(mouse(CMSG_RAW_MOUSE_LEFT_BUTTON_UP, 204, 204, 1040));
		REQUIRE(out.size() == 1);
		CHECK(out[0].type() == MSG_DO_MOVETO_FORMATION);
		CHECK(r.ui.formationOrderIssued());
		// nothing clears it during the game (only TheFormationAssistant's reset does, RW 0x83106E)
		r.send(mouse(CMSG_RAW_MOUSE_RIGHT_BUTTON_UP, 204, 204, 1060));
		r.send(mouse(CMSG_RAW_MOUSE_LEFT_BUTTON_DOWN, 600, 600, 3000));
		r.send(mouse(CMSG_RAW_MOUSE_LEFT_BUTTON_UP, 600, 600, 3010));
		CHECK(r.ui.formationOrderIssued());
	}
	{
		// a chord that fails (the second button too late) replays the presses and sends no formation move
		FormationRig r;
		r.send(mouse(CMSG_RAW_MOUSE_LEFT_BUTTON_DOWN, 200, 200, 1000));
		const auto out = r.send(mouse(CMSG_RAW_MOUSE_RIGHT_BUTTON_DOWN, 200, 200, 1500));
		for (const ClientMessage &m : out)
		{
			CHECK(m.type() != MSG_DO_MOVETO_FORMATION);
		}
		CHECK_FALSE(r.ui.formationOrderIssued());
	}
}

TEST_CASE("SMALLCOND formation condition: the host's flag, no parameter (RW 0x7EC620); no host and multiplayer false")
{
	using namespace scripttest;
	ScriptGame g;
	g.start();
	SmallHost host;
	g.engine().setHost(&host);
	const ScriptCondition c = cond("PLAYER_ISSUED_FORMATION_ORDER", {});
	CHECK_FALSE(evalCond(g.engine(), c));
	host.formation = true;
	CHECK(evalCond(g.engine(), c));
	for (int mode = 1; mode <= 3; ++mode)
	{
		setMultiplayer(*g.lw.logic, mode);
		CHECK_FALSE(evalCond(g.engine(), c));
	}
	setMultiplayer(*g.lw.logic, 0);
	CHECK(evalCond(g.engine(), c));
	g.engine().setHost(nullptr);
	CHECK_FALSE(evalCond(g.engine(), c));
	CHECK(g.engine().stats().unportedConditions.count("PLAYER_ISSUED_FORMATION_ORDER") == 0);
}
