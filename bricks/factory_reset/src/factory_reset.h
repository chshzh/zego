/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

/**
 * @file factory_reset.h
 * @brief Zego factory reset module — public API.
 *
 * Erases all zego-persisted Wi-Fi state and reboots, returning the device to
 * its as-flashed state:
 *   - stored Wi-Fi credentials       (wifi_credentials_delete_all())
 *   - saved Wi-Fi mode                (app/zego_wifi_mode, via zego/wifi)
 *   - learned P2P GO MAC               (net/p2p_gc_go_mac, via zego/network)
 *
 * Enable with CONFIG_ZEGO_FACTORY_RESET=y. Triggered by the
 * 'zego_factory_reset' shell command (CONFIG_ZEGO_FACTORY_RESET_SHELL) and/or
 * a BUTTON_LONGER_PRESS gesture on the shared gesture button
 * (CONFIG_ZEGO_FACTORY_RESET_BUTTON, requires CONFIG_ZEGO_BUTTON and
 * CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS — see Kconfig).
 */

#ifndef ZEGO_FACTORY_RESET_H_
#define ZEGO_FACTORY_RESET_H_

#include <stdint.h>
#include <zephyr/sys/util.h> /* BIT() */

/**
 * @brief Bitmask of individual state groups a factory reset can target.
 */
enum zego_factory_reset_target {
	/** Stored Wi-Fi credentials (SSID/password entries). */
	ZEGO_FACTORY_RESET_WIFI_CRED = BIT(0),
	/** Saved Wi-Fi mode (app/zego_wifi_mode) — reset to compile-time default. */
	ZEGO_FACTORY_RESET_WIFI_MODE = BIT(1),
	/** Learned P2P GO MAC (net/p2p_gc_go_mac). */
	ZEGO_FACTORY_RESET_P2P_GO_MAC = BIT(2),
	/** All of the above. */
	ZEGO_FACTORY_RESET_ALL = ZEGO_FACTORY_RESET_WIFI_CRED | ZEGO_FACTORY_RESET_WIFI_MODE |
				  ZEGO_FACTORY_RESET_P2P_GO_MAC,
};

/**
 * @brief Erase the requested state group(s). Does not reboot.
 *
 * Individual failures are logged but do not stop the other targets from
 * being processed — the function keeps going and returns the first error
 * encountered (if any) after attempting every requested target.
 *
 * @param targets Bitmask of enum zego_factory_reset_target values.
 * @return 0 on success, negative errno of the first failure otherwise.
 */
int zego_factory_reset(enum zego_factory_reset_target targets);

/**
 * @brief Weak hook called just before the reboot that follows a triggered
 *        factory reset (shell or button). Override to give visible feedback
 *        (e.g. an LED pattern) before the device restarts.
 *
 * Not called if zego_factory_reset() is invoked directly by application code
 * without going through the shell command or button trigger.
 */
void zego_factory_reset_on_triggered(void);

#endif /* ZEGO_FACTORY_RESET_H_ */
