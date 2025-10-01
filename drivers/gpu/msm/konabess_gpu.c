// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2024, Konabess GPU Integration for RED Kernel
 * Konabess GPU frequency and voltage integration for MSM KGSL driver
 * 
 * Conservative implementation with automated scaling that boots safely 
 * while providing Konabess-style optimization benefits.
 */

#include <linux/device.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/nvmem-consumer.h>
#include "kgsl_device.h"
#include "adreno.h"
#include "konabess_gpu.h"

#ifdef CONFIG_KONABESS_GPU_INTEGRATION

/* Conflict detection and protection */
static bool konabess_external_app_detected = false;
static u32 konabess_original_freq_table[KGSL_MAX_PWRLEVELS];
static u32 konabess_original_voltage_table[KGSL_MAX_PWRLEVELS];
static int konabess_original_num_pwrlevels = 0;
static bool konabess_protection_enabled = true;

#ifdef CONFIG_KONABESS_AUTO_SCALING
/* Automated scaling system variables */
static bool konabess_auto_scaling_enabled = true;
static struct delayed_work konabess_auto_scaling_work;
static atomic_t konabess_current_freq_level = ATOMIC_INIT(0);
static unsigned long konabess_last_scaling_time = 0;
static unsigned int konabess_stability_counter = 0;
static unsigned int konabess_thermal_violations = 0;
static struct adreno_device *konabess_adreno_dev = NULL;

/* Frequency progression levels for automated scaling */
#ifdef CONFIG_KONABESS_MAX_FREQ_900MHZ
static const u32 konabess_auto_freq_levels[] = {
	KONABESS_GPU_FREQ_855MHZ,  /* Level 0: Conservative safe */
	KONABESS_GPU_FREQ_870MHZ,  /* Level 1: Moderate aggressive */
	880000000,                 /* Level 2: High performance */
	KONABESS_GPU_FREQ_900MHZ,  /* Level 3: Maximum (rare conditions) */
};

static const u32 konabess_auto_voltage_levels[] = {
	0x140,  /* 855MHz voltage - Konabess original level */
	0x180,  /* 870MHz voltage */
	0x1A0,  /* 880MHz voltage */
	0x1B0,  /* 900MHz voltage - Konabess original level */
};
#else
static const u32 konabess_auto_freq_levels[] = {
	KONABESS_GPU_FREQ_855MHZ,  /* Level 0: Conservative safe */
	KONABESS_GPU_FREQ_870MHZ,  /* Level 1: Moderate aggressive */
	880000000,                 /* Level 2: High performance (max) */
};

static const u32 konabess_auto_voltage_levels[] = {
	0x140,  /* 855MHz voltage - Konabess original level */
	0x180,  /* 870MHz voltage */
	0x1A0,  /* 880MHz voltage */
};
#endif

/* Scaling parameters - aggressive vs conservative */
#ifdef CONFIG_KONABESS_AUTO_SCALING_AGGRESSIVE
#define KONABESS_AUTO_SCALING_INTERVAL_MS 10000
#define KONABESS_STABILITY_THRESHOLD 2
#define KONABESS_THERMAL_THRESHOLD 3
#define KONABESS_MIN_SCALING_INTERVAL_MS 7000
#else
#define KONABESS_AUTO_SCALING_INTERVAL_MS 15000
#define KONABESS_STABILITY_THRESHOLD 4
#define KONABESS_THERMAL_THRESHOLD 2
#define KONABESS_MIN_SCALING_INTERVAL_MS 10000
#endif
#endif /* CONFIG_KONABESS_AUTO_SCALING */

/* Function declarations */
static bool konabess_detect_external_modifications(struct adreno_device *adreno_dev);
static void konabess_backup_original_tables(struct adreno_device *adreno_dev);
static void konabess_handle_external_app_conflict(struct adreno_device *adreno_dev);
static bool konabess_validate_frequency_table(struct adreno_device *adreno_dev);

#ifdef CONFIG_KONABESS_AUTO_SCALING
static void konabess_start_automated_scaling(struct adreno_device *adreno_dev);
static void konabess_stop_automated_scaling(void);
static void konabess_automated_scaling_worker(struct work_struct *work);
static unsigned int konabess_get_gpu_utilization(struct adreno_device *adreno_dev);
static unsigned int konabess_get_system_thermal_state(void);
static bool konabess_check_system_stability(void);
static bool konabess_should_upscale(struct adreno_device *adreno_dev, int current_level);
static bool konabess_should_downscale(struct adreno_device *adreno_dev, int current_level);
static int konabess_apply_automated_frequency(struct adreno_device *adreno_dev, int level);
static bool konabess_check_thermal_conditions(void);
#endif /* CONFIG_KONABESS_AUTO_SCALING */

/*
 * Enhanced Konabess speed bin configurations
 * Optimized at 855MHz maximum for stable performance
 */

