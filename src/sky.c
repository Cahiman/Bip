/*
** sky.c — The real sky: where the sun is, and what the weather is like.
**
** The sun's position only depends on the place and the time, so it is
** computed here, without any network: the low precision formulas of the
** US Naval Observatory are good to a hundredth of a degree, which puts
** sunrise and sunset within about a minute.
**
** The place comes from ~/.bip/location if that file exists, otherwise
** from the time zone: zone.tab gives the coordinates of its main city.
**
** The weather comes from Open-Meteo as a WMO code: main.m fetches it,
** this file only translates it.
*/

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bip.h"

#define J2000			946728000.0	/* 2000-01-01 at noon UTC, as a time_t */
#define RADIANS			(M_PI / 180.0)
#define SUN_ON_HORIZON	-0.833		/* refraction + radius of the sun */
#define RISE_MIN		1.0			/* keeps the divisions of sky_sun safe */
#define RISE_MAX		179.0

/* ========================================================================== */
/*  The sun                                                                   */
/* ========================================================================== */

/* Angle between -180 and 180 degrees */
static double	wrap(double degrees)
{
	degrees = fmod(degrees + 180.0, 360.0);
	if (degrees < 0.0)
		degrees += 360.0;
	return (degrees - 180.0);
}

/* Where the sun is among the stars, "days" days after J2000, in degrees */
static void	sun_coordinates(double days, double *declination,
				double *ascension)
{
	double	anomaly;
	double	longitude;
	double	obliquity;

	anomaly = (357.529 + 0.98560028 * days) * RADIANS;
	longitude = (280.459 + 0.98564736 * days + 1.915 * sin(anomaly)
			+ 0.020 * sin(2.0 * anomaly)) * RADIANS;
	obliquity = (23.439 - 0.00000036 * days) * RADIANS;
	*declination = asin(sin(obliquity) * sin(longitude)) / RADIANS;
	*ascension = atan2(cos(obliquity) * sin(longitude), cos(longitude))
		/ RADIANS;
}

/* Height of the sun above the horizon, in degrees */
static double	elevation(double latitude, double declination,
				double hour_angle)
{
	double	phi;
	double	delta;

	phi = latitude * RADIANS;
	delta = declination * RADIANS;
	return (asin(sin(phi) * sin(delta)
			+ cos(phi) * cos(delta) * cos(hour_angle * RADIANS)) / RADIANS);
}

/* Hour angle of sunset (sunrise is its opposite), kept between 1 (the sun
** barely rises) and 179 degrees (it barely sets) */
static double	sunset_angle(double latitude, double declination)
{
	double	phi;
	double	delta;
	double	cosine;
	double	angle;

	phi = latitude * RADIANS;
	delta = declination * RADIANS;
	cosine = (sin(SUN_ON_HORIZON * RADIANS) - sin(phi) * sin(delta))
		/ (cos(phi) * cos(delta));
	angle = acos(fmax(-1.0, fmin(1.0, cosine))) / RADIANS;
	return (fmax(RISE_MIN, fmin(RISE_MAX, angle)));
}

void	sky_sun(t_sky *sky, t_place place, time_t now)
{
	double	days;
	double	declination;
	double	ascension;
	double	hour_angle;
	double	sunset;

	days = ((double)now - J2000) / DAY;
	sun_coordinates(days, &declination, &ascension);
	hour_angle = wrap(280.46061837 + 360.98564736629 * days
			+ place.longitude - ascension);
	sky->sun = elevation(place.latitude, declination, hour_angle);
	sky->highest = elevation(place.latitude, declination, 0.0);
	sky->lowest = elevation(place.latitude, declination, 180.0);
	sunset = sunset_angle(place.latitude, declination);
	sky->day = (hour_angle + sunset) / (2.0 * sunset);
	sky->night = fmod(hour_angle - sunset + 360.0, 360.0)
		/ (360.0 - 2.0 * sunset);
}

/* ========================================================================== */
/*  The weather                                                               */
/* ========================================================================== */

t_weather	weather_from_code(int code)
{
	if (code == 0 || code == 1)
		return (WEATHER_CLEAR);
	if (code == 2)
		return (WEATHER_PARTLY_CLOUDY);
	if (code == 3)
		return (WEATHER_OVERCAST);
	if (code == 45 || code == 48)
		return (WEATHER_FOG);
	if (code >= 51 && code <= 57)
		return (WEATHER_DRIZZLE);
	if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82))
		return (WEATHER_RAIN);
	if ((code >= 71 && code <= 77) || code == 85 || code == 86)
		return (WEATHER_SNOW);
	if (code >= 95 && code <= 99)
		return (WEATHER_STORM);
	return (WEATHER_UNKNOWN);
}

