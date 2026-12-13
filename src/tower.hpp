/*-------------------------------------------------------------------------------

	BARONY
	File: Tower.hpp
	Desc: Computes a scalar "power" value from a player's stats/proficiencies,
	      and derives a per-floor difficulty multiplier from it, loosely
	      calibrated against average floor-1 monster power. Used to scale
	      monster stats/spawns on procedurally generated (e.g. infinite)
	      dungeon floors proportional to player strength, with a slight
	      compounding increase per floor.

	Copyright 2013-2016 (c) Turning Wheel LLC, all rights reserved.
	See LICENSE for details.

-------------------------------------------------------------------------------*/

#pragma once

#include "main.hpp"
#include "stat.hpp"

#include <vector>

namespace Tower
{
	// ---------------------------------------------------------------------
	// Tuning constants
	// ---------------------------------------------------------------------
	// These are runtime-mutable (not constexpr) so they can be tuned live
	// from the stat editor / ImGui debug menu without recompiling. Defined
	// in tower.cpp.

	// Divisor that normalizes a fresh level-1 character's power to ~1.0.
	// Calibrated against REAL logged FLOOR_START data (not guessed class
	// stat blocks): a level-1 character with profBest=61/profSecond=60
	// logged power=11.60. Revisit as more starting classes are sampled.
	extern real_t DIFFICULTY_BASELINE;

	// Converts a proficiency rank (0-100) into an equivalent number of
	// attribute points. Proficiency ranks step in units of 20, so 0.05
	// means one full rank (20) is worth one attribute point.
	extern real_t PROF_TO_STAT;

	// Weight applied to character level in the power formula.
	extern real_t LEVEL_WEIGHT;

	// Weight applied to MAXHP in the power formula.
	extern real_t MAXHP_WEIGHT;

	// Exponent applied to (power / baseline) before the depth multiplier.
	// Values below 1.0 mean a player who out-levels their floor gains
	// ground on the difficulty curve rather than being neutralized by it.
	extern real_t POWER_EXPONENT;

	// Per-floor compounding multiplier (default 1.001, from simulator
	// testing against the skeleton). This is the ONE multiplier every
	// monster receives regardless of tier: monsters already at party level
	// get nothing else (see "Monster-relative scaling" below), so this is
	// what makes them creep up deep in a run. It is also folded into
	// getDifficulty(), so raising it raises skeleton-tier scaling too.
	//
	// Historical note: this used to be tuned high (1.03) to absorb slack from
	// getPower()'s equipment term being gameable (unequip before floor load,
	// re-equip after). Re-check against playtest logs if gear gaming shows up.
	extern real_t DEPTH_EXPONENT;

	// Weighting of best / second-best / remaining proficiencies when
	// collapsing NUMPROFICIENCIES ranks into a single score. Main weapon
	// skill dominates, backup skill matters, breadth is a small bonus.
	extern real_t PROF_WEIGHT_BEST;
	extern real_t PROF_WEIGHT_SECOND;
	extern real_t PROF_WEIGHT_REST;

	// When aggregating a multiplayer party's power, how much to bias
	// toward the strongest member vs. the party mean (0 = pure mean,
	// 1 = pure best-player).
	extern real_t PARTY_CARRY_BIAS;

	// Additional difficulty added per extra player beyond the first,
	// as a fraction of party power (e.g. 0.10 = +10% per extra player).
	extern real_t PARTY_SIZE_SCALING;

	// Floor below which getDifficulty() will not drop, regardless of
	// how weak the party is relative to baseline.
	extern real_t MIN_DIFFICULTY;

	// Master switch: when true, scaleStatsForDifficulty() is a no-op and
	// monsters keep their authored stat_shared.cpp stats untouched.
	// Exposed as its own toggle in the cheat menu, separate from the
	// tuning-constant panel, so you can A/B "is this a scaling problem or
	// a base-stat problem" without having to zero out every constant.
	extern bool DISABLE_MONSTER_SCALING;

	// ---------------------------------------------------------------------
	// Monster-relative scaling
	// ---------------------------------------------------------------------
	// getDifficulty() answers "how far has this party outgrown the floor-1
	// skeleton?" -- which is exactly the right multiplier for a skeleton,
	// and exactly the wrong one for a demon or cockatrice, which are
	// authored to already sit at endgame power. Applying that multiplier to
	// every monster is what made late-game monsters unbeatable.
	//
	// So each monster's authored stat block is measured with the same
	// power formula as the players (minus equipment; see getMonsterPower),
	// expressed as a "tier" relative to the skeleton, and the party
	// difficulty is divided by that tier:
	//
	//   scale = max( DEPTH_EXPONENT^floor,
	//                getDifficulty() / tier^MONSTER_TIER_EXPONENT )
	//
	// A skeleton (tier 1.0) gets exactly getDifficulty(), as before. A
	// monster whose tier already exceeds the party's growth gets only the
	// depth multiplier. Everything in between is caught up to the party
	// rather than blown past it.

