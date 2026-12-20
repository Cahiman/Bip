/*
** render.c — Draws the world and the icon into pixel arrays.
**
** Drawing order of the world, from back to front:
**   sky (background, sun or moon, clouds or stars), fireworks, ground,
**   poop, Bip, effects (apple, ball, hearts…), "+10xp" text, then the
**   gauges, the XP gauge and the buttons on the right.
**
** The drawings live in sprites.h; this file only decides what to draw and
** where. No dependency on Cocoa: main.m displays the resulting pixels.
*/

#include <stdio.h>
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
#define XP_FLASH_FRAMES		4		/* frames where the bar lights up */
#define LEVEL_UP_FRAMES		20		/* a level-up lasts 2 s */
#define TEXT_FRAMES			15		/* "+10xp" stays 1.5 s… */
#define TEXT_BLINK			5		/* …and blinks at the end */
#define ROCKET_RISE			6		/* frames to rise */
#define ROCKET_BURST		12		/* frames of the burst */
#define ROCKET_INTERVAL		6		/* frames between two launches */
#define NB_FIREWORK_SPARKS	16		/* 8 fast, 8 slow */
#define NB_STARS			18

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

/* Halves the brightness (night while Bip sleeps, greyed-out button) */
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

/* ========================================================================== */
/*  Sky and ground                                                            */
/* ========================================================================== */

/*
** Returns 1 during the day. *progress goes from 0 (sunrise, or sunset for
** the night) to 1 (sunset, or sunrise): it places the sun or the moon.
*/
static int	time_of_day(int minutes, double *progress)
{
	int	sunrise;
	int	sunset;
	int	night_length;

	sunrise = SUNRISE_HOUR * 60;
	sunset = SUNSET_HOUR * 60;
	night_length = 24 * 60 - (sunset - sunrise);
	if (minutes >= sunrise && minutes < sunset)
	{
		*progress = (double)(minutes - sunrise) / (sunset - sunrise);
		return (1);
	}
	*progress = (double)((minutes - sunset + 24 * 60) % (24 * 60))
		/ night_length;
	return (0);
}

/* Vertical gradient, lighter near the ground */
static void	draw_background(t_canvas *t, int daytime)
{
	uint32_t	top;
	uint32_t	bottom;
	int			y;

	top = daytime ? SKY_DAY_TOP : SKY_NIGHT_TOP;
	bottom = daytime ? SKY_DAY_BOTTOM : SKY_NIGHT_BOTTOM;
	y = 0;
	while (y < GROUND_Y)
	{
		rectangle(t, 0, y, SCENERY_WIDTH, 1, blend(top, bottom, y, GROUND_Y));
		y++;
	}
}

/* Sun or moon: crosses the scenery along an arc, highest in the middle */
static void	draw_orb(t_canvas *t, const char *const *orb, double progress)
{
	double	distance_to_middle;
	int		x;
	int		y;

	distance_to_middle = 2.0 * progress - 1.0;
	x = (int)(progress * (SCENERY_WIDTH - sprite_width(orb)));
	y = (int)(distance_to_middle * distance_to_middle * 4.0);
	canvas_sprite(t, orb, x, y, 0);
}

/* Two clouds slowly drifting to the right */
static void	draw_clouds(t_canvas *t, unsigned long image)
{
	int	cycle;

	cycle = SCENERY_WIDTH + 12;
	canvas_sprite(t, CLOUD, (int)((image / 30 + 40) % cycle) - 10, 1, 0);
	canvas_sprite(t, SMALL_CLOUD, (int)((image / 45 + 150) % cycle) - 10,
		5, 0);
}

