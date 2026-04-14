# xiao32claudehook

Physical status indicator for [Claude Code](https://claude.com/claude-code) using a **Seeed Xiao ESP32-C6** and its onboard user LED. The board reflects what Claude Code is doing in real time so you can glance at your desk instead of your terminal.

## States

The firmware accepts three one-character commands over USB serial (115200 baud):

| Command | LED behavior  | Meaning              |
| ------- | ------------- | -------------------- |
| `R`     | Solid on      | Claude is thinking / running a tool |
| `W`     | Blinking      | Claude is waiting on you (permission, question, plan approval) |
| `I`     | Off           | Idle / session ended |

## How it works

```
 ┌────────────────┐   hook   ┌────────────────┐   serial    ┌──────────────┐
 │  Claude Code   │ ───────▶ │ claude-led.sh  │ ─────────▶  │ Xiao ESP32-C6 │
 └────────────────┘          └────────────────┘             └──────────────┘
```

1. Claude Code fires lifecycle hooks (`PreToolUse`, `Stop`, `PermissionRequest`, ...).
2. Each hook invokes `claude-led.sh` with a one-letter argument (`R`, `W`, or `I`).
3. The script finds the board's USB-CDC device and writes that character to its serial port.
4. The firmware reads the character and updates the LED state.

## Hardware

- **Board:** Seeed Studio Xiao ESP32-C6
- **LED:** onboard user LED on GPIO 15, **active LOW**
- **Connection:** USB-C to your host (this is also how the serial commands arrive)

No extra wiring required — the onboard LED is enough.

## Firmware

File: `firmware/claude_indicator.ino`

```cpp
#define LED_PIN 15  // Xiao ESP32-C6 onboard user LED (active LOW)

enum State { IDLE, RUNNING, WAITING };
State state = IDLE;

unsigned long lastBlink = 0;
bool ledOn = false;

void setLed(bool on) {
  digitalWrite(LED_PIN, on ? LOW : HIGH);  // active LOW
  ledOn = on;
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  setLed(false);
  Serial.begin(115200);
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'R') { state = RUNNING; setLed(true); }
    else if (c == 'W') { state = WAITING; lastBlink = millis(); setLed(true); }
    else if (c == 'I') { state = IDLE; setLed(false); }
  }

  if (state == WAITING && millis() - lastBlink > 150) {
    lastBlink = millis();
    setLed(!ledOn);
  }
}
```

### Flashing

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) and add the ESP32 board package (`https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`).
2. Select **Tools → Board → XIAO_ESP32C6**.
3. Select the correct **Port** (e.g. `/dev/cu.usbmodem*` on macOS).
4. Upload `firmware/claude_indicator.ino`.

## Host script

File: `host/claude-led.sh`

```bash
#!/usr/bin/env bash
CMD="$1"
PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -n 1)
[ -z "$PORT" ] && exit 0
stty -f "$PORT" 115200 raw -echo 2>/dev/null || exit 0
printf "%s" "$CMD" > "$PORT" 2>/dev/null || true
```

Install it:

```bash
mkdir -p ~/.claude/bin
cp host/claude-led.sh ~/.claude/bin/claude-led.sh
chmod +x ~/.claude/bin/claude-led.sh
```

The script is intentionally forgiving: if the board is unplugged or the port is busy, it silently exits so it never blocks Claude Code.

### Linux note

On Linux the device path is usually `/dev/ttyACM*`. Change the `ls` glob accordingly, and make sure your user is in the `dialout` (or `uucp`) group.

## Claude Code hooks

Add this to `~/.claude/settings.json` (merge with any existing content):

```json
{
  "hooks": {
    "UserPromptSubmit": [
      {
        "hooks": [{ "type": "command", "command": "~/.claude/bin/claude-led.sh R" }]
      }
    ],
    "PreToolUse": [
      {
        "matcher": "",
        "hooks": [{ "type": "command", "command": "t=$(jq -r '.tool_name // empty'); case \"$t\" in AskUserQuestion|ExitPlanMode) ~/.claude/bin/claude-led.sh W ;; *) ~/.claude/bin/claude-led.sh R ;; esac" }]
      }
    ],
    "PostToolUse": [
      {
        "matcher": "",
        "hooks": [{ "type": "command", "command": "~/.claude/bin/claude-led.sh R" }]
      }
    ],
    "PermissionRequest": [
      {
        "matcher": "",
        "hooks": [{ "type": "command", "command": "~/.claude/bin/claude-led.sh W" }]
      }
    ],
    "Elicitation": [
      {
        "hooks": [{ "type": "command", "command": "~/.claude/bin/claude-led.sh W" }]
      }
    ],
    "Stop": [
      {
        "hooks": [{ "type": "command", "command": "~/.claude/bin/claude-led.sh I" }]
      }
    ],
    "SessionStart": [
      {
        "hooks": [{ "type": "command", "command": "~/.claude/bin/claude-led.sh I" }]
      }
    ]
  }
}
```

### Why this mapping

| Event                              | Color | Rationale |
| ---------------------------------- | ----- | --------- |
| `UserPromptSubmit`                 | `R`   | You just sent a prompt — Claude starts thinking. |
| `PreToolUse` (normal tool)         | `R`   | Running a tool is active work. |
| `PreToolUse` (`AskUserQuestion`, `ExitPlanMode`) | `W` | These tools exist to ask you something. |
| `PostToolUse` (any)                | `R`   | Resets to solid after an interactive tool finishes, since Claude usually continues. |
| `PermissionRequest`, `Elicitation` | `W`   | Claude is blocked waiting on your input. |
| `Stop`                             | `I`   | Turn ended. |
| `SessionStart`                     | `I`   | Fresh session, nothing happening yet. |

### Why `Notification` is intentionally NOT wired

Claude Code periodically fires `Notification` events (e.g. "waiting for input" reminders) even when nothing really changed. Hooking `Notification` to `W` causes the LED to start blinking minutes after you went idle. Leaving it unwired keeps the board honest.

## Testing

Once firmware is flashed and hooks are installed, open a Claude Code session and watch:

1. Type any prompt → LED goes **solid**.
2. Claude asks a question or requests permission → LED **blinks**.
3. You answer → LED returns to **solid** while Claude finishes.
4. Claude's turn ends → LED **turns off**.

If nothing happens, check:

- `ls /dev/cu.usbmodem*` finds your board.
- `~/.claude/bin/claude-led.sh R` (run manually) turns the LED on solid.
- `~/.claude/settings.json` is valid JSON (Claude Code silently ignores a malformed file).

## Project layout

```
xiao32claudehook/
├── README.md
├── firmware/
│   └── claude_indicator.ino
└── host/
    └── claude-led.sh
```
