# Task: show AI agent status on my Corne's OLED displays

Build this with me on this machine, step by step. Work in the phases below and
stop at each **STOP** for my confirmation.

## Goal

The keyboard's OLEDs show what my coding agents are doing:

| State | Meaning |
|---|---|
| `IDLE` | No agent activity |
| `WORKING` | At least one agent is running |
| `WAITING` | At least one agent needs my approval or an answer |
| `DONE` | The last running agent has finished |

If several agents run at once, show counts as well (e.g. `2 working / 1 waiting`).
Priority for the main state: WAITING > WORKING > DONE > IDLE.

- This machine: Linux with Claude Code.
- Later: a Windows work PC with Codex, using the same keyboard, firmware and script.

## Hardware and firmware

- Corne (crkbd) v1-v3 type, 6x3 keys + 3 thumb keys per half
- Pro Micro RP2040 on both halves; bootloader drive is `RPI-RP2`
- There is only a reset button, no boot button
- One OLED per half (probably SSD1306 128x32; verify), per-key LEDs
- Firmware: my own Vial build (vial-qmk), which already compiles

## Architecture

    agent hook -> agent_status.py -> USB raw HID -> USB half -> split sync -> other half

No background service. Each hook call updates a small per-session state file,
works out the overall state and sends one HID report.

## Rules

- Inspect my existing keymap and build command first. Extend them; do not start
  over from a default keymap. Keep my layout, layers, RGB and Vial support.
- Never flash without my explicit OK. I press reset myself.
- Never connect or disconnect the cable between the halves while USB is plugged in.
  Remind me of this whenever a step involves that cable.
- Back up `~/.claude/settings.json` before editing. Merge hooks into it and keep
  existing entries.
- Ask before using sudo or installing anything system-wide.
- Send only state codes and counts to the keyboard. Never store, log or send
  prompt text, code, file paths or tool input.
- A missing keyboard or any error must never block or slow an agent: exit 0 silently.
- Points marked *verify* are assumptions. Check them against the local source or
  current docs before relying on them.

## Phase 0: Inspect

1. Find the vial-qmk checkout, my keymap folder and the build command that worked.
2. Read `keymap.c`, `config.h`, `rules.mk`, plus `keyboards/crkbd/crkbd.c` and
   `quantum/via.c`.
3. Note: the stock crkbd `vial` keymap has `OLED_ENABLE = no`. Check my copy.
4. Check that git tracks my keymap; if not, suggest how to save the current state.
5. Rebuild unchanged to confirm a working baseline.

**STOP:** summarise what you found and list the files you will change.

## Phase 1: Firmware, USB half only

### Receiving data

- In vial-qmk, `via.c` owns `raw_hid_receive()`. Do **not** redefine it.
  Implement `raw_hid_receive_kb(uint8_t *data, uint8_t length)` instead; it is a
  weak function that gets every command ID VIA/Vial does not know.
- `via.c` sends the same buffer back afterwards, so do not call `raw_hid_send()`
  yourself. Write an ACK into the buffer so the script can test the connection.
- For any other command ID, keep the default behaviour: `data[0] = id_unhandled`.

32-byte report, without the leading report ID:

| Byte | Content |
|---|---|
| 0 | `0x63`, our command ID (*verify* that VIA/Vial do not use it) |
| 1 | Protocol version, `1` |
| 2 | State: 0 idle, 1 working, 2 waiting, 3 done |
| 3 | Number of working sessions |
| 4 | Number of waiting sessions |
| 5 | Client that sent the last event: 0 Claude, 1 Codex |
| 6-31 | Reserved, `0` |

In the reply, set byte 31 to `0xA5` as the ACK. Ignore unknown versions and
states of 4 or higher.

### Display

- Draw in `oled_task_user()` and return `false`; otherwise `crkbd.c` draws its
  own layer and key log screen.
- Keep the current layer visible in a small line.
- State in large or clear text, counts below it. Simple animation for WORKING,
  blinking or inverted display for WAITING.
- Do not redraw everything on each loop; limit animation to about 5-10 fps. No
  blocking delays.
- Turn the display on when the state changes. DONE falls back to IDLE after 5 min.
- With no report for 60 min, fall back to IDLE so a crashed agent does not stay
  on screen forever.
- Let the display switch off when idle to prevent burn-in (`OLED_TIMEOUT`).

Build it and show me the diff and firmware size.

**STOP:** before I flash, remind me to
1. export my layout from the Vial app to a `.vil` file, because flashing can reset it
2. keep a copy of the last working `.uf2`

