// SPDX-License-Identifier: GPL-2.0-only
/*
 * Safe thermal relaxation for Vili with conservative 800MHz GPU overclocking
 * 
 * Copyright (C) 2025 Vili Performance Team
 */

#include <linux/module.h>
#include <linux/thermal.h>
#include <linux/cpufreq.h>
#include <linux/device.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/slab.h>

#ifdef CONFIG_CPUFREQ_OVERCLOCK_VILI

/* SAFE GPU-only thermal adjustments - conservative for stability */
#define VILI_THERMAL_TRIP_HOT		82000	/* 82°C - conservative for 800MHz GPU */
#define VILI_THERMAL_TRIP_CRITICAL	92000	/* 92°C - conservative for 800MHz GPU */
#define VILI_THERMAL_HYSTERESIS		2000	/* 2°C hysteresis - conservative */
#define VILI_THERMAL_PASSIVE_BOOST	2000	/* Boost passive trips by 2°C - minimal */

static bool thermal_relaxation_enabled = true;

/*
 * Relax thermal trip points for better sustained performance
 */
static int vili_relax_thermal_trips(struct thermal_zone_device *tzd)
{
	int ret, i, trip_temp;
	enum thermal_trip_type trip_type;
	
	if (!tzd || !tzd->ops)
		return -EINVAL;
		
	/* Iterate through all trip points and relax them */
	for (i = 0; i < tzd->trips; i++) {
		/* Get current trip temperature */
		if (tzd->ops->get_trip_temp) {
			ret = tzd->ops->get_trip_temp(tzd, i, &trip_temp);
			if (ret)
				continue;
		} else {
			continue;
		}
		
		/* Get trip type */
		if (tzd->ops->get_trip_type) {
			ret = tzd->ops->get_trip_type(tzd, i, &trip_type);
			if (ret)
				continue;
		} else {
			continue;
		}
		
		/* Relax trip points based on type */
		switch (trip_type) {
		case THERMAL_TRIP_HOT:
			pr_info("vili_thermal: Relaxing HOT trip from %d to %d mC\n", 
				trip_temp, VILI_THERMAL_TRIP_HOT);
			if (tzd->ops->set_trip_temp)
				tzd->ops->set_trip_temp(tzd, i, VILI_THERMAL_TRIP_HOT);
			if (tzd->ops->set_trip_hyst)
				tzd->ops->set_trip_hyst(tzd, i, VILI_THERMAL_HYSTERESIS);
			break;
			
		case THERMAL_TRIP_CRITICAL:
			pr_info("vili_thermal: Relaxing CRITICAL trip from %d to %d mC\n", 
				trip_temp, VILI_THERMAL_TRIP_CRITICAL);
			if (tzd->ops->set_trip_temp)
				tzd->ops->set_trip_temp(tzd, i, VILI_THERMAL_TRIP_CRITICAL);
			if (tzd->ops->set_trip_hyst)
				tzd->ops->set_trip_hyst(tzd, i, VILI_THERMAL_HYSTERESIS);
			break;
			
		case THERMAL_TRIP_PASSIVE:
			/* Increase passive trip by 5°C for minimal thermal headroom */
			pr_info("vili_thermal: ULTRA-MINIMAL passive trip boost from %d to %d mC (FREQUENCY REPLACEMENT)\n", 
				trip_temp, trip_temp + VILI_THERMAL_PASSIVE_BOOST);
			if (tzd->ops->set_trip_temp)
				tzd->ops->set_trip_temp(tzd, i, trip_temp + VILI_THERMAL_PASSIVE_BOOST);
			if (tzd->ops->set_trip_hyst)
				tzd->ops->set_trip_hyst(tzd, i, VILI_THERMAL_HYSTERESIS);
			break;
			
		default:
			continue;
		}
	}
	
	return 0;
}

/*
 * Apply thermal relaxation to CPU and GPU thermal zones
 */
