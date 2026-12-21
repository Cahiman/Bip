/*
** render.c — Draws the world and the icon into pixel arrays.
**
** Drawing order of the world, from back to front:
**   sky (gradient, stars, sun or moon, clouds, rain, snow or fog),
**   fireworks, ground, poop, Bip, effects (apple, ball, hearts…), "+10xp"
**   text, then the gauges, the XP gauge and the buttons on the right.
**
** The sky follows the real sun and weather that main.m passes in (sky.c
** computes them).
**
** The drawings live in sprites.h; this file only decides what to draw and
** where. No dependency on Cocoa: main.m displays the resulting pixels.
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bip.h"
#include "sprites.h"

/* ----- Animation settings (in frames, 10 frames = 1 s) ----- */
#define WALK_SPEED			0.5		/* pixels per frame */
#define PAUSE_CHANCE		80		/* 1 chance in 80 of stopping */
#define TURN_CHANCE			150		/* 1 chance in 150 of turning around */
#define PAUSE_MIN			20
#define PAUSE_MAX			60
#define REACTION_FRAMES		(REACTION_DURATION * FRAMES_PER_SECOND)
#define PRESS_FRAMES		3		/* a button lights up for 0.3 s */
#define TAP_MARGIN			5		/* finger tolerance, in pixels */
#define GROUND_Y			(FB_HEIGHT - 1)	/* ground row */
#define GAUGE_X				(GAUGES_START + 7)
#define GAUGE_LENGTH		(GAUGES_WIDTH - 8)
#define GAUGE_MEDIUM_MIN	60.0	/* yellow below, red below 30 */
#define GAUGE_SPACING		5		/* rows between two bars */
#define MAX_SHOWN_LEVEL		99		/* two digits at most */
#define PERCENT_WIDTH		10		/* "100%" in the fine layer */
#define BAR_LENGTH			(GAUGE_LENGTH - PERCENT_WIDTH - 2)
#define XP_FLASH_FRAMES		4		/* frames where the bar lights up */
#define LEVEL_UP_FRAMES		20		/* a level-up lasts 2 s */
#define TEXT_FRAMES			15		/* "+10xp" stays 1.5 s… */
#define TEXT_BLINK			5		/* …and blinks at the end */
#define ROCKET_RISE			6		/* frames to rise */
#define ROCKET_BURST		20		/* frames of the burst */
#define ROCKET_INTERVAL		5		/* frames between two launches */
#define BURST_RADIUS		34.0	/* pixels: the burst spills out of the sky */
#define BURST_DIRECTIONS	32		/* sparks per ring (2 rings) */
#define TRAIL_STEP			6.0		/* one more trail point every 6 pixels */
#define BIP_CLEARANCE		14		/* rockets rise this far from Bip */
#define SHOW_LIGHT			55		/* % of light the sky keeps, fireworks */
#define SHOW_FADE			5		/* frames to dim the sky, and back */
#define NB_STARS			18
#define NB_CLOUDS			8
#define ORB_SINK			4.0		/* degrees under the horizon per height */
#define SLEEP_LIGHT			70		/* percent of light left, lamp off */
#define RAIN_PAUSE			12		/* frames, at most, between two falls */
#define SNOW_SLOWNESS		3		/* frames per pixel, at least */
#define LIGHTNING_PERIOD	83		/* frames between two flashes */
#define LIGHTNING_FRAMES	2
#define LIGHTNING_GLOW		0.55	/* how white the sky turns */

enum e_action
{
	ACTION_APPLE,
	ACTION_BALL,
	ACTION_LAMP
};

/* ========================================================================== */
/*  Drawing tools                                                             */
/* ========================================================================== */

static t_color	rgb(uint32_t value)
{
	t_color	c;

	c.r = (value >> 16) & 0xff;
	c.g = (value >> 8) & 0xff;
	c.b = value & 0xff;
	c.a = 0xff;
	return (c);
}

/* Blends two colors: step = 0 gives a, step = total gives b */
static t_color	blend(uint32_t a, uint32_t b, int step, int total)
{
	t_color	ca;
	t_color	cb;

	ca = rgb(a);
	cb = rgb(b);
	ca.r += (cb.r - ca.r) * step / total;
	ca.g += (cb.g - ca.g) * step / total;
	ca.b += (cb.b - ca.b) * step / total;
	return (ca);
}

/* Value kept between low and high (low if it is not a number) */
static double	clamp(double value, double low, double high)
{
	return (fmax(low, fmin(high, value)));
}

/* Color channel kept between 0 and 255 */
static uint8_t	channel(int value)
{
	if (value < 0)
		return (0);
	if (value > 255)
		return (255);
	return ((uint8_t)value);
}

/* Mixes two colors: amount = 0 gives a, 1 gives b */
static t_color	mix(t_color a, t_color b, double amount)
{
	amount = clamp(amount, 0.0, 1.0);
	a.r = (uint8_t)(a.r + (b.r - a.r) * amount + 0.5);
	a.g = (uint8_t)(a.g + (b.g - a.g) * amount + 0.5);
	a.b = (uint8_t)(a.b + (b.b - a.b) * amount + 0.5);
	return (a);
}

/* A color at "percent" of its brightness */
static t_color	shade(t_color c, int percent)
{
	c.r = channel(c.r * percent / 100);
	c.g = channel(c.g * percent / 100);
	c.b = channel(c.b * percent / 100);
	return (c);
}

/* Rounds to the nearest integer, negative numbers included */
static int	round_nearest(double value)
{
	if (value < 0)
		return (-(int)(-value + 0.5));
	return ((int)(value + 0.5));
}

/* Color of a sprite letter; magenta if it is not in the palette */
static t_color	letter_color(char letter)
{
	size_t	i;

	i = 0;
	while (i < sizeof(g_palette) / sizeof(g_palette[0]))
	{
		if (g_palette[i].letter == letter)
			return (rgb(g_palette[i].rgb));
		i++;
	}
	return (rgb(0xff00ff));
}

/* Colors one pixel; anything outside the canvas is ignored */
static void	point(t_canvas *t, int x, int y, t_color c)
{
	if (x < 0 || y < 0 || x >= t->width || y >= t->height)
		return ;
	t->pixels[y * t->width + x] = c;
}

static void	rectangle(t_canvas *t, int x, int y, int width, int height,
				t_color c)
{
	int	i;
	int	j;

	j = 0;
	while (j < height)
	{
		i = 0;
		while (i < width)
			point(t, x + i++, y + j, c);
		j++;
	}
}

/* Mixes one pixel of the canvas with a color (fog) */
static void	veil(t_canvas *t, int x, int y, t_color c, double amount)
{
	t_color	*pixel;

	if (x < 0 || y < 0 || x >= t->width || y >= t->height)
		return ;
	pixel = &t->pixels[y * t->width + x];
	*pixel = mix(*pixel, c, amount);
}