Then tell me exactly how to enter the bootloader (*verify*: double-tap reset) and
which file goes on which half.

## Phase 2: Python script

One file, `agent_status.py`, for Linux and Windows:

    agent_status.py send working|waiting|done|idle   # manual test
    agent_status.py hook --client claude|codex       # reads hook JSON from stdin
    agent_status.py test                             # cycle all states, check ACK
    agent_status.py list                             # show matching HID interfaces

- Use the `hidapi` package in a virtual environment. The separate `hid` package
  uses the same module name, so do not install both.
- Select the interface by usage page `0xFF60` and usage `0x61`, plus my keyboard's
  VID/PID. On Linux, make sure the hidraw backend is used and that usage page and
  usage are reported correctly (*verify*).
- Write a leading `0x00` report ID followed by 32 bytes.
- Linux permissions: check whether a Vial udev rule already gives access. Only if
  it does not, propose one with `TAG+="uaccess"`.
- State files: one per `session_id` (hashed) containing state, client and
  timestamp. Use `$XDG_RUNTIME_DIR` on Linux and `%LOCALAPPDATA%` on Windows.
- Hooks can run in parallel: use a file lock and atomic writes. An older event must
  not overwrite a newer one.
- Drop sessions with no event for 60 min.
- Limit every HID operation with a short timeout. Aim for under 200 ms per hook
  call and measure it.
- Add unit tests for state priority, counts, expiry and event mapping that run
  without the keyboard.

**STOP:** run `test` with the keyboard connected and ask me what the display shows.

## Phase 3: Claude Code hooks

Read https://code.claude.com/docs/en/hooks first and check event names and
JSON fields against my installed version. Planned mapping:

| Event | Action |
|---|---|
| `UserPromptSubmit` | working |
| `PermissionRequest` | waiting |
| `Notification`, only types where I must act (e.g. `permission_prompt`, `agent_needs_input`, `elicitation_dialog`) | waiting |
| `PostToolUse` | working |
| `Stop`, `StopFailure` | done |
| `SessionEnd` | remove session |

- Do not map `idle_prompt` to waiting; it would raise a false alarm after a
  finished turn.
- A subagent finishing must not mark the whole session as done.
- Check what fires when I deny a permission or interrupt a turn, so WAITING or
  WORKING does not get stuck.
- The hook must print nothing to stdout, because some events pass that output to
  the agent.
- Install in `~/.claude/settings.json` with absolute paths to the venv Python and
  the script.

**STOP:** show me the settings diff before writing it. Then we test: normal
prompt, permission request, denial, interrupt, two sessions at once, and keyboard
unplugged. You may need me to restart Claude Code.

## Phase 4: Second half

Only after phases 1-3 work.

- Add `#define SPLIT_TRANSACTION_IDS_USER USER_SYNC_AGENT` to `config.h` and
  register a handler with `transaction_register_rpc()` in `keyboard_post_init_user()`.
  See `docs/features/split_keyboard.md`.
- The handler may only copy data. Draw in the OLED task.
- Send from the USB half in `housekeeping_task_user()` on change, plus about every
  500 ms so the other half recovers after a reconnect. Retry if a transfer fails.
- Suggested layout: USB half shows state and layer, other half shows counts or a
  small original 1-bit pet with a pose per state.
- **Both halves need the same new firmware.** Remind me to flash both.

**STOP:** build, show the diff, wait for my OK to flash.

## Phase 5: Prepare the Windows PC with Codex

Do not try to test this here. Create `README-windows.md` and an example
`hooks.json` for `%USERPROFILE%\.codex\hooks.json`.

- Check the current format at https://learn.chatgpt.com/docs/hooks.md
- Mapping: `UserPromptSubmit` and `PostToolUse` -> working, `PermissionRequest` ->
  waiting, `Stop` -> done, `Interrupt` -> idle, `SessionEnd` -> remove session
- Mention that new or changed hooks must be trusted in Codex (`/hooks` in the CLI,
  Settings > Hooks in the app) and that an admin can block personal hooks.
- Mention that I should clear the script and Python packages with IT first.

## Reference

https://github.com/mansonliu/qmk-claude-oled does something similar on a non-split
keyboard with Vial. It has no licence file: use it to understand the approach, do
not copy its code.

## Finished when

- All four states show correctly for real Claude Code sessions
- Two parallel sessions show correct counts
- Typing, layers, LEDs and the Vial app still work
- Unplugging the keyboard causes no errors or delays in Claude Code
- A short README covers build, flash, install and uninstall
