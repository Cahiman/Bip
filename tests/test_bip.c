/*
** test_bip.c — Tests of Bip's engine (make test).
**
** Each test_…() checks one game rule. Time is simulated: chosen times are
** passed to the engine, without ever really waiting.
** Test files are created in tests/tmp_XXXXXX, then deleted.
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "bip.h"
#include "sprites.h"

/* Any starting time (December 2025) */
#define T0			((time_t)1766000000)
#define TOLERANCE	0.05

/* ========================================================================== */
/*  Tiny test framework                                                       */
/* ========================================================================== */

static int	g_tests;
static int	g_failures;
static char	g_dir[] = "tests/tmp_XXXXXX";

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
	bip_advance(&b, T0 + 3 * HOUR);
	CHECK_NEAR(b.energy, 50.0);
	CHECK(b.asleep);
	bip_advance(&b, T0 + 6 * HOUR + MINUTE);
	CHECK(!b.asleep);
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

	printf("  evolution\n");
	b = baby();
	b.xp = XP_ADULT;
	bip_advance(&b, T0 + ADULT_AGE - MINUTE);
	CHECK(b.stage == STAGE_BABY);
	bip_advance(&b, T0 + ADULT_AGE);
	CHECK(b.stage == STAGE_ADULT);
	CHECK(bip_reaction(&b, T0 + ADULT_AGE) == REACTION_EVOLUTION);
	b = baby();
	b.xp = XP_ADULT - 1;
	bip_advance(&b, T0 + 4 * DAY);
	CHECK(b.stage == STAGE_BABY);
	CHECK(bip_pat(&b, T0 + 4 * DAY) == RES_OK);
	CHECK(b.stage == STAGE_ADULT);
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

/* Levels: 0 before adulthood, then one every XP_PER_LEVEL */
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
	b.xp = 1234;
	CHECK(bip_level(&b) == 12 && bip_progress(&b) == 34);
	b.xp = 60;
	CHECK(bip_level(&b) == 1 && bip_progress(&b) == 60);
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
	expected_chars = "+0123456789xp";
	while (*expected_chars != '\0')
	{
		found = 0;
		i = 0;
		while (i < sizeof(g_font) / sizeof(g_font[0]))
			found |= (g_font[i++].ch == *expected_chars);
		check(found, "glyph present for \"+Nxp\"", __LINE__);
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

/* The XP bar is the 4th gauge; its middle row is counted */
#define XP_ROW	(FB_HEIGHT - 3)

/* Purple pixels of the XP bar */
static int	xp_bar_pixels(t_scene *s, const t_bip *b)
{
	scene_draw(s, b, 12 * 60);
	return (count_pixels(s, XP_BAR, GAUGES_START, XP_ROW, GAUGES_WIDTH, 1));
}

/* Pixels of the level number (below the gauge icons) */
static int	level_number_pixels(t_scene *s, const t_bip *b)
{
	scene_draw(s, b, 12 * 60);
	return (count_pixels(s, XP_TEXT, GAUGES_START, FB_HEIGHT - 5, 7, 5));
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
	CHECK(full >= 20);
	b.xp = XP_ADULT / 2;
	CHECK(xp_bar_pixels(&s, &b) == full / 2);
	b.xp = XP_ADULT * 3;
	CHECK(xp_bar_pixels(&s, &b) == full);
	b.stage = STAGE_ADULT;
	b.xp = XP_PER_LEVEL;
	CHECK(xp_bar_pixels(&s, &b) == 0);
	b.xp = 2 * XP_PER_LEVEL + XP_PER_LEVEL / 2;
	CHECK(xp_bar_pixels(&s, &b) == full / 2);
	b.xp = XP_PER_LEVEL;
	CHECK(level_number_pixels(&s, &b) > 0);
	b.xp = 12 * XP_PER_LEVEL;
	CHECK(level_number_pixels(&s, &b) > level_number_pixels(&s,
			&(t_bip){.stage = STAGE_ADULT, .xp = XP_PER_LEVEL}));
	b.xp = 150 * XP_PER_LEVEL;
	CHECK(level_number_pixels(&s, &b) == level_number_pixels(&s,
			&(t_bip){.stage = STAGE_ADULT, .xp = 99 * XP_PER_LEVEL}));
}

/* Animates n frames at the given time, then draws */
static void	animate(t_scene *s, const t_bip *b, int images, time_t now)
{
	while (images-- > 0)
		scene_animate(s, b, now);
	scene_draw(s, b, 12 * 60);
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
			GAUGES_WIDTH, 1) >= 20);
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

/* Wherever Bip is, rockets go up in the sky at least 20 pixels away */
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
			ok = ok && s.rockets[i].start != 0 && s.rockets[i].x >= 10
				&& s.rockets[i].x < SCENERY_WIDTH - 10
				&& abs(s.rockets[i].x - center) >= 20;
	}
	return (ok);
}

/* A commit launches fireworks in the sky, away from Bip, then everything
** goes back to normal. Bip is asleep: it does not move, so the scenes can be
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
	b.xp = 5 * XP_PER_LEVEL;
	scene_animate(&s, &b, T0 + 100);
	CHECK(s.level_seen == 5 && s.level_up_frame == s.image - 2);
	scene_init(&other, 7);
	scene_init(&s, 7);
	b.xp = XP_PER_LEVEL;
	animate(&s, &b, 3, T0 + 100);
	b.xp = 99 * XP_PER_LEVEL;
	animate(&other, &b, 3, T0 + 100);
	CHECK(same_scenery(&s, &other, 0));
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

/* Thousands of frames with random taps: nothing may overflow */
static void	test_render(void)
{
	static t_scene	s;
	t_bip			b;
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
			scene_draw(&s, &b, (image * 7) % (24 * 60));
			scene_icon(&s, &b, (unsigned long)image, T0 + image / 10);
			tidy = tidy && s.x >= 0 && s.x <= SCENERY_WIDTH - 10
				&& clean_image(s.pixels, FB_WIDTH * FB_HEIGHT, 1)
				&& clean_image(s.icon, ICON_WIDTH * ICON_HEIGHT, 0);
		}
	}
	CHECK(tidy);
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
	test_xp_text();
	test_fireworks();
	test_level_up();
	test_render();
	if (rmdir(g_dir) != 0)
		perror("rmdir (test files left over)");
	printf("%d checks, %d failure(s)\n", g_tests, g_failures);
	return (g_failures != 0);
}
