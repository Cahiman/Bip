/*
** sprites.h — All of Bip's drawings, as ASCII art, and their colors.
**
** Each sprite is an array of rows ending with NULL. Each letter is a pixel
** whose color is given by g_palette; '.' is transparent. All the rows of a
** sprite must have the same length (make test checks it).
**
** Bip's sprites face right: the rendering flips them when it walks to the
** left.
**
** To redraw: change the letters, then run `make preview` and open the
** images in the preview/ folder.
*/

#ifndef SPRITES_H
# define SPRITES_H

# include <stddef.h>
# include <stdint.h>

/* ========================================================================== */
/*  Colors                                                                    */
/* ========================================================================== */

typedef struct s_tint
{
	char		letter;
	uint32_t	rgb;		/* 0xRRGGBB */
}	t_tint;

static const t_tint	g_palette[] = {
	{'k', 0x13574f},	/* Bip's outline */
	{'B', 0x3fcfb6},	/* teal body */
	{'D', 0x2b9f8d},	/* body shadow */
	{'H', 0xb4f8eb},	/* highlight */
	{'F', 0x1f8173},	/* feet */
	{'W', 0xffffff},	/* white: eyes, lightning */
	{'N', 0x111318},	/* pupils */
	{'P', 0xff8fab},	/* cheeks */
	{'M', 0x7a2338},	/* mouth */
	{'A', 0xffd54a},	/* antenna tip */
	{'c', 0x8c7b5c},	/* egg outline */
	{'E', 0xf5ecd7},	/* eggshell */
	{'e', 0xcfbf9c},	/* eggshell shadow */
	{'R', 0xe8443e},	/* red: apple, heart, "!" */
	{'r', 0xa82a2a},	/* dark red */
	{'G', 0x5ccb5a},	/* green: leaf */
	{'m', 0x7b4a28},	/* brown: stem, poop */
	{'n', 0xa86c3c},	/* light brown */
	{'Y', 0xffd54a},	/* yellow: sun, light bulb, bolt */
	{'O', 0xffa53d},	/* orange */
	{'L', 0x3d8bff},	/* blue: ball */
	{'S', 0xd3dae4},	/* light grey: cloud, moon */
	{'s', 0x7d8796},	/* grey: cloud shadow, unlit bulb */
	{'d', 0x4a505c},	/* dark grey: bulb base */
	{'Z', 0xcfe2ff},	/* Zzz */
};

/*
** Sky gradient, by sun elevation (in degrees): color at the top and near
** the ground. Between two rows the colors blend, so night turns into day
** little by little. The weather then makes them more vivid (sunny) or
** greyer (clouds, rain…): see g_looks in render.c.
*/
typedef struct s_sky_tint
{
	double		sun;
	uint32_t	top;
	uint32_t	bottom;
}	t_sky_tint;

static const t_sky_tint	g_sky_tints[] = {
	{-18.0, 0x000000, 0x060b1c},	/* night */
	{-12.0, 0x02061a, 0x0e1840},	/* first light */
	{-6.0, 0x0a1747, 0x3a3274},		/* indigo */
	{-2.0, 0x1b3580, 0xb05a78},		/* pink horizon */
	{1.0, 0x2a58b0, 0xf28c4c},		/* sunrise, sunset: orange */
	{4.0, 0x2c70d0, 0xf5c27e},		/* golden hour */
	{7.0, 0x2a76d8, 0xc8dcea},
	{11.0, 0x2477e0, 0x86c4ff},		/* day (in winter too: noon in Paris
									** is only 18° high) */
	{90.0, 0x1a6ee0, 0x7cc0ff},
};