const char	*weather_name(t_weather weather)
{
	static const char	*names[] = {
		"unknown", "clear", "partly cloudy", "overcast", "fog", "drizzle",
		"rain", "snow", "thunderstorm"
	};

	if ((unsigned int)weather >= sizeof(names) / sizeof(names[0]))
		return (names[WEATHER_UNKNOWN]);
	return (names[weather]);
}

/* ========================================================================== */
/*  The place                                                                 */
/* ========================================================================== */

static int	valid_place(double latitude, double longitude)
{
	return (fabs(latitude) <= 90.0 && fabs(longitude) <= 180.0);
}

/* Reads a number and the spaces after it. 0 if there was a number */
static int	read_number(char **s, double *value)
{
	char	*end;

	*value = strtod(*s, &end);
	if (end == *s)
		return (-1);
	while (isspace((unsigned char)*end))
		end++;
	*s = end;
	return (0);
}

/* "48.85 2.35" or "48.8566, 2.3522" (as copied from a map) */
int	place_read(t_place *place, const char *path)
{
	FILE	*f;
	char	line[128];
	char	*s;
	double	latitude;
	double	longitude;

	f = fopen(path, "r");
	if (f == NULL)
		return (-1);
	s = fgets(line, sizeof(line), f);
	fclose(f);
	if (s == NULL || read_number(&s, &latitude) != 0)
		return (-1);
	if (*s == ',')
		s++;
	if (read_number(&s, &longitude) != 0 || *s != '\0'
		|| !valid_place(latitude, longitude))
		return (-1);
	place->latitude = latitude;
	place->longitude = longitude;
	return (0);
}

/* Value of n decimal digits */
static double	digits(const char *s, int n)
{
	double	value;

	value = 0.0;
	while (n-- > 0)
		value = value * 10.0 + (*s++ - '0');
	return (value);
}

/* zone.tab angle: sign, degrees (2 or 3 digits), minutes, maybe seconds,
** as in "+4852" or "-0740023" */
static int	read_angle(const char *s, size_t length, int degree_digits,
				double *angle)
{
	size_t	i;

	if (length != (size_t)degree_digits + 3
		&& length != (size_t)degree_digits + 5)
		return (-1);
	if (s[0] != '+' && s[0] != '-')
		return (-1);
	i = 1;
	while (i < length)
		if (!isdigit((unsigned char)s[i++]))
			return (-1);
	*angle = digits(s + 1, degree_digits)
		+ digits(s + 1 + degree_digits, 2) / 60.0;
	if (length == (size_t)degree_digits + 5)
		*angle += digits(s + 3 + degree_digits, 2) / 3600.0;
	if (s[0] == '-')
		*angle = -*angle;
	return (0);
}

/* "+4852+00220": latitude then longitude */
static int	read_coordinates(t_place *place, const char *s)
{
	size_t	split;

	split = strcspn(s + 1, "+-") + 1;
	if (s[split] == '\0'
		|| read_angle(s, split, 2, &place->latitude) != 0
		|| read_angle(s + split, strlen(s + split), 3,
			&place->longitude) != 0)
		return (-1);
	return (valid_place(place->latitude, place->longitude) ? 0 : -1);
}

/* zone.tab lines: country code, coordinates, zone name, maybe a comment */
int	place_from_zone(t_place *place, const char *zone, const char *zone_tab)
{
	FILE	*f;
	char	line[512];
	char	coordinates[32];
	char	name[128];
	t_place	found;

	if (zone == NULL)
		return (-1);
	f = fopen(zone_tab, "r");
	if (f == NULL)
		return (-1);
	while (fgets(line, sizeof(line), f) != NULL)
	{
		if (line[0] == '#' || sscanf(line, "%*s %31s %127s",
				coordinates, name) != 2 || strcmp(name, zone) != 0)
			continue ;
		fclose(f);
		if (read_coordinates(&found, coordinates) != 0)
			return (-1);
		*place = found;
		return (0);
	}
	fclose(f);
	return (-1);
}
