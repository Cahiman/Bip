/*
** bip.h — Types, constants and prototypes of Bip's engine.
**
** The engine is pure C, with no dependency on Cocoa: it handles the stats,
** the actions, the passing of time, evolution and the save file.
** Every game rule is tuned here, in the constants below.
**
** Time is always the real time in seconds (a time_t, like what time(NULL)
** returns). The engine never reads the clock itself: "now" is passed as a
** parameter, which makes it testable.
*/

#ifndef BIP_H
# define BIP_H

# include <stddef.h>
# include <stdint.h>
# include <time.h>

/* ========================================================================== */
/*  Game rules                                                                */
/* ========================================================================== */

/* ----- Time units, in seconds ----- */
# define MINUTE						60
# define HOUR						(60 * MINUTE)
# define DAY						(24 * HOUR)

/* ----- Stats: from 0 to STAT_MAX ----- */
# define STAT_MAX					100.0
# define FOOD_DURATION				(16 * HOUR)	/* from 100 to 0 */
# define HAPPINESS_DURATION			(24 * HOUR)	/* from 100 to 0 */
# define ENERGY_DURATION			(16 * HOUR)	/* from 100 to 0, awake */
# define SLEEP_DURATION				(3 * HOUR)	/* from 0 to 100, asleep */

/* Stats of a freshly hatched baby */
# define HATCH_FOOD					80.0
# define HATCH_HAPPINESS			80.0
# define HATCH_ENERGY				100.0

/* ----- Actions ----- */
# define APPLE_GAIN					25.0	/* food */
# define APPLE_MAX_FOOD				95.0	/* refuses the apple above this */
# define BALL_GAIN					15.0	/* happiness */
# define BALL_COST					5.0		/* energy spent per game */
# define BALL_MIN_ENERGY			15.0	/* refuses the ball below this */
# define PAT_GAIN					3.0		/* happiness */
# define PAT_DELAY					10		/* one pat counted every 10 s */
# define XP_ACTION					1		/* apple, ball or pat */

/* ----- Sleep ----- */
/* Falls asleep on its own when energy drops below this threshold, and wakes
** up on its own when it is back to STAT_MAX. The lamp forces either one. */
# define SLEEP_THRESHOLD			10.0

/* ----- Poop ----- */
# define POOP_CHANCE				3				/* 1 meal in 3 on average */
# define POOP_DELAY					(2 * MINUTE)	/* time after the meal */
# define POOP_HAPPINESS_FACTOR		2.0		/* happiness drops 2 × faster */

/* ----- Git commits ----- */
# define COMMIT_GAIN				15.0	/* happiness */
# define XP_COMMIT					10
# define MAX_COMMITS_PER_HOUR		10		/* rewarded commits per hour */
# define NO_COMMIT_DELAY			(48 * HOUR)
# define NO_COMMIT_HAPPINESS_FACTOR	2.0		/* happiness drops 2 × faster */

/* ----- Evolution ----- */
# define HATCH_TAPS					5
# define XP_ADULT					100		/* the baby grows up right away */
# define XP_PER_HOUR				1		/* aging: XP per hour since hatching */
# define XP_PER_LEVEL				100		/* adult: XP from level 1 to 2… */
# define XP_LEVEL_STEP				10		/* …and 10 more for each next one */
# define MAX_LEVEL					9999
# define CROWN_LEVEL				10		/* the adult gets its crown */

/* ----- Mood ----- */
# define SULK_THRESHOLD				15.0	/* sulks if a stat is below */
# define NEED_THRESHOLD				30.0	/* "!" on the icon below this */
# define REACTION_DURATION			3		/* length of a reaction, in s */

/* ----- Passing of time ----- */
# define ABSENCE_MIN				MINUTE	/* gap from which time is caught up */
# define ABSENCE_FLOOR				10.0	/* an absence never goes below */
# define SIMULATION_STEP			MINUTE	/* long gaps are cut into steps */

