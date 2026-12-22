/*
** usage.h — How busy the Mac is: CPU and memory.
*/

#ifndef USAGE_H
# define USAGE_H

# include <mach/mach.h>
# include <stdint.h>

/* Cumulative 32-bit kernel counters, all cores added up: only the
** difference between two of them is meaningful */
typedef struct s_cpu_ticks
{
	uint32_t	state[CPU_STATE_MAX];
}	t_cpu_ticks;

/* Both return 0, or -1 if the kernel refuses */
int				cpu_read(t_cpu_ticks *ticks);
int				memory_read(uint64_t *used, uint64_t *total);

/* CPU usage between two readings, from 0 to 100 */
double			cpu_percent(const t_cpu_ticks *before,
					const t_cpu_ticks *after);

#endif
