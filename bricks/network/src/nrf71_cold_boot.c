/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include <zephyr/init.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(zego_nrf71_cold_boot, CONFIG_ZEGO_NETWORK_LOG_LEVEL);

/* Provided by the nRF71 driver (drivers/wifi/nrf71/src/system/wifi_pm.c);
 * its header is private to the driver.
 */
extern int nrf_wifi_power_off(void);

/* The SoC init starts LMAC without clearing the Wi-Fi core retention
 * markers, so after a software reset the ROM warm-boots and IPC never
 * binds. Powering the core off here clears them; the driver then
 * cold-boots it in nrf_wifi_power_on() when the interface starts.
 */
static int zego_nrf71_wifi_cold_boot(void)
{
	int ret = nrf_wifi_power_off();

	if (ret) {
		LOG_WRN("Wi-Fi core power off failed: %d", ret);
	}

	return 0;
}

SYS_INIT(zego_nrf71_wifi_cold_boot, PRE_KERNEL_1, 0);
