# Factory Reset Module Specification

## Document Information

| Field | Value |
|-------|-------|
| Project | zego/factory_reset (standalone library module) |
| Version | 2026-08-04-10-02 |
| PRD Version | N/A (standalone library module) |
| NCS Version | v3.4.0 |
| Target Board(s) | nRF7002DK, nRF54LM20DK, nRF5340 Audio DK |
| Status | Stable |

> `Version` = this spec's own latest edit time (`date +%Y-%m-%d-%H-%M`); bump it on **every** edit.
> `PRD Version` = the PRD Changelog timestamp this spec tracks. The two normally **differ** — never set them equal.

---

## Changelog

| Version | Summary of changes |
|---|---|
| 2026-07-31-00-00 | Initial module: erases Wi-Fi credentials, saved Wi-Fi mode, and learned P2P GO MAC via `zego_factory_reset()`; shell command + dedicated button-hold trigger; build-verified on nRF7002DK with and without the `wifi-p2p` snippet. |
| 2026-08-03-13-20 | Replaced the custom hold-timer button trigger with the button brick's new two-tier `BUTTON_LONGER_PRESS` gesture. `ZEGO_FACTORY_RESET_HOLD_MS` removed (hold duration now comes from `CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS`), `ZEGO_FACTORY_RESET_BUTTON_IDX` default changed 1→0 (now shares the UX gesture button deliberately, via the guarded long press). This is what actually lets one button serve both the 3 s mode-cycle and the longer factory-reset hold — the 3 s tier's action is deferred to release instead of rebooting at 3 s. See `zego/bricks/button/docs/button-spec.md` ("Two-Tier Hold Gesture"). |
| 2026-08-03-13-23 | Reformatted Document Information header to `MODULE_TEMPLATE.md` (added Project / NCS Version / Target Board(s) rows, replaced the single `Module` row) and added an explicit Error Handling section; no behavior changes. |
| 2026-08-03-15-25 | Renamed "UX gesture button" / "gesture button" → **Wi-Fi control button** in prose (Kconfig symbols `CONFIG_ZEGO_UX_BUTTON_IDX` / `CONFIG_ZEGO_FACTORY_RESET_BUTTON_IDX` unchanged — terminology only). |
| 2026-08-04-10-02 | Fixed link failure on STA-only consumers (`CONFIG_ZEGO_WIFI_MODE_SELECTOR=n`): `zego_factory_reset()`'s unconditional call to `zego_wifi_mode_factory_reset()` had no definition when the mode selector isn't compiled in. Added a no-op stub in `zego/bricks/wifi`'s `wifi.c` (STA-only branch) — see wifi-spec.md changelog. No API or behavior change for multi-mode (AP/P2P) consumers. |

---

## Overview

`zego/factory_reset` ties together three independently-owned pieces of
zego-persisted Wi-Fi state and erases them in one call, then reboots — restoring
the device to its as-flashed state:

1. **Stored Wi-Fi credentials** (SSID/password entries) — via Zephyr's
   `wifi_credentials_delete_all()`.
2. **Saved Wi-Fi mode** (`app/zego_wifi_mode`) — via `zego_wifi_mode_factory_reset()`,
   a small public API added to `zego/wifi` (`wifi_mode_selector.c`). Resets the
   in-memory mode to this build's compile-time default in addition to deleting
   the NVS key.
3. **Learned P2P GO MAC** (`net/p2p_gc_go_mac`) — via `wifi_p2p_reset_go_mac()`,
   a small public API added to `zego/network` (`wifi_utils.c`). Only compiled
   in when P2P support (`CONFIG_WIFI_NM_WPA_SUPPLICANT_P2P`) is present; a
   no-op otherwise.

This module does **not** own any of that state itself — it is a thin
orchestrator that calls into the module that owns each piece, matching the
existing zego pattern of key ownership living with the module that persists it.

**Nothing upstream (Zephyr/NCS) provides this as a single operation.** The
underlying primitives exist (`wifi_credentials_delete_all()`, the generic
`settings delete <key>` shell command, Nordic's CAF `factory_reset_event`
broadcast pattern for nRF Desktop/Thread apps) but none of them tie together
zego's specific state, and CAF's pattern requires the Application Event
Manager, which zego does not use (zego is zbus-based).