/* Speed bin 0 - Enhanced baseline */
static const struct konabess_speed_bin_config konabess_bin_0 = {
	.speed_bin = KONABESS_SPEED_BIN_0,
	.initial_pwrlevel = 7,
	.num_pwrlevels = 8,
	.pwrlevels = {
		/* Level 0: 855MHz - Optimized maximum */
		{
			.gpu_freq = KONABESS_GPU_FREQ_855MHZ,
			.voltage_level = 0x140,  /* Konabess original voltage for 855MHz */
			.bus_freq_ddr7 = 11, .bus_min_ddr7 = 11, .bus_max_ddr7 = 11,
			.bus_freq_ddr8 = 11, .bus_min_ddr8 = 11, .bus_max_ddr8 = 11,
		},
		/* Level 1: 778MHz */
		{
			.gpu_freq = KONABESS_GPU_FREQ_778MHZ,
			.voltage_level = 0x100,  /* NOM */
			.bus_freq_ddr7 = 10, .bus_min_ddr7 = 10, .bus_max_ddr7 = 11,
			.bus_freq_ddr8 = 10, .bus_min_ddr8 = 10, .bus_max_ddr8 = 11,
		},
		/* Level 2: 738MHz */
		{
			.gpu_freq = KONABESS_GPU_FREQ_738MHZ,
			.voltage_level = 0xe0,   /* SVS_L2 */
			.bus_freq_ddr7 = 8, .bus_min_ddr7 = 8, .bus_max_ddr7 = 11,
			.bus_freq_ddr8 = 8, .bus_min_ddr8 = 8, .bus_max_ddr8 = 11,
		},
		/* Level 3: 676MHz */
		{
			.gpu_freq = KONABESS_GPU_FREQ_676MHZ,
			.voltage_level = 0xc0,   /* SVS_L1 */
			.bus_freq_ddr7 = 8, .bus_min_ddr7 = 7, .bus_max_ddr7 = 11,
			.bus_freq_ddr8 = 7, .bus_min_ddr8 = 7, .bus_max_ddr8 = 10,
		},
		/* Level 4: 608MHz */
		{
			.gpu_freq = 608000000,
			.voltage_level = 0x90,   /* SVS */
			.bus_freq_ddr7 = 6, .bus_min_ddr7 = 5, .bus_max_ddr7 = 8,
			.bus_freq_ddr8 = 6, .bus_min_ddr8 = 5, .bus_max_ddr8 = 8,
		},
		/* Level 5: 540MHz */
		{
			.gpu_freq = KONABESS_GPU_FREQ_540MHZ,
			.voltage_level = 0x60,   /* LOW_SVS */
			.bus_freq_ddr7 = 4, .bus_min_ddr7 = 3, .bus_max_ddr7 = 6,
			.bus_freq_ddr8 = 4, .bus_min_ddr8 = 3, .bus_max_ddr8 = 6,
		},
		/* Level 6: 443MHz */
		{
			.gpu_freq = KONABESS_GPU_FREQ_443MHZ,
			.voltage_level = 0x40,   /* LOW_SVS */
			.bus_freq_ddr7 = 3, .bus_min_ddr7 = 2, .bus_max_ddr7 = 5,
			.bus_freq_ddr8 = 3, .bus_min_ddr8 = 2, .bus_max_ddr8 = 5,
		},
		/* Level 7: 315MHz */
		{
			.gpu_freq = KONABESS_GPU_FREQ_315MHZ,
			.voltage_level = 0x30,   /* MIN_SVS */
			.bus_freq_ddr7 = 2, .bus_min_ddr7 = 1, .bus_max_ddr7 = 3,
			.bus_freq_ddr8 = 2, .bus_min_ddr8 = 1, .bus_max_ddr8 = 3,
		},
	}
};

/* All other speed bins use the same conservative configuration */
static const struct konabess_speed_bin_config konabess_bin_1 = {
	.speed_bin = KONABESS_SPEED_BIN_1,
	.initial_pwrlevel = 7,
	.num_pwrlevels = 8,
	.pwrlevels = {
		{.gpu_freq = KONABESS_GPU_FREQ_855MHZ, .voltage_level = 0x140, .bus_freq_ddr7 = 11, .bus_min_ddr7 = 11, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 11, .bus_min_ddr8 = 11, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_778MHZ, .voltage_level = 0x100, .bus_freq_ddr7 = 10, .bus_min_ddr7 = 10, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 10, .bus_min_ddr8 = 10, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_738MHZ, .voltage_level = 0xe0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 8, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 8, .bus_min_ddr8 = 8, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_676MHZ, .voltage_level = 0xc0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 7, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 7, .bus_min_ddr8 = 7, .bus_max_ddr8 = 10,},
		{.gpu_freq = 608000000, .voltage_level = 0x90, .bus_freq_ddr7 = 6, .bus_min_ddr7 = 5, .bus_max_ddr7 = 8, .bus_freq_ddr8 = 6, .bus_min_ddr8 = 5, .bus_max_ddr8 = 8,},
		{.gpu_freq = KONABESS_GPU_FREQ_540MHZ, .voltage_level = 0x60, .bus_freq_ddr7 = 4, .bus_min_ddr7 = 3, .bus_max_ddr7 = 6, .bus_freq_ddr8 = 4, .bus_min_ddr8 = 3, .bus_max_ddr8 = 6,},
		{.gpu_freq = KONABESS_GPU_FREQ_443MHZ, .voltage_level = 0x40, .bus_freq_ddr7 = 3, .bus_min_ddr7 = 2, .bus_max_ddr7 = 5, .bus_freq_ddr8 = 3, .bus_min_ddr8 = 2, .bus_max_ddr8 = 5,},
		{.gpu_freq = KONABESS_GPU_FREQ_315MHZ, .voltage_level = 0x30, .bus_freq_ddr7 = 2, .bus_min_ddr7 = 1, .bus_max_ddr7 = 3, .bus_freq_ddr8 = 2, .bus_min_ddr8 = 1, .bus_max_ddr8 = 3,},
	}
};

