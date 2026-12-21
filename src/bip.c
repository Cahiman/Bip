/*
** bip.c — Game rules: stats, actions, passing of time, evolution.
**
** No input/output here: everything is computed from the time passed as a
** parameter. The values (durations, gains, thresholds) are in bip.h.
*/

#include <limits.h>
#include <string.h>
#include "bip.h"

/* ========================================================================== */
/*  Small tools                                                               */
/* ========================================================================== */

/* Raises a stat without going above STAT_MAX */
static void	raise_stat(double *stat, double gain)
{
	*stat += gain;
	if (*stat > STAT_MAX)
		*stat = STAT_MAX;
}

/*
** Lowers a stat without going below the floor.
** A stat already below the floor does not go back up: it stays where it is.
*/
static void	lower_stat(double *stat, double loss, double floor_value)
{
	double	limit;

	limit = floor_value;
	if (*stat < limit)
		limit = *stat;
	*stat -= loss;
	if (*stat < limit)
		*stat = limit;
}

/* "xorshift" pseudo-random generator: simple and repeatable.
** The state must never be 0. */
uint32_t	rng(uint32_t *state)
{
	uint32_t	x;

	x = *state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return (x);
}

/* Starts a reaction (short animation: eating, hearts, refusal…) */
static void	react(t_bip *b, t_reaction reaction, time_t now)
{
	b->reaction = reaction;
	b->reaction_start = now;
}

/* ========================================================================== */
/*  Birth and evolution                                                       */
/* ========================================================================== */

void	bip_new(t_bip *b, time_t now, uint32_t seed)
{
	memset(b, 0, sizeof(*b));
	b->stage = STAGE_EGG;
	b->food = HATCH_FOOD;
	b->happiness = HATCH_HAPPINESS;
	b->energy = HATCH_ENERGY;
	b->last_update = now;
	b->last_commit = now;
	b->seed = seed;
	if (b->seed == 0)
		b->seed = 1;
}

/* The egg opens: baby Bip arrives with fresh stats */
static void	hatch(t_bip *b, time_t now)
{
	b->stage = STAGE_BABY;
	b->hatched_at = now;
	b->food = HATCH_FOOD;
	b->happiness = HATCH_HAPPINESS;
	b->energy = HATCH_ENERGY;
	b->last_commit = now;
	react(b, REACTION_HATCH, now);
}

/* Aging: XP_PER_HOUR for every full hour since hatching, up to "now" */
static long	age_xp(const t_bip *b, time_t now)
{
	if (b->stage == STAGE_EGG || b->hatched_at == 0 || now <= b->hatched_at)
		return (0);
	return ((long)((now - b->hatched_at) / HOUR) * XP_PER_HOUR);
}

/* All the XP at time "now": earned, plus aging */
static long	xp_at(const t_bip *b, time_t now)
{
	return ((long)b->xp + age_xp(b, now));
}

/* The baby becomes an adult as soon as it has XP_ADULT, whether it earned
** it or simply grew older */
static void	check_evolution(t_bip *b, time_t now)
{
	if (b->stage != STAGE_BABY || xp_at(b, now) < XP_ADULT)
		return ;
	b->stage = STAGE_ADULT;
	react(b, REACTION_EVOLUTION, now);
}

/* Adds XP and remembers the gain for the rendering ("+10xp") */
static void	gain_xp(t_bip *b, int xp, time_t now)
{
	if (xp <= 0)
		return ;
	if (b->xp_gained_at == now)
		b->xp_gained += xp;
	else
		b->xp_gained = xp;
	b->xp_gained_at = now;
	b->xp += xp;
	check_evolution(b, now);
}

/* ========================================================================== */
/*  Passing of time                                                           */
/* ========================================================================== */

/* How fast happiness drops at time t (1 = normal) */
static double	happiness_speed(const t_bip *b, time_t t)
{
	double	speed;

	speed = 1.0;
	if (b->poop)
		speed *= POOP_HAPPINESS_FACTOR;
	if (t - b->last_commit >= NO_COMMIT_DELAY)
		speed *= NO_COMMIT_HAPPINESS_FACTOR;
	return (speed);
}

/* Awake: energy drops, Bip falls asleep when it goes below SLEEP_THRESHOLD */
static void	tire(t_bip *b, double seconds, double floor_value)
{
	double	before;

	before = b->energy;
	lower_stat(&b->energy, seconds * STAT_MAX / ENERGY_DURATION, floor_value);
	if (before >= SLEEP_THRESHOLD && b->energy < SLEEP_THRESHOLD)
		b->asleep = 1;
}

/* Asleep: energy comes back, Bip wakes up when it is full */
static void	recover(t_bip *b, double seconds)
{
	double	before;

	before = b->energy;
	raise_stat(&b->energy, seconds * STAT_MAX / SLEEP_DURATION);
	if (before < STAT_MAX && b->energy >= STAT_MAX)
		b->asleep = 0;
}