/* Halves the brightness (greyed-out button) */
static void	darken(t_canvas *t, int x, int y, int width, int height)
{
	t_color	*c;
	int		i;
	int		j;

	j = (y < 0) ? -y : 0;
	while (j < height && y + j < t->height)
	{
		i = (x < 0) ? -x : 0;
		while (i < width && x + i < t->width)
		{
			c = &t->pixels[(y + j) * t->width + x + i];
			c->r /= 2;
			c->g /= 2;
			c->b /= 2;
			i++;
		}
		j++;
	}
}

int	sprite_width(const char *const *sprite)
{
	return ((int)strlen(sprite[0]));
}

int	sprite_height(const char *const *sprite)
{
	int	height;

	height = 0;
	while (sprite[height] != NULL)
		height++;
	return (height);
}

/* Draws a sprite, top left corner at (x, y), flipped if mirror */
void	canvas_sprite(t_canvas *t, const char *const *sprite, int x, int y,
			int mirror)
{
	int	width;
	int	i;
	int	j;
	int	column;

	width = sprite_width(sprite);
	j = 0;
	while (sprite[j] != NULL)
	{
		i = 0;
		while (sprite[j][i] != '\0')
		{
			column = i;
			if (mirror)
				column = width - 1 - i;
			if (sprite[j][i] != '.')
				point(t, x + column, y + j, letter_color(sprite[j][i]));
			i++;
		}
		j++;
	}
}

/* Draws a sprite with its colors at "percent" of their brightness (clouds) */
static void	lit_sprite(t_canvas *t, const char *const *sprite, int x, int y,
				int percent)
{
	int	i;
	int	j;

	j = 0;
	while (sprite[j] != NULL)
	{
		i = 0;
		while (sprite[j][i] != '\0')
		{
			if (sprite[j][i] != '.')
				point(t, x + i, y + j,
					shade(letter_color(sprite[j][i]), percent));
			i++;
		}
		j++;
	}
}

/* ========================================================================== */
/*  Sky and ground                                                            */
/* ========================================================================== */

/*
** How each weather looks: colors more vivid or greyer, clouds, rain or
** snow, and whether the sun, the moon and the stars show through.
*/
typedef struct s_look
{
	int		saturation;		/* percent: 100 unchanged, more is more vivid */
	int		light;			/* brightness, percent */
	int		clouds;			/* how many clouds (at most NB_CLOUDS) */
	int		cloud_light;	/* brightness of the clouds by day, percent */
	int		drops;			/* raindrops */
	int		flakes;			/* snowflakes */
	int		orbs;			/* 1: the sun and the moon show */
	int		stars;			/* percent of the stars that show */
}	t_look;

static const t_look	g_looks[] = {
	[WEATHER_UNKNOWN] = {100, 100, 2, 100, 0, 0, 1, 100},
	[WEATHER_CLEAR] = {135, 105, 0, 100, 0, 0, 1, 100},
	[WEATHER_PARTLY_CLOUDY] = {100, 100, 4, 100, 0, 0, 1, 50},
	[WEATHER_OVERCAST] = {30, 85, 8, 80, 0, 0, 0, 0},
	[WEATHER_FOG] = {15, 95, 0, 0, 0, 0, 0, 0},
	[WEATHER_DRIZZLE] = {30, 80, 6, 70, 18, 0, 0, 0},
	[WEATHER_RAIN] = {25, 70, 8, 60, 45, 0, 0, 0},
	[WEATHER_SNOW] = {20, 95, 6, 90, 0, 36, 0, 0},
	[WEATHER_STORM] = {20, 55, 8, 45, 60, 0, 0, 0},
};

/* Clouds: small (1) or big (0), starting column, frames per pixel moved,
** row. The first two are the clouds of an unknown weather. */
static const int	g_clouds[NB_CLOUDS][4] = {
	{0, 40, 30, 1}, {1, 150, 45, 5}, {0, 100, 38, 0}, {1, 10, 52, 3},
	{0, 170, 34, 4}, {1, 70, 41, 0}, {0, 130, 47, 6}, {1, 200, 36, 2},
};

static const t_look	*look_of(t_weather weather)
{
	if ((unsigned int)weather >= sizeof(g_looks) / sizeof(g_looks[0]))
		weather = WEATHER_UNKNOWN;
	return (&g_looks[weather]);
}

/* Light of day: 0 once the sun is 6° below the horizon, 1 from 6° above */
static double	day_light(const t_sky *sky)
{
	return (clamp((sky->sun + 6.0) / 12.0, 0.0, 1.0));
}

/* Colors of the sky for this sun elevation, before the weather */
static void	sky_tints(double sun, t_color *top, t_color *bottom)
{
	const t_sky_tint	*a;
	const t_sky_tint	*b;
	size_t				i;
	double				amount;

	i = 0;
	while (i + 2 < sizeof(g_sky_tints) / sizeof(g_sky_tints[0])
		&& sun > g_sky_tints[i + 1].sun)
		i++;
	a = &g_sky_tints[i];
	b = &g_sky_tints[i + 1];
	amount = (sun - a->sun) / (b->sun - a->sun);
	*top = mix(rgb(a->top), rgb(b->top), amount);
	*bottom = mix(rgb(a->bottom), rgb(b->bottom), amount);
}

/* The weather on a color: more vivid or greyer, brighter or darker */
static t_color	weathered(t_color c, const t_look *look)
{
	int	grey;

	grey = (c.r + c.g + c.b) / 3;
	c.r = channel((grey + (c.r - grey) * look->saturation / 100)
			* look->light / 100);
	c.g = channel((grey + (c.g - grey) * look->saturation / 100)
			* look->light / 100);
	c.b = channel((grey + (c.b - grey) * look->saturation / 100)
			* look->light / 100);
	return (c);
}

/* Vertical gradient, lighter near the ground; whiter during lightning */
static void	draw_background(t_canvas *t, const t_sky *sky,
				const t_look *look, int flash)
{
	t_color	top;
	t_color	bottom;
	int		y;

	sky_tints(sky->sun, &top, &bottom);
	top = weathered(top, look);
	bottom = weathered(bottom, look);
	if (flash)
	{
		top = mix(top, rgb(LIGHTNING_FLASH), LIGHTNING_GLOW);
		bottom = mix(bottom, rgb(LIGHTNING_FLASH), LIGHTNING_GLOW);
	}
	y = 0;
	while (y < GROUND_Y)
	{
		rectangle(t, 0, y, SCENERY_WIDTH, 1,
			mix(top, bottom, (double)y / (GROUND_Y - 1)));
		y++;
	}
}

/*
** Sun or moon. course: 0 when it rises (on the left), 1 when it sets (on
** the right); just beyond, it is out of the scenery. height: 0 on the
** horizon (half hidden by the ground), 1 at its highest of the day; below
** 0 it is gone.
*/
static void	draw_orb(t_canvas *t, const char *const *orb, double course,
				double height)
{
	int	horizon;
	int	x;
	int	y;

	horizon = GROUND_Y - sprite_height(orb) / 2;
	x = round_nearest(clamp(course, -0.05, 1.05)
			* (SCENERY_WIDTH - sprite_width(orb)));
	y = round_nearest(horizon * (1.0 - clamp(height, -1.0, 1.0)));
	canvas_sprite(t, orb, x, y, 0);
}