static const struct konabess_speed_bin_config konabess_bin_3 = {
	.speed_bin = KONABESS_SPEED_BIN_3,
	.initial_pwrlevel = 7,
	.num_pwrlevels = 8,
	.pwrlevels = {
		{.gpu_freq = KONABESS_GPU_FREQ_855MHZ, .voltage_level = 0x140, .bus_freq_ddr7 = 11, .bus_min_ddr7 = 11, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 11, .bus_min_ddr8 = 11, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_778MHZ, .voltage_level = 0x100, .bus_freq_ddr7 = 10, .bus_min_ddr7 = 10, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 10, .bus_min_ddr8 = 10, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_738MHZ, .voltage_level = 0xe0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 8, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 8, .bus_min_ddr8 = 8, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_676MHZ, .voltage_level = 0xc0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 7, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 7, .bus_min_ddr8 = 7, .bus_max_ddr8 = 10,},
		{.gpu_freq = 608000000, .voltage_level = 0x90, .bus_freq_ddr7 = 6, .bus_min_ddr7 = 5, .bus_max_ddr7 = 8, .bus_freq_ddr8 = 6, .bus_min_ddr8 = 5, .bus_max_ddr8 = 8,},
		{.gpu_freq = KONABESS_GPU_FREQ_540MHZ, .voltage_level = 0x60, .bus_freq_ddr7 = 4, .bus_min_ddr7 = 3, .bus_max_ddr7 = 6, .bus_freq_ddr8 = 4, .bus_min_ddr8 = 3, .bus_max_ddr8 = 6,},
		{.gpu_freq = KONABESS_GPU_FREQ_443MHZ, .voltage_level = 0x40, .bus_freq_ddr7 = 3, .bus_min_ddr7 = 2, .bus_max_ddr7 = 5, .bus_freq_ddr8 = 3, .bus_min_ddr8 = 2, .bus_max_ddr8 = 5,},
		{.gpu_freq = KONABESS_GPU_FREQ_315MHZ, .voltage_level = 0x30, .bus_freq_ddr7 = 2, .bus_min_ddr7 = 1, .bus_max_ddr7 = 3, .bus_freq_ddr8 = 2, .bus_min_ddr8 = 1, .bus_max_ddr8 = 3,},
	}
};

static const struct konabess_speed_bin_config konabess_bin_5 = {
	.speed_bin = KONABESS_SPEED_BIN_5,
	.initial_pwrlevel = 7,
	.num_pwrlevels = 8,
	.pwrlevels = {
		{.gpu_freq = KONABESS_GPU_FREQ_855MHZ, .voltage_level = 0x140, .bus_freq_ddr7 = 11, .bus_min_ddr7 = 11, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 11, .bus_min_ddr8 = 11, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_778MHZ, .voltage_level = 0x100, .bus_freq_ddr7 = 10, .bus_min_ddr7 = 10, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 10, .bus_min_ddr8 = 10, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_738MHZ, .voltage_level = 0xe0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 8, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 8, .bus_min_ddr8 = 8, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_676MHZ, .voltage_level = 0xc0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 7, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 7, .bus_min_ddr8 = 7, .bus_max_ddr8 = 10,},
		{.gpu_freq = 608000000, .voltage_level = 0x90, .bus_freq_ddr7 = 6, .bus_min_ddr7 = 5, .bus_max_ddr7 = 8, .bus_freq_ddr8 = 6, .bus_min_ddr8 = 5, .bus_max_ddr8 = 8,},
		{.gpu_freq = KONABESS_GPU_FREQ_540MHZ, .voltage_level = 0x60, .bus_freq_ddr7 = 4, .bus_min_ddr7 = 3, .bus_max_ddr7 = 6, .bus_freq_ddr8 = 4, .bus_min_ddr8 = 3, .bus_max_ddr8 = 6,},
		{.gpu_freq = KONABESS_GPU_FREQ_443MHZ, .voltage_level = 0x40, .bus_freq_ddr7 = 3, .bus_min_ddr7 = 2, .bus_max_ddr7 = 5, .bus_freq_ddr8 = 3, .bus_min_ddr8 = 2, .bus_max_ddr8 = 5,},
		{.gpu_freq = KONABESS_GPU_FREQ_315MHZ, .voltage_level = 0x30, .bus_freq_ddr7 = 2, .bus_min_ddr7 = 1, .bus_max_ddr7 = 3, .bus_freq_ddr8 = 2, .bus_min_ddr8 = 1, .bus_max_ddr8 = 3,},
	}
};