/* Colors of the scenery (by night and by day), the gauges and the buttons */
# define GROUND_NIGHT			0x1b4022
# define GROUND_DAY				0x2d6a2f
# define GRASS_NIGHT			0x2f7a3a
# define GRASS_DAY				0x58b347
# define STAR_BRIGHT			0xffffff
# define STAR_DIM				0x5d6a80
# define RAIN_NIGHT				0x3f5878
# define RAIN_DAY				0xa9cdf5
# define SNOW_NIGHT				0x7f8896	/* flakes, snowy ground */
# define SNOW_DAY				0xf2f6fb
# define FOG_NIGHT				0x2a2e35
# define FOG_DAY				0xb9c0c8
# define LIGHTNING_FLASH		0xfff7d0
# define PANEL_BACKGROUND		0x000000
# define GAUGE_BACKGROUND		0x2a2a2e
# define GAUGE_HIGH				0x4cd964
# define GAUGE_MEDIUM			0xffcc00
# define GAUGE_LOW				0xff3b30
# define BUTTON_COLOR			0x2c2c30
# define BUTTON_PRESSED			0x5c5c66

/* XP gauge, "+10xp" text and fireworks */
# define XP_BAR					0x9b6dff	/* purple */
# define XP_BAR_FLASH			0xe3d4ff	/* flash when Bip gains XP */
# define XP_FLASH_BACKGROUND	0x4b3a80	/* bar background during the flash */
# define XP_TEXT				0xd2b8ff
# define TEXT_SHADOW			0x000000
# define FIREWORK_HEAD			0xfff4d6	/* rising rocket, start of a burst */
# define FIREWORK_TRAIL			0x8a6a3a

static const uint32_t	g_firework_colors[] = {
	0xff5a7a, 0x5ad1ff, 0xffd84a, 0x8dff6a, 0xc9a8ff
};

/* ========================================================================== */
/*  Adult Bip (16 × 16, with an antenna)                                      */
/* ========================================================================== */

static const char *const	ADULT_IDLE[] = {
	"..........AA....",
	"..........AA....",
	".........k......",
	"........k.......",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHWWWBBWWWBBk.",
	"kBBBWNNBBWNNBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	ADULT_WALK[] = {
	"...........AA...",
	"...........AA...",
	"..........k.....",
	".........k......",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHWWWBBWWWBBk.",
	"kBBBWNNBBWNNBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"....FF....FF....",
	NULL
};

