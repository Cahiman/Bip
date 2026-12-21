/*
** preview.c — Exports enlarged images of the rendering (make preview).
**
** Writes into the folder given as argument:
**   - one image per situation (egg, baby eating, adult at night, rain…);
**   - scene_sheet: all the situations, one below the other;
**   - day_sheet: a sunny day in Paris, every half hour;
**   - rain_frames: 12 frames of rain in a row;
**   - icon_sheet: the Control Strip icon in several states;
**   - firework_sheet: one rocket, frame by frame;
**   - sprite_sheet: every sprite of sprites.h, much enlarged.
** The images are PPM files; make preview converts them to PNG. Scenes are
** shown as on the Touch Bar's screen: 3 pixels per world pixel, 2 per
** pixel of the fine text layer.
*/

#include <stdio.h>
#include <string.h>
#include "bip.h"
#include "sprites.h"

#define T0				((time_t)1766000000)
#define PREVIEW_DAY		((time_t)1776211200)	/* 2026-04-15 at 0:00 UTC */
#define PARIS_OFFSET	(2 * 3600)				/* summer time */
#define DAY_STEPS		40						/* day_sheet: 4:00 to 23:30 */
#define SCREEN_WIDTH	(FB_WIDTH * 3)
#define SCREEN_HEIGHT	(FB_HEIGHT * 3)
#define SCREEN_GAP		3		/* separator rows between two screens */
#define SCREEN_SIZE		((SCREEN_HEIGHT + SCREEN_GAP) * SCREEN_WIDTH)
#define ZOOM_SCENE		2
#define RAIN_FRAMES		12
#define ZOOM_SPRITE		10
#define NB_SITUATIONS	31
#define SPRITE_CELL		18		/* size of one cell of the sheet */
#define SPRITES_PER_ROW	9
#define NB_ICONS		7
#define FIREWORK_FRAMES	20		/* firework_sheet: one rocket frame by frame */
#define FIREWORK_CELL	22
#define SEPARATOR		0x3a3a40

static const char	*g_dir;
static t_weather	g_weather;	/* weather of the next photos */

/* Situations sheet: each scene + a separator */
static t_color	g_sheet[NB_SITUATIONS * SCREEN_SIZE];
static int		g_nb_scenes;

/* ========================================================================== */
/*  Files                                                                     */
/* ========================================================================== */

/* Writes a canvas enlarged "zoom" times, as a binary PPM file */
static void	write_ppm(const char *name, const t_canvas *t, int zoom)
{
	char		path[512];
	FILE		*f;
	t_color	c;
	int			x;
	int			y;

	snprintf(path, sizeof(path), "%s/%s.ppm", g_dir, name);
	f = fopen(path, "wb");
	if (f == NULL)
	{
		perror(path);
		return ;
	}
	fprintf(f, "P6\n%d %d\n255\n", t->width * zoom, t->height * zoom);
	y = -1;
	while (++y < t->height * zoom)
	{
		x = -1;
		while (++x < t->width * zoom)
		{
			c = t->pixels[(y / zoom) * t->width + x / zoom];
			fputc(c.r, f);
			fputc(c.g, f);
			fputc(c.b, f);
		}
	}
	fclose(f);
}

static void	fill(t_color *pixels, int count, uint32_t rgb)
{
	t_color	c;

	c.r = (rgb >> 16) & 0xff;
	c.g = (rgb >> 8) & 0xff;
	c.b = rgb & 0xff;
	c.a = 0xff;
	while (count-- > 0)
		pixels[count] = c;
}

/* ========================================================================== */
/*  Situations                                                                */
/* ========================================================================== */

/* The sky of Paris on April 15 at that local time, with g_weather */
static t_sky	sky_at(int minutes)
{
	t_sky	sky;

	sky_sun(&sky, (t_place){48.8667, 2.3333},
		PREVIEW_DAY + minutes * 60 - PARIS_OFFSET);
	sky.weather = g_weather;
	return (sky);
}

