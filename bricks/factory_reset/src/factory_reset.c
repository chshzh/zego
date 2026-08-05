/*
 * Copyright (c) 2026 Nordic Semiconductor ASA
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

/*
 * factory_reset.c - erase zego-persisted Wi-Fi state and reboot.
 *
 * Ties together three independently-owned pieces of persisted state:
 *   - Wi-Fi credentials  → Zephyr's wifi_credentials_delete_all()
 *   - Wi-Fi mode          → zego_wifi_mode_factory_reset()   (zego/wifi)
 *   - P2P GO MAC          → wifi_p2p_reset_go_mac()          (zego/network)
 *
 * Triggered by the 'zego_factory_reset' shell command and/or a
 * BUTTON_LONGER_PRESS gesture on the shared gesture button - see Kconfig
 * (CONFIG_ZEGO_FACTORY_RESET_SHELL / CONFIG_ZEGO_FACTORY_RESET_BUTTON).
 */

#include "factory_reset.h"

#include <errno.h>
#include <string.h>
#include <strings.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/reboot.h>

#include "wifi.h"
#include "wifi_utils.h"

#if defined(CONFIG_WIFI_CREDENTIALS)
#include <zephyr/net/wifi_credentials.h>
#endif

LOG_MODULE_REGISTER(zego_factory_reset, CONFIG_ZEGO_FACTORY_RESET_LOG_LEVEL);

/* ============================================================================
 * CORE API
 * ============================================================================
 */

int zego_factory_reset(enum zego_factory_reset_target targets)
{
	int first_err = 0;
	int ret;

	if (targets & ZEGO_FACTORY_RESET_WIFI_CRED) {
#if defined(CONFIG_WIFI_CREDENTIALS)
		ret = wifi_credentials_delete_all();
#else
		ret = -ENOTSUP;
#endif
		if (ret) {
			LOG_ERR("Failed to delete Wi-Fi credentials: %d", ret);
			first_err = (ret && !first_err) ? ret : first_err;
		} else {
			LOG_INF("  erased: stored Wi-Fi credentials (all SSID/password entries)");
		}
	}

	if (targets & ZEGO_FACTORY_RESET_WIFI_MODE) {
		ret = zego_wifi_mode_factory_reset();
		first_err = (ret && !first_err) ? ret : first_err;
	}

	if (targets & ZEGO_FACTORY_RESET_P2P_GO_MAC) {
		/* wifi_p2p_reset_go_mac() has an #else stub returning -ENOTSUP
		 * when P2P support isn't compiled in, so this is safe to call
		 * unconditionally; nothing is persisted to erase in that case. */
		ret = wifi_p2p_reset_go_mac();
		first_err = (ret && !first_err) ? ret : first_err;
	}

	return first_err;
}

void __weak zego_factory_reset_on_triggered(void)
{
	/* No-op default. Override to blink an LED etc. before reboot. */
}

/* ============================================================================
 * SHARED TRIGGER PATH (shell + button both funnel through this)
 * ============================================================================
 */

#if CONFIG_ZEGO_FACTORY_RESET_SHELL || CONFIG_ZEGO_FACTORY_RESET_BUTTON

static const char *target_to_str(enum zego_factory_reset_target targets)
{
	if (targets == ZEGO_FACTORY_RESET_ALL) {
		return "all";
	} else if (targets == ZEGO_FACTORY_RESET_WIFI_CRED) {
		return "wifi_cred";
	} else if (targets == ZEGO_FACTORY_RESET_WIFI_MODE) {
		return "wifi_mode";
	} else if (targets == ZEGO_FACTORY_RESET_P2P_GO_MAC) {
		return "p2p_go_mac";
	}
	return "unknown";
}

static void trigger_reset_and_reboot(enum zego_factory_reset_target targets)
{
	LOG_WRN("Factory reset '%s' - erasing:", target_to_str(targets));

	int ret = zego_factory_reset(targets);

	if (ret) {
		LOG_WRN("Factory reset finished with errors (first: %d) - rebooting anyway", ret);
	} else {
		LOG_WRN("Factory reset '%s' complete - rebooting...", target_to_str(targets));
	}

	zego_factory_reset_on_triggered();

	/* Force all pending deferred log messages to flush synchronously,
	 * in this context, before the reboot - a fixed k_sleep() is not a
	 * reliable way to wait for the log/shell backend to drain (e.g. the
	 * shell serial backend's TX ring buffer is tiny by default). This is
	 * the same mechanism Zephyr's own fault/reboot paths use. */
	log_panic();
	sys_reboot(SYS_REBOOT_COLD);
}