/* Bip lives through one time step that ends at time t */
static void	live(t_bip *b, time_t t, double seconds, double floor_value)
{
	if (b->stage == STAGE_EGG)
		return ;
	lower_stat(&b->food, seconds * STAT_MAX / FOOD_DURATION, floor_value);
	lower_stat(&b->happiness, seconds * STAT_MAX / HAPPINESS_DURATION
		* happiness_speed(b, t), floor_value);
	if (b->asleep)
		recover(b, seconds);
	else
		tire(b, seconds, floor_value);
	if (b->poop_due != 0 && t >= b->poop_due)
	{
		b->poop = 1;
		b->poop_due = 0;
	}
	check_evolution(b, t);
}

/* Moves a timestamp back (0 means "never" and stays 0) */
static void	shift_back(time_t *timestamp, time_t jump)
{
	if (*timestamp == 0)
		return ;
	*timestamp -= jump;
	if (*timestamp < 1)
		*timestamp = 1;
}

/*
** The Mac's clock went backwards: every timestamp is moved back by the
** same amount, as if that gap had never happened. Ages and running delays
** (pat, commit hour…) stay consistent that way.
*/
static void	ignore_clock_jump(t_bip *b, time_t now)
{
	time_t	jump;

	jump = b->last_update - now;
	shift_back(&b->hatched_at, jump);
	shift_back(&b->last_commit, jump);
	shift_back(&b->commit_hour_start, jump);
	shift_back(&b->last_pat, jump);
	shift_back(&b->poop_due, jump);
	shift_back(&b->reaction_start, jump);
	b->last_update = now;
}

/*
** Makes time pass from last_update to now, in steps of at most
** SIMULATION_STEP seconds: a long gap goes through the same stages as
** real time (falling asleep, waking up, poop, evolution).
*/
void	bip_advance(t_bip *b, time_t now)
{
	time_t	t;
	time_t	step;
	double	floor_value;

	if (now < b->last_update)
	{
		ignore_clock_jump(b, now);
		return ;
	}
	floor_value = 0.0;
	if (now - b->last_update > ABSENCE_MIN)
		floor_value = ABSENCE_FLOOR;
	t = b->last_update;
	while (t < now)
	{
		step = now - t;
		if (step > SIMULATION_STEP)
			step = SIMULATION_STEP;
		t += step;
		live(b, t, (double)step, floor_value);
	}
	b->last_update = now;
}

/* ========================================================================== */
/*  Player actions                                                            */
/* ========================================================================== */

static t_result	refuse(t_bip *b, time_t now)
{
	react(b, REACTION_REFUSE, now);
	return (RES_REFUSED);
}

/* After a meal, a poop may show up a bit later */
static void	schedule_poop(t_bip *b, time_t now)
{
	if (b->poop || b->poop_due != 0)
		return ;
	if (rng(&b->seed) % POOP_CHANCE == 0)
		b->poop_due = now + POOP_DELAY;
}

/* Apple: +25 food. Refused if Bip is already full */
t_result	bip_apple(t_bip *b, time_t now)
{
	bip_advance(b, now);
	if (b->stage == STAGE_EGG || b->asleep)
		return (RES_IGNORED);
	if (b->food > APPLE_MAX_FOOD)
		return (refuse(b, now));
	raise_stat(&b->food, APPLE_GAIN);
	schedule_poop(b, now);
	react(b, REACTION_EAT, now);
	gain_xp(b, XP_ACTION, now);
	return (RES_OK);
}

/* Ball: +15 happiness, -5 energy. Refused if Bip is too tired */
t_result	bip_ball(t_bip *b, time_t now)
{
	bip_advance(b, now);
	if (b->stage == STAGE_EGG || b->asleep)
		return (RES_IGNORED);
	if (b->energy < BALL_MIN_ENERGY)
		return (refuse(b, now));
	raise_stat(&b->happiness, BALL_GAIN);
	lower_stat(&b->energy, BALL_COST, 0.0);
	react(b, REACTION_PLAY, now);
	gain_xp(b, XP_ACTION, now);
	return (RES_OK);
}

/* Lamp: puts Bip to sleep or wakes it up */
t_result	bip_lamp(t_bip *b, time_t now)
{
	bip_advance(b, now);
	if (b->stage == STAGE_EGG)
		return (RES_IGNORED);
	b->asleep = !b->asleep;
	b->reaction = REACTION_NONE;
	return (RES_OK);
}

/* A tap on the egg makes it wobble; on the 5th, it hatches */
static t_result	tap_egg(t_bip *b, time_t now)
{
	b->egg_taps++;
	if (b->egg_taps >= HATCH_TAPS)
		hatch(b, now);
	else
		react(b, REACTION_SHAKE, now);
	return (RES_OK);
}

