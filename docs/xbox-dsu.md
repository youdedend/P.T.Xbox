# Xbox DSU controller (experimental)

Use an existing Android DSU/Cemuhook server on a **trusted LAN**. DSU is
unauthenticated and unencrypted: a device that can impersonate the configured
server can inject input. It does not transport microphone or speaker audio.

1. Open **Options > DSU controllers**. **Search network** sends a DSU version
   request as a local UDP broadcast on port 26760. Select a result and press A to
   use it; search does not connect automatically. Some Wi-Fi networks or Android
   apps do not respond to broadcasts. If nothing is found, enter the phone's
   IPv4 address and port manually, as shown in the app.
2. Left/right changes a value; X/Y makes larger IP/port steps. Choose slot 0–3
   and **Connect**. The saved address and slot remain available after restart.
   **Connect automatically** is opt-in and is suppressed in Safe Mode.
3. Open the in-game Xbox Debug Menu with LS + RS to connect/disconnect the saved
   server or change auto-connect. Gyro must also be enabled in the game's
   accessibility settings. A lost stream releases the virtual controller after
   two seconds and retries. The Xbox controller remains enabled.

This is a single-server, single-slot implementation inspired by Jadyx's DSU
settings, **not full Jadyx parity**: Jadyx supports additional discovery,
server management and player/gyro assignments. Broadcast discovery, Xbox
network permissions, virtual controller and motion behavior require console
and Android-app verification. No companion app is included.

# Direct start

**Options > Start game directly** skips the launcher after game data is ready.
It is off by default. On the next launch a three-second prompt allows any
button/key to cancel for that launch. The launcher remains available if game
data is missing or Safe Mode is active. In-game, LS + RS opens the Xbox Debug
Menu, where **Start game directly** can be turned off for future launches.
