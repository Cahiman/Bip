/*
** save.c — Bip's files in ~/.bip.
**
** The save file is a "key=value" text file, one line per field:
**
**     # Bip save file
**     version=1
**     stage=1
**     food=87.250000
**     ...
**
** Decimal numbers are written with a dot (C locale, the default one for a
** C program or a Cocoa app).
**
** Everything is first written to <path>.tmp, then rename() puts it in
** place of the old file in one go: a crash in the middle of writing never
** leaves a half-written save file.
*/

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "bip.h"

#define SAVE_VERSION	"1"

/* ========================================================================== */
/*  Description of the saved fields                                           */
/* ========================================================================== */

typedef enum e_type
{
	T_REAL,			/* double, between min and max */
	T_INT,			/* int, between min and max */
	T_TIME,			/* time_t, positive or zero */
	T_SEED			/* uint32_t, non-zero */
}	t_type;

typedef struct s_field
{
	const char	*key;		/* name in the file */
	const char	*old_key;	/* name in saves written before the English
							** translation (NULL: same name) */
	t_type		type;
	size_t		position;	/* where the field is in t_bip (offsetof) */
	long		min;
	long		max;
}	t_field;

/*
** FIELD(food, "faim", ...) gives { "food", "faim", ..., offsetof(t_bip, food),
** ... }: the key in the file is always the field's name in t_bip. The
** second name is the old French key, still accepted when reading so that
** older saves keep working. To save a new field, add one line here.
*/
#define FIELD(name, old, type, min, max) \
	{#name, old, type, offsetof(t_bip, name), min, max}

static const t_field	g_fields[] = {
	FIELD(stage, "stade", T_INT, STAGE_EGG, STAGE_ADULT),
	FIELD(food, "faim", T_REAL, 0, (long)STAT_MAX),
	FIELD(happiness, "joie", T_REAL, 0, (long)STAT_MAX),
	FIELD(energy, "energie", T_REAL, 0, (long)STAT_MAX),
	FIELD(asleep, "dort", T_INT, 0, 1),
	FIELD(poop, "crotte", T_INT, 0, 1),
	FIELD(xp, NULL, T_INT, 0, INT_MAX),
	FIELD(egg_taps, "taps_oeuf", T_INT, 0, HATCH_TAPS),
	FIELD(hour_commits, "commits_fenetre", T_INT, 0, MAX_COMMITS_PER_HOUR),
	FIELD(hatched_at, "eclosion", T_TIME, 0, 0),
	FIELD(last_update, "derniere_maj", T_TIME, 0, 0),
	FIELD(last_commit, "dernier_commit", T_TIME, 0, 0),
	FIELD(commit_hour_start, "fenetre_commits", T_TIME, 0, 0),
	FIELD(last_pat, "derniere_caresse", T_TIME, 0, 0),
	FIELD(poop_due, "crotte_prevue", T_TIME, 0, 0),
	FIELD(seed, "graine", T_SEED, 0, 0),
};

#define NB_FIELDS	(sizeof(g_fields) / sizeof(g_fields[0]))

/* Each field read sets one bit (plus one bit for "version") */
_Static_assert(NB_FIELDS < 31, "too many fields for the bit mask");
#define VERSION_BIT	(1u << NB_FIELDS)
#define ALL_READ	((1u << (NB_FIELDS + 1)) - 1)

/* ========================================================================== */
/*  Paths                                                                     */
/* ========================================================================== */

/* dest = path + suffix; returns 0 if it fits in PATH_MAX */
static int	add_suffix(char *dest, const char *path, const char *suffix)
{
	int	n;

	n = snprintf(dest, PATH_MAX, "%s%s", path, suffix);
	return (n < 0 || n >= PATH_MAX);
}

/* Home folder: $HOME, or the account's one if HOME is empty */
static const char	*home_dir(void)
{
	const char		*home;
	struct passwd	*account;

	home = getenv("HOME");
	if (home != NULL && home[0] != '\0')
		return (home);
	account = getpwuid(getuid());
	if (account == NULL)
		return (NULL);
	return (account->pw_dir);
}

int	bip_path(char *path, size_t size, const char *name)
{
	const char	*home;
	int			n;

	home = home_dir();
	if (home == NULL)
		return (-1);
	n = snprintf(path, size, "%s/.bip", home);
	if (n < 0 || (size_t)n >= size)
		return (-1);
	if (mkdir(path, 0755) != 0 && errno != EEXIST)
		return (-1);
	n = snprintf(path, size, "%s/.bip/%s", home, name);
	return (n < 0 || (size_t)n >= size);
}

/* ========================================================================== */
/*  Writing                                                                   */
/* ========================================================================== */

/* Writes one "key=value" line for a field */
static void	write_field(FILE *f, const t_bip *b, const t_field *c)
{
	const char	*address;

	address = (const char *)b + c->position;
	if (c->type == T_REAL)
		fprintf(f, "%s=%.6f\n", c->key, *(const double *)address);
	else if (c->type == T_INT)
		fprintf(f, "%s=%d\n", c->key, *(const int *)address);
	else if (c->type == T_TIME)
		fprintf(f, "%s=%lld\n", c->key,
			(long long)*(const time_t *)address);
	else
		fprintf(f, "%s=%u\n", c->key, *(const uint32_t *)address);
}

static void	write_content(FILE *f, const t_bip *b)
{
	size_t	i;

	fprintf(f, "# Bip save file\n");
	fprintf(f, "version=%s\n", SAVE_VERSION);
	i = 0;
	while (i < NB_FIELDS)
		write_field(f, b, &g_fields[i++]);
}

int	save_write(const t_bip *b, const char *path)
{
	char	temp_path[PATH_MAX];
	FILE	*f;
	int		failed;

	if (add_suffix(temp_path, path, ".tmp") != 0)
		return (-1);
	f = fopen(temp_path, "w");
	if (f == NULL)
		return (-1);
	write_content(f, b);
	failed = ferror(f) || fflush(f) != 0 || fsync(fileno(f)) != 0;
	if (fclose(f) != 0 || failed || rename(temp_path, path) != 0)
	{
		unlink(temp_path);
		return (-1);
	}
	return (0);
}

/* ========================================================================== */
/*  Reading                                                                   */
/* ========================================================================== */

/* The whole text must be a number: "12" yes, "12abc" or "" no */
static int	text_to_real(const char *text, double *count)
{
	char	*end;

	*count = strtod(text, &end);
	return (end == text || *end != '\0' || !isfinite(*count));
}

static int	text_to_integer(const char *text, long long *count)
{
	char	*end;

	errno = 0;
	*count = strtoll(text, &end, 10);
	return (end == text || *end != '\0' || errno == ERANGE);
}

static int	integer_in_range(const t_field *c, long long n)
{
	if (c->type == T_INT)
		return (n >= c->min && n <= c->max);
	if (c->type == T_TIME)
		return (n >= 0);
	return (n >= 1 && n <= UINT32_MAX);
}

/* Stores an already checked integer at its place in t_bip */
static void	store_integer(char *address, t_type type, long long n)
{
	if (type == T_INT)
		*(int *)address = (int)n;
	else if (type == T_TIME)
		*(time_t *)address = (time_t)n;
	else
		*(uint32_t *)address = (uint32_t)n;
}

/* Reads the value of a field; returns 0 if it is valid */
static int	read_field(t_bip *b, const t_field *c, const char *text)
{
	char		*address;
	double		real;
	long long	integer;

	address = (char *)b + c->position;
	if (c->type == T_REAL)
	{
		if (text_to_real(text, &real) || real < c->min || real > c->max)
			return (-1);
		*(double *)address = real;
		return (0);
	}
	if (text_to_integer(text, &integer) || !integer_in_range(c, integer))
		return (-1);
	store_integer(address, c->type, integer);
	return (0);
}

/* The current key, or the old French one */
static int	key_matches(const t_field *f, const char *key)
{
	return (strcmp(key, f->key) == 0
		|| (f->old_key != NULL && strcmp(key, f->old_key) == 0));
}

/*
** Parses a "key=value" line (without its \n); returns 0 if it is valid.
** Blank lines, comments (#) and unknown keys are ignored. Each field read
** sets its bit in *seen.
*/
static int	read_line(t_bip *b, char *line, uint32_t *seen)
{
	char	*equal;
	size_t	i;

	if (line[0] == '\0' || line[0] == '#')
		return (0);
	equal = strchr(line, '=');
	if (equal == NULL)
		return (-1);
	*equal = '\0';
	if (strcmp(line, "version") == 0)
	{
		*seen |= VERSION_BIT;
		return (strcmp(equal + 1, SAVE_VERSION) != 0);
	}
	i = 0;
	while (i < NB_FIELDS && !key_matches(&g_fields[i], line))
		i++;
	if (i == NB_FIELDS)
		return (0);
	*seen |= 1u << i;
	return (read_field(b, &g_fields[i], equal + 1));
}

/*
** Reads the whole file; returns 0 if it is valid and complete.
** getline() reads each line in full, whatever its length (it grows the
** buffer by itself, which is freed at the end).
*/
static int	read_file(FILE *f, t_bip *b)
{
	char		*line;
	size_t		capacity;
	ssize_t		length;
	uint32_t	seen;
	int			failed;

	line = NULL;
	capacity = 0;
	seen = 0;
	failed = 0;
	while (!failed && (length = getline(&line, &capacity, f)) > 0)
	{
		if (line[length - 1] == '\n')
			line[length - 1] = '\0';
		failed = read_line(b, line, &seen);
	}
	free(line);
	if (failed || ferror(f) || seen != ALL_READ)
		return (-1);
	return (0);
}

t_load	save_read(t_bip *b, const char *path)
{
	FILE	*f;
	t_bip	loaded;
	int		failed;

	f = fopen(path, "r");
	if (f == NULL && errno == ENOENT)
		return (LOAD_MISSING);
	if (f == NULL)
		return (LOAD_CORRUPT);
	memset(&loaded, 0, sizeof(loaded));
	failed = read_file(f, &loaded);
	fclose(f);
	if (failed)
		return (LOAD_CORRUPT);
	*b = loaded;
	return (LOAD_OK);
}

/* Moves a corrupt file aside to <path>.old */
static void	set_aside(const char *path)
{
	char	old_path[PATH_MAX];

	if (add_suffix(old_path, path, ".old") == 0)
		rename(path, old_path);
}

t_load	save_load(t_bip *b, const char *path, time_t now, uint32_t seed)
{
	t_load	result;

	result = save_read(b, path);
	if (result == LOAD_OK)
	{
		bip_advance(b, now);
		return (result);
	}
	if (result == LOAD_CORRUPT)
		set_aside(path);
	bip_new(b, now, seed);
	return (result);
}

/* ========================================================================== */
/*  Commits                                                                   */
/* ========================================================================== */

/* Counts the non-blank lines of a file, then deletes it */
static int	count_then_delete(const char *path)
{
	FILE	*f;
	int		c;
	int		rows;
	int		blank_line;

	f = fopen(path, "r");
	if (f == NULL)
		return (0);
	rows = 0;
	blank_line = 1;
	while ((c = fgetc(f)) != EOF)
	{
		if (c == '\n')
		{
			rows += !blank_line;
			blank_line = 1;
		}
		else if (!isspace(c))
			blank_line = 0;
	}
	rows += !blank_line;
	fclose(f);
	unlink(path);
	return (rows);
}

/*
** The git hook appends one line to <path> on every commit. The file is
** renamed before being read: a commit arriving during the read simply
** creates a new file, read the next second. A copy left over by an
** interrupted read is counted too.
*/
int	commits_read(const char *path)
{
	char	copy_path[PATH_MAX];
	int		total;

	if (add_suffix(copy_path, path, ".reading") != 0)
		return (0);
	total = count_then_delete(copy_path);
	if (rename(path, copy_path) == 0)
		total += count_then_delete(copy_path);
	return (total);
}