/* Pat (tap on Bip): +3 happiness, at most once every 10 s */
t_result	bip_pat(t_bip *b, time_t now)
{
	bip_advance(b, now);
	if (b->stage == STAGE_EGG)
		return (tap_egg(b, now));
	if (b->asleep)
		return (RES_IGNORED);
	if (b->last_pat != 0
		&& now - b->last_pat < PAT_DELAY)
		return (RES_IGNORED);
	b->last_pat = now;
	raise_stat(&b->happiness, PAT_GAIN);
	react(b, REACTION_HAPPY, now);
	gain_xp(b, XP_ACTION, now);
	return (RES_OK);
}

/* Tap on the poop: it goes away */
t_result	bip_clean(t_bip *b, time_t now)
{
	bip_advance(b, now);
	if (!b->poop)
		return (RES_IGNORED);
	b->poop = 0;
	if (!b->asleep)
		react(b, REACTION_HAPPY, now);
	return (RES_OK);
}

/*
** Commits: +15 happiness and +10 XP each, at most MAX_COMMITS_PER_HOUR per
** hour. Even above the limit, a commit resets the 48 h delay.
*/
int	bip_commits(t_bip *b, int count, time_t now)
{
	int	rewarded;

	bip_advance(b, now);
	if (count <= 0)
		return (0);
	b->last_commit = now;
	if (b->stage == STAGE_EGG)
		return (0);
	if (now - b->commit_hour_start >= HOUR)
	{
		b->commit_hour_start = now;
		b->hour_commits = 0;
	}
	rewarded = 0;
	while (rewarded < count && b->hour_commits < MAX_COMMITS_PER_HOUR)
	{
		raise_stat(&b->happiness, COMMIT_GAIN);
		b->hour_commits++;
		rewarded++;
	}
	if (rewarded > 0)
		react(b, REACTION_COMMIT, now);
	gain_xp(b, rewarded * XP_COMMIT, now);
	return (rewarded);
}

/* ========================================================================== */
/*  Mood                                                                      */
/* ========================================================================== */

/* Sulks if a stat is too low (except as an egg or asleep) */
int	bip_sulks(const t_bip *b)
{
	if (b->stage == STAGE_EGG || b->asleep)
		return (0);
	return (b->food < SULK_THRESHOLD || b->happiness < SULK_THRESHOLD
		|| b->energy < SULK_THRESHOLD);
}

/* Needs something: poop or a low stat (energy: only when awake) */
int	bip_needs_care(const t_bip *b)
{
	if (b->stage == STAGE_EGG)
		return (0);
	if (b->poop || b->food < NEED_THRESHOLD || b->happiness < NEED_THRESHOLD)
		return (1);
	return (!b->asleep && b->energy < NEED_THRESHOLD);
}

/* Reaction being played, or REACTION_NONE once it is over */
t_reaction	bip_reaction(const t_bip *b, time_t now)
{
	if (now < b->reaction_start
		|| now - b->reaction_start >= REACTION_DURATION)
		return (REACTION_NONE);
	return ((t_reaction)b->reaction);
}

int	bip_xp(const t_bip *b)
{
	long	xp;

	xp = xp_at(b, b->last_update);
	if (xp > INT_MAX)
		return (INT_MAX);
	return ((int)xp);
}

/* XP it takes to go from level n to level n + 1: a bit more every time */
static long	level_cost(int level)
{
	return (XP_PER_LEVEL + (long)XP_LEVEL_STEP * (level - 1));
}

/* Level of an adult with that much XP; *start: the XP where it began */
static int	adult_level(long xp, long *start)
{
	int	level;

	level = 1;
	*start = XP_ADULT;
	while (level < MAX_LEVEL && xp >= *start + level_cost(level))
	{
		*start += level_cost(level);
		level++;
	}
	return (level);
}

int	bip_level(const t_bip *b)
{
	long	start;

	if (b->stage != STAGE_ADULT)
		return (0);
	return (adult_level(xp_at(b, b->last_update), &start));
}

int	bip_progress(const t_bip *b)
{
	long	xp;
	long	start;
	long	progress;
	int		level;

	xp = xp_at(b, b->last_update);
	if (b->stage == STAGE_EGG || xp <= 0)
		return (0);
	if (b->stage == STAGE_BABY)
		return (xp >= XP_ADULT ? 100 : (int)(xp * 100 / XP_ADULT));
	level = adult_level(xp, &start);
	if (xp <= start)
		return (0);
	progress = (xp - start) * 100 / level_cost(level);
	return (progress > 100 ? 100 : (int)progress);
}

int	bip_xp_recent(const t_bip *b, time_t now)
{
	if (now < b->xp_gained_at
		|| now - b->xp_gained_at >= REACTION_DURATION)
		return (0);
	return (b->xp_gained);
}