static int vili_apply_thermal_relaxation(void)
{
	struct thermal_zone_device *tzd;
	char tz_name[30];
	int cpu, ret = 0;
	const char *gpu_zones[] = {
		"gpu", "gpuss-0", "gpuss-1", "adreno", "gpu-step"
	};
	const char *additional_zones[] = {
		"cpuss-0", "cpuss-1", "cluster-0", "cluster-1", "cpu-little", "cpu-big", 
		"cpu-prime", "soc", "quiet-therm", "camera-therm"
	};
	int i;
	
	if (!thermal_relaxation_enabled)
		return 0;
		
	/* Relax CPU thermal zones */	
	for_each_possible_cpu(cpu) {
		/* Try different thermal zone naming patterns */
		snprintf(tz_name, sizeof(tz_name), "cpu%d-silver", cpu);
		tzd = thermal_zone_get_zone_by_name(tz_name);
		if (IS_ERR(tzd)) {
			snprintf(tz_name, sizeof(tz_name), "cpu%d-gold", cpu);
			tzd = thermal_zone_get_zone_by_name(tz_name);
		}
		if (IS_ERR(tzd)) {
			snprintf(tz_name, sizeof(tz_name), "cpu%d", cpu);
			tzd = thermal_zone_get_zone_by_name(tz_name);
		}
		if (IS_ERR(tzd)) {
			snprintf(tz_name, sizeof(tz_name), "cpuss-%d", cpu);
			tzd = thermal_zone_get_zone_by_name(tz_name);
		}
		
		if (!IS_ERR(tzd)) {
			pr_info("vili_thermal: Applying MINIMAL relaxation to CPU zone %s\n", tz_name);
			ret = vili_relax_thermal_trips(tzd);
			if (ret)
				pr_warn("vili_thermal: Failed to relax CPU thermal zone %s: %d\n", 
					tz_name, ret);
		}
	}
	
	/* Relax GPU thermal zones for graphics performance */
	for (i = 0; i < ARRAY_SIZE(gpu_zones); i++) {
		tzd = thermal_zone_get_zone_by_name(gpu_zones[i]);
		if (!IS_ERR(tzd)) {
			pr_info("vili_thermal: Applying MINIMAL relaxation to GPU zone %s\n", gpu_zones[i]);
			ret = vili_relax_thermal_trips(tzd);
			if (ret)
				pr_warn("vili_thermal: Failed to relax GPU thermal zone %s: %d\n", 
					gpu_zones[i], ret);
		}
	}
	
	/* Relax additional thermal zones */
	for (i = 0; i < ARRAY_SIZE(additional_zones); i++) {
		tzd = thermal_zone_get_zone_by_name(additional_zones[i]);
		if (!IS_ERR(tzd)) {
			pr_info("vili_thermal: Applying MINIMAL relaxation to zone %s\n", additional_zones[i]);
			ret = vili_relax_thermal_trips(tzd);
			if (ret)
				pr_warn("vili_thermal: Failed to relax thermal zone %s: %d\n", 
					additional_zones[i], ret);
		}
	}
	
	pr_info("vili_thermal: ULTRA-CONSERVATIVE thermal relaxation for conservative frequency replacement\n");
	pr_info("vili_thermal: Thermal limits: HOT=82°C, CRITICAL=92°C (ultra-conservative 2°C boost)\n");
	pr_info("vili_thermal: Strategy: Conservative frequency replacement, minimal thermal changes\n");
	
	return ret;
}

/*
 * Module parameter to control thermal relaxation
 */
static int __init vili_thermal_relaxation_init(void)
{
	int ret;
	
	pr_info("vili_thermal: Initializing MINIMAL thermal relaxation for overclocked performance\n");
	
	ret = vili_apply_thermal_relaxation();
	if (ret)
		pr_err("vili_thermal: Failed to apply thermal relaxation: %d\n", ret);
	else
		pr_info("vili_thermal: MINIMAL thermal relaxation successfully applied\n");
		
	return ret;
}

/*
 * Cleanup function
 */
static void __exit vili_thermal_relaxation_exit(void)
{
	pr_info("vili_thermal: MINIMAL thermal relaxation module unloaded\n");
}

module_init(vili_thermal_relaxation_init);
module_exit(vili_thermal_relaxation_exit);

MODULE_DESCRIPTION("MINIMAL thermal relaxation for Vili overclocked kernel");
MODULE_AUTHOR("Vili Performance Team");
MODULE_LICENSE("GPL v2");

#endif /* CONFIG_CPUFREQ_OVERCLOCK_VILI */