/* Height of an orb for draw_orb. Below the horizon it sinks fast: gone
** 1° below, like the real sun (the sprite is much bigger than it). */
static double	orb_height(double elevation, double highest)
{
	if (elevation >= 0.0)
		return (elevation / highest);
	return (elevation / ORB_SINK);
}

/* The real sun; the moon takes the opposite path, during the night */
static void	draw_orbs(t_canvas *t, const t_sky *sky)
{
	if (sky->highest > 0.0)
		draw_orb(t, SUN, sky->day, orb_height(sky->sun, sky->highest));
	if (sky->lowest < 0.0 && sky->sun < 0.0)
		draw_orb(t, MOON, sky->night, sky->sun / sky->lowest);
}

/* Stars at fixed places; each one twinkles on its own cycle. They come
** out one by one as dusk deepens. */
static void	draw_stars(t_canvas *t, const t_sky *sky, const t_look *look,
				unsigned long image)
{
	int	count;
	int	i;
	int	x;
	int	y;

	count = (int)(NB_STARS * clamp((-sky->sun - 4.0) / 8.0, 0.0, 1.0))
		* look->stars / 100;
	i = 0;
	while (i < count)
	{
		x = (i * 47 + 13) % SCENERY_WIDTH;
		y = (i * 5 + 1) % 12;
		if ((image / 7 + (unsigned long)i * 3) % 10 == 0)
			point(t, x, y, rgb(STAR_BRIGHT));
		else
			point(t, x, y, rgb(STAR_DIM));
		i++;
	}
}

/* Clouds slowly drifting to the right, dark at night */
static void	draw_clouds(t_canvas *t, const t_look *look, double light,
				unsigned long image)
{
	unsigned long	cycle;
	int				percent;
	int				i;
	int				x;

	cycle = SCENERY_WIDTH + 12;
	percent = look->cloud_light * (25 + (int)(75.0 * light)) / 100;
	i = 0;
	while (i < look->clouds && i < NB_CLOUDS)
	{
		x = (int)((image / (unsigned long)g_clouds[i][2]
					+ (unsigned long)g_clouds[i][1]) % cycle) - 10;
		lit_sprite(t, g_clouds[i][0] ? SMALL_CLOUD : CLOUD, x,
			g_clouds[i][3], percent);
		i++;
	}
}

/* A random-looking number for a pair (a raindrop, one of its falls):
** always the same for the same pair, so nothing has to be kept */
static unsigned long	noise(int a, unsigned long b)
{
	uint32_t	h;

	h = (uint32_t)a * 0x9e3779b1u ^ ((uint32_t)b + 0x7f4a7c15u);
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return (h);
}

/*
** Raindrops: two-pixel streaks pushed left by the wind. Each drop has its
** own speed (2 or 3 pixels per frame), its own pause before falling again
** and a new random column at every fall: the rain never falls in step.
*/
static void	draw_rain(t_canvas *t, int drops, double light,
				unsigned long image)
{
	t_color			c;
	unsigned long	period;
	unsigned long	time;
	int				i;
	int				y;

	c = mix(rgb(RAIN_NIGHT), rgb(RAIN_DAY), light);
	i = -1;
	while (++i < drops)
	{
		period = GROUND_Y / 2 + 1 + noise(i, 0) % RAIN_PAUSE;
		time = image + noise(i, 1);
		y = (int)(time % period) * (2 + (int)(noise(i, 2) % 2)) - 1;
		if (y >= GROUND_Y)
			continue ;
		point(t, (int)(noise(i, time / period + 3) % SCENERY_WIDTH) - y / 3,
			y, c);
		if (y + 1 < GROUND_Y)
			point(t, (int)(noise(i, time / period + 3) % SCENERY_WIDTH)
				- y / 3, y + 1, c);
	}
}

/* Snowflakes: falling slowly, each at its own pace, swaying from side to
** side, from a new random column at every fall */
static void	draw_snow(t_canvas *t, int flakes, double light,
				unsigned long image)
{
	t_color			c;
	unsigned long	slowness;
	unsigned long	time;
	unsigned long	phase;
	int				i;

	c = mix(rgb(SNOW_NIGHT), rgb(SNOW_DAY), light);
	i = -1;
	while (++i < flakes)
	{
		slowness = SNOW_SLOWNESS + noise(i, 0) % 3;
		time = image + noise(i, 1);
		phase = (time / 6) % 4;
		point(t, (int)(noise(i, time / (slowness * GROUND_Y) + 3)
				% (SCENERY_WIDTH - 1)) + (phase == 1 || phase == 2),
			(int)(time / slowness % GROUND_Y), c);
	}
}

/* Fog: everything behind Bip fades into grey, thicker near the ground,
** in slowly drifting bands */
static void	draw_fog(t_canvas *t, double light, unsigned long image)
{
	t_color	fog;
	double	amount;
	int		drift;
	int		x;
	int		y;

	fog = mix(rgb(FOG_NIGHT), rgb(FOG_DAY), light);
	drift = (int)(image / 6 % 48);
	y = -1;
	while (++y < GROUND_Y)
	{
		x = -1;
		while (++x < SCENERY_WIDTH)
		{
			amount = 0.3 + 0.4 * y / GROUND_Y;
			if ((x + drift + y * 5) % 48 < 20)
				amount += 0.15;
			veil(t, x, y, fog, amount);
		}
	}
}

/* Thunderstorm: about every 8 s, a bolt and a flash for two frames */
static int	lightning(const t_sky *sky, unsigned long image)
{
	return (sky->weather == WEATHER_STORM
		&& (image + LIGHTNING_PERIOD / 2) % LIGHTNING_PERIOD
		< LIGHTNING_FRAMES);
}

static void	draw_sky(t_canvas *t, const t_sky *sky, unsigned long image)
{
	const t_look	*look;
	double			light;
	int				flash;

	look = look_of(sky->weather);
	light = day_light(sky);
	flash = lightning(sky, image);
	draw_background(t, sky, look, flash);
	draw_stars(t, sky, look, image);
	if (look->orbs)
		draw_orbs(t, sky);
	draw_clouds(t, look, light, image);
	if (flash)
		canvas_sprite(t, LIGHTNING, (int)((image / LIGHTNING_PERIOD * 61
					+ 30) % (SCENERY_WIDTH - 20)) + 10, 3, 0);
	draw_rain(t, look->drops, light, image);
	draw_snow(t, look->flakes, light, image);
	if (sky->weather == WEATHER_FOG)
		draw_fog(t, light, image);
}

