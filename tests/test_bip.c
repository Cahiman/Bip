/*
** test_bip.c — Tests of Bip's engine (make test).
**
** Each test_…() checks one game rule. Time is simulated: chosen times are
** passed to the engine, without ever really waiting.
** Test files are created in tests/tmp_XXXXXX, then deleted.
*/

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "bip.h"
#include "sprites.h"
#include "usage.h"

/* Any starting time (December 2025) */
#define T0			((time_t)1766000000)
#define TOLERANCE	0.05
#define DEC_21		((time_t)1797811200)	/* 2026-12-21 at 0:00 UTC */
#define JUNE_21		((time_t)1782000000)	/* 2026-06-21 at 0:00 UTC */
#define SUN_YELLOW	0xffd54a				/* 'Y' in the palette */
#define MOON_GREY	0xd3dae4				/* 'S' */
#define WHITE		0xffffff				/* 'W': lightning */
#define LIGHTNING_TEST_FRAME	42			/* a frame with a flash */
#define GROUND_ROW	(FB_HEIGHT - 1)

/* ========================================================================== */
/*  Tiny test framework                                                       */
/* ========================================================================== */

static int	g_tests;
static int	g_failures;
static char	g_dir[] = "tests/tmp_XXXXXX";

/* Noon, sun high, weather unknown: the sky of most rendering tests */
static const t_sky	g_noon = {.sun = 40.0, .highest = 40.0, .lowest = -40.0,
	.day = 0.5, .night = 1.5, .weather = WEATHER_UNKNOWN};

static void	check(int ok, const char *text, int line)
{
	g_tests++;
	if (ok)
		return ;
	g_failures++;
	printf("    FAILED line %d: %s\n", line, text);
}

static void	check_near(double actual, double expected,
				const char *text, int line)
{
	g_tests++;
	if (fabs(actual - expected) <= TOLERANCE)
		return ;
	g_failures++;
	printf("    FAILED line %d: %s is %.4f instead of %.4f\n",
		line, text, actual, expected);
}