	// How strongly a monster's tier discounts the catch-up multiplier.
	//   0.0 = tier ignored (old behavior: every monster gets the full
	//         getDifficulty() multiplier)
	//   1.0 = fully monster-relative (all sub-par monsters are scaled to
	//         the same target power; anything above target is untouched
	//         apart from depth)
	// Between the two, stronger monsters keep more of their authored edge
	// over weaker ones.
	extern real_t MONSTER_TIER_EXPONENT;

	// Lowest tier a monster can be treated as. 1.0 = the skeleton, so
	// nothing weaker than the skeleton is ever scaled harder than the
	// skeleton is. Lower it to let rats/gyrobots catch up harder.
	extern real_t MIN_MONSTER_TIER;

	// Power of the reference monster (tier 1.0). 0 = auto: measure the
	// authored skeleton with the current weights (recomputed automatically
	// if LEVEL_WEIGHT / MAXHP_WEIGHT / PROF_* change). Set a positive
	// value to pin it manually.
	extern real_t MONSTER_REFERENCE_POWER;

	// ---------------------------------------------------------------------
	// Scaling constants
	// ---------------------------------------------------------------------
	// Numbers that control how much stronger a monster can get

	extern real_t HP_EXPONENT;
	extern real_t DEX_CON_EXPONENT;
	extern real_t PROF_SCALE_EXPONENT;

	// ---------------------------------------------------------------------
	// NOTE ON GEAR:
	// getPower() now includes a live-measured equipment term (AC and
	// equipped weapon attack), rather than being fully gear-blind. This
	// can still be gamed by unequipping before a floor loads and
	// re-equipping after; DEPTH_EXPONENT was originally tuned to assume
	// gear-blind power and absorb expected gear scaling implicitly, so it
	// may now be double-counting gear now that this term exists. Re-check
	// DEPTH_EXPONENT against playtest data once the equipment term has
	// been logged across a range of floors and characters.
	// ---------------------------------------------------------------------

	// Computes a scalar "power" score for a single character's stat block.
	// Combines level, average attributes, a rank-weighted proficiency
	// score, equipped AC/weapon attack, and max HP. See gear note above.
	real_t getPower(Stat* stats);

	// Computes the current difficulty multiplier for the given dungeon
	// floor, based on the power of all connected players (party-aware:
	// biases toward the strongest player and scales up with party size).
	// Result is clamped to a minimum of MIN_DIFFICULTY.
	real_t getDifficulty(int floor);

	// Computes a scalar power score for a MONSTER's stat block: the same
	// level / attribute / proficiency / max-HP terms as getPower(), using
	// the same weights, but deliberately WITHOUT the equipment term.
	// Monster gear is random loot rolled per spawn and isn't visible to the
	// simulator, and a tier that shifted with a lucky weapon drop would make
	// scaling non-deterministic per monster type.
	//
	// Call it on the stat block BEFORE scaling: it reads the authored
	// (or editor-customized) values, which is the point.
	real_t getMonsterPower(Stat* stats);

	// Power of the reference monster (the authored skeleton) that defines
	// tier 1.0. Honors MONSTER_REFERENCE_POWER if set, otherwise measured
	// live from the skeleton's default stat block.
	real_t getMonsterReferencePower();

	// Monster power expressed relative to the reference skeleton, clamped
	// to at least MIN_MONSTER_TIER. Skeleton = 1.0; larger = authored for
	// later in the game.
	real_t getMonsterTier(Stat* stats);

	// The multiplier actually applied to this monster:
	//   max( DEPTH_EXPONENT^floor, difficulty / tier^MONSTER_TIER_EXPONENT )
	// `difficulty` is the party difficulty from getDifficulty(floor) (or a
	// simulated equivalent). Always >= 1.0. Pure function of the stat block,
	// so the simulator can call it without spawning anything.
	real_t getMonsterScale(Stat* stats, real_t difficulty, int floor);

	// Logs a per-player power/difficulty snapshot via printlog(), one line
	// per connected player. Call at the moment a player dies, before
	// respawn/ghost logic resets anything (trigger = "DEATH").
	// Output is prefixed "[DIFFICULTY]" and is grep-able for offline
	// playtest analysis.
	void logPlayerPowerSnapshot(const char* trigger);

	// ---------------------------------------------------------------------
	// Per-floor playtest accumulators
	// ---------------------------------------------------------------------
	// These track outcome data across the lifetime of a single floor, so it
	// can be logged alongside player power at floor end. This is what lets
	// power be correlated against actual difficulty outcomes (not just
	// player progression) when tuning DEPTH_EXPONENT.

