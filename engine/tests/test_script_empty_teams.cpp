// OpenBFME unit tests: TeamPrototype::updateState (RW 0x7A676D, BFME2 0x7A34AC the same) deletes a team once its last member is gone. GPL-3.0.
//
// Expected values follow the RotWK functions cited at each check, never the engine's own output: an active instance (Team + 0x5D) without a member goes
// (RW 0x7A67B1 .. 0x7A67D9) unless its prototype is a singleton (+ 0x18 bit 0) or it is its owner's default team; the relationship overrides other teams and
// the players hold for it go first (RW 0x7A6309), its sequential scripts with it (~Team -> RW 0x604CD9).

#include "doctest.h"
#include "LogicTestUtil.h"
#include "ScriptTestUtil.h"

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/XferLoad.h"
#include "Common/XferSave.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/ScriptEngine/ScriptConditions.h"
#include "GameLogic/ScriptEngine/ScriptEngine.h"

#include <string>
#include <vector>

using namespace scripttest;

namespace
{
void destroy(ScriptGame &g, Object *o)
{
	g.lw.logic->destroyObject(o);
	g.frame();
	g.frame();
}

std::vector<TeamID> ids(const TeamPrototype &proto)
{
	std::vector<TeamID> out;
	for (const Team *t : proto.teams())
	{
		out.push_back(t->getID());
	}
	return out;
}

struct RaidGame : ScriptGame
{
	TeamFactory &teams = lw.players.teams();
	Player *alice = lw.players.findPlayerWithName("Alice");
	Player *bob = lw.players.findPlayerWithName("Bob");
	TeamPrototype *raid = teams.initTeam("Raid", bob, false);
	RaidGame()
	{
		REQUIRE(lw.w.load("Object Raider\n  KindOf = SELECTABLE\nEnd\n", INI_LOAD_OVERWRITE, "units.ini").empty());
		start();
	}
	Object *raider(Team *&team)
	{
		team = teams.createTeam(raid, true);
		return lw.make("Raider", team);
	}
};
} // namespace

TEST_CASE("empty teams (RW 0x7A676D): an active team goes with its last member, with the overrides and sequential scripts that name it; its prototype counts "
		  "one less and the name answers the newest one left")
{
	RaidGame g;
	Team *first = nullptr, *second = nullptr;
	Object *a = g.raider(first), *b = g.raider(second);
	const TeamID firstId = first->getID(), secondId = second->getID();
	g.frame();
	REQUIRE(ids(*g.raid) == std::vector<TeamID>{ firstId, secondId });
	Team *home = g.alice->getDefaultTeam();
	home->setTeamRelationship(second, ALLIES);
	g.alice->setTeamRelationship(second, ALLIES);
	ScriptEngine::SequentialScript r;
	r.team = secondId;
	r.framesToWait = 1000;
	static const Script none;
	r.script = &none;
	g.engine().appendSequentialScript(r);
	CHECK(ScriptConditions::team(g.engine(), "Bob/Raid") == second); // RW 0x75A1F1: the list head, the newest

	destroy(g, b);
	CHECK(ids(*g.raid) == std::vector<TeamID>{ firstId });
	CHECK(g.raid->countTeamInstances() == 1);
	CHECK(g.teams.findTeamByID(secondId) == nullptr);
	CHECK(ScriptConditions::team(g.engine(), "Bob/Raid") == first);
	CHECK_FALSE(home->hasRelationshipOverrides());
	CHECK_FALSE(g.alice->hasTeamRelationships());
	CHECK(g.engine().sequentialScripts().empty());

	destroy(g, a);
	CHECK(g.raid->teams().empty());
	CHECK(ScriptConditions::team(g.engine(), "Bob/Raid") == nullptr); // RW 0x75A1FB: no create flag, no team
	Team *third = g.teams.createTeam(g.raid, true);
	CHECK(third->getID() == secondId + 1); // an id is issued once
}