/* ========================================================================== */
/*  Types                                                                     */
/* ========================================================================== */

typedef enum e_stage
{
	STAGE_EGG,
	STAGE_BABY,
	STAGE_ADULT
}	t_stage;

/* Short animation triggered by an event */
typedef enum e_reaction
{
	REACTION_NONE,
	REACTION_EAT,
	REACTION_PLAY,
	REACTION_HAPPY,			/* pat, cleaning: hearts */
	REACTION_REFUSE,
	REACTION_SHAKE,			/* the egg gets a tap */
	REACTION_HATCH,
	REACTION_EVOLUTION,
	REACTION_COMMIT			/* rewarded commit: hearts, fireworks */
}	t_reaction;

/* What an action did */
typedef enum e_result
{
	RES_IGNORED,			/* nothing happens (egg, asleep, too soon…) */
	RES_OK,
	RES_REFUSED				/* Bip refuses: not hungry, too tired */
}	t_result;

/* What loading the save file did */
typedef enum e_load
{
	LOAD_OK,
	LOAD_MISSING,			/* no file: new egg */
	LOAD_CORRUPT			/* unreadable file: set aside, new egg */
}	t_load;

/*
** Bip's whole state. The "saved" fields are written to ~/.bip/save.
** A timestamp of 0 means "never".
** The 0/1 fields are ints to keep them simple to save.
*/
typedef struct s_bip
{
	/* --- saved --- */
	int			stage;				/* STAGE_EGG, STAGE_BABY or STAGE_ADULT */
	double		food;				/* 0 to 100, 100 = well fed */
	double		happiness;			/* 0 to 100 */
	double		energy;				/* 0 to 100 */
	int			asleep;				/* 1 if Bip is asleep */
	int			poop;				/* 1 if a poop is lying around */
	int			xp;					/* XP earned (aging adds more) */
	int			egg_taps;			/* taps received by the egg */
	int			hour_commits;		/* rewarded commits in the current hour */
	time_t		hatched_at;			/* when it left the egg */
	time_t		last_update;		/* last pass through bip_advance */
	time_t		last_commit;
	time_t		commit_hour_start;	/* start of the current commit hour */
	time_t		last_pat;
	time_t		poop_due;			/* time when the poop will appear */
	uint32_t	seed;				/* state of the pseudo-random generator */
	/* --- short-lived, not saved --- */
	int			reaction;			/* REACTION_… being played */
	time_t		reaction_start;
	int			xp_gained;			/* last XP gain ("+10xp") */
	time_t		xp_gained_at;		/* when it happened */
}	t_bip;

/* ========================================================================== */
/*  bip.c: game rules                                                         */
/* ========================================================================== */

/* Creates a brand new egg. The (non-zero) seed makes randomness repeatable */
void			bip_new(t_bip *b, time_t now, uint32_t seed);

/* Makes time pass until "now". A gap of more than one minute (Mac off,
** asleep, app closed) is caught up without going below 10.
** If the clock went backwards, the gap is ignored. */
void			bip_advance(t_bip *b, time_t now);

/* Player actions (each one makes time pass first) */
t_result		bip_apple(t_bip *b, time_t now);
t_result		bip_ball(t_bip *b, time_t now);
t_result		bip_lamp(t_bip *b, time_t now);
t_result		bip_pat(t_bip *b, time_t now);		/* tap on Bip */
t_result		bip_clean(t_bip *b, time_t now);	/* tap on the poop */

/* Rewards commits; returns how many were counted */
int				bip_commits(t_bip *b, int count, time_t now);

/* Mood, for the rendering */
int				bip_sulks(const t_bip *b);
int				bip_needs_care(const t_bip *b);	/* "!" on the icon */
t_reaction		bip_reaction(const t_bip *b, time_t now);

/* XP gained less than REACTION_DURATION seconds ago, otherwise 0. Gains
** within the same second add up (two apples: 2). */
int				bip_xp_recent(const t_bip *b, time_t now);

