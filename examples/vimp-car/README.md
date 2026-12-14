# Optional /car resource

This example is not enabled or installed by default. It registers `/car` on the server: do not start it alongside
another resource that registers the same command. Copy this folder to the server's `resources` folder and add
`ensure vimp-car` to `server.cfg` only after agreeing on activation. To revert, stop `vimp-car` and remove that line;
this does not delete vehicles already made or cancel a creation already queued in the client. The command is
unrestricted: all players may use it.

Use `/car list`, then `/car banshee` (model names are case-insensitive). The vehicle appears nearby; enter it
manually. One request per client is allowed at a time. Models may take up to 60 seconds to load. If the game's
pending-vehicle guard is full, creation waits for room and a subsequent request remains blocked; the resource
does not bypass the guard or cancel a queued creation. Errors are reported in chat and the client log.

The 20 base model names are a selection from [Kerosene's vehicle list at fa6cc9a](https://github.com/ACDevkit/Kerosene/blob/fa6cc9adc9f4b1e6673873126b0fb9be2789e404/data/vehicles.txt),
which identifies them from GTA VI 1.0.2.1 game data. Its documented model-key algorithm is the low 64 bits of
MurmurHash3 x64 128, seed zero, over the lowercase model name. This is not a GTA V joaat hash. Police and other
variants require presets and are not included. Availability and creation of each model in this VI:MP build have
not been tested in game; the runtime can reject a model or fail to create it.