/* Puts the scene, as the Touch Bar shows it, at place "index" of a stack
** of screens (the world, then the fine text layer on top) */
static void	stack_screen(t_color *stack, int index, const t_scene *s)
{
	t_color	*screen;
	t_color	c;
	int		x;
	int		y;

	screen = stack + index * SCREEN_SIZE;
	y = -1;
	while (++y < SCREEN_HEIGHT)
	{
		x = -1;
		while (++x < SCREEN_WIDTH)
		{
			c = s->text[(y / 2) * FINE_WIDTH + x / 2];
			if (c.a == 0)
				c = s->pixels[(y / 3) * FB_WIDTH + x / 3];
			screen[y * SCREEN_WIDTH + x] = c;
		}
	}
	fill(screen + SCREEN_HEIGHT * SCREEN_WIDTH, SCREEN_GAP * SCREEN_WIDTH,
		SEPARATOR);
}

/* Writes the first "count" screens of a stack */
static void	write_stack(const char *name, t_color *stack, int count,
				int zoom)
{
	t_canvas	t;

	t.pixels = stack;
	t.width = SCREEN_WIDTH;
	t.height = count * (SCREEN_HEIGHT + SCREEN_GAP) - SCREEN_GAP;
	write_ppm(name, &t, zoom);
}

/* Animates n frames, draws, exports and adds to the sheet */
static void	photo(const char *name, t_scene *s, t_bip *b, int images,
				int minutes)
{
	t_sky	sky;

	while (images-- > 0)
		scene_animate(s, b, b->last_update);
	sky = sky_at(minutes);
	scene_draw(s, b, &sky);
	stack_screen(g_sheet, g_nb_scenes, s);
	write_stack(name, g_sheet + g_nb_scenes * SCREEN_SIZE, 1, ZOOM_SCENE);
	g_nb_scenes++;
}

/* A Bip and a scene ready, at the wanted stage, at time T0 */
static void	prepare(t_bip *b, t_scene *s, int stage)
{
	bip_new(b, T0, 7);
	scene_init(s, 7);
	if (stage == STAGE_EGG)
		return ;
	b->egg_taps = HATCH_TAPS;
	b->stage = stage;
	b->hatched_at = T0;
	b->food = 70;
	b->happiness = 85;
	b->energy = 45;
	b->xp = (stage == STAGE_ADULT) ? 150 : 40;
}

static void	situations_egg(void)
{
	t_bip	b;
	t_scene	s;
	int		i;

	prepare(&b, &s, STAGE_EGG);
	photo("01_egg_morning", &s, &b, 10, 9 * 60);
	i = 0;
	while (i++ < 3)
		scene_touch(&s, &b, (int)s.x + 3, 10, T0);
	photo("02_egg_cracked_tap", &s, &b, 1, 10 * 60);
	scene_touch(&s, &b, (int)s.x + 3, 10, T0);
	scene_touch(&s, &b, (int)s.x + 3, 10, T0);
	photo("03_hatching", &s, &b, 6, 11 * 60);
}

static void	situations_baby(void)
{
	t_bip	b;
	t_scene	s;

	prepare(&b, &s, STAGE_BABY);
	s.pause = 0;
	photo("04_baby_walking", &s, &b, 40, 14 * 60);
	scene_touch(&s, &b, BUTTONS_START + 5, 10, T0);
	photo("05_baby_eating", &s, &b, 1, 12 * 60 + 30);
	prepare(&b, &s, STAGE_BABY);
	scene_touch(&s, &b, BUTTONS_START + BUTTON_WIDTH + 5, 10, T0);
	photo("06_baby_playing", &s, &b, 3, 16 * 60);
	prepare(&b, &s, STAGE_BABY);
	b.food = 10;
	b.poop = 1;
	photo("07_baby_sulking_poop", &s, &b, 2, 18 * 60);
	prepare(&b, &s, STAGE_BABY);
	b.asleep = 1;
	photo("08_baby_asleep_night", &s, &b, 12, 23 * 60);
}

/* Commits: hearts, "+Nxp" and fireworks, at several moments */
static void	situations_commit(void)
{
	t_bip	b;
	t_scene	s;

	prepare(&b, &s, STAGE_ADULT);
	s.x = 40;
	bip_commits(&b, 1, T0);
	photo("15_commit_rockets", &s, &b, 10, 22 * 60);
	photo("16_commit_full_fireworks", &s, &b, 6, 22 * 60);
	prepare(&b, &s, STAGE_BABY);
	s.x = 150;
	s.direction = -1;
	bip_commits(&b, 2, T0);
	photo("17_baby_two_commits", &s, &b, 3, 15 * 60);
	prepare(&b, &s, STAGE_ADULT);
	b.xp = 310 - 5;
	s.x = 100;
	scene_animate(&s, &b, T0);
	bip_commits(&b, 1, T0);
	photo("18_adult_level_up", &s, &b, 4, 17 * 60);
}