---

## Location

- **Path**: `zego/bricks/factory_reset/`
- **Files**: `src/factory_reset.c`, `src/factory_reset.h`, `Kconfig`,
  `CMakeLists.txt`, `zephyr/module.yml`, `docs/`

---

## Module Type

- [x] **Application module** — no dedicated thread. Shell command registered
  via `SHELL_CMD_ARG_REGISTER` when `CONFIG_ZEGO_FACTORY_RESET_SHELL=y`. Button
  trigger implemented as a `BUTTON_CHAN` zbus listener for the
  `BUTTON_LONGER_PRESS` gesture when `CONFIG_ZEGO_FACTORY_RESET_BUTTON=y` —
  no timer or state machine of its own.

---

## Dependencies

Depends on `ZEGO_WIFI` and `ZEGO_NETWORK` (for the public reset APIs they
expose) and, when the button trigger is enabled, `ZEGO_BUTTON`. Consuming apps
register it the same way as every other brick — add it to
`EXTRA_ZEPHYR_MODULES` in the app's `CMakeLists.txt`:

```cmake
get_filename_component(ZEGO_FACTORY_RESET_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../bricks/factory_reset REALPATH)
list(APPEND EXTRA_ZEPHYR_MODULES ... ${ZEGO_FACTORY_RESET_DIR})
```

---

## Public API

```c
enum zego_factory_reset_target {
    ZEGO_FACTORY_RESET_WIFI_CRED   = BIT(0),
    ZEGO_FACTORY_RESET_WIFI_MODE   = BIT(1),
    ZEGO_FACTORY_RESET_P2P_GO_MAC  = BIT(2),
    ZEGO_FACTORY_RESET_ALL = WIFI_CRED | WIFI_MODE | P2P_GO_MAC,
};

int zego_factory_reset(enum zego_factory_reset_target targets);
void zego_factory_reset_on_triggered(void);  /* weak hook, e.g. LED feedback */
```

`zego_factory_reset()` erases the requested target(s) and returns; it does
**not** reboot. Callers going through the shell command or button trigger get
the reboot automatically via the shared `trigger_reset_and_reboot()` path,
which also calls the `zego_factory_reset_on_triggered()` weak hook just before
`sys_reboot(SYS_REBOOT_COLD)` so an app/UX module can override it for visible
feedback (e.g. an LED pattern).

---

## Shell Command

Available when `CONFIG_ZEGO_FACTORY_RESET_SHELL=y` (default `y`).

```
zego_factory_reset [list|all|wifi_cred|wifi_mode|p2p_go_mac]
```

- No argument defaults to `all`.
- `list` prints the available targets without performing a reset.
- Any other target erases only that piece of state, then reboots.

---

## Button Trigger

Available when `CONFIG_ZEGO_FACTORY_RESET_BUTTON=y` (default `y`, requires
`CONFIG_ZEGO_BUTTON` **and** `CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS` set to a
non-zero value — e.g. `10000` for a 10 s hold — by the consuming project; the
gesture does not exist otherwise). A `BUTTON_LONGER_PRESS` on the configured
button always performs a full (`all`) reset — there is no way to select a
subset via the button. The hold duration is **not** configured here; it comes
entirely from the button brick's `CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS`.

Implemented as a `BUTTON_CHAN` listener matching
`BUTTON_LONGER_PRESS` on `CONFIG_ZEGO_FACTORY_RESET_BUTTON_IDX` — no timer,
no own hold-duration Kconfig, no new gesture. `zego/button` does the gesture
classification.