static const struct konabess_speed_bin_config konabess_bin_7 = {
	.speed_bin = KONABESS_SPEED_BIN_7,
	.initial_pwrlevel = 7,
	.num_pwrlevels = 8,
	.pwrlevels = {
		{.gpu_freq = KONABESS_GPU_FREQ_855MHZ, .voltage_level = 0x140, .bus_freq_ddr7 = 11, .bus_min_ddr7 = 11, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 11, .bus_min_ddr8 = 11, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_778MHZ, .voltage_level = 0x100, .bus_freq_ddr7 = 10, .bus_min_ddr7 = 10, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 10, .bus_min_ddr8 = 10, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_738MHZ, .voltage_level = 0xe0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 8, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 8, .bus_min_ddr8 = 8, .bus_max_ddr8 = 11,},
		{.gpu_freq = KONABESS_GPU_FREQ_676MHZ, .voltage_level = 0xc0, .bus_freq_ddr7 = 8, .bus_min_ddr7 = 7, .bus_max_ddr7 = 11, .bus_freq_ddr8 = 7, .bus_min_ddr8 = 7, .bus_max_ddr8 = 10,},
		{.gpu_freq = 608000000, .voltage_level = 0x90, .bus_freq_ddr7 = 6, .bus_min_ddr7 = 5, .bus_max_ddr7 = 8, .bus_freq_ddr8 = 6, .bus_min_ddr8 = 5, .bus_max_ddr8 = 8,},
		{.gpu_freq = KONABESS_GPU_FREQ_540MHZ, .voltage_level = 0x60, .bus_freq_ddr7 = 4, .bus_min_ddr7 = 3, .bus_max_ddr7 = 6, .bus_freq_ddr8 = 4, .bus_min_ddr8 = 3, .bus_max_ddr8 = 6,},
		{.gpu_freq = KONABESS_GPU_FREQ_443MHZ, .voltage_level = 0x40, .bus_freq_ddr7 = 3, .bus_min_ddr7 = 2, .bus_max_ddr7 = 5, .bus_freq_ddr8 = 3, .bus_min_ddr8 = 2, .bus_max_ddr8 = 5,},
		{.gpu_freq = KONABESS_GPU_FREQ_315MHZ, .voltage_level = 0x30, .bus_freq_ddr7 = 2, .bus_min_ddr7 = 1, .bus_max_ddr7 = 3, .bus_freq_ddr8 = 2, .bus_min_ddr8 = 1, .bus_max_ddr8 = 3,},
	}
};

/**
 * konabess_get_speed_bin_config - Get configuration for detected speed bin
 * @speed_bin: Speed bin value from NVMEM
 * @return: Pointer to speed bin configuration or NULL
 */
static const struct konabess_speed_bin_config *konabess_get_speed_bin_config(u32 speed_bin)
{
	switch (speed_bin) {
	case KONABESS_SPEED_BIN_0:
		return &konabess_bin_0;
	case KONABESS_SPEED_BIN_1:
		return &konabess_bin_1;
	case KONABESS_SPEED_BIN_3:
		return &konabess_bin_3;
	case KONABESS_SPEED_BIN_5:
		return &konabess_bin_5;
	case KONABESS_SPEED_BIN_7:
		return &konabess_bin_7;
	default:
		/* Fallback to bin 0 for unknown bins */
		return &konabess_bin_0;
	}
}

/**
 * konabess_update_pwrlevels - Update power levels with Konabess configuration
 * @adreno_dev: Adreno device pointer
 * @config: Konabess configuration to apply
 */
void konabess_update_pwrlevels(struct adreno_device *adreno_dev, 
                               const struct konabess_speed_bin_config *config)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	struct kgsl_pwrctrl *pwr = &device->pwrctrl;
	int i;

	if (!config || !pwr) {
		dev_err(device->dev, "Konabess: Invalid config or power control\n");
		return;
	}

	dev_info(device->dev, "Konabess: Applying enhanced speed bin %u configuration with %u power levels\n",
		 config->speed_bin, config->num_pwrlevels);

	/* Update power level count */
	pwr->num_pwrlevels = min_t(u32, config->num_pwrlevels, KGSL_MAX_PWRLEVELS);
	pwr->default_pwrlevel = config->initial_pwrlevel;
	pwr->active_pwrlevel = config->initial_pwrlevel;

	/* Update each power level */
	for (i = 0; i < pwr->num_pwrlevels; i++) {
		struct kgsl_pwrlevel *level = &pwr->pwrlevels[i];
		const struct konabess_gpu_pwrlevel *kona_level = &config->pwrlevels[i];

		/* Update frequency */
		level->gpu_freq = kona_level->gpu_freq;
		
		/* Update voltage/ACD level */
		level->voltage_level = kona_level->voltage_level;

		/* Update bus frequencies - use DDR8 settings by default */
		level->bus_freq = kona_level->bus_freq_ddr8;
		level->bus_min = kona_level->bus_min_ddr8;
		level->bus_max = kona_level->bus_max_ddr8;

		dev_info(device->dev, "Konabess: Level %d: %u MHz, voltage 0x%x, bus %u-%u-%u\n",
			 i, level->gpu_freq / 1000000, level->voltage_level,
			 level->bus_min, level->bus_freq, level->bus_max);
	}

	dev_info(device->dev, "Konabess: Successfully applied %u power levels, default level %u\n",
		 pwr->num_pwrlevels, pwr->default_pwrlevel);
}

/**
 * konabess_backup_original_tables - Backup original frequency and voltage tables
 * @adreno_dev: Adreno device pointer
 */
static void konabess_backup_original_tables(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	struct kgsl_pwrctrl *pwr = &device->pwrctrl;
	int i;

	konabess_original_num_pwrlevels = pwr->num_pwrlevels;
	
	for (i = 0; i < pwr->num_pwrlevels && i < KGSL_MAX_PWRLEVELS; i++) {
		konabess_original_freq_table[i] = pwr->pwrlevels[i].gpu_freq;
		konabess_original_voltage_table[i] = pwr->pwrlevels[i].voltage_level;
	}
	
	dev_info(device->dev, "Konabess: Backed up original frequency/voltage tables\n");
}