/* A row of dirt (or snow) and a few tufts of grass, darker at night */
static void	draw_ground(t_canvas *t, const t_sky *sky)
{
	double	light;
	t_color	ground;
	t_color	grass;
	int		x;

	light = day_light(sky);
	ground = mix(rgb(GROUND_NIGHT), rgb(GROUND_DAY), light);
	if (sky->weather == WEATHER_SNOW)
		ground = mix(rgb(SNOW_NIGHT), rgb(SNOW_DAY), light);
	grass = mix(rgb(GRASS_NIGHT), rgb(GRASS_DAY), light);
	rectangle(t, 0, GROUND_Y, SCENERY_WIDTH, 1, ground);
	x = 0;
	while (x < SCENERY_WIDTH)
	{
		if ((x * 7 + 3) % 11 < 2)
			point(t, x, GROUND_Y - 1, grass);
		x++;
	}
}

/* The whole scenery tinted with a color (a firework's flash) */
static void	veil_scenery(t_canvas *t, t_color c, double amount)
{
	int	x;
	int	y;

	y = -1;
	while (++y < t->height)
	{
		x = -1;
		while (++x < SCENERY_WIDTH)
			veil(t, x, y, c, amount);
	}
}

/* Lamp off: the scenery gets darker, but stays lit by the real sky */
static void	dim_scenery(t_canvas *t, int percent)
{
	t_color	*c;
	int		x;
	int		y;

	y = -1;
	while (++y < t->height)
	{
		x = -1;
		while (++x < SCENERY_WIDTH)
		{
			c = &t->pixels[y * t->width + x];
			*c = shade(*c, percent);
		}
	}
}

/* ========================================================================== */
/*  Choosing Bip's sprite                                                     */
/* ========================================================================== */

/* Reaction being played, or REACTION_NONE */
static t_reaction	current_reaction(const t_scene *s)
{
	if (s->image - s->reaction_frame >= REACTION_FRAMES)
		return (REACTION_NONE);
	return ((t_reaction)s->reaction_seen);
}

/* Number of frames since the reaction started */
static unsigned long	reaction_age(const t_scene *s)
{
	return (s->image - s->reaction_frame);
}

/* True during the 2 s following a level-up */
static int	leveling_up(const t_scene *s)
{
	return (s->level_up_frame != 0
		&& s->image - s->level_up_frame < LEVEL_UP_FRAMES);
}

static const char *const	*egg_sprite(const t_bip *b)
{
	if (b->egg_taps == 0)
		return (EGG);
	if (b->egg_taps < HATCH_TAPS - 2)
		return (EGG_CRACKED);
	return (EGG_BROKEN);
}

/* The poses of the current stage (baby or adult) */
/* The baby's poses, the adult's, or from level 10 the crowned adult's */
static const char *const *const	*poses(const t_bip *b)
{
	if (b->stage == STAGE_BABY)
		return (g_poses_baby);
	if (bip_level(b) >= CROWN_LEVEL)
		return (g_poses_crowned);
	return (g_poses_adult);
}

static int	bip_width(const t_bip *b)
{
	if (b->stage == STAGE_EGG)
		return (sprite_width(EGG));
	return (sprite_width(poses(b)[POSE_IDLE]));
}

/* The pose depends on what Bip is doing, by order of priority */
static t_pose	choose_pose(const t_scene *s, const t_bip *b)
{
	t_reaction	r;

	r = current_reaction(s);
	if (b->asleep)
		return (POSE_SLEEP);
	if (r == REACTION_EAT && (reaction_age(s) / 3) % 2 == 0)
		return (POSE_EAT);
	if (r == REACTION_EAT)
		return (POSE_IDLE);
	if (r == REACTION_PLAY)
		return (POSE_PLAY);
	if (r == REACTION_HAPPY || r == REACTION_COMMIT
		|| r == REACTION_HATCH || r == REACTION_EVOLUTION)
		return (POSE_HAPPY);
	if (r == REACTION_REFUSE || bip_sulks(b))
		return (POSE_SULK);
	if (s->pause == 0 && (s->image / 3) % 2 == 1)
		return (POSE_WALK);
	if (s->pause > 0 && s->image % 40 < 2)
		return (POSE_BLINK);
	return (POSE_IDLE);
}

static const char *const	*sprite_bip(const t_scene *s, const t_bip *b)
{
	if (b->stage == STAGE_EGG)
		return (egg_sprite(b));
	return (poses(b)[choose_pose(s, b)]);
}

/* Small moves: the egg wobbles, Bip shakes its head or hops */
static void	offset(const t_scene *s, const t_bip *b, int *dx, int *dy)
{
	t_reaction		r;
	unsigned long	age;

	r = current_reaction(s);
	age = reaction_age(s);
	*dx = 0;
	*dy = 0;
	if ((r == REACTION_SHAKE || r == REACTION_REFUSE) && age < 8)
		*dx = (age % 2) ? 1 : -1;
	else if (b->stage == STAGE_EGG && s->image % 50 < 4)
		*dx = (s->image % 2) ? 1 : -1;
	else if (r == REACTION_PLAY && (age / 2) % 2 == 0)
		*dy = -1;
}

/* ========================================================================== */
/*  Bip and its effects                                                       */
/* ========================================================================== */

/* Two hearts rising next to it */
static void	draw_hearts(t_canvas *t, int x, int width, unsigned long age)
{
	canvas_sprite(t, HEART, x + width, 8 - (int)(age / 3), 0);
	if (age >= 10)
		canvas_sprite(t, HEART, x - 5, 10 - (int)((age - 10) / 3), 0);
}

/* Sparkles blinking around it */
static void	draw_sparkles(t_canvas *t, int x, int width, unsigned long age)
{
	if ((age / 2) % 2 == 0)
	{
		canvas_sprite(t, SPARKLE, x - 4, 4, 0);
		canvas_sprite(t, SPARKLE, x + width + 1, 10, 0);
	}
	else
	{
		canvas_sprite(t, SPARKLE, x - 3, 12, 0);
		canvas_sprite(t, SPARKLE, x + width, 2, 0);
	}
}

/* The ball bounces in front of it */
static void	draw_ball(t_canvas *t, int front, unsigned long age)
{
	static const int	heights[] = {0, 3, 5, 6, 6, 5, 3, 0};

	canvas_sprite(t, SMALL_BALL, front, GROUND_Y - 4 - heights[age % 8], 0);
}

static void	draw_effects(t_canvas *t, const t_scene *s, int x, int width)
{
	t_reaction		r;
	unsigned long	age;
	int				front;

	r = current_reaction(s);
	age = reaction_age(s);
	front = x + width + 1;
	if (s->direction < 0)
		front = x - 6;
	if (r == REACTION_EAT && age < 2 * FRAMES_PER_SECOND)
		canvas_sprite(t, SMALL_APPLE, front, GROUND_Y - 5, 0);
	if (r == REACTION_PLAY)
		draw_ball(t, front, age);
	if (r == REACTION_HAPPY || r == REACTION_COMMIT
		|| r == REACTION_EVOLUTION)
		draw_hearts(t, x, width, age);
	if (r == REACTION_EVOLUTION || r == REACTION_HATCH)
		draw_sparkles(t, x, width, age);
	else if (leveling_up(s))
		draw_sparkles(t, x, width, s->image - s->level_up_frame);
	if (r == REACTION_HATCH)
	{
		canvas_sprite(t, SHELL, x - 6, GROUND_Y - 3, 0);
		canvas_sprite(t, SHELL, x + width + 1, GROUND_Y - 3, 1);
	}
}

