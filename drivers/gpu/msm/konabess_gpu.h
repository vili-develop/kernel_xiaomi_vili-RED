/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (c) 2024, Konabess GPU Integration for RED Kernel
 * Konabess GPU frequency and voltage integration for MSM KGSL driver
 */

#ifndef _KONABESS_GPU_H_
#define _KONABESS_GPU_H_

#ifdef CONFIG_KONABESS_GPU_INTEGRATION

/*
 * Konabess GPU frequency tables derived from Konabess settings
 * for Lahaina (SM8350) Adreno 660 GPU
 * 
 * These frequencies and voltages are based on proven stable
 * Konabess configurations that provide enhanced performance
 * while maintaining system stability.
 */

/* Speed bin definitions matching Konabess */
#define KONABESS_SPEED_BIN_0    0  /* Base speed bin */
#define KONABESS_SPEED_BIN_1    1  /* Enhanced bin 1 */
#define KONABESS_SPEED_BIN_3    3  /* Enhanced bin 3 */
#define KONABESS_SPEED_BIN_5    5  /* Enhanced bin 5 */
#define KONABESS_SPEED_BIN_7    7  /* Enhanced bin 7 */

/* Konabess enhanced GPU frequencies (Hz) */
#define KONABESS_GPU_FREQ_900MHZ   900000000
#define KONABESS_GPU_FREQ_870MHZ   870000000
#define KONABESS_GPU_FREQ_865MHZ   865000000
#define KONABESS_GPU_FREQ_855MHZ   855000000
#define KONABESS_GPU_FREQ_840MHZ   840000000
#define KONABESS_GPU_FREQ_778MHZ   778000000
#define KONABESS_GPU_FREQ_738MHZ   738000000
#define KONABESS_GPU_FREQ_676MHZ   676000000
#define KONABESS_GPU_FREQ_540MHZ   540000000
#define KONABESS_GPU_FREQ_443MHZ   443000000
#define KONABESS_GPU_FREQ_379MHZ   379000000
#define KONABESS_GPU_FREQ_315MHZ   315000000
#define KONABESS_GPU_FREQ_200MHZ   200000000
#define KONABESS_GPU_FREQ_100MHZ   100000000

/* Konabess voltage/ACD levels (derived from settings) */
#define KONABESS_VOLTAGE_TURBO_L1  0x882a5ffd  /* For 900MHz */
#define KONABESS_VOLTAGE_TURBO     0x882a5ffd  /* For 840MHz */
#define KONABESS_VOLTAGE_NOM_L1    0xa82a5ffd  /* For 778MHz */
#define KONABESS_VOLTAGE_NOM       0xa82a5ffd  /* For 738MHz */
#define KONABESS_VOLTAGE_SVS_L2    0x882b5ffd  /* For 676MHz */
#define KONABESS_VOLTAGE_SVS_L1    0xa82b5ffd  /* For 540MHz */
#define KONABESS_VOLTAGE_SVS       0xa82c5ffd  /* For 443MHz */
#define KONABESS_VOLTAGE_LOW_SVS   0xa82d5ffd  /* For 379MHz */
#define KONABESS_VOLTAGE_MIN_SVS   0x882e5ffd  /* For 315MHz */
#define KONABESS_VOLTAGE_XO        0x882f5ffd  /* For low freqs */

/* Bus frequency indices for different DDR types */
#define KONABESS_BUS_MAX_DDR7      11
#define KONABESS_BUS_MAX_DDR8      11
#define KONABESS_BUS_HIGH_DDR7     10
#define KONABESS_BUS_HIGH_DDR8     10
#define KONABESS_BUS_MID_DDR7      8
#define KONABESS_BUS_MID_DDR8      7
#define KONABESS_BUS_LOW_DDR7      2
#define KONABESS_BUS_LOW_DDR8      2

/* Konabess power level structure */
struct konabess_gpu_pwrlevel {
	u32 gpu_freq;
	u32 voltage_level;  /* ACD level */
	u32 bus_freq_ddr7;
	u32 bus_min_ddr7;
	u32 bus_max_ddr7;
	u32 bus_freq_ddr8;
	u32 bus_min_ddr8;
	u32 bus_max_ddr8;
};

/* Konabess speed bin configuration */
struct konabess_speed_bin_config {
	u32 speed_bin;
	u32 initial_pwrlevel;
	u32 num_pwrlevels;
	struct konabess_gpu_pwrlevel pwrlevels[11];  /* Max 11 levels */
};

/* Function declarations */
#ifdef CONFIG_KONABESS_GPU_INTEGRATION
void konabess_apply_gpu_settings(struct adreno_device *adreno_dev);
int konabess_get_speed_bin(struct device *dev);
const struct konabess_speed_bin_config* konabess_get_config(u32 speed_bin);
void konabess_update_pwrlevels(struct adreno_device *adreno_dev, 
                               const struct konabess_speed_bin_config *config);
#else
static inline void konabess_apply_gpu_settings(struct adreno_device *adreno_dev) {}
static inline int konabess_get_speed_bin(struct device *dev) { return 0; }
static inline const struct konabess_speed_bin_config* konabess_get_config(u32 speed_bin) { return NULL; }
static inline void konabess_update_pwrlevels(struct adreno_device *adreno_dev, 
                                             const struct konabess_speed_bin_config *config) {}
#endif

#endif /* CONFIG_KONABESS_GPU_INTEGRATION */
#endif /* _KONABESS_GPU_H_ */
