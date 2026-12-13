/*-------------------------------------------------------------------------------

	BARONY
	File: Tower.cpp
	Desc: See tower.hpp.

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#include "main.hpp"
#include "game.hpp"
#include "stat.hpp"
#include "entity.hpp"
#include "items.hpp"
#include "prng.hpp"
#include "magic/magic.hpp"
#include "scores.hpp"
#include "monster.hpp"
#include "net.hpp"
#include "player.hpp"
#include "tower.hpp"

#include <algorithm>
#include <cmath>

namespace Tower
{
	real_t DIFFICULTY_BASELINE = 15.0;
	real_t PROF_TO_STAT = 0.05;
	real_t LEVEL_WEIGHT = 2.0;
	real_t MAXHP_WEIGHT = 0.10;
	real_t POWER_EXPONENT = 0.93;
	real_t DEPTH_EXPONENT = 1.001;
	real_t PROF_WEIGHT_BEST   = 0.60;
	real_t PROF_WEIGHT_SECOND = 0.25;
	real_t PROF_WEIGHT_REST   = 0.15;
	real_t PARTY_CARRY_BIAS = 0.25;
	real_t PARTY_SIZE_SCALING = 0.10;
	real_t MIN_DIFFICULTY = 1.0;
	bool DISABLE_MONSTER_SCALING = false;
	real_t MONSTER_TIER_EXPONENT = 1.0;
	real_t MIN_MONSTER_TIER = 1.0;
	real_t MONSTER_REFERENCE_POWER = 0.0; // 0 = auto (measure the authored skeleton)
	real_t HP_EXPONENT = 0.9;
	real_t DEX_CON_EXPONENT = 0.5; // sqrt
	real_t PROF_SCALE_EXPONENT = 0.2;

	std::vector<CurvePoint> playerPowerCurve;
	bool autoCollectEnabled = false;

	int floorMonstersKilled[MAXPLAYERS] = { 0 };
	Uint32 floorStartTicks = 0;

	// The part of "power" that comes purely from a stat block: level,
	// attribute average, rank-weighted proficiencies, and max HP. Shared by
	// players (getPower) and monsters (getMonsterPower) so both are measured
	// on the same scale. Equipment is NOT included here.
	static real_t getStatBlockPower(Stat* s)
	{
		real_t statAvg = (s->STR + s->DEX + s->CON + s->INT + s->PER + s->CHR) / 6.0;

		// Collect all proficiency ranks (getProficiency takes a plain
		// 0..NUMPROFICIENCIES-1 index, per its usage elsewhere in the
		// codebase, e.g. net proficiency sync in actgeneral.cpp).
		int p[NUMPROFICIENCIES];
		for ( int i = 0; i < NUMPROFICIENCIES; ++i )
		{
			p[i] = s->getProficiency(i);
		}
		std::sort(p, p + NUMPROFICIENCIES, std::greater<int>());

		real_t rest = 0.0;
		for ( int i = 2; i < NUMPROFICIENCIES; ++i )
		{
			rest += p[i];
		}
		rest /= static_cast<real_t>(NUMPROFICIENCIES - 2);

		real_t profScore = PROF_WEIGHT_BEST * p[0]
			+ PROF_WEIGHT_SECOND * p[1]
			+ PROF_WEIGHT_REST * rest;

		return LEVEL_WEIGHT * s->LVL + statAvg
			+ PROF_TO_STAT * profScore + MAXHP_WEIGHT * s->MAXHP;
	}

	real_t getPower(Stat* s)
	{
		if ( !s )
		{
			return DIFFICULTY_BASELINE;
		}

		// Equipment term: live-measured AC and equipped weapon attack.
		// Null-guarded since an unarmed character has no s->weapon.
		// See gear note in tower.hpp: this can still be gamed by
		// unequipping before a floor loads, and may double-count against
		// DEPTH_EXPONENT until that constant is re-checked.
		real_t weaponAttack = s->weapon ? s->weapon->weaponGetAttack(s) : 0.0;
		real_t equipmentAvg = (AC(s) + weaponAttack) * 0.5;

		return getStatBlockPower(s) + equipmentAvg;
	}

	real_t getDifficulty(int floor)
	{
		real_t total = 0.0;
		real_t best = 0.0;
		int n = 0;

		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( !client_disconnected[i] && stats[i] )
			{
				real_t p = getPower(stats[i]);
				total += p;
				best = std::max(best, p);
				++n;
			}
		}

		if ( n == 0 )
		{
			return MIN_DIFFICULTY;
		}

		real_t mean = total / n;
		real_t party = mean + PARTY_CARRY_BIAS * (best - mean); // bias toward the carry
		party *= 1.0 + PARTY_SIZE_SCALING * (n - 1);             // more players, more pressure

		real_t d = std::pow(party / DIFFICULTY_BASELINE, POWER_EXPONENT)
			* std::pow(DEPTH_EXPONENT, static_cast<real_t>(floor));

		return std::max(MIN_DIFFICULTY, d);
	}

	real_t getMonsterPower(Stat* s)
	{
		if ( !s )
		{
			return 0.0;
		}
		return getStatBlockPower(s);
	}

	real_t getMonsterReferencePower()
	{
		if ( MONSTER_REFERENCE_POWER > 0.0 )
		{
			return MONSTER_REFERENCE_POWER;
		}

		// Auto mode: measure the authored skeleton with the current
		// weights. The weights are live-tunable from the ImGui menu, so
		// remember which ones the cached value was built with and rebuild
		// only when one of them changes. (Building a Stat per monster
		// spawn would also work, but it's wasteful for a constant.)
		struct Weights
		{
			real_t level, maxhp, prof, best, second, rest;
		};
		static bool cacheValid = false;
		static Weights cachedWeights = { 0, 0, 0, 0, 0, 0 };
		static real_t cachedPower = 0.0;

		const Weights now = {
			LEVEL_WEIGHT, MAXHP_WEIGHT, PROF_TO_STAT,
			PROF_WEIGHT_BEST, PROF_WEIGHT_SECOND, PROF_WEIGHT_REST
		};
		const bool unchanged = cacheValid
			&& cachedWeights.level == now.level
			&& cachedWeights.maxhp == now.maxhp
			&& cachedWeights.prof == now.prof
			&& cachedWeights.best == now.best
			&& cachedWeights.second == now.second
			&& cachedWeights.rest == now.rest;

		if ( !unchanged )
		{
			Stat skeleton(0);
			setDefaultMonsterStats(&skeleton, 1000 + SKELETON);
			cachedPower = getStatBlockPower(&skeleton);
			cachedWeights = now;
			cacheValid = true;
		}

		// Guard against a degenerate weight setup (power <= 0) so tier
		// division below can never blow up; fall back to the player baseline.
		return (cachedPower > 0.0) ? cachedPower : DIFFICULTY_BASELINE;
	}

	real_t getMonsterTier(Stat* s)
	{
		static constexpr real_t TIER_EPSILON = 0.01; // keeps a bad MIN_MONSTER_TIER from dividing by ~0
		const real_t lowest = std::max(MIN_MONSTER_TIER, TIER_EPSILON);
		if ( !s )
		{
			return lowest;
		}
		return std::max(lowest, getMonsterPower(s) / getMonsterReferencePower());
	}

	real_t getMonsterScale(Stat* s, real_t difficulty, int floor)
	{
		// Depth is the one multiplier every monster gets, however strong:
		// a small compounding bump that becomes noticeable deep in the run.
		const real_t depthScale = std::max(static_cast<real_t>(1.0),
			std::pow(DEPTH_EXPONENT, static_cast<real_t>(floor)));
		if ( !s )
		{
			return depthScale;
		}

		// Catch-up: how much of the party's growth this monster still has
		// to make up, given where it was authored. Tier 1 (skeleton) = the
		// full party difficulty; a monster already stronger than the party
		// difficulty drops below the depth floor and gets depth only.
		const real_t tier = getMonsterTier(s);
		real_t catchUp = difficulty / std::pow(tier, MONSTER_TIER_EXPONENT);
		// Bats are stupidly powerful, nerf scalling :)
		if (s->type == BAT_SMALL) {
			catchUp *= 0.25;
		}
		return std::max(depthScale, catchUp);
	}

	void logPlayerPowerSnapshot(const char* trigger)
	{
		// trigger: "DEATH" (or any ad-hoc trigger; FLOOR_START/FLOOR_END
		// have their own dedicated logging in onFloorStart()/onFloorEnd()).
		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( client_disconnected[i] || !stats[i] )
			{
				continue;
			}

			real_t pw = getPower(stats[i]);
			real_t weaponAttack = stats[i]->weapon ? stats[i]->weapon->weaponGetAttack(stats[i]) : 0.0;

			printlog(
				"[DIFFICULTY] event=%s floor=%d player=%d lvl=%d ac=%d weaponattack=%.2f "
				"str=%d dex=%d con=%d int=%d per=%d chr=%d "
				"maxhp=%d power=%.2f partyDifficulty=%.2f",
				trigger,
				currentlevel,
				i,
				stats[i]->LVL,
				AC(stats[i]),
				weaponAttack,
				stats[i]->STR, stats[i]->DEX, stats[i]->CON,
				stats[i]->INT, stats[i]->PER, stats[i]->CHR,
				stats[i]->MAXHP,
				pw,
				getDifficulty(currentlevel)
			);
		}
	}

	void onFloorStart()
	{
		// Reset per-floor accumulators for the floor being entered.
		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			floorMonstersKilled[i] = 0;
		}
		floorStartTicks = ticks;

		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( client_disconnected[i] || !stats[i] )
			{
				continue;
			}

			real_t pw = getPower(stats[i]);
			real_t weaponAttack = stats[i]->weapon ? stats[i]->weapon->weaponGetAttack(stats[i]) : 0.0;

			int p[NUMPROFICIENCIES];
			for ( int k = 0; k < NUMPROFICIENCIES; ++k )
			{
				p[k] = stats[i]->getProficiency(k);
			}
			std::sort(p, p + NUMPROFICIENCIES, std::greater<int>());
			real_t profRest = 0.0;
			for ( int k = 2; k < NUMPROFICIENCIES; ++k )
			{
				profRest += p[k];
			}
			profRest /= static_cast<real_t>(NUMPROFICIENCIES - 2);

			printlog(
				"[DIFFICULTY] event=FLOOR_START floor=%d player=%d "
				"lvl=%d str=%d dex=%d con=%d int=%d per=%d chr=%d maxhp=%d "
				"profBest=%d profSecond=%d profRest=%.2f "
				"ac=%d weaponAttack=%.2f "
				"power=%.2f partyDifficulty=%.2f",
				currentlevel,
				i,
				stats[i]->LVL, stats[i]->STR, stats[i]->DEX, stats[i]->CON,
				stats[i]->INT, stats[i]->PER, stats[i]->CHR, stats[i]->MAXHP,
				p[0], p[1], profRest,
				AC(stats[i]), weaponAttack,
				pw,
				getDifficulty(currentlevel)
			);

			if ( autoCollectEnabled )
			{
				playerPowerCurve.push_back({ currentlevel, static_cast<float>(pw), true });
			}

			// On-screen echo so this can be read live in-game without
			// needing to exit and check the log file. MESSAGE_DEBUG is
			// filtered out of normal play unless debug messages are on;
			// swap to MESSAGE_MISC if it's not showing up for you.
			messagePlayer(i, MESSAGE_DEBUG,
				"[DIFFICULTY] floor=%d power=%.2f difficulty=%.2f (lvl=%d hp=%d profBest=%d)",
				currentlevel, pw, getDifficulty(currentlevel),
				stats[i]->LVL, stats[i]->MAXHP, p[0]
			);
		}
	}

	void onFloorEnd(int monstersEncountered, int totalGold, int totalItems,
		const int itemValuePerPlayer[MAXPLAYERS])
	{
		Uint32 timeOnFloorSec = (ticks - floorStartTicks) / TICKS_PER_SECOND;

		for ( int i = 0; i < MAXPLAYERS; ++i )
		{
			if ( client_disconnected[i] || !stats[i] )
			{
				continue;
			}

			printlog(
				"[DIFFICULTY] event=FLOOR_END floor=%d player=%d "
				"timeOnFloorSec=%u monstersEncountered=%d monstersKilled=%d "
				"goldFound=%d itemsFound=%d itemValue=%d",
				currentlevel,
				i,
				timeOnFloorSec,
				monstersEncountered,
				floorMonstersKilled[i],
				totalGold,
				totalItems,
				itemValuePerPlayer[i]
			);
		}
	}

	void notifyMonsterKilled(int player)
	{
		if ( player < 0 || player >= MAXPLAYERS )
		{
			return;
		}
		++floorMonstersKilled[player];
	}

	void scaleStatsForDifficulty(Stat* stats, real_t difficulty, int floor)
	{
		if ( !stats || DISABLE_MONSTER_SCALING )
		{
			return; // scaling disabled entirely
		}

		// Per-monster multiplier. Must be computed here, before any stat
		// below is touched, so the tier reflects the monster's authored
		// stats rather than its already-scaled ones.
		const real_t scale = getMonsterScale(stats, difficulty, floor);
		if ( scale <= 1.0 )
		{
			return; // nothing to apply
		}


		real_t hpScale = std::pow(scale, HP_EXPONENT);
		real_t softScale = std::pow(scale, DEX_CON_EXPONENT);
		real_t profScale = std::pow(scale, PROF_SCALE_EXPONENT);

		stats->MAXHP = static_cast<Sint32>(stats->MAXHP * hpScale);
		stats->HP = stats->MAXHP; // freshly summoned, so HP == MAXHP post-scale
		stats->OLDHP = stats->HP;

		if ( stats->STR > 0 )
		{
			stats->STR = static_cast<Sint32>(stats->STR * scale);
		}

		stats->DEX = (stats->DEX > 0)
			? static_cast<Sint32>(stats->DEX * softScale)
			: stats->DEX;
		stats->CON = (stats->CON > 0)
			? static_cast<Sint32>(stats->CON * softScale)
			: stats->CON;

		// INT/PER/CHR/LVL/GOLD intentionally left unscaled; see header note.

		for ( int i = 0; i < NUMPROFICIENCIES; ++i )
		{
			int rank = stats->getProficiency(i);
			if ( rank <= 0 )
			{
				continue;
			}
			int scaled = static_cast<int>(rank * profScale);
			scaled = std::min(scaled, 100);
			stats->setProficiency(i, scaled);
		}
	}

	void clearAutoCollectedCurve()
	{
		playerPowerCurve.erase(
			std::remove_if(playerPowerCurve.begin(), playerPowerCurve.end(),
				[](const CurvePoint& p) { return p.autoCollected; }),
			playerPowerCurve.end()
		);
	}

	void toggleMonsterScaling()
	{
		DISABLE_MONSTER_SCALING = !DISABLE_MONSTER_SCALING;
		printlog("[DIFFICULTY] Monster stat scaling %s", DISABLE_MONSTER_SCALING ? "DISABLED" : "ENABLED");
	}
}