/* Stars at fixed places; each one twinkles on its own cycle */
static void	draw_stars(t_canvas *t, unsigned long image)
{
	int	i;
	int	x;
	int	y;

	i = 0;
	while (i < NB_STARS)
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

static void	draw_sky(t_canvas *t, int minutes, unsigned long image)
{
	double	progress;
	int		daytime;

	daytime = time_of_day(minutes, &progress);
	draw_background(t, daytime);
	if (daytime)
	{
		draw_orb(t, SUN, progress);
		draw_clouds(t, image);
	}
	else
	{
		draw_stars(t, image);
		draw_orb(t, MOON, progress);
	}
}

/* A row of dirt and a few tufts of grass */
static void	draw_ground(t_canvas *t)
{
	int	x;

	rectangle(t, 0, GROUND_Y, SCENERY_WIDTH, 1, rgb(GROUND_COLOR));
	x = 0;
	while (x < SCENERY_WIDTH)
	{
		if ((x * 7 + 3) % 11 < 2)
			point(t, x, GROUND_Y - 1, rgb(GRASS_COLOR));
		x++;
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
static const char *const *const	*poses(const t_bip *b)
{
	if (b->stage == STAGE_BABY)
		return (g_poses_baby);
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
** Spark directions: 16 points on a circle, every 22.5°.
** Even index: fast spark with a trail; odd index: slow and paler.
*/
static const double	g_directions[NB_FIREWORK_SPARKS][2] = {
	{1.0, 0.0}, {0.92, 0.38}, {0.71, 0.71}, {0.38, 0.92},
	{0.0, 1.0}, {-0.38, 0.92}, {-0.71, 0.71}, {-0.92, 0.38},
	{-1.0, 0.0}, {-0.92, -0.38}, {-0.71, -0.71}, {-0.38, -0.92},
	{0.0, -1.0}, {0.38, -0.92}, {0.71, -0.71}, {0.92, -0.38}
};

/* Rounds to the nearest integer, negative numbers included */
static int	round_nearest(double value)
{
	if (value < 0)
		return (-(int)(-value + 0.5));
	return ((int)(value + 0.5));
}

/* A random launch column in the sky, away from Bip */
static int	launch_column(t_scene *s)
{
	int	x;
	int	center;

	x = 10 + (int)(rng(&s->rng) % (SCENERY_WIDTH - 20));
	center = (int)s->x + 8;
	if (x > center - 20 && x < center + 20)
		x = 10 + (x + SCENERY_WIDTH / 2) % (SCENERY_WIDTH - 20);
	return (x);
}

/* Prepares NB_ROCKETS rockets, launched one after the other */
static void	launch_fireworks(t_scene *s)
{
	int	i;

	i = 0;
	while (i < NB_ROCKETS)
	{
		s->rockets[i].x = launch_column(s);
		s->rockets[i].height = 5 + (int)(rng(&s->rng) % 3);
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

/* A spark at "radius" from the center, in direction k */
static void	spark(t_canvas *t, const t_rocket *rocket, int k, double radius,
				double fall, t_color c)
{
	point(t, rocket->x + round_nearest(g_directions[k][0] * radius),
		rocket->height + round_nearest(g_directions[k][1] * radius * 0.75
			+ fall), c);
}

/* Radius of the burst: it opens fast, then slows down (up to 8 pixels) */
static double	burst_radius(int age)
{
	double	remaining;

	remaining = 1.0 - (double)age / (ROCKET_BURST - 1);
	return (1.0 + 7.0 * (1.0 - remaining * remaining));
}

/* Darkens a color: step = 0 keeps it, step = total gives black */
static t_color	fade_out(t_color c, int step, int total)
{
	c.r -= c.r * step / total;
	c.g -= c.g * step / total;
	c.b -= c.b * step / total;
	return (c);
}

/*
** Spark k of the burst. Even index: fast, with a dark trail.
** Odd index: twice as slow and paler, it fills the middle.
** They all darken during the last 4 frames.
*/
static void	draw_spark(t_canvas *t, const t_rocket *rocket, int k, int age)
{
	double	radius;
	double	fall;
	t_color	c;
	int		end;

	radius = burst_radius(age);
	fall = age * age * 0.02;
	end = ROCKET_BURST - 4;
	c = rgb(rocket->color);
	if (k % 2 == 1)
	{
		radius *= 0.55;
		c = blend(rocket->color, FIREWORK_HEAD, 1, 2);
	}
	else if (age < end)
		spark(t, rocket, k, radius - 1.3, fall, fade_out(c, 1, 2));
	if (age >= end)
		c = fade_out(c, age - end + 1, 5);
	spark(t, rocket, k, radius, fall, c);
}

/* A white cross-shaped flash, then the spray; at the end, only one spark
** in two, alternating: they twinkle */
static void	draw_burst(t_canvas *t, const t_rocket *rocket, int age)
{
	int	k;

	if (age < 2)
	{
		rectangle(t, rocket->x - age, rocket->height, 1 + 2 * age, 1,
			rgb(FIREWORK_HEAD));
		rectangle(t, rocket->x, rocket->height - age, 1, 1 + 2 * age,
			rgb(FIREWORK_HEAD));
		return ;
	}
	k = -1;
	while (++k < NB_FIREWORK_SPARKS)
		if (age < ROCKET_BURST - 4 || (k + age) % 2 == 0)
			draw_spark(t, rocket, k, age);
}

static void	draw_fireworks(t_canvas *t, const t_scene *s)
{
	const t_rocket	*rocket;
	unsigned long	age;
	int				i;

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

/*
** A gauge: a 3-row bar starting at row y, small icon on the left, centered
** on the bar. The heart (4 rows) thus sits one row lower than the apple
** and the bolt (5 rows): 4 gauges fit in the 20 rows without their icons
** sticking together.
*/
static void	draw_gauge(t_canvas *t, int y, const char *const *icon,
				double value)
{
	int	filled;

	filled = (int)(value * GAUGE_LENGTH / STAT_MAX + 0.5);
	canvas_sprite(t, icon, GAUGES_START + 1,
		y + 1 - (sprite_height(icon) - 1) / 2, 0);
	rectangle(t, GAUGE_X, y, GAUGE_LENGTH, 3, rgb(GAUGE_BACKGROUND));
	rectangle(t, GAUGE_X, y, filled, 3, level_color(value));
}

/* The level number, in place of an icon (right against the bar); it
** blinks when Bip has just leveled up */
static void	draw_level_number(t_canvas *t, const t_scene *s,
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
	x = GAUGE_X - 1 - text_width(text);
	if (x < GAUGES_START)
		x = GAUGES_START;
	draw_text(t, text, x, y - 1, c);
}

/*
** 4th gauge, XP: the level on the left, the progress toward the next step
** on the right (baby: adulthood; adult: the next level). It lights up on
** every gain, even one too small to move a pixel.
*/
static void	draw_xp_gauge(t_canvas *t, const t_scene *s, const t_bip *b,
				int y)
{
	uint32_t	color;
	uint32_t	background;

	color = XP_BAR;
	background = GAUGE_BACKGROUND;
	if (s->xp_shown > 0 && s->image - s->xp_frame < XP_FLASH_FRAMES)
	{
		color = XP_BAR_FLASH;
		background = XP_FLASH_BACKGROUND;
	}
	draw_level_number(t, s, b, y);
	rectangle(t, GAUGE_X, y, GAUGE_LENGTH, 3, rgb(background));
	rectangle(t, GAUGE_X, y,
		bip_progress(b) * GAUGE_LENGTH / XP_PER_LEVEL, 3, rgb(color));
}

static void	draw_gauges(t_canvas *t, const t_scene *s, const t_bip *b)
{
	rectangle(t, GAUGES_START, 0, GAUGES_WIDTH, FB_HEIGHT,
		rgb(PANEL_BACKGROUND));
	draw_gauge(t, 1, SMALL_APPLE, b->food);
	draw_gauge(t, 1 + GAUGE_SPACING, HEART, b->happiness);
	draw_gauge(t, 1 + 2 * GAUGE_SPACING, BOLT, b->energy);
	draw_xp_gauge(t, s, b, 1 + 3 * GAUGE_SPACING);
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

void	scene_draw(t_scene *s, const t_bip *b, int minutes)
{
	t_canvas	t;

	t.pixels = s->pixels;
	t.width = FB_WIDTH;
	t.height = FB_HEIGHT;
	draw_sky(&t, minutes, s->image);
	draw_fireworks(&t, s);
	draw_ground(&t);
	if (b->poop && s->poop_placed)
		canvas_sprite(&t, POOP, s->poop_x, GROUND_Y - 5, 0);
	draw_bip(&t, s, b);
	if (b->asleep)
	{
		darken(&t, 0, 0, SCENERY_WIDTH, FB_HEIGHT);
		draw_zzz(&t, s, b);
	}
	draw_xp_text(&t, s, b);
	draw_gauges(&t, s, b);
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
