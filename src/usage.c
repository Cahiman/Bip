/*
** usage.c — How busy the Mac is: CPU and memory, asked to the kernel.
*/

#include <string.h>
#include <sys/sysctl.h>
#include "usage.h"

/* mach_host_self() takes a new reference at each call: ask only once */
static host_t	this_mac(void)
{
	static host_t	host = MACH_PORT_NULL;

	if (host == MACH_PORT_NULL)
		host = mach_host_self();
	return (host);
}

/*
** Ticks spent in each state (user, system, idle, nice) since boot, as the
** sum of all cores. host_statistics(HOST_CPU_LOAD_INFO) gives that sum too,
** but sometimes returns the same values twice in a row.
** The kernel allocates the array: it must be given back, or it leaks.
*/
int	cpu_read(t_cpu_ticks *ticks)
{
	processor_cpu_load_info_t	load;
	processor_info_array_t		info;
	mach_msg_type_number_t		count;
	natural_t					cores;
	natural_t					i;

	if (host_processor_info(this_mac(), PROCESSOR_CPU_LOAD_INFO, &cores,
			&info, &count) != KERN_SUCCESS)
		return (-1);
	load = (processor_cpu_load_info_t)info;
	memset(ticks, 0, sizeof(*ticks));
	i = 0;
	while (i < cores * CPU_STATE_MAX)
	{
		ticks->state[i % CPU_STATE_MAX]
			+= load[i / CPU_STATE_MAX].cpu_ticks[i % CPU_STATE_MAX];
		i++;
	}
	vm_deallocate(mach_task_self(), (vm_address_t)info,
		count * sizeof(integer_t));
	return (0);
}

/* The 32-bit subtraction stays right when a counter wraps around to 0 */
double	cpu_percent(const t_cpu_ticks *before, const t_cpu_ticks *after)
{
	uint64_t	total;
	uint32_t	idle;
	int			i;

	total = 0;
	i = 0;
	while (i < CPU_STATE_MAX)
	{
		total += (uint32_t)(after->state[i] - before->state[i]);
		i++;
	}
	idle = after->state[CPU_STATE_IDLE] - before->state[CPU_STATE_IDLE];
	if (total == 0)
		return (0.0);
	return (100.0 * (double)(total - idle) / (double)total);
}

/* In bytes. Close to Activity Monitor's "Memory Used": app memory (without
** its purgeable part) + wired + compressed. */
int	memory_read(uint64_t *used, uint64_t *total)
{
	vm_statistics64_data_t	vm;
	mach_msg_type_number_t	count;
	vm_size_t				page;
	size_t					size;
	uint64_t				pages;

	size = sizeof(*total);
	count = HOST_VM_INFO64_COUNT;
	if (sysctlbyname("hw.memsize", total, &size, NULL, 0) != 0
		|| host_page_size(this_mac(), &page) != KERN_SUCCESS
		|| host_statistics64(this_mac(), HOST_VM_INFO64,
			(host_info64_t)&vm, &count) != KERN_SUCCESS)
		return (-1);
	pages = (uint64_t)vm.internal_page_count + vm.wire_count
		+ vm.compressor_page_count;
	if (pages > vm.purgeable_count)
		pages -= vm.purgeable_count;
	*used = pages * page;
	return (0);
}
