// OpenBFME unit tests (retail data): the live game's side of PLAYER_ISSUED_FORMATION_ORDER (RW 0x7EC620) and HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS
// (RW 0x7E6017) on the advanced tutorial, the map with the formation condition's one retail use: what LiveGame publishes before each frame request
// (the HUD's flag, TheEva's played record) is what the map script engine reads through its host. The Eva is a synthetic one. GPL-3.0.

#include "doctest.h"

#include "CampaignTestUtil.h"
#include "IniTestUtil.h"
#include "ScriptTestUtil.h"

#include "Common/Audio/AudioAssetCache.h"
#include "Common/Audio/AudioEntryPoints.h"
#include "Common/Audio/AudioIni.h"
#include "Common/Audio/GameAudio.h"
#include "Common/Audio/SimulatedAudioDevice.h"
#include "GameClient/Eva.h"
#include "GameLogic/Economy.h"

#include <memory>
#include <string>

namespace
{
struct FormationView : ScriptLocalView
{
	bool issued = false;
	float cameraScrollDistance() const override { return 0.0f; }
	bool objectivesScreenOpen() const override { return false; }
	bool formationOrderIssued() const override { return issued; }
};

const char kRetailEvaAudio[] =
	"AudioSettings\n  AudioRoot = Data\\Audio\n  SoundsFolder = Sounds\n  MusicFolder = Tracks\n  StreamingFolder = Speech\n  AmbientStreamFolder = AmbientStreams\n  SoundsExtension = wav\n"
	"  SampleCount2D = 4\n  SampleCount3D = 4\n  StreamCount = 3\n  MinSampleVolume = 2%\n  DefaultSoundVolume = 100%\n  DefaultVoiceVolume = 100%\n  DefaultMusicVolume = 100%\n  DefaultAmbientVolume = 100%\n  DefaultMovieVolume = 100%\nEnd\n"
	"AudioEvent DefaultSoundEffect\n  Volume = 100\n  Priority = high\n  Limit = 0\n  MinRange = 160\n  MaxRange = 640\n  PlayPercent = 100\n  Type = ui everyone\n  Type = +DEFAULT\nEnd\n"
	"PredefinedEvaEvent DefaultEvaEvent\n  Priority = 5\n  TimeBetweenEventsMS = 20000\n  ExpirationTimeMS = 1500\nEnd\n"
	"NewEvaEvent SmallCondHorn\n  Priority = 6\n  ExpirationTimeMS = 5000\nEnd\n";

// a synthetic Eva installed as TheEva for the test's lifetime (the previous one, if any, put back)
struct InstalledEva
{
	initest::Fixture fx;
	AudioIniState ini;
	std::unique_ptr<AudioAssetCache> cache;
	std::unique_ptr<SimulatedAudioDevice> device;
	std::unique_ptr<AudioManager> audio;
	std::unique_ptr<Eva> eva;
	Eva *previous = AudioApi::currentEva();
	double t = 0.0;
	InstalledEva()
	{
		fx.mount({ { "data\\audio\\sounds\\unused.wav", std::string() } });
		ini.registerBlocks(fx.env.blocks);
		const std::string err = initest::loadError(fx.env, "smallcond_retail_audio.ini", kRetailEvaAudio);
		REQUIRE_MESSAGE(err.empty(), err);
		cache = std::make_unique<AudioAssetCache>(&fx.fsys, 4u << 20);
		device = std::make_unique<SimulatedAudioDevice>(cache.get());
		audio = std::make_unique<AudioManager>(ini, *cache, *device, RandomAlgorithm::ZH_CarryChain, 5);
		eva = std::make_unique<Eva>(ini, *audio);
		AudioApi::installEva(eva.get());
	}
	~InstalledEva() { AudioApi::installEva(previous); }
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
} // namespace

TEST_CASE("SMALLCOND retail formation and eva: the advanced tutorial's live game publishes the HUD's formation flag and TheEva's played record "
		  "to the map script engine before each frame request")
{
	OPENBFME_REQUIRE_START(s);
	campaigntest::Mission m;
	m.loadTutorial(*s, "map advanced tutorial");
	REQUIRE(m.logic().economy().context().gameMode == EconomyContext::MODE_TUTORIAL);
	REQUIRE(m.engine().host() != nullptr);
	const ScriptCondition formation = scripttest::cond("PLAYER_ISSUED_FORMATION_ORDER", {});
	// no HUD: false
	m.game->setScriptLocalView(nullptr);
	CHECK_FALSE(ScriptConditions::evaluate(m.engine(), formation));
	FormationView view;
	m.game->setScriptLocalView(&view);
	CHECK_FALSE(ScriptConditions::evaluate(m.engine(), formation));
	// the HUD's flag reaches the logic with the next frame request (the publish), not before
	view.issued = true;
	CHECK_FALSE(ScriptConditions::evaluate(m.engine(), formation));
	m.step();
	CHECK(ScriptConditions::evaluate(m.engine(), formation));
	m.game->setScriptLocalView(nullptr);
	CHECK_FALSE(ScriptConditions::evaluate(m.engine(), formation));

	// TheEva: the event plays at the logic frame the live game set (here by hand, as LiveGameAudio::update does)
	InstalledEva e;
	auto heard = [&](float seconds) {
		return ScriptConditions::evaluate(m.engine(), scripttest::cond("HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS",
														  { scripttest::sp(76, "SmallCondHorn"), scripttest::rp(seconds) }));
	};
	m.step();
	CHECK_FALSE(heard(100.0f));
	const UnsignedInt playedAt = m.frame();
	e.eva->setLogicFrame(playedAt);
	REQUIRE(e.eva->reportEventByName("SmallCondHorn", nullptr, e.t));
	e.run(50.0);
	std::uint32_t frame = 0;
	REQUIRE(e.eva->lastPlayedFrame(e.ini.eva.findIndex("SmallCondHorn", false), &frame));
	REQUIRE(frame == playedAt);
	// not published yet
	CHECK_FALSE(heard(100.0f));
	m.game->publishScriptLocalView();
	CHECK(heard(1.5f));
	// 1.5 s is 8 frames: true through playedAt + 8, false after
	for (int i = 0; i < 50 && m.frame() < playedAt + 8; ++i)
	{
		m.step();
	}
	CHECK(m.frame() == playedAt + 8);
	CHECK(heard(1.5f));
	m.step();
	CHECK_FALSE(heard(1.5f));
	CHECK(heard(100.0f));
	// another Eva installed (or none): the copy follows it
	AudioApi::installEva(nullptr);
	m.step();
	CHECK_FALSE(heard(100.0f));
	CHECK(m.engine().stats().unportedConditions.count("PLAYER_ISSUED_FORMATION_ORDER") == 0);
	CHECK(m.engine().stats().unportedConditions.count("HAS_EVA_EVENT_PLAYED_IN_LAST_N_SECONDS") == 0);
}