static void	draw_bip(t_canvas *t, const t_scene *s, const t_bip *b)
{
	const char *const	*sprite;
	int					dx;
	int					dy;

	sprite = sprite_bip(s, b);
	offset(s, b, &dx, &dy);
	canvas_sprite(t, sprite, (int)s->x + dx,
		GROUND_Y - sprite_height(sprite) + dy, s->direction < 0);
	draw_effects(t, s, (int)s->x, sprite_width(sprite));
}

/* "z"s drifting up while it sleeps */
static void	draw_zzz(t_canvas *t, const t_scene *s, const t_bip *b)
{
	int	start_x;
	int	phase;

	start_x = (int)s->x + bip_width(b) - 2;
	phase = (int)(s->image % 40);
	canvas_sprite(t, SMALL_Z, start_x + phase / 8, 9 - phase / 5, 0);
	phase = (int)((s->image + 20) % 40);
	canvas_sprite(t, SMALL_Z, start_x + phase / 8, 9 - phase / 5, 0);
}

/* ========================================================================== */
/*  Fireworks (on every commit)                                               */
/* ========================================================================== */

/*
** Launch column of rocket i: one rocket per quarter of the sky, so that
** together they cover all of it, but never right behind Bip
*/
static int	launch_column(t_scene *s, int i)
{
	int	zone;
	int	x;
	int	center;

	zone = SCENERY_WIDTH / NB_ROCKETS;
	x = i * zone + zone / 4 + (int)(rng(&s->rng) % (unsigned int)(zone / 2));
	center = (int)s->x + 8;
	if (abs(x - center) >= BIP_CLEARANCE)
		return (x);
	x = (x < center) ? center - BIP_CLEARANCE : center + BIP_CLEARANCE;
	if (x < 0)
		x = center + BIP_CLEARANCE;
	if (x >= SCENERY_WIDTH)
		x = center - BIP_CLEARANCE;
	return (x);
}

/* Prepares NB_ROCKETS rockets, launched one after the other */
static void	launch_fireworks(t_scene *s)
{
	int	i;

	i = 0;
	while (i < NB_ROCKETS)
	{
		s->rockets[i].x = launch_column(s, i);
		s->rockets[i].height = 5 + (int)(rng(&s->rng) % 5);
		s->rockets[i].color = g_firework_colors[rng(&s->rng)
			% (sizeof(g_firework_colors) / sizeof(g_firework_colors[0]))];
		s->rockets[i].start = s->image + 1 + i * ROCKET_INTERVAL;
		i++;
	}
}

/* The rocket rises from the ground to its height, followed by a trail */
static void	draw_rise(t_canvas *t, const t_rocket *rocket, int age)
{
	int	y;

	y = GROUND_Y - 1 - (GROUND_Y - 1 - rocket->height) * age / ROCKET_RISE;
	point(t, rocket->x, y + 2, blend(FIREWORK_TRAIL, 0x000000, 1, 2));
	point(t, rocket->x, y + 1, rgb(FIREWORK_TRAIL));
	point(t, rocket->x, y, rgb(FIREWORK_HEAD));
}

/* Radius of the burst: it opens fast, then slows down, up to BURST_RADIUS:
** wider than the sky is tall, so it spills out of the frame */
static double	burst_radius(int age)
{
	double	remaining;

	remaining = 1.0 - (double)age / (ROCKET_BURST - 1);
	return (1.0 + (BURST_RADIUS - 1.0) * (1.0 - remaining * remaining));
}

/* Direction of spark k: the inner ring sits between the outer sparks */
static double	spark_angle(int k)
{
	return ((k % BURST_DIRECTIONS + 0.5 * (k >= BURST_DIRECTIONS))
		* 2.0 * M_PI / BURST_DIRECTIONS);
}

/* Speed of spark k, from 0 to 1: the outer ones (first BURST_DIRECTIONS)
** are fast, the inner ones slower; each one a little different */
static double	spark_speed(const t_rocket *rocket, int k)
{
	double	luck;

	luck = (double)(noise(k, rocket->color) % 1000) / 1000.0;
	if (k < BURST_DIRECTIONS)
		return (0.8 + 0.2 * luck);
	return (0.3 + 0.4 * luck);
}

/*
** Spark k of the burst, with a trail that grows longer as it flies away
** (the burst is a bit flattened, and falls as it ages): the outer sparks
** reach the edges, the inner ones, paler, fill the middle. The trail and,
** at the end, the whole spark melt into the sky instead of turning dark.
*/
static void	draw_spark(t_canvas *t, const t_rocket *rocket, int k, int age)
{
	double	radius;
	double	opacity;
	double	r;
	t_color	c;
	int		j;

	radius = burst_radius(age) * spark_speed(rocket, k);
	c = rgb(rocket->color);
	if (k >= BURST_DIRECTIONS)
		c = blend(rocket->color, FIREWORK_HEAD, 1, 2);
	opacity = 1.0;
	if (age >= ROCKET_BURST - 6)
		opacity = 1.0 - (age - (ROCKET_BURST - 6) + 1) / 7.0;
	j = 1 + (int)(radius / TRAIL_STEP);
	while (--j >= 0)
	{
		r = radius - 1.5 * j;
		veil(t, rocket->x + round_nearest(cos(spark_angle(k)) * r),
			rocket->height + round_nearest(sin(spark_angle(k)) * r * 0.75
				+ age * age * 0.03),
			c, opacity * (1.0 - j / (2.0 + radius / TRAIL_STEP)));
	}
}

/* A white flash, then the spray; at the end, only one spark in two,
** alternating: they twinkle */
static void	draw_burst(t_canvas *t, const t_rocket *rocket, int age)
{
	int	k;

	if (age < 2)
	{
		rectangle(t, rocket->x - 2 * age, rocket->height, 1 + 4 * age, 1,
			rgb(FIREWORK_HEAD));
		rectangle(t, rocket->x, rocket->height - age, 1, 1 + 2 * age,
			rgb(FIREWORK_HEAD));
		return ;
	}
	k = -1;
	while (++k < 2 * BURST_DIRECTIONS)
		if (age < ROCKET_BURST - 6 || (k + age) % 2 == 0)
			draw_spark(t, rocket, k, age);
}

/* Frame where the show ends: the last rocket's burst is over */
static unsigned long	show_end(const t_scene *s)
{
	return (s->rockets[NB_ROCKETS - 1].start + ROCKET_RISE + ROCKET_BURST);
}