/* All of Bip's XP: earned, plus XP_PER_HOUR per hour of age since it
** hatched (counted up to its last bip_advance) */
int				bip_xp(const t_bip *b);

/* Level: 0 for the egg and the baby. The adult starts at level 1 (100 XP);
** going from level n to n + 1 takes XP_PER_LEVEL + (n - 1) × XP_LEVEL_STEP:
** 100 XP, then 110, 120… (200 XP: level 2, 310 XP: level 3). */
int				bip_level(const t_bip *b);

/* Progress toward the next step, in % (0 to 100): adulthood for the baby,
** the next level for the adult */
int				bip_progress(const t_bip *b);

/* ========================================================================== */
/*  save.c: files in ~/.bip                                                   */
/* ========================================================================== */

/* Builds ~/.bip/<name> (and creates ~/.bip if needed). 0 if all went well */
int				bip_path(char *path, size_t size, const char *name);

/* Writes the save file (temporary file, then rename). 0 if all went well */
int				save_write(const t_bip *b, const char *path);

/* Reads the save file without changing anything on disk */
t_load			save_read(t_bip *b, const char *path);

/* Reads the save file and catches up the elapsed time. If the file is
** missing or corrupt, creates an egg (and keeps the old file as
** <path>.old). */
t_load			save_load(t_bip *b, const char *path,
					time_t now, uint32_t seed);

/* Reads the commits file: renames it, counts its lines, deletes it.
** Returns the number of commits found. */
int				commits_read(const char *path);

/* "xorshift" pseudo-random generator, shared by bip.c and render.c */
uint32_t		rng(uint32_t *state);

/* ========================================================================== */
/*  sky.c: the real sun and the real weather                                  */
/* ========================================================================== */

/* Weather shown in the sky */
typedef enum e_weather
{
	WEATHER_UNKNOWN,		/* no forecast (offline): a couple of clouds */
	WEATHER_CLEAR,
	WEATHER_PARTLY_CLOUDY,
	WEATHER_OVERCAST,
	WEATHER_FOG,
	WEATHER_DRIZZLE,
	WEATHER_RAIN,
	WEATHER_SNOW,
	WEATHER_STORM
}	t_weather;

/* A place on Earth, in degrees (north and east are positive) */
typedef struct s_place
{
	double		latitude;
	double		longitude;
}	t_place;

/* What the rendering needs to draw the sky */
typedef struct s_sky
{
	double		sun;			/* sun elevation, in degrees (< 0: set) */
	double		highest;		/* its elevation at today's solar noon */
	double		lowest;			/* …and at solar midnight */
	double		day;			/* 0 at sunrise, 1 at sunset */
	double		night;			/* 0 at sunset, 1 at the next sunrise */
	t_weather	weather;
}	t_sky;

/* The sun seen from a place at a given time (weather left untouched) */
void			sky_sun(t_sky *sky, t_place place, time_t now);

/* Weather of a WMO code (the one Open-Meteo gives) */
t_weather		weather_from_code(int code);
const char		*weather_name(t_weather weather);

/* Reads "latitude longitude" (~/.bip/location). 0 if valid */
int				place_read(t_place *place, const char *path);

/* Coordinates of a time zone's main city, from zone.tab. 0 if found */
int				place_from_zone(t_place *place, const char *zone,
					const char *zone_tab);

/* ========================================================================== */
/*  render.c: drawing into the framebuffer                                    */
/* ========================================================================== */

/*
** The world is FB_WIDTH × FB_HEIGHT logical pixels; one logical pixel is
** 1.5 pt on the Touch Bar. If the item does not show up, reduce FB_WIDTH:
** only the scenery shrinks, gauges and buttons stay on the right.
*/
# define FB_WIDTH			320
# define FB_HEIGHT			20
# define PT_PER_PIXEL		1.5