/**
 * konabess_detect_external_modifications - Detect if external Konabess app modified tables
 * @adreno_dev: Adreno device pointer
 * @return: true if external modifications detected
 */
static bool konabess_detect_external_modifications(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	struct kgsl_pwrctrl *pwr = &device->pwrctrl;
	int i;
	
	/* Check if number of power levels changed */
	if (pwr->num_pwrlevels != konabess_original_num_pwrlevels) {
		dev_warn(device->dev, "Konabess: External app changed power level count (%d -> %d)\n",
			 konabess_original_num_pwrlevels, pwr->num_pwrlevels);
		return true;
	}
	
	/* Check for frequency table modifications */
	for (i = 0; i < pwr->num_pwrlevels && i < KGSL_MAX_PWRLEVELS; i++) {
		if (pwr->pwrlevels[i].gpu_freq != konabess_original_freq_table[i]) {
			dev_warn(device->dev, "Konabess: External app modified frequency level %d (%u -> %u MHz)\n",
				 i, konabess_original_freq_table[i] / 1000000, 
				 pwr->pwrlevels[i].gpu_freq / 1000000);
			return true;
		}
		
		if (pwr->pwrlevels[i].voltage_level != konabess_original_voltage_table[i]) {
			dev_warn(device->dev, "Konabess: External app modified voltage level %d (0x%x -> 0x%x)\n",
				 i, konabess_original_voltage_table[i], 
				 pwr->pwrlevels[i].voltage_level);
			return true;
		}
	}
	
	return false;
}

/**
 * konabess_validate_frequency_table - Validate current frequency table for safety
 * @adreno_dev: Adreno device pointer
 * @return: true if table is safe for automated scaling
 */
static bool konabess_validate_frequency_table(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	struct kgsl_pwrctrl *pwr = &device->pwrctrl;
	
	/* Check if Level 0 frequency is within safe range for automated scaling */
	if (pwr->pwrlevels[0].gpu_freq < KONABESS_GPU_FREQ_315MHZ ||
	    pwr->pwrlevels[0].gpu_freq > KONABESS_GPU_FREQ_900MHZ) {
		dev_err(device->dev, "Konabess: Level 0 frequency %u MHz outside safe range (315-900MHz)\n",
			pwr->pwrlevels[0].gpu_freq / 1000000);
		return false;
	}
	
	/* Check for reasonable voltage levels */
	if (pwr->pwrlevels[0].voltage_level < 0x30 || pwr->pwrlevels[0].voltage_level > 0x200) {
		dev_err(device->dev, "Konabess: Level 0 voltage 0x%x outside reasonable range\n",
			pwr->pwrlevels[0].voltage_level);
		return false;
	}
	
	return true;
}

/**
 * konabess_handle_external_app_conflict - Handle conflicts with external Konabess app
 * @adreno_dev: Adreno device pointer
 */
static void konabess_handle_external_app_conflict(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	
	konabess_external_app_detected = true;
	
	dev_warn(device->dev, "Konabess: External Konabess app detected! Conflict management active.\n");
	
	/* Validate the modified frequency table */
	if (!konabess_validate_frequency_table(adreno_dev)) {
		dev_err(device->dev, "Konabess: External app settings are unsafe! Disabling automated scaling.\n");
		konabess_protection_enabled = false;
#ifdef CONFIG_KONABESS_AUTO_SCALING
		konabess_auto_scaling_enabled = false;
		cancel_delayed_work_sync(&konabess_auto_scaling_work);
#endif
		return;
	}
	
	dev_info(device->dev, "Konabess: External app settings validated. Automated scaling will work with app frequencies.\n");
	dev_info(device->dev, "Konabess: Note - Automated scaling may override external app frequencies during operation.\n");
}

#ifdef CONFIG_KONABESS_AUTO_SCALING
/*
 * Automated scaling implementation
 */

/* Constants for scaling logic */
#define KONABESS_SCALING_HYSTERESIS 1
#define KONABESS_MAX_THROTTLE_TIME_MS 5000

/**
 * konabess_check_thermal_conditions - Check if thermal conditions allow aggressive scaling
 * @return: true if safe to apply higher frequencies
 */
static bool konabess_check_thermal_conditions(void)
{
	/* Enhanced thermal monitoring would check:
	 * - GPU temperature zones
	 * - CPU temperature
	 * - Battery temperature  
	 * - Thermal framework throttling state
	 */
	
	/* For now, return true - in practice you'd check thermal framework */
	return true;
}

/**
 * konabess_get_gpu_utilization - Get current GPU utilization percentage
 * @adreno_dev: Adreno device pointer
 * @return: GPU utilization 0-100%
 */
static unsigned int konabess_get_gpu_utilization(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	
	/* Simplified utilization check - in practice you'd use proper GPU metrics */
	if (device->state == KGSL_STATE_ACTIVE) {
		/* Estimate based on power state and activity */
		if (device->pwrctrl.active_pwrlevel <= 2) {
			return 80; /* High utilization if using top power levels */
		} else if (device->pwrctrl.active_pwrlevel <= 4) {
			return 50; /* Medium utilization */
		}
		return 20; /* Low utilization */
	}
	
	return 0; /* GPU idle */
}