#endif /* CONFIG_ZEGO_FACTORY_RESET_SHELL || CONFIG_ZEGO_FACTORY_RESET_BUTTON */

/* ============================================================================
 * SHELL COMMAND: zego_factory_reset [list|all|wifi_cred|wifi_mode|p2p_go_mac]
 * ============================================================================
 */

#if CONFIG_ZEGO_FACTORY_RESET_SHELL

static void print_target_list(const struct shell *sh)
{
	shell_print(sh, "Available factory-reset targets:");
	shell_print(sh, "  all         Reset everything below (default)");
	shell_print(sh, "  wifi_cred   Stored Wi-Fi credentials (SSID/password)");
	shell_print(sh, "  wifi_mode   Saved Wi-Fi mode -> compile-time default");
	shell_print(sh, "  p2p_go_mac  Learned P2P GO MAC");
}

static int cmd_factory_reset(const struct shell *sh, size_t argc, char **argv)
{
	const char *arg = (argc > 1) ? argv[1] : "all";
	enum zego_factory_reset_target target;

	if (strcasecmp(arg, "list") == 0) {
		print_target_list(sh);
		return 0;
	} else if (strcasecmp(arg, "all") == 0) {
		target = ZEGO_FACTORY_RESET_ALL;
	} else if (strcasecmp(arg, "wifi_cred") == 0) {
		target = ZEGO_FACTORY_RESET_WIFI_CRED;
	} else if (strcasecmp(arg, "wifi_mode") == 0) {
		target = ZEGO_FACTORY_RESET_WIFI_MODE;
	} else if (strcasecmp(arg, "p2p_go_mac") == 0) {
		target = ZEGO_FACTORY_RESET_P2P_GO_MAC;
	} else {
		shell_error(sh, "Unknown target '%s'. Run 'zego_factory_reset list' for options.",
			    arg);
		return -EINVAL;
	}

	shell_print(sh, "Erasing '%s' -- rebooting...", arg);
	trigger_reset_and_reboot(target);

	return 0;
}

SHELL_CMD_ARG_REGISTER(zego_factory_reset, NULL,
			"Erase zego-persisted Wi-Fi state and reboot.\n"
			"Usage: zego_factory_reset [list|all|wifi_cred|wifi_mode|p2p_go_mac]\n"
			"  (no argument defaults to 'all')",
			cmd_factory_reset, 1, 1);

#endif /* CONFIG_ZEGO_FACTORY_RESET_SHELL */

/* ============================================================================
 * BUTTON TRIGGER (always performs a full 'all' reset)
 * ============================================================================
 */

#if CONFIG_ZEGO_FACTORY_RESET_BUTTON

#include "button.h"

static void btn_listener_cb(const struct zbus_channel *chan)
{
	const struct button_msg *msg = zbus_chan_const_msg(chan);

	/* BUTTON_LONGER_PRESS already encodes both "which button" and "how long"
	 * (CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS) - no separate hold timer is needed
	 * here. The gesture fires while still held, so the device resets
	 * immediately at the threshold, before the user releases. */
	if (msg->button_number == CONFIG_ZEGO_FACTORY_RESET_BUTTON_IDX &&
	    msg->type == BUTTON_LONGER_PRESS) {
		/* zego/button already logged "<name> longer press" for this
		 * gesture (before publishing, precisely so this line runs) —
		 * no need to repeat it here. */
		trigger_reset_and_reboot(ZEGO_FACTORY_RESET_ALL);
	}
}

ZBUS_LISTENER_DEFINE(factory_reset_btn_listener, btn_listener_cb);
ZBUS_CHAN_ADD_OBS(BUTTON_CHAN, factory_reset_btn_listener, 0);

#endif /* CONFIG_ZEGO_FACTORY_RESET_BUTTON */