/*
** While the rockets fly, the sky dims (so they show, even at noon), and
** each burst lights the whole sky with its color for a moment
*/
static void	light_sky(t_canvas *t, const t_scene *s)
{
	const t_rocket	*rocket;
	unsigned long	in;
	unsigned long	out;
	int				i;

	if (s->rockets[0].start == 0 || s->image < s->rockets[0].start
		|| s->image >= show_end(s))
		return ;
	in = s->image - s->rockets[0].start;
	out = show_end(s) - s->image;
	if (out < in)
		in = out;
	if (in > SHOW_FADE)
		in = SHOW_FADE;
	dim_scenery(t, 100 - (100 - SHOW_LIGHT) * (int)in / SHOW_FADE);
	i = -1;
	while (++i < NB_ROCKETS)
	{
		rocket = &s->rockets[i];
		in = s->image - rocket->start;
		if (s->image >= rocket->start && in >= ROCKET_RISE
			&& in < ROCKET_RISE + 3)
			veil_scenery(t, rgb(rocket->color),
				0.25 - 0.08 * (double)(in - ROCKET_RISE));
	}
}

static void	draw_fireworks(t_canvas *t, const t_scene *s)
{
	const t_rocket	*rocket;
	unsigned long	age;
	int				i;

	light_sky(t, s);
	i = 0;
	while (i < NB_ROCKETS)
	{
		rocket = &s->rockets[i++];
		if (rocket->start == 0 || s->image < rocket->start)
			age = ROCKET_RISE + ROCKET_BURST;
		else
			age = s->image - rocket->start;
		if (age < ROCKET_RISE)
			draw_rise(t, rocket, (int)age);
		else if (age < ROCKET_RISE + ROCKET_BURST)
			draw_burst(t, rocket, (int)age - ROCKET_RISE);
	}
}

/* ========================================================================== */
/*  "+10xp" text                                                              */
/* ========================================================================== */

static const t_glyph	*glyph(char ch)
{
	size_t	i;

	i = 0;
	while (i < sizeof(g_font) / sizeof(g_font[0]))
	{
		if (g_font[i].ch == ch)
			return (&g_font[i]);
		i++;
	}
	return (NULL);
}

/* Writes a text with the tiny font (an unknown character: a blank) */
static void	draw_text(t_canvas *t, const char *text, int x, int y,
				t_color c)
{
	const t_glyph	*g;
	int				i;
	int				j;

	while (*text != '\0')
	{
		g = glyph(*text++);
		j = -1;
		while (g != NULL && ++j < GLYPH_HEIGHT)
		{
			i = -1;
			while (++i < GLYPH_WIDTH)
				if (g->rows[j][i] == '#')
					point(t, x + i, y + j, c);
		}
		x += GLYPH_WIDTH + 1;
	}
}

static int	text_width(const char *text)
{
	return ((int)strlen(text) * (GLYPH_WIDTH + 1) - 1);
}

/* Text column: left of Bip (the first heart rises on the right), or on
** the right if there is no room */
static int	text_column(const t_scene *s, const t_bip *b, int width)
{
	int	left;

	left = (int)s->x - width - 2;
	if (left < 0)
		return ((int)s->x + bip_width(b) + 2);
	return (left);
}

/* The text slowly rises, blinks, then goes away. A black shadow keeps it
** readable over the fireworks. */
static void	draw_xp_text(t_canvas *t, const t_scene *s, const t_bip *b)
{
	char			text[16];
	unsigned long	age;
	int				x;
	int				y;

	age = s->image - s->xp_frame;
	if (s->xp_shown <= 0 || age >= TEXT_FRAMES)
		return ;
	if (age >= TEXT_FRAMES - TEXT_BLINK && age % 2 == 1)
		return ;
	snprintf(text, sizeof(text), "+%dxp", s->xp_shown);
	x = text_column(s, b, text_width(text));
	y = 5 - (int)(age / 3);
	draw_text(t, text, x + 1, y + 1, rgb(TEXT_SHADOW));
	draw_text(t, text, x, y, rgb(XP_TEXT));
}

/* ========================================================================== */
/*  Gauges and buttons                                                        */
/* ========================================================================== */

static t_color	level_color(double value)
{
	if (value < NEED_THRESHOLD)
		return (rgb(GAUGE_LOW));
	if (value < GAUGE_MEDIUM_MIN)
		return (rgb(GAUGE_MEDIUM));
	return (rgb(GAUGE_HIGH));
}

/* World column or row → fine layer (3 fine pixels for 2 world pixels) */
static int	fine(int world)
{
	return (world * 3 / 2);
}

/* Top row, in the fine layer, of a 5-row text centered on the 3-row bar
** that starts at world row y. The 4 lines of text keep 2 or 3 empty rows
** between them. */
static int	text_top(int y)
{
	return (3 * (2 * y + 3) / 4 - 2);
}

/* "58%" right of the bar that starts at world row y, in the fine layer */
static void	draw_percent(t_canvas *fine_layer, const char *text, int y,
				t_color c)
{
	draw_text(fine_layer, text, fine(GAUGE_X + BAR_LENGTH) + 2,
		text_top(y), c);
}

/*
** A gauge: a 3-row bar starting at row y, small icon on the left, centered
** on the bar, and the value in % on the right, in the bar's color. The
** heart (4 rows) thus sits one row lower than the apple and the bolt (5
** rows): 4 gauges fit in the 20 rows.
*/
static void	draw_gauge(t_canvas *t, t_canvas *fine_layer, int y,
				const char *const *icon, double value)
{
	char	text[8];
	int		filled;

	filled = (int)(value * BAR_LENGTH / STAT_MAX + 0.5);
	canvas_sprite(t, icon, GAUGES_START + 1,
		y + 1 - (sprite_height(icon) - 1) / 2, 0);
	rectangle(t, GAUGE_X, y, BAR_LENGTH, 3, rgb(GAUGE_BACKGROUND));
	rectangle(t, GAUGE_X, y, filled, 3, level_color(value));
	snprintf(text, sizeof(text), "%d%%",
		(int)(value * 100.0 / STAT_MAX + 0.5));
	draw_percent(fine_layer, text, y, level_color(value));
}

/* The level number, in place of an icon (right against the bar), in the
** fine layer; it blinks when Bip has just leveled up */
static void	draw_level_number(t_canvas *fine_layer, const t_scene *s,
				const t_bip *b, int y)
{
	char	text[4];
	t_color	c;
	int		level;
	int		x;

	level = bip_level(b);
	if (level > MAX_SHOWN_LEVEL)
		level = MAX_SHOWN_LEVEL;
	snprintf(text, sizeof(text), "%d", level);
	c = rgb(XP_TEXT);
	if (leveling_up(s) && (s->image / 2) % 2 == 0)
		c = rgb(XP_BAR_FLASH);
	x = fine(GAUGE_X) - 2 - text_width(text);
	if (x < fine(GAUGES_START))
		x = fine(GAUGES_START);
	draw_text(fine_layer, text, x, text_top(y), c);
}