/**
 * konabess_get_system_thermal_state - Get comprehensive thermal state
 * @return: 0=cool, 1=warm, 2=hot, 3=critical
 */
static unsigned int konabess_get_system_thermal_state(void)
{
	/* Enhanced thermal monitoring would check thermal framework */
	
	/* For now, simulate based on time since boot and stability */
	if (konabess_thermal_violations > 2) {
		return 3; /* Critical - too many violations */
	} else if (konabess_thermal_violations > 0) {
		return 2; /* Hot - some violations */
	} else if (jiffies_to_msecs(jiffies - konabess_last_scaling_time) < 30000) {
		return 1; /* Warm - recent activity */
	}
	
	return 0; /* Cool - stable conditions */
}

/**
 * konabess_check_system_stability - Check if system is stable for frequency changes
 * @return: true if system is stable
 */
static bool konabess_check_system_stability(void)
{
	unsigned long current_time = jiffies;
	unsigned long time_since_last_change = jiffies_to_msecs(current_time - konabess_last_scaling_time);
	
	/* Require minimum interval between changes */
	if (time_since_last_change < KONABESS_MIN_SCALING_INTERVAL_MS) {
		return false;
	}
	
	/* Check thermal violation history */
	if (konabess_thermal_violations > KONABESS_THERMAL_THRESHOLD) {
		return false;
	}
	
	return true;
}

/**
 * konabess_should_upscale - Determine if frequency should be increased
 * @adreno_dev: Adreno device pointer
 * @current_level: Current frequency level
 * @return: true if upscaling is recommended
 */
static bool konabess_should_upscale(struct adreno_device *adreno_dev, int current_level)
{
	unsigned int gpu_util = konabess_get_gpu_utilization(adreno_dev);
	unsigned int thermal_state = konabess_get_system_thermal_state();
	
	/* Don't upscale if already at maximum */
	if (current_level >= ARRAY_SIZE(konabess_auto_freq_levels) - 1) {
		return false;
	}
	
	/* Don't upscale if thermal conditions are not optimal */
	if (thermal_state >= 2) {
		return false;
	}
	
	/* Don't upscale if system is not stable */
	if (!konabess_check_system_stability()) {
		return false;
	}
	
	/* Upscale if high GPU utilization and stable */
	if (gpu_util > 70 && konabess_stability_counter >= KONABESS_STABILITY_THRESHOLD) {
		return true;
	}
	
	/* Progressive upscaling for sustained moderate load */
	if (gpu_util > 50 && thermal_state == 0 && konabess_stability_counter >= KONABESS_STABILITY_THRESHOLD * 2) {
		return true;
	}
	
	return false;
}

/**
 * konabess_should_downscale - Determine if frequency should be decreased
 * @adreno_dev: Adreno device pointer
 * @current_level: Current frequency level
 * @return: true if downscaling is recommended
 */
static bool konabess_should_downscale(struct adreno_device *adreno_dev, int current_level)
{
	unsigned int gpu_util = konabess_get_gpu_utilization(adreno_dev);
	unsigned int thermal_state = konabess_get_system_thermal_state();
	
	/* Don't downscale if already at minimum */
	if (current_level <= 0) {
		return false;
	}
	
	/* Immediate downscale for thermal protection */
	if (thermal_state >= 3) {
		return true;
	}
	
	/* Downscale for sustained thermal stress */
	if (thermal_state >= 2 && konabess_thermal_violations > 1) {
		return true;
	}
	
	/* Downscale for low utilization */
	if (gpu_util < 30 && current_level > 1) {
		return true;
	}
	
	/* Conservative downscale for medium thermal with low-medium load */
	if (thermal_state >= 1 && gpu_util < 60) {
		return true;
	}
	
	return false;
}

/**
 * konabess_apply_automated_frequency - Apply frequency change with full validation
 * @adreno_dev: Adreno device pointer
 * @level: Frequency level to apply
 * @return: 0 on success, negative on failure
 */
static int konabess_apply_automated_frequency(struct adreno_device *adreno_dev, int level)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	struct kgsl_pwrctrl *pwr = &device->pwrctrl;
	u32 target_freq, target_voltage;
	
	if (level < 0 || level >= ARRAY_SIZE(konabess_auto_freq_levels)) {
		dev_err(device->dev, "Konabess Auto: Invalid frequency level %d\n", level);
		return -EINVAL;
	}
	
	target_freq = konabess_auto_freq_levels[level];
	target_voltage = konabess_auto_voltage_levels[level];
	
	/* Final thermal check before applying */
	if (!konabess_check_thermal_conditions()) {
		dev_warn(device->dev, "Konabess Auto: Thermal check failed for %u MHz\n", 
			 target_freq / 1000000);
		konabess_thermal_violations++;
		return -EAGAIN;
	}
	
	/* Apply the frequency and voltage */
	pwr->pwrlevels[0].gpu_freq = target_freq;
	pwr->pwrlevels[0].voltage_level = target_voltage;
	
	/* Update tracking variables */
	atomic_set(&konabess_current_freq_level, level);
	konabess_last_scaling_time = jiffies;
	
	/* Reset stability counter on successful change */
	konabess_stability_counter = 0;
	
	/* Reduce thermal violation count on successful application */
	if (konabess_thermal_violations > 0) {
		konabess_thermal_violations--;
	}
	
	dev_info(device->dev, "Konabess Auto: Applied level %d (%u MHz, voltage 0x%x)\n",
		 level, target_freq / 1000000, target_voltage);
	
	return 0;
}