static const char *const	ADULT_BLINK[] = {
	"..........AA....",
	"..........AA....",
	".........k......",
	"........k.......",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBBBBBBBBBBk.",
	"kBBBBBBBBBBBBBBk",
	"kBBBkkkBBkkkBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	ADULT_EAT[] = {
	"..........AA....",
	"..........AA....",
	".........k......",
	"........k.......",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHWWWBBWWWBBk.",
	"kBBBWNNBBWNNBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBMMMMBBBBBk",
	".kDBBBMMMMBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	ADULT_PLAY[] = {
	"..........AA....",
	"..........AA....",
	".........k......",
	"........k.......",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBNBBBBNBBBk.",
	"kBBBNBNBBNBNBBBk",
	"kBBBBBBBBBBBBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBMMMMBBBBBk",
	".kDBBBBMMBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	ADULT_HAPPY[] = {
	"..........AA....",
	"..........AA....",
	".........k......",
	"........k.......",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBNBBBBNBBBk.",
	"kBBBNBNBBNBNBBBk",
	"kBBBBBBBBBBBBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBMBBMBBBBBk",
	".kDBBBBMMBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	ADULT_SULK[] = {
	"................",
	".........kk.....",
	"........k..k....",
	"........k..AA...",
	".....kkkkkkAA...",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHkkkBBkkkBBk.",
	"kBBBWWWBBWWWBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBBBBBBBBBBBBBBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBMBBMBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	ADULT_SLEEP[] = {
	"................",
	".........kk.....",
	"........k..k....",
	"........k..AA...",
	".....kkkkkkAA...",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBBBBBBBBBBk.",
	"kBBBNBNBBNBNBBBk",
	"kBBBBNBBBBNBBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMBBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

/* ========================================================================== */
/*  Crowned Bip: the adult from level 10 (16 × 16, a crown, no antenna)       */
/* ========================================================================== */

static const char *const	CROWNED_IDLE[] = {
	"................",
	".....Y.YY.Y.....",
	".....YYYYYY.....",
	".....YRYYRY.....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHWWWBBWWWBBk.",
	"kBBBWNNBBWNNBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	CROWNED_WALK[] = {
	"................",
	".....Y.YY.Y.....",
	".....YYYYYY.....",
	".....YRYYRY.....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHWWWBBWWWBBk.",
	"kBBBWNNBBWNNBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"....FF....FF....",
	NULL
};

static const char *const	CROWNED_BLINK[] = {
	"................",
	".....Y.YY.Y.....",
	".....YYYYYY.....",
	".....YRYYRY.....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBBBBBBBBBBk.",
	"kBBBBBBBBBBBBBBk",
	"kBBBkkkBBkkkBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	CROWNED_EAT[] = {
	"................",
	".....Y.YY.Y.....",
	".....YYYYYY.....",
	".....YRYYRY.....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHWWWBBWWWBBk.",
	"kBBBWNNBBWNNBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBMMMMBBBBBk",
	".kDBBBMMMMBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	CROWNED_PLAY[] = {
	"................",
	".....Y.YY.Y.....",
	".....YYYYYY.....",
	".....YRYYRY.....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBNBBBBNBBBk.",
	"kBBBNBNBBNBNBBBk",
	"kBBBBBBBBBBBBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBMMMMBBBBBk",
	".kDBBBBMMBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	CROWNED_HAPPY[] = {
	"................",
	".....Y.YY.Y.....",
	".....YYYYYY.....",
	".....YRYYRY.....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBNBBBBNBBBk.",
	"kBBBNBNBBNBNBBBk",
	"kBBBBBBBBBBBBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBMBBMBBBBBk",
	".kDBBBBMMBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	CROWNED_SULK[] = {
	"................",
	"......Y.YY.Y....",
	"......YYYYYY....",
	"......YRYYRY....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHkkkBBkkkBBk.",
	"kBBBWWWBBWWWBBBk",
	"kBBBWNNBBWNNBBBk",
	"kBBBBBBBBBBBBBBk",
	"kBBBBBBMMBBBBBBk",
	".kDBBBMBBMBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};

static const char *const	CROWNED_SLEEP[] = {
	"................",
	"......Y.YY.Y....",
	"......YYYYYY....",
	"......YRYYRY....",
	".....kkkkkk.....",
	"...kkBBBBBBkk...",
	"..kBBBBBBBBBBk..",
	".kBHHBBBBBBBBBk.",
	".kBHBBBBBBBBBBk.",
	"kBBBNBNBBNBNBBBk",
	"kBBBBNBBBBNBBBBk",
	"kBPPBBBBBBBBPPBk",
	"kBBBBBBMBBBBBBBk",
	".kDBBBBBBBBBBDk.",
	"..kkDDDDDDDDkk..",
	"...FF......FF...",
	NULL
};
/* ========================================================================== */
/*  Baby Bip (12 × 12, no antenna: it grows in adulthood)                     */
/* ========================================================================== */

static const char *const	BABY_IDLE[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHWWBBWWBBk",
	"kBBWNBBWNBBk",
	"kBBWNBBWNBBk",
	"kBPBBBBBBPBk",
	"kBBBBMMBBBBk",
	".kDBBBBBBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

static const char *const	BABY_WALK[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHWWBBWWBBk",
	"kBBWNBBWNBBk",
	"kBBWNBBWNBBk",
	"kBPBBBBBBPBk",
	"kBBBBMMBBBBk",
	".kDBBBBBBDk.",
	"..kkDDDDkk..",
	"....FF..FF..",
	NULL
};

static const char *const	BABY_BLINK[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHBBBBBBBBk",
	"kBBBBBBBBBBk",
	"kBBkkBBkkBBk",
	"kBPBBBBBBPBk",
	"kBBBBMMBBBBk",
	".kDBBBBBBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

static const char *const	BABY_EAT[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHWWBBWWBBk",
	"kBBWNBBWNBBk",
	"kBBWNBBWNBBk",
	"kBPBBBBBBPBk",
	"kBBBMMMMBBBk",
	".kDBMMMMBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

static const char *const	BABY_PLAY[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHNNBBNNBBk",
	"kBNBBNNBBNBk",
	"kBBBBBBBBBBk",
	"kBPBBBBBBPBk",
	"kBBBMMMMBBBk",
	".kDBBMMBBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

static const char *const	BABY_HAPPY[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHNNBBNNBBk",
	"kBNBBNNBBNBk",
	"kBBBBBBBBBBk",
	"kBPBBBBBBPBk",
	"kBBBMBBMBBBk",
	".kDBBMMBBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

static const char *const	BABY_SULK[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHkkBBkkBBk",
	"kBBWWBBWWBBk",
	"kBBWNBBWNBBk",
	"kBBBBBBBBBBk",
	"kBBBBMMBBBBk",
	".kDBMBBMBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

static const char *const	BABY_SLEEP[] = {
	"....kkkk....",
	"..kkBBBBkk..",
	".kBBBBBBBBk.",
	".kBHBBBBBBk.",
	"kBHBBBBBBBBk",
	"kBBBBBBBBBBk",
	"kBBkkBBkkBBk",
	"kBPBBBBBBPBk",
	"kBBBBMBBBBBk",
	".kDBBBBBBDk.",
	"..kkDDDDkk..",
	"...FF..FF...",
	NULL
};

/* ========================================================================== */
/*  Egg (10 × 12): intact, cracked, almost open                               */
/* ========================================================================== */

static const char *const	EGG[] = {
	"...cccc...",
	"..cEEEEc..",
	".cEWEEEEc.",
	".cWEEBBEc.",
	"cEWEEBBEEc",
	"cEEEEEEEEc",
	"cEBBEEEEEc",
	"cEBBEEEBEc",
	"cEEEEEEEec",
	"cEEEEEEeec",
	".ceEEEeec.",
	"..cccccc..",
	NULL
};

static const char *const	EGG_CRACKED[] = {
	"...cccc...",
	"..cEEEEc..",
	".cEWEEEEc.",
	".cWEEBBEc.",
	"cEWEEBBEEc",
	"cEcEcEEEEc",
	"ccBcBcEEEc",
	"cEBBEEEBEc",
	"cEEEEEEEec",
	"cEEEEEEeec",
	".ceEEEeec.",
	"..cccccc..",
	NULL
};

static const char *const	EGG_BROKEN[] = {
	"...cccc...",
	"..cEEEEc..",
	".cEWEEEEc.",
	".cWEEBBEc.",
	"cEWEEBBEEc",
	"cEcEcEcEcc",
	"ccBcBcEcEc",
	"cEBBEEEBEc",
	"cEEEEEEEec",
	"cEEEEEEeec",
	".ceEEEeec.",
	"..cccccc..",
	NULL
};

/* Piece of eggshell after hatching (flipped for the other side) */
static const char *const	SHELL[] = {
	"E.E.E",
	"EEEEe",
	".eee.",
	NULL
};

/* ========================================================================== */
/*  Objects and effects                                                       */
/* ========================================================================== */

static const char *const	SMALL_APPLE[] = {
	"..mG.",
	".RRR.",
	"RWRRR",
	"RRRRR",
	".RRR.",
	NULL
};

static const char *const	HEART[] = {
	"RR.RR",
	"RRRRR",
	".RRR.",
	"..R..",
	NULL
};

static const char *const	BOLT[] = {
	"..YY",
	".YY.",
	"YYYY",
	".YY.",
	"YY..",
	NULL
};

static const char *const	SMALL_BALL[] = {
	".LL.",
	"LWLL",
	"YYYY",
	".LL.",
	NULL
};

static const char *const	POOP[] = {
	"..m...",
	".mnm..",
	".mmnm.",
	"mnmmnm",
	"mmmmmm",
	NULL
};

static const char *const	SMALL_Z[] = {
	"ZZZZ",
	"..Z.",
	".Z..",
	"ZZZZ",
	NULL
};

static const char *const	SPARKLE[] = {
	".Y.",
	"YWY",
	".Y.",
	NULL
};

/* "!" on the icon when Bip needs something */
static const char *const	EXCLAMATION[] = {
	"RR",
	"RR",
	"RR",
	"RR",
	"RR",
	"RR",
	"..",
	"RR",
	"RR",
	NULL
};

/* ========================================================================== */
/*  Sky                                                                       */
/* ========================================================================== */

static const char *const	SUN[] = {
	"..YYY..",
	".YYYYY.",
	"YYYYYYY",
	"YYYYYYO",
	"YYYYYYO",
	".YYYYO.",
	"..OOO..",
	NULL
};

static const char *const	MOON[] = {
	"..SSS.",
	".SSS..",
	"SSS...",
	"SSS...",
	"SSS...",
	".SSS..",
	"..SSS.",
	NULL
};

static const char *const	CLOUD[] = {
	"...SS......",
	"..SSSS.SS..",
	".SSSSSSSSS.",
	"SSSSSSSSSSS",
	".sssssssss.",
	NULL
};

static const char *const	SMALL_CLOUD[] = {
	"..SS...",
	".SSSSS.",
	"SSSSSSS",
	".sssss.",
	NULL
};

static const char *const	LIGHTNING[] = {
	"..W",
	".W.",
	"WW.",
	".W.",
	"..W",
	".W.",
	"W..",
	"W..",
	NULL
};

/* ========================================================================== */
/*  Button icons (12 × 12)                                                    */
/* ========================================================================== */

static const char *const	BUTTON_APPLE[] = {
	"......mGG...",
	"......mGGG..",
	"..RRR.m.RR..",
	".RRRRRRRRRR.",
	"RRWWRRRRRRRR",
	"RWWRRRRRRRRR",
	"RWRRRRRRRRRR",
	"RRRRRRRRRRRr",
	"RRRRRRRRRRrr",
	".RRRRRRRRrr.",
	"..RRRRRRrr..",
	"...RR..RR...",
	NULL
};

static const char *const	BUTTON_BALL[] = {
	"....LLLL....",
	"..LLLLLLLL..",
	".LWWLLLLLLL.",
	".LWLLLLLLLL.",
	"LLLLLLLLLLLL",
	"YYYYYYYYYYYY",
	"YYYYYYYYYYYY",
	"LLLLLLLLLLLL",
	"LLLLLLLLLLLL",
	".LLLLLLLLLL.",
	"..LLLLLLLL..",
	"....LLLL....",
	NULL
};

static const char *const	BUTTON_LAMP_ON[] = {
	"...YYYY...",
	"..YYYYYY..",
	".YYWYYYYY.",
	".YWYYYYYY.",
	".YYYYYYYY.",
	".YYYYYYYY.",
	"..YYYYYY..",
	"...YYYY...",
	"...dSSd...",
	"...SddS...",
	"...dSSd...",
	"....dd....",
	NULL
};

static const char *const	BUTTON_LAMP_OFF[] = {
	"...ssss...",
	"..ssssss..",
	".ssSsssss.",
	".sSssssss.",
	".ssssssss.",
	".ssssssss.",
	"..ssssss..",
	"...ssss...",
	"...dSSd...",
	"...SddS...",
	"...dSSd...",
	"....dd....",
	NULL
};

/* ========================================================================== */
/*  Bip's poses: which sprite for which animation                             */
/* ========================================================================== */

typedef enum e_pose
{
	POSE_IDLE,
	POSE_WALK,		/* alternates with POSE_IDLE */
	POSE_BLINK,
	POSE_EAT,		/* alternates with POSE_IDLE: chewing */
	POSE_PLAY,
	POSE_HAPPY,
	POSE_SULK,
	POSE_SLEEP,
	NB_POSES
}	t_pose;

static const char *const *const	g_poses_baby[NB_POSES] = {
	BABY_IDLE, BABY_WALK, BABY_BLINK, BABY_EAT,
	BABY_PLAY, BABY_HAPPY, BABY_SULK, BABY_SLEEP
};

static const char *const *const	g_poses_adult[NB_POSES] = {
	ADULT_IDLE, ADULT_WALK, ADULT_BLINK, ADULT_EAT,
	ADULT_PLAY, ADULT_HAPPY, ADULT_SULK, ADULT_SLEEP
};

static const char *const *const	g_poses_crowned[NB_POSES] = {
	CROWNED_IDLE, CROWNED_WALK, CROWNED_BLINK, CROWNED_EAT,
	CROWNED_PLAY, CROWNED_HAPPY, CROWNED_SULK, CROWNED_SLEEP
};

/* ========================================================================== */
/*  Tiny font (3 × 6) for "+10xp"                                             */
/* ========================================================================== */

/*
** '#': lit pixel, '.': empty. Digits and "+" use the first 5 rows; "x"
** and "p" are lowercase, and the "p" goes down to the 6th row (otherwise
** it would look like a "P").
*/
# define GLYPH_WIDTH		3
# define GLYPH_HEIGHT		6

typedef struct s_glyph
{
	char		ch;
	const char	*rows[GLYPH_HEIGHT];
}	t_glyph;

static const t_glyph	g_font[] = {
	{'+', {"...", ".#.", "###", ".#.", "...", "..."}},
	{'%', {"#..", "..#", ".#.", "#..", "..#", "..."}},
	{'0', {"###", "#.#", "#.#", "#.#", "###", "..."}},
	{'1', {".#.", "##.", ".#.", ".#.", "###", "..."}},
	{'2', {"###", "..#", "###", "#..", "###", "..."}},
	{'3', {"###", "..#", ".##", "..#", "###", "..."}},
	{'4', {"#.#", "#.#", "###", "..#", "..#", "..."}},
	{'5', {"###", "#..", "###", "..#", "###", "..."}},
	{'6', {"###", "#..", "###", "#.#", "###", "..."}},
	{'7', {"###", "..#", "..#", ".#.", ".#.", "..."}},
	{'8', {"###", "#.#", "###", "#.#", "###", "..."}},
	{'9', {"###", "#.#", "###", "..#", "###", "..."}},
	{'x', {"...", "...", "#.#", ".#.", "#.#", "..."}},
	{'p', {"...", "...", "##.", "#.#", "##.", "#.."}},
};

/* ========================================================================== */
/*  List of all sprites (for make test and make preview)                      */
/* ========================================================================== */

typedef struct s_named_sprite
{
	const char			*name;
	const char *const	*rows;
}	t_named_sprite;

static const t_named_sprite	g_sprites[] = {
	{"adult_idle", ADULT_IDLE}, {"adult_walk", ADULT_WALK},
	{"adult_blink", ADULT_BLINK}, {"adult_eat", ADULT_EAT},
	{"adult_play", ADULT_PLAY}, {"adult_happy", ADULT_HAPPY},
	{"adult_sulk", ADULT_SULK}, {"adult_sleep", ADULT_SLEEP},
	{"crowned_idle", CROWNED_IDLE}, {"crowned_walk", CROWNED_WALK},
	{"crowned_blink", CROWNED_BLINK}, {"crowned_eat", CROWNED_EAT},
	{"crowned_play", CROWNED_PLAY}, {"crowned_happy", CROWNED_HAPPY},
	{"crowned_sulk", CROWNED_SULK}, {"crowned_sleep", CROWNED_SLEEP},
	{"baby_idle", BABY_IDLE}, {"baby_walk", BABY_WALK},
	{"baby_blink", BABY_BLINK}, {"baby_eat", BABY_EAT},
	{"baby_play", BABY_PLAY}, {"baby_happy", BABY_HAPPY},
	{"baby_sulk", BABY_SULK}, {"baby_sleep", BABY_SLEEP},
	{"egg", EGG}, {"egg_cracked", EGG_CRACKED}, {"egg_broken", EGG_BROKEN},
	{"shell", SHELL}, {"small_apple", SMALL_APPLE},
	{"heart", HEART}, {"bolt", BOLT}, {"small_ball", SMALL_BALL},
	{"poop", POOP}, {"small_z", SMALL_Z}, {"sparkle", SPARKLE},
	{"exclamation", EXCLAMATION}, {"sun", SUN}, {"moon", MOON},
	{"cloud", CLOUD}, {"small_cloud", SMALL_CLOUD}, {"lightning", LIGHTNING},
	{"button_apple", BUTTON_APPLE}, {"button_ball", BUTTON_BALL},
	{"button_lamp_on", BUTTON_LAMP_ON},
	{"button_lamp_off", BUTTON_LAMP_OFF},
	{NULL, NULL}
};

#endif