#define CHECK(condition)	check((condition), #condition, __LINE__)
#define CHECK_NEAR(actual, expected) \
	check_near((actual), (expected), #actual, __LINE__)

/* Builds a path in the tests' temporary folder */
static const char	*path(const char *name)
{
	static char	buffers[4][512];
	static int	i;

	i = (i + 1) % 4;
	snprintf(buffers[i], sizeof(buffers[i]), "%s/%s", g_dir, name);
	return (buffers[i]);
}

static int	exists(const char *file)
{
	return (access(file, F_OK) == 0);
}

static void	write_text(const char *file, const char *text)
{
	FILE	*f;

	f = fopen(file, "w");
	if (f == NULL)
		return ;
	fputs(text, f);
	fclose(f);
}

/* A baby that just hatched at T0, stats at 80/80/100 */
static t_bip	baby(void)
{
	t_bip	b;
	int		i;

	bip_new(&b, T0, 42);
	i = 0;
	while (i++ < HATCH_TAPS)
		bip_pat(&b, T0);
	return (b);
}

/* ========================================================================== */
/*  Game rules                                                                */
/* ========================================================================== */

static void	test_egg(void)
{
	t_bip	b;
	int		i;

	printf("  egg and hatching\n");
	bip_new(&b, T0, 42);
	CHECK(b.stage == STAGE_EGG);
	bip_advance(&b, T0 + 10 * HOUR);
	CHECK_NEAR(b.food, HATCH_FOOD);
	CHECK(bip_apple(&b, T0 + 10 * HOUR) == RES_IGNORED);
	CHECK(bip_ball(&b, T0 + 10 * HOUR) == RES_IGNORED);
	CHECK(bip_lamp(&b, T0 + 10 * HOUR) == RES_IGNORED);
	CHECK(!bip_sulks(&b) && !bip_needs_care(&b));
	i = 0;
	while (++i < HATCH_TAPS)
		bip_pat(&b, T0 + 10 * HOUR);
	CHECK(b.stage == STAGE_EGG);
	CHECK(bip_reaction(&b, T0 + 10 * HOUR) == REACTION_SHAKE);
	CHECK(bip_pat(&b, T0 + 11 * HOUR) == RES_OK);
	CHECK(b.stage == STAGE_BABY);
	CHECK(b.hatched_at == T0 + 11 * HOUR);
	CHECK(bip_reaction(&b, T0 + 11 * HOUR) == REACTION_HATCH);
}

static void	test_decline(void)
{
	t_bip	b;
	time_t	t;

	printf("  stats going down\n");
	b = baby();
	b.food = 100;
	b.happiness = 100;
	b.energy = 100;
	bip_advance(&b, T0 + 8 * HOUR);
	CHECK_NEAR(b.food, 50.0);
	CHECK_NEAR(b.happiness, 100.0 - 100.0 / 3);
	CHECK_NEAR(b.energy, 50.0);
	b = baby();
	b.food = 100;
	t = T0;
	while (t < T0 + FOOD_DURATION)
		bip_advance(&b, ++t);
	CHECK_NEAR(b.food, 0.0);
	CHECK(b.asleep);
}

static void	test_absence(void)
{
	t_bip	b;

	printf("  catching up an absence\n");
	b = baby();
	b.food = 50;
	b.happiness = 50;
	b.energy = 50;
	bip_advance(&b, T0 + 3 * DAY - MINUTE);
	CHECK_NEAR(b.food, ABSENCE_FLOOR);
	CHECK_NEAR(b.happiness, ABSENCE_FLOOR);
	CHECK_NEAR(b.energy, ABSENCE_FLOOR);
	CHECK(!b.asleep);
	CHECK(bip_sulks(&b));
	b.food = 5;
	bip_advance(&b, T0 + 4 * DAY);
	CHECK_NEAR(b.food, 5.0);
}

static void	test_clock_backwards(void)
{
	t_bip	b;
	double	food;

	printf("  clock going backwards\n");
	b = baby();
	CHECK(bip_pat(&b, T0 + 30) == RES_OK);
	food = b.food;
	bip_advance(&b, T0 - HOUR);
	CHECK_NEAR(b.food, food);
	CHECK(b.last_update == T0 - HOUR);
	CHECK(b.hatched_at == T0 - HOUR - 30);
	CHECK(bip_pat(&b, T0 - HOUR + 5) == RES_IGNORED);
	CHECK(bip_pat(&b, T0 - HOUR + 10) == RES_OK);
}

static void	test_apple(void)
{
	t_bip	b;

	printf("  apple\n");
	b = baby();
	b.food = 50;
	CHECK(bip_apple(&b, T0) == RES_OK);
	CHECK_NEAR(b.food, 75.0);
	CHECK(b.xp == 1);
	CHECK(bip_reaction(&b, T0 + 2) == REACTION_EAT);
	CHECK(bip_reaction(&b, T0 + REACTION_DURATION) == REACTION_NONE);
	b.food = 90;
	CHECK(bip_apple(&b, T0) == RES_OK);
	CHECK_NEAR(b.food, STAT_MAX);
	CHECK(bip_apple(&b, T0) == RES_REFUSED);
	CHECK(bip_reaction(&b, T0) == REACTION_REFUSE);
	CHECK(b.xp == 2);
	b.food = 50;
	bip_lamp(&b, T0);
	CHECK(bip_apple(&b, T0) == RES_IGNORED);
}

static void	test_ball(void)
{
	t_bip	b;

	printf("  ball\n");
	b = baby();
	b.happiness = 50;
	b.energy = 50;
	CHECK(bip_ball(&b, T0) == RES_OK);
	CHECK_NEAR(b.happiness, 65.0);
	CHECK_NEAR(b.energy, 45.0);
	CHECK(b.xp == 1);
	b.energy = 14;
	CHECK(bip_ball(&b, T0) == RES_REFUSED);
	CHECK_NEAR(b.energy, 14.0);
	b.energy = BALL_MIN_ENERGY;
	CHECK(bip_ball(&b, T0) == RES_OK);
}

static void	test_pat(void)
{
	t_bip	b;

	printf("  pat\n");
	b = baby();
	b.happiness = 50;
	CHECK(bip_pat(&b, T0) == RES_OK);
	CHECK_NEAR(b.happiness, 53.0);
	CHECK(bip_pat(&b, T0 + 5) == RES_IGNORED);
	CHECK_NEAR(b.happiness, 53.0);
	CHECK(bip_pat(&b, T0 + PAT_DELAY) == RES_OK);
	CHECK_NEAR(b.happiness, 56.0);
	CHECK(b.xp == 2);
}

static void	test_sleep(void)
{
	t_bip	b;

	printf("  sleep\n");
	b = baby();
	b.energy = 0;
	CHECK(bip_lamp(&b, T0) == RES_OK && b.asleep);
	bip_advance(&b, T0 + SLEEP_DURATION / 2);
	CHECK_NEAR(b.energy, 50.0);
	CHECK(b.asleep);
	bip_advance(&b, T0 + SLEEP_DURATION + MINUTE);
	CHECK(!b.asleep);
	CHECK(SLEEP_DURATION == 3 * HOUR);
	CHECK(b.energy > 99.0);
	b.energy = SLEEP_THRESHOLD + 0.01;
	bip_advance(&b, b.last_update + 10);
	CHECK(b.asleep);
	b.energy = 5;
	bip_lamp(&b, b.last_update);
	bip_advance(&b, b.last_update + 10);
	CHECK(!b.asleep);
	b.energy = STAT_MAX;
	bip_lamp(&b, b.last_update);
	bip_advance(&b, b.last_update + MINUTE);
	CHECK(b.asleep);
}

static void	test_poop(void)
{
	t_bip	b;
	t_bip	tidy;
	double	before;
	int		poops;
	int		i;

	printf("  poop\n");
	b = baby();
	poops = 0;
	i = 0;
	while (i++ < 300)
	{
		b.food = 50;
		b.poop_due = 0;
		bip_apple(&b, T0);
		poops += (b.poop_due != 0);
	}
	CHECK(poops > 60 && poops < 140);
	b = baby();
	b.poop_due = T0 + POOP_DELAY;
	bip_advance(&b, T0 + POOP_DELAY - 1);
	CHECK(!b.poop);
	bip_advance(&b, T0 + POOP_DELAY);
	CHECK(b.poop && b.poop_due == 0);
	CHECK(bip_needs_care(&b));
	tidy = b;
	tidy.poop = 0;
	before = b.happiness;
	bip_advance(&b, b.last_update + HOUR);
	bip_advance(&tidy, tidy.last_update + HOUR);
	CHECK_NEAR(before - b.happiness, 2 * (before - tidy.happiness));
	CHECK(bip_clean(&b, b.last_update) == RES_OK && !b.poop);
	CHECK(bip_clean(&b, b.last_update) == RES_IGNORED);
}

static void	test_commits(void)
{
	t_bip	b;
	t_bip	neglected;

	printf("  commits\n");
	b = baby();
	b.happiness = 50;
	CHECK(bip_commits(&b, 1, T0) == 1);
	CHECK_NEAR(b.happiness, 65.0);
	CHECK(b.xp == XP_COMMIT);
	CHECK(bip_reaction(&b, T0) == REACTION_COMMIT);
	CHECK(bip_xp_recent(&b, T0) == XP_COMMIT);
	CHECK(bip_commits(&b, 12, T0 + 10) == MAX_COMMITS_PER_HOUR - 1);
	CHECK(bip_xp_recent(&b, T0 + 10)
		== (MAX_COMMITS_PER_HOUR - 1) * XP_COMMIT);
	CHECK(bip_commits(&b, 1, T0 + 20) == 0);
	CHECK(bip_xp_recent(&b, T0 + 20) == 0);
	CHECK(bip_reaction(&b, T0 + 20) == REACTION_NONE);
	CHECK(b.last_commit == T0 + 20);
	CHECK(b.xp == MAX_COMMITS_PER_HOUR * XP_COMMIT);
	CHECK(bip_commits(&b, 1, T0 + HOUR) == 1);
	b = baby();
	neglected = baby();
	neglected.last_commit = T0 - NO_COMMIT_DELAY;
	bip_advance(&b, T0 + HOUR);
	bip_advance(&neglected, T0 + HOUR);
	CHECK_NEAR(HATCH_HAPPINESS - neglected.happiness,
		2 * (HATCH_HAPPINESS - b.happiness));
	bip_new(&b, T0, 1);
	CHECK(bip_commits(&b, 3, T0 + 5) == 0);
	CHECK(b.last_commit == T0 + 5);
}

static void	test_evolution(void)
{
	t_bip	b;
	int		earned;

	printf("  evolution\n");
	b = baby();
	b.xp = XP_ADULT - 1;
	bip_advance(&b, T0 + MINUTE);
	CHECK(b.stage == STAGE_BABY);
	CHECK(bip_pat(&b, T0 + MINUTE) == RES_OK);
	CHECK(b.stage == STAGE_ADULT);
	CHECK(bip_reaction(&b, T0 + MINUTE) == REACTION_EVOLUTION);
	b = baby();
	earned = b.xp;
	bip_advance(&b, T0 + 10 * HOUR + 59 * MINUTE);
	CHECK(bip_xp(&b) == earned + 10 * XP_PER_HOUR && b.xp == earned);
	bip_advance(&b, T0 + (XP_ADULT - earned) / XP_PER_HOUR * HOUR - MINUTE);
	CHECK(b.stage == STAGE_BABY && bip_progress(&b) == 99);
	bip_advance(&b, T0 + (XP_ADULT - earned) / XP_PER_HOUR * HOUR);
	CHECK(b.stage == STAGE_ADULT && bip_xp(&b) == XP_ADULT);
	bip_new(&b, T0, 3);
	bip_advance(&b, T0 + 30 * DAY);
	CHECK(b.stage == STAGE_EGG && bip_xp(&b) == 0);
}

/* The last XP gain, shown by the rendering as "+Nxp" */
static void	test_xp_gained(void)
{
	t_bip	b;

	printf("  XP gained (for \"+Nxp\")\n");
	b = baby();
	CHECK(bip_xp_recent(&b, T0) == 0);
	CHECK(bip_apple(&b, T0 + 1) == RES_OK);
	CHECK(bip_xp_recent(&b, T0 + 1) == XP_ACTION);
	CHECK(bip_ball(&b, T0 + 1) == RES_OK);
	CHECK(bip_xp_recent(&b, T0 + 1) == 2 * XP_ACTION);
	CHECK(bip_xp_recent(&b, T0 + REACTION_DURATION) == 2 * XP_ACTION);
	CHECK(bip_xp_recent(&b, T0 + 1 + REACTION_DURATION) == 0);
	CHECK(bip_xp_recent(&b, T0) == 0);
	CHECK(bip_pat(&b, T0 + 2) == RES_OK);
	CHECK(bip_xp_recent(&b, T0 + 2) == XP_ACTION);
	CHECK(bip_lamp(&b, T0 + 3) == RES_OK);
	CHECK(bip_xp_recent(&b, T0 + 3) == XP_ACTION);
	CHECK(b.xp == 3 * XP_ACTION);
	bip_new(&b, T0, 5);
	CHECK(bip_commits(&b, 1, T0) == 0 && bip_xp_recent(&b, T0) == 0);
}

/* Levels: 0 before adulthood, then each one takes XP_LEVEL_STEP more XP
** than the one before (100, 110, 120…) */
static void	test_levels(void)
{
	t_bip	b;

	printf("  levels and progress\n");
	bip_new(&b, T0, 9);
	CHECK(bip_level(&b) == 0 && bip_progress(&b) == 0);
	b = baby();
	b.xp = 40;
	CHECK(bip_level(&b) == 0 && bip_progress(&b) == 40);
	b.xp = 130;
	CHECK(bip_level(&b) == 0 && bip_progress(&b) == XP_ADULT);
	b.stage = STAGE_ADULT;
	b.xp = 100;
	CHECK(bip_level(&b) == 1 && bip_progress(&b) == 0);
	b.xp = 199;
	CHECK(bip_level(&b) == 1 && bip_progress(&b) == 99);
	b.xp = 200;
	CHECK(bip_level(&b) == 2 && bip_progress(&b) == 0);
	b.xp = 309;
	CHECK(bip_level(&b) == 2 && bip_progress(&b) == 99);
	b.xp = 310;
	CHECK(bip_level(&b) == 3 && bip_progress(&b) == 0);
	b.xp = 430;
	CHECK(bip_level(&b) == 4 && bip_progress(&b) == 0);
	b.xp = 1360 + 95;
	CHECK(bip_level(&b) == 10 && bip_progress(&b) == 50);
	b.xp = 60;
	CHECK(bip_level(&b) == 1 && bip_progress(&b) == 0);
	b.xp = INT_MAX;
	CHECK(bip_level(&b) == MAX_LEVEL && bip_progress(&b) == 100);
	b.xp = 190;
	b.hatched_at = T0;
	b.last_update = T0 + 10 * HOUR;
	CHECK(bip_xp(&b) == 200 && bip_level(&b) == 2);
}

static void	test_mood(void)
{
	t_bip	b;

	printf("  mood\n");
	b = baby();
	CHECK(!bip_sulks(&b) && !bip_needs_care(&b));
	b.food = 14;
	CHECK(bip_sulks(&b) && bip_needs_care(&b));
	bip_apple(&b, T0);
	CHECK(!bip_sulks(&b) && !bip_needs_care(&b));
	b.energy = 5;
	CHECK(bip_sulks(&b));
	bip_lamp(&b, T0);
	CHECK(!bip_sulks(&b) && !bip_needs_care(&b));
}

/* ========================================================================== */
/*  Save file and other files                                                 */
/* ========================================================================== */

/* A valid save file, line by line */
static const char	*g_template[] = {
	"# Test save file", "version=1", "stage=1", "food=50.5",
	"happiness=60", "energy=70", "asleep=0", "poop=1", "xp=12", "egg_taps=5",
	"hour_commits=2", "hatched_at=1766000000", "last_update=1766000100",
	"last_commit=1766000000", "commit_hour_start=1766000000",
	"last_pat=0", "poop_due=0", "seed=12345", NULL
};

/* Writes the template, replacing the line that starts with "key=" with
** "replacement" (NULL: the line is removed) */
static void	write_template(const char *file, const char *key,
				const char *replacement)
{
	FILE	*f;
	size_t	n;
	int		i;

	f = fopen(file, "w");
	if (f == NULL)
		return ;
	n = (key == NULL) ? 0 : strlen(key);
	i = -1;
	while (g_template[++i] != NULL)
	{
		if (key == NULL || strncmp(g_template[i], key, n) != 0
			|| g_template[i][n] != '=')
			fprintf(f, "%s\n", g_template[i]);
		else if (replacement != NULL)
			fprintf(f, "%s\n", replacement);
	}
	fclose(f);
}

static void	test_write_read(void)
{
	t_bip	b;
	t_bip	loaded;

	printf("  write, then read\n");
	b = baby();
	b.food = 42.123456;
	b.poop = 1;
	b.poop_due = T0 + 99;
	b.xp = 37;
	b.last_commit = T0 - 5;
	CHECK(save_write(&b, path("save")) == 0);
	CHECK(!exists(path("save.tmp")));
	CHECK(save_read(&loaded, path("save")) == LOAD_OK);
	CHECK(loaded.stage == b.stage && loaded.asleep == b.asleep);
	CHECK(fabs(loaded.food - b.food) < 1e-6);
	CHECK_NEAR(loaded.happiness, b.happiness);
	CHECK_NEAR(loaded.energy, b.energy);
	CHECK(loaded.poop == 1 && loaded.poop_due == T0 + 99);
	CHECK(loaded.xp == 37 && loaded.egg_taps == b.egg_taps);
	CHECK(loaded.hatched_at == b.hatched_at
		&& loaded.last_update == b.last_update);
	CHECK(loaded.last_commit == T0 - 5 && loaded.seed == b.seed);
	unlink(path("save"));
}

/* A save written before the English translation, with the old French keys */
static void	test_old_french_save(void)
{
	t_bip	b;

	printf("  save with the old French keys\n");
	write_text(path("save"), "# Sauvegarde de Bip\nversion=1\nstade=1\n"
		"faim=97.5\njoie=98\nenergie=16.25\ndort=0\ncrotte=1\nxp=82\n"
		"taps_oeuf=5\ncommits_fenetre=3\neclosion=1766000000\n"
		"derniere_maj=1766000100\ndernier_commit=1766000050\n"
		"fenetre_commits=1766000000\nderniere_caresse=1766000090\n"
		"crotte_prevue=0\ngraine=4242\n");
	CHECK(save_read(&b, path("save")) == LOAD_OK);
	CHECK(b.stage == STAGE_BABY && b.asleep == 0 && b.poop == 1);
	CHECK(b.xp == 82 && b.egg_taps == 5 && b.hour_commits == 3);
	CHECK_NEAR(b.food, 97.5);
	CHECK_NEAR(b.happiness, 98.0);
	CHECK_NEAR(b.energy, 16.25);
	CHECK(b.hatched_at == 1766000000 && b.last_update == 1766000100);
	CHECK(b.last_commit == 1766000050 && b.commit_hour_start == 1766000000);
	CHECK(b.last_pat == 1766000090 && b.seed == 4242);
	CHECK(save_write(&b, path("save")) == 0);
	CHECK(save_read(&b, path("save")) == LOAD_OK && b.xp == 82);
	unlink(path("save"));
}

static void	test_template(void)
{
	t_bip	b;
	char	long_text[300];

	printf("  reading a hand-written file\n");
	write_template(path("save"), NULL, NULL);
	CHECK(save_load(&b, path("save"), 1766000100, 7)
		== LOAD_OK);
	CHECK(b.stage == STAGE_BABY && b.poop == 1 && b.xp == 12);
	CHECK_NEAR(b.food, 50.5);
	CHECK(b.seed == 12345);
	write_template(path("save"), "version",
		"version=1\n\n# comment\nunknown_key=3");
	CHECK(save_read(&b, path("save")) == LOAD_OK);
	memset(long_text, 'x', sizeof(long_text) - 1);
	long_text[sizeof(long_text) - 1] = '\0';
	memcpy(long_text, "version=1\n# ", 12);
	write_template(path("save"), "version", long_text);
	CHECK(save_read(&b, path("save")) == LOAD_OK);
	unlink(path("save"));
}

/* Checks that a corrupt file gives an egg and goes to save.old */
static void	check_corrupt(const char *key, const char *replacement,
				int line)
{
	t_bip	b;

	write_template(path("save"), key, replacement);
	check(save_load(&b, path("save"), T0, 7) == LOAD_CORRUPT
		&& b.stage == STAGE_EGG && exists(path("save.old"))
		&& !exists(path("save")), key, line);
	unlink(path("save.old"));
}

static void	test_corrupt_file(void)
{
	t_bip	b;
	char	long_text[300];

	printf("  missing or corrupt file\n");
	CHECK(save_load(&b, path("save"), T0, 7) == LOAD_MISSING);
	CHECK(b.stage == STAGE_EGG && !exists(path("save.old")));
	memset(long_text, 'x', sizeof(long_text) - 1);
	long_text[sizeof(long_text) - 1] = '\0';
	check_corrupt("xp", NULL, __LINE__);
	check_corrupt("version", NULL, __LINE__);
	check_corrupt("version", "version=2", __LINE__);
	check_corrupt("food", "food=150", __LINE__);
	check_corrupt("food", "food=", __LINE__);
	check_corrupt("happiness", "happiness=lots", __LINE__);
	check_corrupt("stage", "stage=7", __LINE__);
	check_corrupt("asleep", "asleep=1.5", __LINE__);
	check_corrupt("seed", "seed=0", __LINE__);
	check_corrupt("hatched_at", "hatched_at=-3", __LINE__);
	check_corrupt("xp", "xp=99999999999999999999", __LINE__);
	check_corrupt("happiness", "this is not a line", __LINE__);
	check_corrupt("happiness", long_text, __LINE__);
	write_text(path("save"), "");
	CHECK(save_load(&b, path("save"), T0, 7) == LOAD_CORRUPT);
	unlink(path("save.old"));
}

static void	test_restart(void)
{
	t_bip	b;
	t_bip	reread;

	printf("  quit, then restart 2 h later\n");
	b = baby();
	CHECK(save_write(&b, path("save")) == 0);
	CHECK(save_load(&reread, path("save"), T0 + 2 * HOUR, 7)
		== LOAD_OK);
	CHECK_NEAR(reread.food, HATCH_FOOD - 12.5);
	CHECK_NEAR(reread.happiness, HATCH_HAPPINESS - 100.0 / 12);
	CHECK_NEAR(reread.energy, HATCH_ENERGY - 12.5);
	CHECK(reread.last_update == T0 + 2 * HOUR);
	unlink(path("save"));
}

static void	test_commits_file(void)
{
	printf("  commits file\n");
	CHECK(commits_read(path("commits")) == 0);
	write_text(path("commits"), "1766000000\n1766000001\n1766000002\n");
	CHECK(commits_read(path("commits")) == 3);
	CHECK(!exists(path("commits")));
	CHECK(!exists(path("commits.reading")));
	CHECK(commits_read(path("commits")) == 0);
	write_text(path("commits.reading"), "1\n2\n");
	write_text(path("commits"), "3\n\n  \n4");
	CHECK(commits_read(path("commits")) == 4);
}

static void	test_directory(void)
{
	char	expected[512];
	char	actual[512];
	char	*home;
	char	old_path[512];

	printf("  ~/.bip folder\n");
	home = getenv("HOME");
	snprintf(old_path, sizeof(old_path), "%s", home ? home : "");
	setenv("HOME", g_dir, 1);
	snprintf(expected, sizeof(expected), "%s/.bip/save", g_dir);
	CHECK(bip_path(actual, sizeof(actual), "save") == 0);
	CHECK(strcmp(actual, expected) == 0);
	CHECK(exists(path(".bip")));
	CHECK(bip_path(actual, 10, "save") != 0);
	setenv("HOME", old_path, 1);
	rmdir(path(".bip"));
}

/* ========================================================================== */
/*  Rendering                                                                 */
/* ========================================================================== */

static int	known_letter(char letter)
{
	size_t	i;

	if (letter == '.')
		return (1);
	i = 0;
	while (i < sizeof(g_palette) / sizeof(g_palette[0]))
		if (g_palette[i++].letter == letter)
			return (1);
	return (0);
}

/* All rows the same length, all letters in the palette */
static int	sprite_valid(const char *const *rows)
{
	size_t	width;
	int		i;
	int		j;

	width = strlen(rows[0]);
	j = -1;
	while (rows[++j] != NULL)
	{
		if (strlen(rows[j]) != width)
			return (0);
		i = -1;
		while (rows[j][++i] != '\0')
			if (!known_letter(rows[j][i]))
				return (0);
	}
	return (width > 0);
}

/* Each glyph is 3 × 6, in '#' and '.', and "+0123456789xp" all exist */
static void	test_font(void)
{
	const char	*expected_chars;
	size_t		i;
	int			j;
	int			found;

	i = 0;
	while (i < sizeof(g_font) / sizeof(g_font[0]))
	{
		j = -1;
		while (++j < GLYPH_HEIGHT)
			check(strlen(g_font[i].rows[j]) == GLYPH_WIDTH
				&& strspn(g_font[i].rows[j], "#.") == GLYPH_WIDTH,
				"glyph 3 × 6 in '#' and '.'", __LINE__);
		i++;
	}
	expected_chars = "+%0123456789xp";
	while (*expected_chars != '\0')
	{
		found = 0;
		i = 0;
		while (i < sizeof(g_font) / sizeof(g_font[0]))
			found |= (g_font[i++].ch == *expected_chars);
		check(found, "glyph present for \"+Nxp\" and \"58%\"", __LINE__);
		expected_chars++;
	}
}

static void	test_sprites(void)
{
	int	i;

	printf("  well-formed sprites\n");
	i = -1;
	while (g_sprites[++i].name != NULL)
		check(sprite_valid(g_sprites[i].rows), g_sprites[i].name,
			__LINE__);
	CHECK(sprite_height(ADULT_IDLE) < FB_HEIGHT);
	CHECK(sprite_width(ADULT_IDLE) < SCENERY_WIDTH);
	test_font();
}

static void	test_touch(void)
{
	t_bip	b;
	t_scene	s;
	int		apple;

	printf("  taps on the Touch Bar\n");
	b = baby();
	scene_init(&s, 3);
	s.x = 50;
	apple = BUTTONS_START + BUTTON_WIDTH / 2;
	b.food = 50;
	CHECK(scene_touch(&s, &b, apple, 10, T0) == RES_OK);
	CHECK_NEAR(b.food, 75.0);
	CHECK(scene_touch(&s, &b, apple + BUTTON_WIDTH, 10, T0) == RES_OK);
	CHECK_NEAR(b.happiness, HATCH_HAPPINESS + BALL_GAIN);
	CHECK(scene_touch(&s, &b, GAUGES_START + 3, 10, T0) == RES_IGNORED);
	CHECK(scene_touch(&s, &b, 52, 10, T0) == RES_OK);
	CHECK(scene_touch(&s, &b, 150, 10, T0 + 20) == RES_IGNORED);
	CHECK(scene_touch(&s, &b, apple + 2 * BUTTON_WIDTH, 10, T0 + 20)
		== RES_OK && b.asleep);
	CHECK(scene_touch(&s, &b, FB_WIDTH, 10, T0 + 20) == RES_IGNORED);
	CHECK(scene_touch(&s, &b, -1, 10, T0 + 20) == RES_IGNORED);
	b.poop = 1;
	scene_animate(&s, &b, T0 + 20);
	CHECK(s.poop_placed);
	CHECK(scene_touch(&s, &b, s.poop_x + 2, 10, T0 + 20) == RES_OK);
	CHECK(!b.poop);
}

/* Number of pixels of color rgb in a rectangle of the world */
static int	count_pixels(const t_scene *s, uint32_t rgb, int x, int y,
				int width, int height)
{
	t_color	c;
	int		count;
	int		i;
	int		j;

	count = 0;
	j = y - 1;
	while (++j < y + height)
	{
		i = x - 1;
		while (++i < x + width)
		{
			c = s->pixels[j * FB_WIDTH + i];
			count += (c.r == ((rgb >> 16) & 0xff) && c.g == ((rgb >> 8)
						& 0xff) && c.b == (rgb & 0xff));
		}
	}
	return (count);
}

/* Pixels of a color in the fine text layer */
static int	count_text(const t_scene *s, uint32_t rgb, int x, int y,
				int width, int height)
{
	t_color	c;
	int		count;
	int		i;
	int		j;

	count = 0;
	j = y - 1;
	while (++j < y + height)
	{
		i = x - 1;
		while (++i < x + width)
		{
			c = s->text[j * FINE_WIDTH + i];
			count += (c.a != 0 && c.r == ((rgb >> 16) & 0xff)
					&& c.g == ((rgb >> 8) & 0xff) && c.b == (rgb & 0xff));
		}
	}
	return (count);
}

/* Any text pixel in a rectangle of the fine layer */
static int	any_text(const t_scene *s, int x, int y, int width, int height)
{
	int	i;
	int	j;

	j = y - 1;
	while (++j < y + height)
	{
		i = x - 1;
		while (++i < x + width)
			if (s->text[j * FINE_WIDTH + i].a != 0)
				return (1);
	}
	return (0);
}

/* The gauges' panel in the fine layer, its right half (the percentages)
** and the rows of each of its 4 lines of text */
#define FINE_PANEL		(GAUGES_START * 3 / 2)
#define FINE_PANEL_W	(GAUGES_WIDTH * 3 / 2)
#define FINE_PERCENT	(FINE_PANEL + FINE_PANEL_W / 2)

static const int	g_lines[4][2] = {{0, 8}, {8, 8}, {16, 8}, {24, 6}};

/* The XP bar is the 4th gauge; its middle row is counted */
#define XP_ROW	(FB_HEIGHT - 3)

/* Purple pixels of the XP bar */
static int	xp_bar_pixels(t_scene *s, const t_bip *b)
{
	scene_draw(s, b, &g_noon);
	return (count_pixels(s, XP_BAR, GAUGES_START, XP_ROW, GAUGES_WIDTH, 1));
}

/* Pixels of the level number (below the gauge icons, fine layer) */
static int	level_number_pixels(t_scene *s, const t_bip *b)
{
	scene_draw(s, b, &g_noon);
	return (count_text(s, XP_TEXT, FINE_PANEL, g_lines[3][0], 10,
			g_lines[3][1]));
}

/* Baby: the bar leads to adulthood; adult: it starts over at every
** level */
static void	test_xp_bar(void)
{
	static t_scene	s;
	t_bip			b;
	int				full;

	printf("  XP bar and levels\n");
	scene_init(&s, 4);
	bip_new(&b, T0, 4);
	CHECK(xp_bar_pixels(&s, &b) == 0);
	b = baby();
	b.xp = XP_ADULT;
	full = xp_bar_pixels(&s, &b);
	CHECK(full >= 10);
	b.xp = XP_ADULT / 2;
	CHECK(xp_bar_pixels(&s, &b) == full / 2);
	b.xp = XP_ADULT * 3;
	CHECK(xp_bar_pixels(&s, &b) == full);
	b.stage = STAGE_ADULT;
	b.xp = XP_PER_LEVEL;
	CHECK(xp_bar_pixels(&s, &b) == 0);
	b.xp = 2 * XP_PER_LEVEL + (XP_PER_LEVEL + XP_LEVEL_STEP) / 2;
	CHECK(xp_bar_pixels(&s, &b) == full / 2);
	b.xp = XP_PER_LEVEL;
	CHECK(level_number_pixels(&s, &b) > 0);
	b.xp = 1750;
	CHECK(bip_level(&b) == 12);
	CHECK(level_number_pixels(&s, &b) > level_number_pixels(&s,
			&(t_bip){.stage = STAGE_ADULT, .xp = XP_PER_LEVEL}));
	b.xp = 200000;
	CHECK(bip_level(&b) > 99);
	CHECK(level_number_pixels(&s, &b) == level_number_pixels(&s,
			&(t_bip){.stage = STAGE_ADULT, .xp = 57430}));
	CHECK(bip_level(&(t_bip){.stage = STAGE_ADULT, .xp = 57430}) == 99);
}

/* Text of the XP gauge for a stage and an amount of XP */
static const char	*label(int stage, int xp)
{
	static char	text[16];
	t_bip		b;

	b = baby();
	b.stage = stage;
	b.xp = xp;
	xp_label(&b, text, sizeof(text));
	return (text);
}

/* Pixels of a color among the percentages of one line (0 to 3) */
static int	percent_pixels(t_scene *s, const t_bip *b, int line, uint32_t rgb)
{
	scene_draw(s, b, &g_noon);
	return (count_text(s, rgb, FINE_PERCENT, g_lines[line][0],
			FINE_PANEL_W / 2, g_lines[line][1]));
}

/* First column of the percentage of a line, in world pixels */
static int	percent_column(const t_scene *s, int line)
{
	int	x;

	x = FINE_PERCENT;
	while (x < FINE_PANEL + FINE_PANEL_W
		&& !any_text(s, x, g_lines[line][0], 1, g_lines[line][1]))
		x++;
	return (x * 2 / 3);
}

/* "58%" right of the XP bar: it follows every gain of a whole percent,
** and never covers the bar, not even "100%" */
static void	test_xp_label(void)
{
	static t_scene	s;
	static t_scene	other;
	t_bip			b;

	printf("  XP percentage\n");
	CHECK(strcmp(label(STAGE_EGG, 0), "") == 0);
	CHECK(strcmp(label(STAGE_BABY, 0), "0%") == 0);
	CHECK(strcmp(label(STAGE_BABY, 58), "58%") == 0);
	CHECK(strcmp(label(STAGE_BABY, 138), "100%") == 0);
	CHECK(strcmp(label(STAGE_ADULT, 255), "50%") == 0);
	CHECK(strcmp(label(STAGE_ADULT, 310), "0%") == 0);
	CHECK(strcmp(label(STAGE_ADULT, 199), "99%") == 0);
	scene_init(&s, 5);
	scene_init(&other, 5);
	bip_new(&b, T0, 5);
	CHECK(percent_pixels(&s, &b, 3, XP_TEXT) == 0);
	b = baby();
	b.xp = 58;
	scene_draw(&s, &b, &g_noon);
	b.xp = 59;
	scene_draw(&other, &b, &g_noon);
	CHECK(memcmp(s.text, other.text, sizeof(s.text)) != 0);
	CHECK(percent_pixels(&s, &b, 3, XP_TEXT) > 10);
	b.xp = 138;
	CHECK(percent_pixels(&s, &b, 3, XP_TEXT) > 20);
	CHECK(count_pixels(&s, XP_BAR, percent_column(&s, 3), FB_HEIGHT - 5,
			GAUGES_START + GAUGES_WIDTH - percent_column(&s, 3), 5) == 0);
}

/* Food, happiness and energy also show "58%", in their bar's color, in
** smaller text: the 4 lines never touch, and "100%" stays in the panel */
static void	test_gauge_percent(void)
{
	static t_scene	s;
	static t_scene	other;
	t_bip			b;

	printf("  gauges in %%\n");
	scene_init(&s, 6);
	scene_init(&other, 6);
	b = baby();
	b.food = 100.0;
	b.happiness = 45.0;
	b.energy = 10.0;
	b.xp = 138;
	CHECK(percent_pixels(&s, &b, 0, GAUGE_HIGH) > 15);
	CHECK(percent_pixels(&s, &b, 1, GAUGE_MEDIUM) > 5);
	CHECK(percent_pixels(&s, &b, 2, GAUGE_LOW) > 5);
	CHECK(!any_text(&s, FINE_PANEL + FINE_PANEL_W - 1, 0, 1, FINE_HEIGHT));
	CHECK(!any_text(&s, FINE_PANEL, 6, FINE_PANEL_W, 2));
	CHECK(!any_text(&s, FINE_PANEL, 14, FINE_PANEL_W, 2));
	CHECK(!any_text(&s, FINE_PANEL, 21, FINE_PANEL_W, 3));
	CHECK(!any_text(&s, 0, 0, FINE_PANEL, FINE_HEIGHT));
	b.food = 70.0;
	scene_draw(&s, &b, &g_noon);
	b.food = 71.0;
	scene_draw(&other, &b, &g_noon);
	CHECK(memcmp(s.text, other.text, sizeof(s.text)) != 0);
}

/* Animates n frames at the given time, then draws */
static void	animate(t_scene *s, const t_bip *b, int images, time_t now)
{
	while (images-- > 0)
		scene_animate(s, b, now);
	scene_draw(s, b, &g_noon);
}

/* "+1xp" after an apple, "+20xp" after two commits, then nothing */
static void	test_xp_text(void)
{
	static t_scene	s;
	t_bip			b;

	printf("  \"+Nxp\" text\n");
	b = baby();
	b.food = 50;
	scene_init(&s, 5);
	s.x = 80;
	animate(&s, &b, 1, T0);
	CHECK(count_pixels(&s, XP_TEXT, 0, 0, SCENERY_WIDTH, FB_HEIGHT) == 0);
	scene_touch(&s, &b, BUTTONS_START + 5, 10, T0);
	animate(&s, &b, 1, T0);
	CHECK(s.xp_shown == XP_ACTION);
	CHECK(count_pixels(&s, XP_TEXT, 0, 0, SCENERY_WIDTH, FB_HEIGHT) > 0);
	CHECK(count_pixels(&s, XP_FLASH_BACKGROUND, GAUGES_START, XP_ROW,
			GAUGES_WIDTH, 1) >= 5);
	animate(&s, &b, 20, T0);
	CHECK(count_pixels(&s, XP_TEXT, 0, 0, SCENERY_WIDTH, FB_HEIGHT) == 0);
	bip_commits(&b, 2, T0 + 1);
	animate(&s, &b, 1, T0 + 1);
	CHECK(s.xp_shown == 2 * XP_COMMIT);
	animate(&s, &b, 1, T0 + 1 + REACTION_DURATION);
	bip_commits(&b, 1, T0 + 10);
	animate(&s, &b, 1, T0 + 10 + REACTION_DURATION);
	CHECK(s.xp_shown == 2 * XP_COMMIT);
}

/* True if both scenes have the same scenery from column x on */
static int	same_scenery(const t_scene *a, const t_scene *b, int x)
{
	int	i;
	int	j;

	j = -1;
	while (++j < FB_HEIGHT)
	{
		i = x - 1;
		while (++i < SCENERY_WIDTH)
			if (memcmp(&a->pixels[j * FB_WIDTH + i],
					&b->pixels[j * FB_WIDTH + i], sizeof(t_color)))
				return (0);
	}
	return (1);
}

/* Wherever Bip is, the rockets rise at least 14 pixels away from it, in
** the sky, and spread over it: from its first quarter to its last one */
static int	fireworks_far_from_bip(void)
{
	static t_scene	s;
	t_bip			b;
	int				attempt;
	int				i;
	int				center;
	int				ok;

	ok = 1;
	attempt = -1;
	while (++attempt < 200)
	{
		b = baby();
		scene_init(&s, (uint32_t)attempt + 1);
		s.x = attempt % (SCENERY_WIDTH - 16);
		bip_commits(&b, 1, T0);
		scene_animate(&s, &b, T0);
		center = (int)s.x + 8;
		i = -1;
		while (++i < NB_ROCKETS)
			ok = ok && s.rockets[i].start != 0 && s.rockets[i].x >= 0
				&& s.rockets[i].x < SCENERY_WIDTH
				&& abs(s.rockets[i].x - center) >= 14;
		ok = ok && s.rockets[0].x < SCENERY_WIDTH / 2
			&& s.rockets[NB_ROCKETS - 1].x >= SCENERY_WIDTH / 2;
	}
	return (ok);
}

/* True if a bright spark lights column x (much brighter than without
** fireworks: the dimming and the flash stay far below that) */
static int	spark_in_column(const t_scene *with, const t_scene *without, int x)
{
	t_color	a;
	t_color	b;
	int		j;

	j = -1;
	while (++j < FB_HEIGHT - 1)
	{
		a = with->pixels[j * FB_WIDTH + x];
		b = without->pixels[j * FB_WIDTH + x];
		if (a.r + a.g + a.b > b.r + b.g + b.b + 250)
			return (1);
	}
	return (0);
}

/* Over the whole show, at night, the columns of the sky lit by sparks */
static int	fireworks_width(void)
{
	static t_scene	with;
	static t_scene	without;
	static int		lit[SCENERY_WIDTH];
	t_sky			night;
	t_bip			b;
	int				x;
	int				count;

	b = baby();
	b.asleep = 1;
	night = g_noon;
	night.sun = -30.0;
	scene_init(&with, 9);
	scene_init(&without, 9);
	with.x = 90;
	without.x = 90;
	scene_draw(&without, &b, &night);
	bip_commits(&b, 1, T0);
	while (with.image < 60)
	{
		scene_animate(&with, &b, T0);
		scene_draw(&with, &b, &night);
		x = -1;
		while (++x < SCENERY_WIDTH)
			lit[x] |= spark_in_column(&with, &without, x);
	}
	count = 0;
	x = -1;
	while (++x < SCENERY_WIDTH)
		count += lit[x];
	return (count);
}

/* A commit launches fireworks all over the sky (dimmed meanwhile, so they
** show), away from Bip, then everything goes back to normal. Bip is asleep: it does not move, so the scenes can be
** compared. */
static void	test_fireworks(void)
{
	static t_scene	with;
	static t_scene	without;
	t_bip			b;
	t_bip			commit;

	printf("  fireworks\n");
	b = baby();
	b.asleep = 1;
	commit = b;
	scene_init(&with, 6);
	scene_init(&without, 6);
	with.x = 20;
	without.x = 20;
	CHECK(bip_commits(&commit, 1, T0) == 1);
	animate(&with, &commit, 12, T0);
	animate(&without, &b, 12, T0);
	CHECK(!same_scenery(&with, &without, 60));
	animate(&with, &commit, 40, T0 + REACTION_DURATION);
	animate(&without, &b, 40, T0 + REACTION_DURATION);
	CHECK(same_scenery(&with, &without, 0));
	b.asleep = 0;
	scene_init(&without, 6);
	animate(&without, &b, 1, T0);
	CHECK(without.rockets[0].start == 0);
	CHECK(fireworks_far_from_bip());
	CHECK(fireworks_width() >= SCENERY_WIDTH * 3 / 4);
}

/* A level-up makes the number blink and Bip sparkle, once; a level gained
** long ago (world closed) does not replay anything */
static void	test_level_up(void)
{
	static t_scene	s;
	static t_scene	other;
	t_bip			b;

	printf("  level-up\n");
	b = baby();
	b.stage = STAGE_ADULT;
	b.xp = 2 * XP_PER_LEVEL - 5;
	scene_init(&s, 7);
	scene_animate(&s, &b, T0);
	CHECK(s.level_seen == 1 && s.level_up_frame == 0);
	bip_commits(&b, 1, T0);
	scene_animate(&s, &b, T0);
	CHECK(s.level_seen == 2 && s.level_up_frame == s.image);
	bip_commits(&b, 1, T0 + 1);
	scene_animate(&s, &b, T0 + 1);
	CHECK(s.level_up_frame == s.image - 1);
	b.xp = 560;
	scene_animate(&s, &b, T0 + 100);
	CHECK(s.level_seen == 5 && s.level_up_frame == s.image - 2);
	scene_init(&other, 7);
	scene_init(&s, 7);
	b.xp = XP_PER_LEVEL;
	animate(&s, &b, 3, T0 + 100);
	b.xp = 1180;
	animate(&other, &b, 3, T0 + 100);
	CHECK(bip_level(&b) == CROWN_LEVEL - 1);
	CHECK(same_scenery(&s, &other, 0));
}

/* Red gems of the crown above Bip's eyes (rows 0 to 8), Bip at column 100 */
static int	crown_gems(t_scene *s, const t_bip *b)
{
	scene_init(s, 8);
	s->x = 100;
	scene_draw(s, b, &g_noon);
	return (count_pixels(s, 0xe8443e, 100, 0, 16, 9));
}

/* Red pixels of the Control Strip icon */
static int	icon_gems(t_scene *s, const t_bip *b)
{
	int	count;
	int	i;

	scene_icon(s, b, 2, T0 + 100);
	count = 0;
	i = -1;
	while (++i < ICON_WIDTH * ICON_HEIGHT)
		count += (s->icon[i].a != 0 && s->icon[i].r == 0xe8
				&& s->icon[i].g == 0x44 && s->icon[i].b == 0x3e);
	return (count);
}

/* From level 10, the adult wears a crown instead of its antenna, in the
** world and on the icon (asleep too; in the world, the lamp being off
** dims its colors) */
static void	test_crown(void)
{
	static t_scene	s;
	t_bip			b;

	printf("  crown from level 10\n");
	CHECK(sprite_width(CROWNED_IDLE) == sprite_width(ADULT_IDLE));
	CHECK(sprite_height(CROWNED_SLEEP) == sprite_height(ADULT_SLEEP));
	b = baby();
	b.stage = STAGE_ADULT;
	b.xp = 1359;
	CHECK(bip_level(&b) == CROWN_LEVEL - 1);
	CHECK(crown_gems(&s, &b) == 0 && icon_gems(&s, &b) == 0);
	b.xp = 1360;
	CHECK(bip_level(&b) == CROWN_LEVEL);
	CHECK(crown_gems(&s, &b) == 2 && icon_gems(&s, &b) == 2);
	b.asleep = 1;
	CHECK(icon_gems(&s, &b) == 2);
}

/* No magenta (color of an unknown letter); all opaque if asked, otherwise
** each pixel is either opaque or fully transparent */
static int	clean_image(const t_color *pixels, int count, int opaque)
{
	while (count-- > 0)
	{
		if (pixels[count].a != 0xff && (opaque || pixels[count].a != 0))
			return (0);
		if (pixels[count].r == 0xff && pixels[count].g == 0
			&& pixels[count].b == 0xff)
			return (0);
	}
	return (1);
}

/* Prepares one of test_render's situations */
static t_bip	situation(int number)
{
	t_bip	b;

	b = baby();
	if (number == 0)
		bip_new(&b, T0, 1);
	if (number == 2 || number == 5)
		b.stage = STAGE_ADULT;
	if (number == 3)
		b.asleep = 1;
	if (number == 4 || number == 5)
	{
		b.food = 5;
		b.poop = 1;
	}
	return (b);
}

/* A different sky at every frame: sun from -40° to 60°, every weather
** and one that does not exist, polar night, sometimes not even a number */
static t_sky	any_sky(int image)
{
	t_sky	sky;

	sky.sun = image % 101 - 40.0;
	sky.highest = (image % 3 == 0) ? -5.0 : 60.0;
	sky.lowest = -60.0;
	sky.day = (image % 130) / 100.0 - 0.15;
	sky.night = 1.0 - sky.day;
	sky.weather = (t_weather)(image % 10);
	if (image % 97 == 0)
		sky.sun = NAN;
	return (sky);
}

/* Thousands of frames with random taps: nothing may overflow */
static void	test_render(void)
{
	static t_scene	s;
	t_bip			b;
	t_sky			sky;
	int				number;
	int				image;
	int				tidy;

	printf("  rendering 6,000 frames with taps and commits\n");
	tidy = 1;
	number = -1;
	while (++number < 6)
	{
		b = situation(number);
		scene_init(&s, (uint32_t)number + 1);
		image = -1;
		while (++image < 1000)
		{
			if (image % 37 == 0)
				scene_touch(&s, &b, (image * 13) % (FB_WIDTH + 10) - 5,
					10, T0 + image / 10);
			if (image % 150 == 0)
				bip_commits(&b, 1 + image % 4, T0 + image / 10);
			scene_animate(&s, &b, T0 + image / 10);
			sky = any_sky(image);
			scene_draw(&s, &b, &sky);
			scene_icon(&s, &b, (unsigned long)image, T0 + image / 10);
			tidy = tidy && s.x >= 0 && s.x <= SCENERY_WIDTH - 10
				&& clean_image(s.pixels, FB_WIDTH * FB_HEIGHT, 1)
				&& clean_image(s.text, FINE_WIDTH * FINE_HEIGHT, 0)
				&& clean_image(s.icon, ICON_WIDTH * ICON_HEIGHT, 0);
		}
	}
	CHECK(tidy);
}

/* ========================================================================== */
/*  Real sky                                                                  */
/* ========================================================================== */

/* First sunrise and sunset of a day, in minutes after 0:00 UTC (-1: none) */
static void	sun_times(t_place place, time_t day, int *rise, int *set)
{
	t_sky	sky;
	int		minute;
	int		up;
	int		now_up;

	*rise = -1;
	*set = -1;
	sky_sun(&sky, place, day);
	up = (sky.sun > -0.833);
	minute = 0;
	while (++minute < 24 * 60)
	{
		sky_sun(&sky, place, day + minute * 60);
		now_up = (sky.sun > -0.833);
		if (now_up && !up && *rise < 0)
			*rise = minute;
		if (!now_up && up && *set < 0)
			*set = minute;
		up = now_up;
	}
}

/* Sunrise and sunset as Open-Meteo gives them, to the minute. The sun is
** highest at solar noon, high in summer, never up in a polar night. */
static void	test_sun(void)
{
	t_sky	sky;
	int		rise;
	int		set;

	printf("  real sun\n");
	sun_times((t_place){51.4724, 0.0116}, DEC_21, &rise, &set);
	CHECK(abs(rise - (8 * 60 + 2)) <= 1);
	CHECK(abs(set - (15 * 60 + 53)) <= 1);
	sun_times((t_place){48.8667, 2.3333}, DEC_21, &rise, &set);
	CHECK(abs(rise - (7 * 60 + 42)) <= 2);
	CHECK(abs(set - (15 * 60 + 57)) <= 2);
	sky_sun(&sky, (t_place){51.4724, 0.0116}, DEC_21 + 8 * 3600 + 2 * 60);
	CHECK(fabs(sky.day) < 0.01);
	sky_sun(&sky, (t_place){51.4724, 0.0116}, DEC_21 + 15 * 3600 + 54 * 60);
	CHECK(fabs(sky.day - 1.0) < 0.01 && fabs(sky.night) < 0.01);
	sky_sun(&sky, (t_place){51.4724, 0.0116}, DEC_21);
	CHECK(sky.sun < -50.0 && sky.night > 0.4 && sky.night < 0.6);
	sky_sun(&sky, (t_place){48.8667, 2.3333}, JUNE_21 + 11 * 3600 + 51 * 60);
	CHECK(fabs(sky.sun - 64.6) < 0.3 && fabs(sky.highest - 64.6) < 0.3);
	CHECK_NEAR(sky.day, 0.5);
	sky_sun(&sky, (t_place){-33.8667, 151.2167}, DEC_21);
	CHECK(fabs(sky.highest - 79.6) < 0.3);
	sky_sun(&sky, (t_place){69.65, 18.96}, DEC_21 + 11 * 3600);
	CHECK(sky.highest < 0.0 && sky.sun < 0.0);
	CHECK(isfinite(sky.day) && isfinite(sky.night));
	sky_sun(&sky, (t_place){90.0, 0.0}, JUNE_21);
	CHECK(sky.lowest > 0.0 && isfinite(sky.day) && isfinite(sky.night));
}

/* Open-Meteo's WMO codes */
static void	test_weather_codes(void)
{
	static const int	codes[][2] = {
		{0, WEATHER_CLEAR}, {1, WEATHER_CLEAR}, {2, WEATHER_PARTLY_CLOUDY},
		{3, WEATHER_OVERCAST}, {45, WEATHER_FOG}, {48, WEATHER_FOG},
		{51, WEATHER_DRIZZLE}, {57, WEATHER_DRIZZLE}, {61, WEATHER_RAIN},
		{67, WEATHER_RAIN}, {80, WEATHER_RAIN}, {82, WEATHER_RAIN},
		{71, WEATHER_SNOW}, {77, WEATHER_SNOW}, {85, WEATHER_SNOW},
		{86, WEATHER_SNOW}, {95, WEATHER_STORM}, {99, WEATHER_STORM},
		{-1, WEATHER_UNKNOWN}, {4, WEATHER_UNKNOWN}, {60, WEATHER_UNKNOWN},
		{100, WEATHER_UNKNOWN}
	};
	size_t				i;
	int					ok;

	printf("  weather codes\n");
	ok = 1;
	i = 0;
	while (i < sizeof(codes) / sizeof(codes[0]))
	{
		ok = ok && weather_from_code(codes[i][0]) == (t_weather)codes[i][1];
		i++;
	}
	CHECK(ok);
	CHECK(strcmp(weather_name(WEATHER_STORM), "thunderstorm") == 0);
	CHECK(strcmp(weather_name((t_weather)42), "unknown") == 0);
}

/* Reads ~/.bip/location (here, the test folder): the place is only
** changed by a valid file */
static int	read_place(t_place *p, const char *text)
{
	write_text(path("location"), text);
	return (place_read(p, path("location")));
}

/* ~/.bip/location: two numbers, typed or copied from a map */
static void	test_place_file(void)
{
	t_place	p;

	printf("  location file\n");
	CHECK(read_place(&p, "48.85 2.35\n") == 0);
	CHECK(fabs(p.latitude - 48.85) < 1e-9 && fabs(p.longitude - 2.35) < 1e-9);
	CHECK(read_place(&p, "  -33.8688, 151.2093  \n") == 0);
	CHECK(fabs(p.latitude + 33.8688) < 1e-9);
	CHECK(fabs(p.longitude - 151.2093) < 1e-9);
	p.latitude = 1.0;
	CHECK(read_place(&p, "91 0\n") != 0);
	CHECK(read_place(&p, "45 181\n") != 0);
	CHECK(read_place(&p, "48.85\n") != 0);
	CHECK(read_place(&p, "48.85 2.35 Paris\n") != 0);
	CHECK(read_place(&p, "48,85 2,35\n") != 0);
	CHECK(read_place(&p, "Paris\n") != 0);
	CHECK(read_place(&p, "nan nan\n") != 0);
	CHECK(read_place(&p, "") != 0);
	CHECK(p.latitude == 1.0);
	unlink(path("location"));
	CHECK(place_read(&p, path("location")) != 0);
}

/* zone.tab: "+DDMM+DDDMM" or "+DDMMSS+DDDMMSS" */
static void	test_place_zone(void)
{
	t_place	p;

	printf("  time zone's city\n");
	write_text(path("zone.tab"), "# country\tcoordinates\tTZ\tcomments\n"
		"#XX\t+0101+00101\tEurope/Paris\n"
		"FR\t+4852+00220\tEurope/Paris\n"
		"US\t+404251-0740023\tAmerica/New_York\tEastern (most areas)\n"
		"AU\t-3352+15113\tAustralia/Sydney\tNew South Wales\n"
		"XX\t+48x2+00220\tBroken/Digit\n"
		"XX\t+4852\tBroken/Half\n"
		"XX\t+48520+00220\tBroken/Length\n"
		"XX\t+9952+00220\tBroken/Range\n");
	CHECK(place_from_zone(&p, "Europe/Paris", path("zone.tab")) == 0);
	CHECK(fabs(p.latitude - (48 + 52 / 60.0)) < 1e-9);
	CHECK(fabs(p.longitude - (2 + 20 / 60.0)) < 1e-9);
	CHECK(place_from_zone(&p, "America/New_York", path("zone.tab")) == 0);
	CHECK(fabs(p.latitude - (40 + 42 / 60.0 + 51 / 3600.0)) < 1e-9);
	CHECK(fabs(p.longitude + (74 + 23 / 3600.0)) < 1e-9);
	CHECK(place_from_zone(&p, "Australia/Sydney", path("zone.tab")) == 0);
	CHECK(fabs(p.latitude + (33 + 52 / 60.0)) < 1e-9);
	p.latitude = 1.0;
	CHECK(place_from_zone(&p, "Broken/Digit", path("zone.tab")) != 0);
	CHECK(place_from_zone(&p, "Broken/Half", path("zone.tab")) != 0);
	CHECK(place_from_zone(&p, "Broken/Length", path("zone.tab")) != 0);
	CHECK(place_from_zone(&p, "Broken/Range", path("zone.tab")) != 0);
	CHECK(place_from_zone(&p, "Mars/Olympus", path("zone.tab")) != 0);
	CHECK(place_from_zone(&p, NULL, path("zone.tab")) != 0);
	CHECK(p.latitude == 1.0);
	unlink(path("zone.tab"));
	CHECK(place_from_zone(&p, "Europe/Paris", path("zone.tab")) != 0);
}

/* The noon sky with another weather and sun elevation */
static t_sky	sky_with(t_weather weather, double sun)
{
	t_sky	sky;

	sky = g_noon;
	sky.weather = weather;
	sky.sun = sun;
	return (sky);
}

/* Draws an egg on the right (nothing yellow, out of the way) under a sky */
static void	draw_under(t_scene *s, t_sky sky, int asleep)
{
	t_bip	b;

	bip_new(&b, T0, 3);
	b.asleep = asleep;
	scene_init(s, 3);
	s->x = 150;
	scene_draw(s, &b, &sky);
}

static t_color	pixel(const t_scene *s, int x, int y)
{
	return (s->pixels[y * FB_WIDTH + x]);
}

static int	luma(t_color c)
{
	return (c.r + c.g + c.b);
}

/* Sum of the luma of a row, left of the egg (150 pixels): a few
** raindrops do not change it much */
static int	row_luma(const t_scene *s, int y)
{
	int	x;
	int	sum;

	sum = 0;
	x = -1;
	while (++x < 150)
		sum += luma(pixel(s, x, y));
	return (sum);
}

/* By day the sky is clearly blue, even more when it is sunny; clouds and
** rain make it greyer and darker; orange at sunrise, black at night */
static void	test_sky_colors(void)
{
	static t_scene	s;
	t_color			c;
	t_color			sunny;
	t_color			cloudy;
	int				grey;

	printf("  sky colors\n");
	draw_under(&s, g_noon, 0);
	c = pixel(&s, 1, 0);
	CHECK(c.b >= 200 && c.b >= c.r + 120);
	draw_under(&s, sky_with(WEATHER_CLEAR, 40.0), 0);
	sunny = pixel(&s, 1, 0);
	CHECK(sunny.b - sunny.r > c.b - c.r);
	draw_under(&s, sky_with(WEATHER_OVERCAST, 40.0), 0);
	cloudy = pixel(&s, 1, 0);
	CHECK(cloudy.b - cloudy.r < 60);
	grey = row_luma(&s, 0);
	draw_under(&s, sky_with(WEATHER_STORM, 40.0), 0);
	CHECK(row_luma(&s, 0) < grey);
	draw_under(&s, sky_with(WEATHER_FOG, 40.0), 0);
	c = pixel(&s, 1, 0);
	CHECK(abs(c.r - c.b) < 25 && luma(c) > 300);
	draw_under(&s, sky_with(WEATHER_CLEAR, 0.5), 0);
	c = pixel(&s, 1, GROUND_ROW - 1);
	CHECK(c.r > c.b + 80);
	draw_under(&s, sky_with(WEATHER_UNKNOWN, -30.0), 0);
	CHECK(luma(pixel(&s, 1, 0)) < 30);
	draw_under(&s, sky_with(WEATHER_CLEAR, 40.0), 1);
	CHECK(pixel(&s, 1, 0).b >= 150);
}

/* From night to day, a quarter of a degree of sun never changes the sky
** by more than a few shades: no sudden switch */
static void	test_sky_gradient(void)
{
	static t_scene	s;
	t_color			before[2];
	t_color			c;
	double			sun;
	int				smooth;
	int				row;

	printf("  sky gradient\n");
	smooth = 1;
	sun = -25.0;
	while (sun <= 40.0)
	{
		draw_under(&s, sky_with(WEATHER_UNKNOWN, sun), 0);
		row = -1;
		while (++row < 2)
		{
			c = pixel(&s, 1, row * (GROUND_ROW - 1));
			if (sun > -25.0)
				smooth = smooth && abs(c.r - before[row].r) <= 12
					&& abs(c.g - before[row].g) <= 12
					&& abs(c.b - before[row].b) <= 12;
			before[row] = c;
		}
		sun += 0.25;
	}
	CHECK(smooth);
}

/* Pixels of a color in the scenery, left of the egg (it has white) */
static int	scenery_pixels(const t_scene *s, uint32_t rgb)
{
	return (count_pixels(s, rgb, 0, 0, 150, FB_HEIGHT));
}

/* The sun rises from the ground on the left, is highest at noon, sets on
** the right; clouds hide it. The moon and the stars come out at night. */
static void	test_sun_and_moon(void)
{
	static t_scene	s;
	t_sky			sky;

	printf("  sun and moon\n");
	draw_under(&s, g_noon, 0);
	CHECK(count_pixels(&s, SUN_YELLOW, 90, 0, 24, 7) > 20);
	sky = sky_with(WEATHER_UNKNOWN, 0.0);
	sky.day = 0.0;
	draw_under(&s, sky, 0);
	CHECK(count_pixels(&s, SUN_YELLOW, 0, GROUND_ROW - 3, 8, 3) > 5);
	CHECK(count_pixels(&s, SUN_YELLOW, 0, 0, SCENERY_WIDTH, GROUND_ROW - 3)
		== 0);
	sky.day = 1.0;
	draw_under(&s, sky, 0);
	CHECK(count_pixels(&s, SUN_YELLOW, SCENERY_WIDTH - 8, GROUND_ROW - 3, 8, 3)
		> 5);
	sky.sun = -1.0;
	sky.day = 0.5;
	draw_under(&s, sky, 0);
	CHECK(scenery_pixels(&s, SUN_YELLOW) == 0);
	draw_under(&s, sky_with(WEATHER_OVERCAST, 40.0), 0);
	CHECK(scenery_pixels(&s, SUN_YELLOW) == 0);
	sky = sky_with(WEATHER_CLEAR, -30.0);
	sky.night = 0.5;
	draw_under(&s, sky, 0);
	CHECK(count_pixels(&s, MOON_GREY, 90, 0, 24, 12) > 10);
	CHECK(scenery_pixels(&s, STAR_DIM) + scenery_pixels(&s, STAR_BRIGHT)
		>= 10);
	sky.weather = WEATHER_OVERCAST;
	draw_under(&s, sky, 0);
	CHECK(scenery_pixels(&s, MOON_GREY) == 0);
	CHECK(scenery_pixels(&s, STAR_DIM) + scenery_pixels(&s, STAR_BRIGHT) == 0);
	sky = sky_with(WEATHER_CLEAR, -5.0);
	draw_under(&s, sky, 0);
	CHECK(scenery_pixels(&s, STAR_DIM) + scenery_pixels(&s, STAR_BRIGHT) <= 3);
}

/* Rain, snow (white ground too) and lightning, only with their weather */
static void	test_weather_drawing(void)
{
	static t_scene	s;
	t_bip			b;
	t_sky			sky;

	printf("  rain, snow, lightning\n");
	draw_under(&s, sky_with(WEATHER_RAIN, 40.0), 0);
	CHECK(scenery_pixels(&s, RAIN_DAY) > 20);
	draw_under(&s, sky_with(WEATHER_CLEAR, 40.0), 0);
	CHECK(scenery_pixels(&s, RAIN_DAY) == 0);
	CHECK(scenery_pixels(&s, SNOW_DAY) == 0);
	CHECK(scenery_pixels(&s, WHITE) == 0);
	draw_under(&s, sky_with(WEATHER_SNOW, 40.0), 0);
	CHECK(count_pixels(&s, SNOW_DAY, 0, 0, SCENERY_WIDTH, GROUND_ROW) > 20);
	CHECK(count_pixels(&s, SNOW_DAY, 0, GROUND_ROW, 100, 1) == 100);
	bip_new(&b, T0, 3);
	sky = sky_with(WEATHER_STORM, 40.0);
	scene_init(&s, 3);
	s.x = 150;
	s.image = LIGHTNING_TEST_FRAME;
	scene_draw(&s, &b, &sky);
	CHECK(scenery_pixels(&s, WHITE) > 5);
	s.image += 10;
	scene_draw(&s, &b, &sky);
	CHECK(scenery_pixels(&s, WHITE) == 0);
}

/* CPU: share of non-idle ticks, even when a counter wraps around */
static void	test_cpu_percent(void)
{
	t_cpu_ticks	before;
	t_cpu_ticks	after;

	memset(&before, 0, sizeof(before));
	after = before;
	CHECK_NEAR(cpu_percent(&before, &after), 0.0);
	after.state[CPU_STATE_IDLE] = 75;
	after.state[CPU_STATE_USER] = 20;
	after.state[CPU_STATE_SYSTEM] = 5;
	CHECK_NEAR(cpu_percent(&before, &after), 25.0);
	before.state[CPU_STATE_USER] = UINT32_MAX - 9;
	after.state[CPU_STATE_USER] = 15;
	CHECK_NEAR(cpu_percent(&before, &after), 28.5714);
}

/* The real Mac: the kernel answers, with believable values */
static void	test_usage(void)
{
	t_cpu_ticks	before;
	t_cpu_ticks	after;
	uint64_t	used;
	uint64_t	total;

	CHECK(cpu_read(&before) == 0);
	usleep(100000);
	CHECK(cpu_read(&after) == 0);
	CHECK(memcmp(&before, &after, sizeof(before)) != 0);
	CHECK(cpu_percent(&before, &after) >= 0.0);
	CHECK(cpu_percent(&before, &after) <= 100.0);
	CHECK(memory_read(&used, &total) == 0);
	CHECK(used > 0 && used < total);
}

/* ========================================================================== */

int	main(void)
{
	if (mkdtemp(g_dir) == NULL)
	{
		perror("mkdtemp");
		return (1);
	}
	printf("Tests of Bip's engine\n");
	test_egg();
	test_decline();
	test_absence();
	test_clock_backwards();
	test_apple();
	test_ball();
	test_pat();
	test_sleep();
	test_poop();
	test_commits();
	test_xp_gained();
	test_levels();
	test_evolution();
	test_mood();
	test_write_read();
	test_template();
	test_old_french_save();
	test_corrupt_file();
	test_restart();
	test_commits_file();
	test_directory();
	test_sprites();
	test_touch();
	test_xp_bar();
	test_xp_label();
	test_gauge_percent();
	test_xp_text();
	test_fireworks();
	test_level_up();
	test_crown();
	test_render();
	test_sun();
	test_weather_codes();
	test_place_file();
	test_place_zone();
	test_sky_colors();
	test_sky_gradient();
	test_sun_and_moon();
	test_weather_drawing();
	test_cpu_percent();
	test_usage();
	if (rmdir(g_dir) != 0)
		perror("rmdir (test files left over)");
	printf("%d checks, %d failure(s)\n", g_tests, g_failures);
	return (g_failures != 0);
}