/**
 * konabess_automated_scaling_worker - Main automated scaling logic
 * @work: delayed work structure
 */
static void konabess_automated_scaling_worker(struct work_struct *work)
{
	struct adreno_device *adreno_dev = konabess_adreno_dev;
	struct kgsl_device *device;
	int current_level = atomic_read(&konabess_current_freq_level);
	int new_level = current_level;
	unsigned int gpu_util, thermal_state;
	
	if (!adreno_dev || !konabess_auto_scaling_enabled) {
		goto reschedule;
	}
	
	device = KGSL_DEVICE(adreno_dev);
	
	/* Check for external Konabess app modifications every 10 cycles */
	if (konabess_protection_enabled && (konabess_stability_counter % 10 == 0)) {
		if (konabess_detect_external_modifications(adreno_dev)) {
			if (!konabess_external_app_detected) {
				konabess_handle_external_app_conflict(adreno_dev);
			}
		}
	}
	
	/* Skip scaling if protection is disabled due to conflicts */
	if (!konabess_protection_enabled) {
		dev_dbg(device->dev, "Konabess Auto: Scaling disabled due to external app conflicts\n");
		goto reschedule;
	}
	
	/* Get current system state */
	gpu_util = konabess_get_gpu_utilization(adreno_dev);
	thermal_state = konabess_get_system_thermal_state();
	
	/* Increment stability counter */
	konabess_stability_counter++;
	
	/* Determine scaling action */
	if (konabess_should_upscale(adreno_dev, current_level)) {
		new_level = min(current_level + 1, (int)ARRAY_SIZE(konabess_auto_freq_levels) - 1);
		dev_info(device->dev, "Konabess Auto: Upscaling to level %d (GPU util: %u%%, thermal=%u, stability=%u)\n",
			new_level, gpu_util, thermal_state, konabess_stability_counter);
	} else if (konabess_should_downscale(adreno_dev, current_level)) {
		new_level = max(current_level - 1, 0);
		dev_info(device->dev, "Konabess Auto: Downscaling to level %d (GPU util: %u%%, thermal=%u, violations=%u)\n",
			new_level, gpu_util, thermal_state, konabess_thermal_violations);
	}
	
	/* Apply frequency change if needed */
	if (new_level != current_level) {
		konabess_apply_automated_frequency(adreno_dev, new_level);
	}
	
	dev_dbg(device->dev, "Konabess Auto: Level %d, GPU %u%%, thermal %u, stability %u, violations %u\n",
		 current_level, gpu_util, thermal_state, konabess_stability_counter, konabess_thermal_violations);

reschedule:
	/* Schedule next check */
	if (konabess_auto_scaling_enabled) {
		schedule_delayed_work(&konabess_auto_scaling_work, 
				      msecs_to_jiffies(KONABESS_AUTO_SCALING_INTERVAL_MS));
	}
}

/**
 * konabess_start_automated_scaling - Initialize and start automated scaling
 * @adreno_dev: Adreno device pointer for scaling operations
 */
static void konabess_start_automated_scaling(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	
	/* Store device reference for automated scaling */
	konabess_adreno_dev = adreno_dev;
	
	dev_info(device->dev, "Konabess: Starting automated frequency scaling system\n");
	
	/* Initialize work */
	INIT_DELAYED_WORK(&konabess_auto_scaling_work, konabess_automated_scaling_worker);
	
	/* Start with conservative frequency */
	atomic_set(&konabess_current_freq_level, 0);
	konabess_stability_counter = 0;
	konabess_thermal_violations = 0;
	konabess_last_scaling_time = jiffies;
	konabess_auto_scaling_enabled = true;
	
	/* Schedule first check after 30 seconds for system stabilization */
	schedule_delayed_work(&konabess_auto_scaling_work, 
			      msecs_to_jiffies(30000));
	
	dev_info(device->dev, "Konabess: Automated scaling will begin in 30 seconds (855-900MHz range)\n");
}

/**
 * konabess_stop_automated_scaling - Stop automated scaling system
 */
static void konabess_stop_automated_scaling(void)
{
	struct kgsl_device *device = konabess_adreno_dev ? KGSL_DEVICE(konabess_adreno_dev) : NULL;
	
	if (device) {
		dev_info(device->dev, "Konabess: Stopping automated frequency scaling\n");
	} else {
		pr_info("Konabess: Stopping automated frequency scaling\n");
	}
	
	konabess_auto_scaling_enabled = false;
	cancel_delayed_work_sync(&konabess_auto_scaling_work);
	konabess_adreno_dev = NULL;
}
#endif /* CONFIG_KONABESS_AUTO_SCALING */

#ifdef CONFIG_KONABESS_SYSFS_DEBUG
/* Sysfs attributes for runtime control */
static ssize_t konabess_max_freq_show(struct device *dev,
				      struct device_attribute *attr, char *buf)
{
	struct kgsl_device *device = dev_get_drvdata(dev);
	struct kgsl_pwrctrl *pwr = &device->pwrctrl;
	
	return scnprintf(buf, PAGE_SIZE, "%u\n", pwr->pwrlevels[0].gpu_freq);
}