> **Why this shares the Wi-Fi control button instead of needing a dedicated one**:
> a naive "just hold longer on the same button" can't work, because
> `zego/ux`'s `BUTTON_LONG_PRESS` handler (on `CONFIG_ZEGO_UX_BUTTON_IDX`)
> reboots at `CONFIG_ZEGO_BUTTON_LONG_PRESS_MS` (3 s) — before any longer hold
> could be detected. The button brick's two-tier **guarded long press** solves
> exactly this: when `CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS` is set, the 3 s
> `BUTTON_LONG_PRESS` action is **deferred to release** instead of firing at
> 3 s, so a hold continuing to the longer threshold can safely supersede it.
> See `zego/bricks/button/docs/button-spec.md` ("Two-Tier Hold Gesture") for
> the full design, including why the short tier is release-triggered while the
> long tier fires while still held.
>
> `CONFIG_ZEGO_FACTORY_RESET_BUTTON_IDX` therefore defaults to **0** — the
> same index as `CONFIG_ZEGO_UX_BUTTON_IDX` — so a single button carries both
> the 3 s mode-cycle and the longer factory-reset gesture. Set it to a
> different index only if you deliberately want factory reset on a separate
> button instead.

---

## Kconfig Flags

| Symbol | Type | Default | Description |
|--------|------|---------|-------------|
| `CONFIG_ZEGO_FACTORY_RESET` | bool | n | Enable this module; depends on `ZEGO_WIFI && ZEGO_NETWORK` |
| `CONFIG_ZEGO_FACTORY_RESET_SHELL` | bool | y | Register the `zego_factory_reset` shell command (depends on `SHELL`) |
| `CONFIG_ZEGO_FACTORY_RESET_BUTTON` | bool | y | Enable the button trigger via `BUTTON_LONGER_PRESS` (depends on `ZEGO_BUTTON`; also requires `CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS` set non-zero by the project) |
| `CONFIG_ZEGO_FACTORY_RESET_BUTTON_IDX` | int | 0 | 0-based button index carrying the gesture — deliberately shares `CONFIG_ZEGO_UX_BUTTON_IDX`'s default so one button serves both tiers |
| `CONFIG_ZEGO_FACTORY_RESET_LOG_LEVEL` | int | 3 (INF) | Log level (0=off … 4=debug) |

**Selects automatically**: `SETTINGS`, `REBOOT`.

> **Related button-brick Kconfig (owned by `zego/button`, not this module)**:
> `CONFIG_ZEGO_BUTTON_LONGER_PRESS_MS` — the hold duration for the gesture
> (default `0` = gesture disabled). The consuming project must set it (e.g.
> `10000`) for the button trigger to fire.

---

## Error Handling

| Error Condition | Detection | Response |
|----------------|-----------|----------|
| `wifi_credentials_delete_all()` fails | Non-zero return in `zego_factory_reset()` (WIFI_CRED target) | `LOG_ERR`, recorded as first error, other targets still processed |
| `wifi_credentials` not compiled in (`CONFIG_WIFI_CREDENTIALS=n`) | Compile-time guard in `zego_factory_reset()` | Returns `-ENOTSUP` for the WIFI_CRED target, recorded as first error |
| `zego_wifi_mode_factory_reset()` fails | Non-zero return in `zego_factory_reset()` (WIFI_MODE target) | `LOG_ERR` (logged by the wifi brick), recorded as first error |
| `wifi_p2p_reset_go_mac()` fails | Non-zero return in `zego_factory_reset()` (P2P_GO_MAC target) | `LOG_ERR` (logged by the network brick), recorded as first error |
| P2P not compiled in (`CONFIG_WIFI_NM_WPA_SUPPLICANT_P2P=n`) | Compile-time guard in `zego_factory_reset()` | P2P_GO_MAC target is a silent no-op (nothing persisted to erase) |
| Any target failed overall | `zego_factory_reset()` return value (first error seen) | `trigger_reset_and_reboot()` logs `LOG_WRN` and **reboots anyway** — a partial reset is better than a boot loop from a stale state |

---

## Build Verification

Compiled and linked cleanly against `zego/nordic-wifi-app-template` on
`nrf7002dk/nrf5340/cpuapp`, both:
- Default config (STA + SoftAP, no P2P) — exercises the
  `CONFIG_WIFI_NM_WPA_SUPPLICANT_P2P` disabled path (P2P GO MAC target is a
  no-op).
- With `-DSNIPPET=wifi-p2p` — exercises the enabled path
  (`wifi_p2p_reset_go_mac()` linked and called).

Not yet validated on hardware (UART shell command output, button gesture
timing, actual NVS erasure) — see `chsh-sk-ncs-4-test-validation` if/when this
module is integrated into an app.
