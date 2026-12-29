### BLE Security (Optional PIN Authentication)

This firmware includes an optional PIN-based authentication mechanism for the
legacy profile. When enabled, the badge displays a 4-digit PIN on the LED matrix
upon entering BT-PAIRING mode. A client must send this PIN before the badge
accepts any BLE write that changes it: bitmap transfers, next-gen commands and
wireless firmware updates (see [What is protected](#what-is-protected)).

Security is **disabled by default**, preserving full backward compatibility with
existing apps, libraries, and tools. It can be enabled via the badge's
**SECURITY** menu.

#### Authentication flow

When security is enabled:

1. Put the badge in BT-PAIRING mode — a 4-digit PIN is shown on the display.
2. Connect to the badge over BLE.
3. Send the PIN as a single write to characteristic `0xFEE1` before any `wang`
   packet:

| Byte  | Content                                                                |
|-------|------------------------------------------------------------------------|
| 0–3   | PIN digits as ASCII characters (e.g. `6512` → `0x36 0x35 0x31 0x32`)   |
| 4–15  | Zero padding                                                           |

4. If the PIN matches, all subsequent  transfers are accepted normally
   for the duration of the connection.
5. If the PIN does not match, the write is rejected and the transfer is blocked.
6. If a `wang` packet is sent before a correct PIN, it is rejected.

The PIN always goes to `0xFEE1` of the legacy profile, also when the client
only wants to use the next-gen profile or update the firmware. Dual-boot builds
have a second `0xFEE0`/`0xFEE1` pair for the firmware update: the legacy one is
the write-only characteristic, the update one can also be read.

#### What is protected

When security is enabled, these are refused until the connection is authorized
(correct PIN, or the bypass button on the badge):

| Channel                                   | Refused before the PIN                          |
|-------------------------------------------|-------------------------------------------------|
| Legacy profile, `0xFEE1`                  | `wang` transfers                                |
| Next-gen profile, `0xF057`                | every command (power, streaming, settings, ...) |
| Firmware update, `0xFEE1` (dual-boot only) | erase, program, verify and end                  |

These stay open, because they do not change the badge:

- the firmware update info query (command `0x84`) and the slot info
  characteristic `0xFEE2`, which only report the running slot, image size,
  block size and chip id,
- reading characteristics and turning notifications on or off,
- the battery and device information services.

USB is not affected: whoever holds the cable holds the badge.

#### Backward compatibility

When security is **disabled** (default), the badge behaves identically to the
original OEM firmware — `wang` transfers are accepted directly without any
PIN. No changes are required in existing clients.

When security is **enabled**, clients that do not implement the PIN flow will
have their transfers rejected. The badge owner can also temporarily bypass the
PIN for a single session by pressing **KEY4** while in BT-PAIRING mode — this
allows legacy clients to connect without a PIN for that session only, reverting
to secure mode on the next disconnect.

#### Auth state lifecycle

- A new PIN is generated each time BT-PAIRING mode is entered.
- The PIN stops working when BT-PAIRING mode is left. Before the mode is
  entered for the first time after power-on there is no PIN at all, and every
  attempt is rejected. This matters with always-on BLE, where the badge can be
  reached outside BT-PAIRING mode: a connection that is already authorized
  stays so, a new one has to wait for the next PIN.
- Auth state resets on every BLE disconnect — the PIN must be sent again on
  reconnect.
- The security setting (enabled/disabled) persists across reboots and is stored
  in flash.

#### Return codes

A PIN write to `0xFEE1` returns:

| Result                                         | ATT response                |
|------------------------------------------------|-----------------------------|
| PIN matched                                    | `SUCCESS` (`0x00`)          |
| PIN wrong                                      | `ATT_ERR_UNLIKELY` (`0x0E`) |
| Not a valid PIN attempt                        | `ATT_ERR_UNLIKELY` (`0x0E`) |
| `wang` sent before PIN when security enabled   | `ATT_ERR_UNLIKELY` (`0x0E`) |

Writes to the other protected channels get the same answer before the PIN:

| Result                                                    | ATT response                |
|-----------------------------------------------------------|-----------------------------|
| Next-gen command on `0xF057` before PIN                   | `ATT_ERR_UNLIKELY` (`0x0E`) |
| Firmware update erase/program/verify/end before PIN       | `ATT_ERR_UNLIKELY` (`0x0E`) |

A refused command is not executed and, on the next-gen profile, no error code
is notified on `0xF056`. A firmware update command sent as a write without
response is dropped silently, as such writes have no answer.

#### Impact on third-party clients

Third-party libraries and tools (e.g. Python, Rust, Go) are unaffected as long
as the badge owner keeps security disabled (default). If security is enabled,
clients need to:

1. Detect the PIN prompt — the badge will reject the first `"wang"` write,
   next-gen command or firmware update command with an error if security is on.
   For a firmware update, do not take the answer to the info query (`0x84`)
   as a sign that no PIN is needed, since it is served without one, and send
   the first erase command as a write with response: a refused write without
   response gives no error.
2. Prompt the user to enter the PIN shown on the badge.
3. Send the PIN packet to `0xFEE1` as described above.
4. Retry the `wang` transfer, command or update.