TEST_CASE("empty teams (RW 0x7A676D): a team still being made (+ 0x5D clear), a singleton's and a player's default team stay without a member")
{
	RaidGame g;
	Team *making = g.teams.createTeam(g.raid, false);
	TeamPrototype *guards = g.teams.initTeam("Guards", g.bob, true);
	guards->getFirstTeam()->setActive();
	Team *home = g.bob->getDefaultTeam();
	home->setActive();
	REQUIRE(home->getFirstMember() == nullptr);
	g.frame();
	g.frame();
	CHECK(ids(*g.raid) == std::vector<TeamID>{ making->getID() });
	CHECK(guards->countTeamInstances() == 1);
	CHECK(g.bob->getDefaultTeam() == home);
	CHECK(g.teams.findTeamByID(home->getID()) == home);
	making->setActive();
	g.frame();
	CHECK(g.raid->teams().empty());
}

TEST_CASE("empty teams: a snapshot taken before a team went loads into the game that lost it, and one taken after into the game that still has it")
{
	const auto build = [](RaidGame &g, Team *(&t)[3]) {
		for (Team *&team : t)
		{
			team = g.teams.createTeam(g.raid, false);
		}
		t[1]->setState("Middle");
	};
	const auto empty = [](ObjectID) -> Object * { return nullptr; };
	RaidGame full, lost;
	Team *ft[3], *lt[3];
	build(full, ft);
	build(lost, lt);
	const std::vector<TeamID> all = ids(*full.raid);
	lost.teams.deleteTeam(lt[1]);
	const std::vector<TeamID> two = ids(*lost.raid);
	REQUIRE(two == std::vector<TeamID>{ all[0], all[2] });
	XferSave before, after;
	full.teams.xfer(before);
	lost.teams.xfer(after);

	XferLoad older(before.data());
	lost.teams.xfer(older);
	lost.teams.loadPostProcess(empty);
	CHECK(ids(*lost.raid) == all);
	CHECK(lost.teams.findTeamByID(all[1])->getState() == "Middle");
	XferSave again;
	lost.teams.xfer(again);
	CHECK(again.data() == before.data()); // the same order too

	XferLoad newer(after.data());
	full.teams.xfer(newer);
	// until the post-process the team is there, but a save (the Objects block's copy of the core blocks) leaves it out
	CHECK(full.raid->countTeamInstances() == 3);
	XferSave pending;
	full.teams.xfer(pending);
	CHECK(pending.data() == after.data());
	full.teams.loadPostProcess(empty);
	CHECK(ids(*full.raid) == two);
}

TEST_CASE("empty teams: a team the snapshot lacks is not found while the load is pending, so a snapshot that still names it is refused")
{
	RaidGame g;
	Team *teams[3];
	for (Team *&team : teams)
	{
		team = g.teams.createTeam(g.raid, false);
	}
	const TeamID middle = teams[1]->getID();
	XferSave lacking; // the same game without its middle team
	{
		RaidGame other;
		Team *t[3];
		for (Team *&team : t)
		{
			team = other.teams.createTeam(other.raid, false);
		}
		REQUIRE(t[1]->getID() == middle);
		other.teams.deleteTeam(t[1]);
		other.teams.xfer(lacking);
	}
	const auto find = [&g](ObjectID id) { return g.lw.logic->findObjectByID(id); };

	SUBCASE("a player's default team")
	{
		Team *home = g.bob->getDefaultTeam();
		g.bob->setDefaultTeam(teams[1]);
		XferSave players;
		g.lw.players.xfer(players);
		g.bob->setDefaultTeam(home);
		XferLoad loadTeams(lacking.data());
		g.teams.xfer(loadTeams);
		CHECK(g.teams.findTeamByID(middle) == nullptr);
		CHECK(g.teams.findTeamByID(teams[0]->getID()) == teams[0]);
		CHECK(g.teams.findTeamByID(teams[2]->getID()) == teams[2]);
		XferLoad loadPlayers(players.data());
		CHECK_THROWS_WITH(g.lw.players.xfer(loadPlayers), doctest::Contains(("its default team " + std::to_string(middle) + " does not exist").c_str()));
	}
	SUBCASE("an object's team")
	{
		Object *o = g.lw.make("Raider", teams[1]);
		XferLoad loadTeams(lacking.data());
		g.teams.xfer(loadTeams);
		CHECK_THROWS_WITH(g.teams.loadPostProcess(find), doctest::Contains("which the snapshot lacks, still has a member"));
		CHECK(o->getTeam() == teams[1]); // refused before any list was touched
		CHECK(teams[1]->getFirstMember() == o);
	}
}