/* Real weather at 1 pm, then dawn and dusk under a clear sky */
static void	situations_weather(void)
{
	static const char	*names[] = {"19_clear", "20_partly_cloudy",
		"21_overcast", "22_fog", "23_drizzle", "24_rain", "25_snow",
		"26_thunderstorm"};
	t_bip				b;
	t_scene				s;
	int					i;

	i = 0;
	while (i < 8)
	{
		prepare(&b, &s, STAGE_ADULT);
		s.x = 120;
		g_weather = (t_weather)(WEATHER_CLEAR + i);
		photo(names[i], &s, &b, 42, 13 * 60);
		i++;
	}
	prepare(&b, &s, STAGE_ADULT);
	g_weather = WEATHER_CLEAR;
	photo("27_dawn", &s, &b, 4, 6 * 60 + 40);
	photo("28_dusk", &s, &b, 4, 20 * 60 + 50);
	g_weather = WEATHER_UNKNOWN;
}

/* Level 10: the crown, awake, happy and asleep */
static void	situations_crown(void)
{
	t_bip	b;
	t_scene	s;

	prepare(&b, &s, STAGE_ADULT);
	b.xp = 1360;
	s.pause = 0;
	s.x = 60;
	photo("29_crowned_walking", &s, &b, 6, 11 * 60);
	scene_touch(&s, &b, (int)s.x + 8, 10, T0);
	photo("30_crowned_pat", &s, &b, 8, 15 * 60);
	b.asleep = 1;
	photo("31_crowned_asleep_night", &s, &b, 12, 23 * 60);
}

static void	situations_adult(void)
{
	t_bip	b;
	t_scene	s;

	prepare(&b, &s, STAGE_ADULT);
	s.pause = 0;
	s.x = 150;
	s.direction = -1;
	photo("09_adult_walking_night", &s, &b, 4, 21 * 60 + 30);
	scene_touch(&s, &b, (int)s.x + 8, 10, T0);
	photo("10_adult_pat", &s, &b, 8, 13 * 60);
	b.food = 100;
	scene_touch(&s, &b, BUTTONS_START + 5, 10, T0);
	photo("11_adult_refuses_apple", &s, &b, 1, 13 * 60);
	prepare(&b, &s, STAGE_ADULT);
	b.stage = STAGE_BABY;
	b.xp = XP_ADULT;
	bip_advance(&b, T0 + MINUTE);
	photo("12_adult_evolution", &s, &b, 3, 8 * 60);
	prepare(&b, &s, STAGE_ADULT);
	photo("13_sunrise", &s, &b, 50, 7 * 60 + 5);
	scene_touch(&s, &b, BUTTONS_START + 2 * BUTTON_WIDTH + 5, 10, T0);
	photo("14_adult_lamp_off", &s, &b, 1, 15 * 60);
}

/* ========================================================================== */
/*  Sheets                                                                    */
/* ========================================================================== */

static void	scene_sheet(void)
{
	write_stack("scene_sheet", g_sheet, g_nb_scenes, 1);
}

/* The icon in several states, side by side */
static void	icon_sheet(void)
{
	static t_color	pixels[ICON_HEIGHT * (ICON_WIDTH + 1)
		* NB_ICONS];
	t_bip				b;
	t_scene				s;
	t_canvas				t;
	int					i;
	int					y;

	fill(pixels, ICON_HEIGHT * (ICON_WIDTH + 1) * NB_ICONS,
		SEPARATOR);
	i = 0;
	while (i < NB_ICONS)
	{
		prepare(&b, &s, i == 0 ? STAGE_EGG : STAGE_ADULT);
		b.stage = (i == 1) ? STAGE_BABY : b.stage;
		b.food = (i == 3) ? 20 : b.food;
		b.happiness = (i == 4) ? 10 : b.happiness;
		b.asleep = (i == 5);
		b.xp = (i == 6) ? 1360 : b.xp;
		scene_icon(&s, &b, (i == 2) ? 0 : 2, T0);
		y = -1;
		while (++y < ICON_HEIGHT)
			memcpy(&pixels[y * (ICON_WIDTH + 1) * NB_ICONS
				+ i * (ICON_WIDTH + 1)], &s.icon[y * ICON_WIDTH],
				ICON_WIDTH * sizeof(t_color));
		i++;
	}
	t.pixels = pixels;
	t.width = (ICON_WIDTH + 1) * NB_ICONS;
	t.height = ICON_HEIGHT;
	write_ppm("icon_sheet", &t, ZOOM_SPRITE);
}