void	xp_label(const t_bip *b, char *text, size_t size)
{
	if (size == 0)
		return ;
	text[0] = '\0';
	if (b->stage != STAGE_EGG)
		snprintf(text, size, "%d%%", bip_progress(b));
}

/*
** 4th gauge, XP: the level on the left, the progress toward the next step
** (baby: adulthood; adult: the next level) as a bar, then as "58%" on the
** right. It lights up on every gain, even one too small to move a pixel.
*/
static void	draw_xp_gauge(t_canvas *t, t_canvas *fine_layer,
				const t_scene *s, const t_bip *b)
{
	char		text[8];
	uint32_t	color;
	uint32_t	background;
	int			y;

	y = 1 + 3 * GAUGE_SPACING;
	color = XP_BAR;
	background = GAUGE_BACKGROUND;
	if (s->xp_shown > 0 && s->image - s->xp_frame < XP_FLASH_FRAMES)
	{
		color = XP_BAR_FLASH;
		background = XP_FLASH_BACKGROUND;
	}
	draw_level_number(fine_layer, s, b, y);
	rectangle(t, GAUGE_X, y, BAR_LENGTH, 3, rgb(background));
	rectangle(t, GAUGE_X, y,
		bip_progress(b) * BAR_LENGTH / 100, 3, rgb(color));
	xp_label(b, text, sizeof(text));
	draw_percent(fine_layer, text, y,
		rgb(color == XP_BAR ? XP_TEXT : XP_BAR_FLASH));
}

static void	draw_gauges(t_canvas *t, t_canvas *fine_layer, const t_scene *s,
				const t_bip *b)
{
	rectangle(t, GAUGES_START, 0, GAUGES_WIDTH, FB_HEIGHT,
		rgb(PANEL_BACKGROUND));
	draw_gauge(t, fine_layer, 1, SMALL_APPLE, b->food);
	draw_gauge(t, fine_layer, 1 + GAUGE_SPACING, HEART, b->happiness);
	draw_gauge(t, fine_layer, 1 + 2 * GAUGE_SPACING, BOLT, b->energy);
	draw_xp_gauge(t, fine_layer, s, b);
}

/* A rounded button with its icon in the middle */
static void	draw_button(t_canvas *t, int number,
				const char *const *icon, int pressed, int greyed)
{
	t_color	background;
	t_color	black;
	int		x;
	int		end;

	x = BUTTONS_START + number * BUTTON_WIDTH + 1;
	end = x + BUTTON_WIDTH - 3;
	background = rgb(pressed ? BUTTON_PRESSED : BUTTON_COLOR);
	black = rgb(PANEL_BACKGROUND);
	rectangle(t, x, 1, BUTTON_WIDTH - 2, FB_HEIGHT - 2, background);
	point(t, x, 1, black);
	point(t, end, 1, black);
	point(t, x, FB_HEIGHT - 2, black);
	point(t, end, FB_HEIGHT - 2, black);
	canvas_sprite(t, icon, x - 1 + (BUTTON_WIDTH - sprite_width(icon)) / 2,
		(FB_HEIGHT - sprite_height(icon)) / 2, 0);
	if (greyed)
		darken(t, x, 1, BUTTON_WIDTH - 2, FB_HEIGHT - 2);
}

static int	is_pressed(const t_scene *s, int number)
{
	return (s->press > 0 && s->button == number);
}

/* Apple and ball are greyed out when Bip cannot take them */
static void	draw_buttons(t_canvas *t, const t_scene *s, const t_bip *b)
{
	int					egg;
	const char *const	*lamp;

	egg = (b->stage == STAGE_EGG);
	lamp = b->asleep ? BUTTON_LAMP_OFF : BUTTON_LAMP_ON;
	rectangle(t, BUTTONS_START, 0, NB_BUTTONS * BUTTON_WIDTH, FB_HEIGHT,
		rgb(PANEL_BACKGROUND));
	draw_button(t, ACTION_APPLE, BUTTON_APPLE,
		is_pressed(s, ACTION_APPLE), egg || b->asleep);
	draw_button(t, ACTION_BALL, BUTTON_BALL,
		is_pressed(s, ACTION_BALL), egg || b->asleep);
	draw_button(t, ACTION_LAMP, lamp,
		is_pressed(s, ACTION_LAMP), egg);
}

/* ========================================================================== */
/*  Scene: animation from one frame to the next                               */
/* ========================================================================== */

void	scene_init(t_scene *s, uint32_t seed)
{
	memset(s, 0, sizeof(*s));
	s->x = (SCENERY_WIDTH - sprite_width(EGG)) / 2;
	s->direction = 1;
	s->pause = PAUSE_MIN;
	s->button = -1;
	s->reaction_seen = REACTION_NONE;
	s->level_seen = -1;
	s->rng = seed;
	if (s->rng == 0)
		s->rng = 1;
}

/* Replays the animation of the engine's current reaction from the start;
** a commit also launches the fireworks */
static void	start_reaction(t_scene *s, const t_bip *b)
{
	s->reaction_seen = b->reaction;
	s->reaction_start = b->reaction_start;
	s->reaction_frame = s->image;
	if (b->reaction == REACTION_COMMIT)
		launch_fireworks(s);
}

/* A new reaction (a commit, for example) starts its animation */
static void	note_reaction(t_scene *s, const t_bip *b, time_t now)
{
	if (bip_reaction(b, now) == REACTION_NONE)
		return ;
	if (b->reaction == s->reaction_seen
		&& b->reaction_start == s->reaction_start)
		return ;
	start_reaction(s, b);
}

/* A new XP gain (action, commit) makes "+Nxp" appear */
static void	note_xp(t_scene *s, const t_bip *b, time_t now)
{
	int	gain;

	gain = bip_xp_recent(b, now);
	if (gain <= 0)
		return ;
	if (gain == s->xp_shown && b->xp_gained_at == s->xp_gained_at)
		return ;
	s->xp_shown = gain;
	s->xp_gained_at = b->xp_gained_at;
	s->xp_frame = s->image;
}

/*
** A level-up that just happened starts its animation. On the first pass
** (launch) or if the gain is old (the world was closed at that moment),
** the level is noted without playing anything.
*/
static void	note_level(t_scene *s, const t_bip *b, time_t now)
{
	int	level;

	level = bip_level(b);
	if (s->level_seen >= 0 && level > s->level_seen
		&& bip_xp_recent(b, now) > 0)
		s->level_up_frame = s->image;
	s->level_seen = level;
}

/* A poop that just appeared lands behind Bip */
static void	place_poop(t_scene *s, const t_bip *b)
{
	int	width;
	int	behind;
	int	front;

	if (!b->poop)
		s->poop_placed = 0;
	if (!b->poop || s->poop_placed)
		return ;
	width = sprite_width(POOP);
	behind = (int)s->x - width - 1;
	front = (int)s->x + bip_width(b) + 1;
	if (s->direction < 0)
	{
		behind = front;
		front = (int)s->x - width - 1;
	}
	s->poop_x = behind;
	if (behind < 0 || behind > SCENERY_WIDTH - width)
		s->poop_x = front;
	s->poop_placed = 1;
}