	// Per-player kill counter for the current floor. Incremented via
	// notifyMonsterKilled(), hooked into spawnPlayerXP() (actplayer.cpp),
	// which fires once per kill that grants XP to a specific player.
	extern int floorMonstersKilled[MAXPLAYERS];

	// Game tick count recorded when the current floor was entered. Used to
	// compute timeOnFloorSec at onFloorEnd().
	extern Uint32 floorStartTicks;

	// Call once, immediately after a new floor finishes loading (right
	// after loadedNextLevel = true;). Logs FLOOR_START (player power/
	// difficulty snapshot per player) and resets all per-floor
	// accumulators for the floor being entered.
	void onFloorStart();

	// Call once, immediately before the party leaves the current floor
	// (i.e. right before the next onFloorStart() would fire), or on game
	// end. Logs FLOOR_END: timeOnFloorSec, monstersEncountered,
	// monstersKilled (per player), goldFound, itemsFound.
	//
	// monstersEncountered/goldFound/itemsFound are totals for the floor as
	// a whole (not per player); itemValue is per-player since item sell
	// value depends on player-specific appraisal/trading.
	void onFloorEnd(int monstersEncountered, int totalGold, int totalItems,
		const int itemValuePerPlayer[MAXPLAYERS]);

	// Hook this into spawnPlayerXP() (actplayer.cpp), immediately after its
	// existing guard (player valid, xpAmount > 0). Increments
	// floorMonstersKilled[player] for the current floor.
	void notifyMonsterKilled(int player);
	// ---------------------------------------------------------------------
	// Difficulty-based monster stat scaling
	// ---------------------------------------------------------------------
	// Applies difficulty scaling to a freshly-initialized monster's stat
	// block. Call once, immediately after the monster's authored base stats
	// are set (in actmonster.cpp: right after the initXXX() switch).
	//
	// `difficulty` is the party difficulty (getDifficulty(floor)); the
	// multiplier actually applied is per-monster, from getMonsterScale(),
	// which discounts it by the monster's own authored power and floors it
	// at the depth multiplier. `floor` is needed for that depth floor.
	//
	// Not every stat scales the same way or by the same amount (the
	// multiplier below is the per-monster scale, not raw difficulty):
	//   - HP/MAXHP scale close to linearly (scale^0.9): the primary,
	//     safest durability lever.
	//   - STR scales its positive part only (never amplify a negative
	//     STR further negative).
	//   - Proficiencies scale and clamp to the existing 0-100 rank cap,
	//     so they're naturally self-limiting.
	//   - DEX/CON scale gently (sqrt(scale)): these affect
	//     AC/dodge/attack-speed and regen, and scaling them as hard as HP
	//     risks making monsters feel unfair (unhittable/unkillable)
	//     rather than harder.
	//   - INT/PER/CHR are left unscaled: they drive AI/perception/trade
	//     behavior, not raw combat danger.
	//   - LVL is deliberately left unscaled. LVL likely drives XP-on-kill
	//     and possibly loot table selection elsewhere; scaling it with
	//     difficulty (which itself grows from player LVL) would create a
	//     feedback loop (difficulty up -> monster LVL up -> more XP per
	//     kill -> player levels faster -> difficulty up further).
	//   - GOLD is untouched here; reward-parity scaling is an economy
	//     decision, not a difficulty one, and should be opted into
	//     separately if desired.
	void scaleStatsForDifficulty(Stat* stats, real_t difficulty, int floor);

	// Toggle function matching the toggleButton(label, boolRef, &fn)
	// convention already used in the cheat menu (see showCheatMenu's
	// God Mode / No Clip / etc. buttons). Flips DISABLE_MONSTER_SCALING.
	void toggleMonsterScaling();

	// ---------------------------------------------------------------------
	// Playtest curve data (for the ImGui Difficulty Simulator)
	// ---------------------------------------------------------------------
	// A single (floor, power) sample. autoCollected distinguishes samples
	// pushed live by onFloorStart() from ones a user typed into the
	// simulator by hand, so the two can be cleared/rendered independently.
	struct CurvePoint
	{
		int floor;
		float power;
		bool autoCollected;
	};

	// Player power samples collected across a play session. onFloorStart()
	// pushes into this automatically when autoCollectEnabled is true; the
	// simulator UI can also push manual what-if points directly.
	extern std::vector<CurvePoint> playerPowerCurve;

	// When true, onFloorStart() appends a sample to playerPowerCurve for
	// every connected player on every floor transition. Toggle this from
	// the simulator rather than editing it directly, so UI state (e.g. a
	// checkbox) stays in sync.
	extern bool autoCollectEnabled;

	// Clears only autoCollected==true entries from playerPowerCurve,
	// preserving any manually-entered points.
	void clearAutoCollectedCurve();
}
