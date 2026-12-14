# The F8 console

VI:MP has a console in the game, like FiveM's. Press **F8** to open it and F8 or Esc to close it. While it is open,
the game gets no keys. `console_key` in vimp.ini picks another key; `console=0` turns it off.

F8 is also VODKA's vehicle camera under larp. The console hides its key from the game layer, so F8 only opens the
console.

## What it shows

Every line of vimp.log as it is written: errors in red, warnings in amber. The lines you type are in aqua, and the
console's answers in white. PgUp and PgDn scroll, Ctrl+L empties it.

## Commands

Type `help` for the list and `help <command>` for one. Tab completes a command; Up and Down bring back the lines you
typed.

| Command | What it does |
|---|---|
| `help [command]` | the commands and how to use them |
| `clear` | empties the console |
| `resmon [0 \| 1]` | shows or hides what each resource takes (see below) |
| `clocktrace [stop]` | temporarily trace game-clock observations and synchronization corrections (see below) |
| `settings` | the settings you can change here, with their values |
| `cmdlist` | every command: the console's, the chat's, the client resources' and the server's |
| `say <text>` | a chat line; `say /kick 3` is a server command |
| `quit` | closes the game |

**Settings.** `debug`, `prompt_debug`, `tags`, `notices`, `players_list`, `game_clock`, `fps`, `tag_range`, `ui_scale`. The name
alone says the value, and turns an on/off one over (`debug` turns debug mode on or off). With a value it sets it:
`tag_range 80`. A change lasts until the game closes; vimp.ini keeps the value for the next time.

**Test commands.** `ents`, `mark <text>`, `clearworld [peds | cars]`, `tasks`, `scripts [kill <name>]`, `controls`.
They need debug on (`debug 1`). Until 0.3.0-beta.5 they were chat commands with `/`; the chat now says where they
went.

**The rest.** The chat's own commands (`players`, `id`, `pos`, `tp`, `time`, `kill`, `ping`) work here without the
slash. So do the commands the server's client scripts register (`RegisterCommand`). Anything else goes to the server
as `/<line>`, as if typed in the chat.

## Clock diagnostics

`clocktrace` explicitly starts a read-only, 120-second trace; `clocktrace stop` ends it early. It is off by default.
Reproduce the clock jump while it is active, then find `clock trace:` lines in the current `vimp*.log` beside
`vimp.asi` (the startup line identifies the log name). They include monotonic timestamps, sampled game-minute
changes, gaps in sampling, and each world-sync SET_CLOCK_TIME attempt and immediate readback, its server target,
signed minute differences, scale, packet age, application interval, and force/frozen/drift causes. With the
server-driven clock, ordinary second advances are not logged as corrections: attempts are logged on acquisition or
when the observed game minute differs from the target. The scale is the server's requested rate, not a verified
native rate. A positive signed
difference is forward, using the shortest path around midnight; exactly 12 hours is treated as positive.
The trace also stops if the clock cannot be read or returns an invalid hour or minute.

Samples are 250 ms apart at best and do not prove what happened between them. The readback is immediate, can lag the
native, and an unsuccessful apply can have partially completed. A correction near an observed jump supports but does
not prove causation; other scripts or game logic can change the clock independently. Trace lines do not include
coordinates, names or identifiers. The normal log can contain those and can be transmitted when server logging is
enabled: review and share only relevant `clock trace:` lines, and check the server's logging policy before starting.

## resmon

`resmon` shows a panel on the right, also with the console closed:

- **This game:** each client resource, the milliseconds its Lua takes per frame (average over the last second), its
  longest call in that second, and the memory of its Lua state.
- **Server:** the same per server resource, in milliseconds per second. The server only answers players its access
  lists allow `command.resmon` (`add_ace group.admin command allow` covers it); for others the panel says it is for
  admins. An older server does not answer.

A call from one resource into another (an export, an event) counts for both: the caller waited for it.

The server's own console has `resmon` too.