/* Bip does not wander around while it is busy with something else */
static int	bip_still(const t_scene *s, const t_bip *b)
{
	return (b->stage == STAGE_EGG || b->asleep || bip_sulks(b)
		|| current_reaction(s) != REACTION_NONE);
}

/* Moves one step; stops or turns around from time to time */
static void	walk(t_scene *s, int width)
{
	if (s->pause > 0)
	{
		s->pause--;
		return ;
	}
	s->x += s->direction * WALK_SPEED;
	if (s->x <= 0)
		s->direction = 1;
	else if (s->x >= SCENERY_WIDTH - width)
		s->direction = -1;
	else if (rng(&s->rng) % TURN_CHANCE == 0)
		s->direction = -s->direction;
	if (rng(&s->rng) % PAUSE_CHANCE == 0)
		s->pause = PAUSE_MIN
			+ (int)(rng(&s->rng) % (PAUSE_MAX - PAUSE_MIN));
}

/* Keeps Bip fully inside the scenery (it grows when it becomes an adult) */
static void	keep_in_scenery(t_scene *s, int width)
{
	if (s->x < 0)
		s->x = 0;
	if (s->x > SCENERY_WIDTH - width)
		s->x = SCENERY_WIDTH - width;
}

void	scene_animate(t_scene *s, const t_bip *b, time_t now)
{
	s->image++;
	if (s->press > 0)
		s->press--;
	note_reaction(s, b, now);
	note_xp(s, b, now);
	note_level(s, b, now);
	place_poop(s, b);
	if (!bip_still(s, b))
		walk(s, bip_width(b));
	keep_in_scenery(s, bip_width(b));
}

/* ========================================================================== */
/*  Drawing the world and the icon                                            */
/* ========================================================================== */

void	scene_draw(t_scene *s, const t_bip *b, const t_sky *sky)
{
	t_canvas	t;
	t_canvas	fine_layer;

	t.pixels = s->pixels;
	t.width = FB_WIDTH;
	t.height = FB_HEIGHT;
	fine_layer.pixels = s->text;
	fine_layer.width = FINE_WIDTH;
	fine_layer.height = FINE_HEIGHT;
	memset(s->text, 0, sizeof(s->text));
	draw_sky(&t, sky, s->image);
	draw_fireworks(&t, s);
	draw_ground(&t, sky);
	if (b->poop && s->poop_placed)
		canvas_sprite(&t, POOP, s->poop_x, GROUND_Y - 5, 0);
	draw_bip(&t, s, b);
	if (b->asleep)
	{
		dim_scenery(&t, SLEEP_LIGHT);
		draw_zzz(&t, s, b);
	}
	draw_xp_text(&t, s, b);
	draw_gauges(&t, &fine_layer, s, b);
	draw_buttons(&t, s, b);
}

/* True if Bip was just made happy (pat, commit…): the icon shows it */
static int	icon_happy(const t_bip *b, time_t now)
{
	t_reaction	r;

	if (b->stage == STAGE_EGG || b->asleep)
		return (0);
	r = bip_reaction(b, now);
	return (r == REACTION_HAPPY || r == REACTION_COMMIT
		|| r == REACTION_HATCH || r == REACTION_EVOLUTION);
}

/* Icon sprite: the same face as in the world, kept simpler */
static const char *const	*icon_sprite(const t_bip *b, unsigned long image,
								int happy)
{
	if (b->stage == STAGE_EGG)
		return (egg_sprite(b));
	if (b->asleep)
		return (poses(b)[POSE_SLEEP]);
	if (happy)
		return (poses(b)[POSE_HAPPY]);
	if (bip_sulks(b))
		return (poses(b)[POSE_SULK]);
	if (image % 8 == 0)
		return (poses(b)[POSE_BLINK]);
	return (poses(b)[POSE_IDLE]);
}

/*
** Transparent background (the Control Strip's grey button shows behind).
** Bip breathes (moves up and down one pixel). On the right: a hopping
** heart when it is happy, otherwise a blinking "!" when it needs something.
*/
void	scene_icon(t_scene *s, const t_bip *b, unsigned long image,
			time_t now)
{
	t_canvas			t;
	t_color				transparent;
	const char *const	*sprite;
	int					breath;
	int					happy;

	t.pixels = s->icon;
	t.width = ICON_WIDTH;
	t.height = ICON_HEIGHT;
	memset(&transparent, 0, sizeof(transparent));
	rectangle(&t, 0, 0, ICON_WIDTH, ICON_HEIGHT, transparent);
	happy = icon_happy(b, now);
	sprite = icon_sprite(b, image, happy);
	breath = (!b->asleep && (image / 2) % 2 == 1);
	canvas_sprite(&t, sprite, 1 + (16 - sprite_width(sprite)) / 2,
		ICON_HEIGHT - 2 - sprite_height(sprite) + breath, 0);
	if (happy)
		canvas_sprite(&t, HEART, ICON_WIDTH - 5, 2 + (int)(image % 2), 0);
	else if (bip_needs_care(b) && image % 2 == 0)
		canvas_sprite(&t, EXCLAMATION, ICON_WIDTH - 3, 3, 0);
}

/* ========================================================================== */
/*  Taps                                                                      */
/* ========================================================================== */

/* True if column x touches an object (with the finger tolerance) */
static int	under_finger(int x, int start, int width)
{
	return (x >= start - TAP_MARGIN && x < start + width + TAP_MARGIN);
}

static t_result	press_button(t_scene *s, t_bip *b, int number, time_t now)
{
	s->button = number;
	s->press = PRESS_FRAMES;
	if (number == ACTION_APPLE)
		return (bip_apple(b, now));
	if (number == ACTION_BALL)
		return (bip_ball(b, now));
	return (bip_lamp(b, now));
}

/*
** The buttons on the right, then the poop (it wins if it is under Bip),
** then Bip itself. Row y is not used: on a bar 20 pixels high, the finger
** covers almost the whole height.
*/
t_result	scene_touch(t_scene *s, t_bip *b, int x, int y, time_t now)
{
	t_result	result;

	(void)y;
	if (x < 0 || x >= FB_WIDTH)
		return (RES_IGNORED);
	if (x >= BUTTONS_START)
		result = press_button(s, b, (x - BUTTONS_START) / BUTTON_WIDTH, now);
	else if (x >= GAUGES_START)
		result = RES_IGNORED;
	else if (b->poop && s->poop_placed
		&& under_finger(x, s->poop_x, sprite_width(POOP)))
		result = bip_clean(b, now);
	else if (under_finger(x, (int)s->x, bip_width(b)))
		result = bip_pat(b, now);
	else
		result = RES_IGNORED;
	if (result != RES_IGNORED
		&& bip_reaction(b, now) != REACTION_NONE)
		start_reaction(s, b);
	return (result);
}