/* The first rocket of a commit, frame by frame, side by side */
static void	firework_sheet(void)
{
	static t_color	pixels[FB_HEIGHT * FIREWORK_CELL * FIREWORK_FRAMES];
	t_bip				b;
	t_scene				s;
	t_canvas				t;
	t_sky				sky;
	int					i;
	int					y;
	int					x;

	prepare(&b, &s, STAGE_ADULT);
	s.x = 10;
	bip_commits(&b, 1, T0);
	i = -1;
	while (++i < FIREWORK_FRAMES)
	{
		scene_animate(&s, &b, T0);
		sky = sky_at(22 * 60);
		scene_draw(&s, &b, &sky);
		x = s.rockets[0].x - FIREWORK_CELL / 2;
		x = (x < 0) ? 0 : x;
		y = -1;
		while (++y < FB_HEIGHT)
			memcpy(&pixels[(y * FIREWORK_FRAMES + i) * FIREWORK_CELL],
				&s.pixels[y * FB_WIDTH + x], FIREWORK_CELL * sizeof(t_color));
	}
	t.pixels = pixels;
	t.width = FIREWORK_CELL * FIREWORK_FRAMES;
	t.height = FB_HEIGHT;
	write_ppm("firework_sheet", &t, ZOOM_SPRITE);
}

/* A sunny day, from 4:00 to 23:30, every half hour */
static void	day_sheet(void)
{
	static t_color	stack[DAY_STEPS * SCREEN_SIZE];
	static t_scene	s;
	t_bip			b;
	t_sky			sky;
	int				i;

	prepare(&b, &s, STAGE_ADULT);
	s.x = 150;
	g_weather = WEATHER_CLEAR;
	i = -1;
	while (++i < DAY_STEPS)
	{
		sky = sky_at(4 * 60 + i * 30);
		scene_draw(&s, &b, &sky);
		stack_screen(stack, i, &s);
	}
	g_weather = WEATHER_UNKNOWN;
	write_stack("day_sheet", stack, DAY_STEPS, 1);
}

/* Rain, frame after frame: each drop at its own pace */
static void	rain_frames(void)
{
	static t_color	stack[RAIN_FRAMES * SCREEN_SIZE];
	static t_scene	s;
	t_bip			b;
	t_sky			sky;
	int				i;

	prepare(&b, &s, STAGE_ADULT);
	s.x = 150;
	g_weather = WEATHER_RAIN;
	sky = sky_at(13 * 60);
	i = -1;
	while (++i < RAIN_FRAMES)
	{
		s.image++;
		scene_draw(&s, &b, &sky);
		stack_screen(stack, i, &s);
	}
	g_weather = WEATHER_UNKNOWN;
	write_stack("rain_frames", stack, RAIN_FRAMES, 1);
}

/* Every sprite of sprites.h on a grid */
static void	sprite_sheet(void)
{
	static t_color	pixels[SPRITE_CELL * SPRITE_CELL * 64];
	t_canvas				t;
	int					count;
	int					i;

	count = 0;
	while (g_sprites[count].name != NULL && count < 63)
		count++;
	t.pixels = pixels;
	t.width = SPRITE_CELL * SPRITES_PER_ROW;
	t.height = SPRITE_CELL * ((count + SPRITES_PER_ROW - 1)
			/ SPRITES_PER_ROW);
	fill(pixels, t.width * t.height, 0x1c1c22);
	i = 0;
	while (i < count)
	{
		canvas_sprite(&t, g_sprites[i].rows,
			(i % SPRITES_PER_ROW) * SPRITE_CELL + 1,
			(i / SPRITES_PER_ROW) * SPRITE_CELL + 1, 0);
		i++;
	}
	write_ppm("sprite_sheet", &t, ZOOM_SPRITE);
}

int	main(int argc, char **argv)
{
	g_dir = (argc > 1) ? argv[1] : ".";
	situations_egg();
	situations_baby();
	situations_adult();
	situations_commit();
	situations_weather();
	situations_crown();
	scene_sheet();
	day_sheet();
	rain_frames();
	icon_sheet();
	firework_sheet();
	sprite_sheet();
	printf("%d situations exported to %s/\n", g_nb_scenes, g_dir);
	return (0);
}