/*
** A finer layer for the small text of the gauges, drawn over the world:
** 3 fine pixels for 2 world pixels (a fine pixel is 1 pt, 2 pixels of the
** Touch Bar's screen). Transparent, except for the text.
*/
# define FINE_WIDTH			(FB_WIDTH * 3 / 2)
# define FINE_HEIGHT		(FB_HEIGHT * 3 / 2)
# define NB_BUTTONS			3			/* apple, ball, lamp */
# define BUTTON_WIDTH		28
# define GAUGES_WIDTH		40
# define BUTTONS_START		(FB_WIDTH - NB_BUTTONS * BUTTON_WIDTH)
# define GAUGES_START		(BUTTONS_START - GAUGES_WIDTH)
# define SCENERY_WIDTH		GAUGES_START	/* columns 0 to 195 */

/* Control Strip icon */
# define ICON_WIDTH			22
# define ICON_HEIGHT		20

# define FRAMES_PER_SECOND	10			/* while the world is visible */

/* One pixel: red, green, blue, opacity (in this order in memory) */
typedef struct s_color
{
	uint8_t		r;
	uint8_t		g;
	uint8_t		b;
	uint8_t		a;
}	t_color;

/* A surface to draw on: the world or the icon */
typedef struct s_canvas
{
	t_color		*pixels;
	int			width;
	int			height;
}	t_canvas;

/* A firework rocket: it rises, then bursts */
# define NB_ROCKETS			4			/* one per quarter of the sky */

typedef struct s_rocket
{
	int				x;				/* launch column */
	int				height;			/* row where it bursts */
	uint32_t		color;			/* 0xRRGGBB */
	unsigned long	start;			/* launch frame; 0: no rocket */
}	t_rocket;

/* Everything the rendering keeps from one frame to the next (never saved) */
typedef struct s_scene
{
	t_color			pixels[FB_HEIGHT * FB_WIDTH];	/* the world */
	t_color			text[FINE_HEIGHT * FINE_WIDTH];	/* the fine layer */
	t_color			icon[ICON_HEIGHT * ICON_WIDTH];
	unsigned long	image;			/* frames animated since launch */
	double			x;				/* Bip's left column */
	int				direction;		/* 1: to the right, -1: to the left */
	int				pause;			/* frames of standing still left */
	int				poop_x;			/* left column of the poop */
	int				poop_placed;
	int				button;			/* last pressed button */
	int				press;			/* frames of the press effect left */
	int				reaction_seen;	/* last reaction noticed */
	time_t			reaction_start;
	unsigned long	reaction_frame;	/* frame where that reaction started */
	t_rocket		rockets[NB_ROCKETS];
	int				xp_shown;		/* gain on display ("+10xp") */
	time_t			xp_gained_at;	/* its time, to spot a new one */
	unsigned long	xp_frame;		/* frame where the text appeared */
	int				level_seen;		/* level on display; -1: not seen yet */
	unsigned long	level_up_frame;	/* frame of the last level-up */
	uint32_t		rng;
}	t_scene;

void			scene_init(t_scene *s, uint32_t seed);

/* Moves the animation forward one frame: Bip walks, stops, reacts */
void			scene_animate(t_scene *s, const t_bip *b, time_t now);

/* Draws the world into s->pixels, under the given sky, and the gauges'
** small text into s->text */
void			scene_draw(t_scene *s, const t_bip *b, const t_sky *sky);

/* Draws the icon into s->icon, on a transparent background
** (image: counter at 2 frames/s) */
void			scene_icon(t_scene *s, const t_bip *b, unsigned long image,
					time_t now);

/* A tap in logical coordinates: button, poop, Bip, or nothing */
t_result		scene_touch(t_scene *s, t_bip *b, int x, int y,
					time_t now);

/* Text right of the XP bar: "58%", the progress toward the next step
** (empty for the egg) */
void			xp_label(const t_bip *b, char *text, size_t size);

/* Drawing tools, also used by make preview */
void			canvas_sprite(t_canvas *t, const char *const *sprite,
					int x, int y, int mirror);
int				sprite_width(const char *const *sprite);
int				sprite_height(const char *const *sprite);

#endif