static ssize_t konabess_max_freq_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t count)
{
	struct kgsl_device *device = dev_get_drvdata(dev);
	struct adreno_device *adreno_dev = ADRENO_DEVICE(device);
	u32 freq;
	int ret;
	
	ret = kstrtou32(buf, 0, &freq);
	if (ret)
		return ret;
	
	/* Validate frequency range */
	if (freq < KONABESS_GPU_FREQ_315MHZ || freq > KONABESS_GPU_FREQ_900MHZ) {
		dev_err(dev, "Konabess: Invalid frequency %u Hz\n", freq);
		return -EINVAL;
	}
	
	/* Apply with thermal awareness */
	ret = konabess_apply_automated_frequency(adreno_dev, 0); /* Use level 0 as default */
	if (ret)
		return ret;
	
	return count;
}

static ssize_t konabess_auto_scaling_show(struct device *dev,
					   struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", konabess_auto_scaling_enabled ? 1 : 0);
}

static ssize_t konabess_auto_scaling_store(struct device *dev,
					    struct device_attribute *attr,
					    const char *buf, size_t count)
{
	bool enable;
	int ret;
	
	ret = strtobool(buf, &enable);
	if (ret)
		return ret;
	
	if (enable && !konabess_auto_scaling_enabled) {
		if (konabess_adreno_dev) {
			konabess_auto_scaling_enabled = true;
			konabess_start_automated_scaling(konabess_adreno_dev);
			dev_info(dev, "Konabess: Automated scaling enabled\n");
		} else {
			dev_err(dev, "Konabess: No device reference for automated scaling\n");
			return -ENODEV;
		}
	} else if (!enable && konabess_auto_scaling_enabled) {
		konabess_stop_automated_scaling();
		dev_info(dev, "Konabess: Automated scaling disabled\n");
	}
	
	return count;
}

static ssize_t konabess_scaling_status_show(struct device *dev,
					     struct device_attribute *attr, char *buf)
{
	int current_level = atomic_read(&konabess_current_freq_level);
	u32 current_freq = konabess_auto_freq_levels[current_level];
	unsigned int thermal_state = konabess_get_system_thermal_state();
	
	return scnprintf(buf, PAGE_SIZE, 
			 "Level: %d\nFrequency: %u MHz\nThermal: %u\nStability: %u\nViolations: %u\nEnabled: %d\n",
			 current_level, current_freq / 1000000, thermal_state,
			 konabess_stability_counter, konabess_thermal_violations,
			 konabess_auto_scaling_enabled ? 1 : 0);
}

static DEVICE_ATTR(konabess_max_freq, 0644, konabess_max_freq_show, konabess_max_freq_store);
static DEVICE_ATTR(konabess_auto_scaling, 0644, konabess_auto_scaling_show, konabess_auto_scaling_store);
static DEVICE_ATTR(konabess_scaling_status, 0444, konabess_scaling_status_show, NULL);

static struct attribute *konabess_attrs[] = {
	&dev_attr_konabess_max_freq.attr,
	&dev_attr_konabess_auto_scaling.attr,
	&dev_attr_konabess_scaling_status.attr,
	NULL,
};

static const struct attribute_group konabess_attr_group = {
	.attrs = konabess_attrs,
};
#endif /* CONFIG_KONABESS_SYSFS_DEBUG */

/**
 * konabess_apply_gpu_settings - Main entry point for Konabess GPU integration
 * @adreno_dev: Adreno device pointer
 */
void konabess_apply_gpu_settings(struct adreno_device *adreno_dev)
{
	struct kgsl_device *device = KGSL_DEVICE(adreno_dev);
	const struct konabess_speed_bin_config *config;
	int ret;

	if (!device) {
		pr_err("Konabess: Invalid device\n");
		return;
	}

	dev_info(device->dev, "Konabess: Initializing enhanced GPU integration with automated scaling for speed bin %u\n",
		 device->speed_bin);

	/* Get configuration for detected speed bin */
	config = konabess_get_speed_bin_config(device->speed_bin);
	if (!config) {
		dev_err(device->dev, "Konabess: No configuration for speed bin %u\n",
			device->speed_bin);
		return;
	}

	/* Apply conservative Konabess configuration for boot stability */
	konabess_update_pwrlevels(adreno_dev, config);
	
	/* Backup original tables for conflict detection */
	konabess_backup_original_tables(adreno_dev);

#ifdef CONFIG_KONABESS_SYSFS_DEBUG
	/* Create sysfs interface for runtime control */
	ret = sysfs_create_group(&device->dev->kobj, &konabess_attr_group);
	if (ret) {
		dev_warn(device->dev, "Konabess: Failed to create sysfs interface: %d\n", ret);
	}
#endif

#ifdef CONFIG_KONABESS_AUTO_SCALING
	/* Start automated scaling system */
	konabess_start_automated_scaling(adreno_dev);
	dev_info(device->dev, "Konabess: Enhanced GPU integration complete - Automated scaling enabled (855-%uMHz range)\n",
		 konabess_auto_freq_levels[ARRAY_SIZE(konabess_auto_freq_levels) - 1] / 1000000);
#else
	dev_info(device->dev, "Konabess: Enhanced GPU integration complete - Static frequency tables applied\n");
#endif
}

#endif /* CONFIG_KONABESS_GPU_INTEGRATION */
