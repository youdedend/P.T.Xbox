# Xbox DSU controller (experimental)

P.T. can receive controller input and gyroscope data from an existing Android
DSU/Cemuhook server on the same network. No Android companion app is included.
The client is off by default and must be connected again each session.

1. Start the DSU server in the Android app and find the phone's IPv4 address,
   UDP port (normally 26760), and controller slot (0–3).
2. On Xbox, open **Options** and scroll down to the DSU rows. Set each of the
   four IP parts, the port, and controller slot with left/right on the D-pad.
   Choose **DSU connection** and press A to connect. The status appears below
   the rows; configure a different endpoint after disconnecting.
3. Start P.T. from Home. The Android controller is exposed as an additional
   virtual DualShock-style gamepad; the physical Xbox pad is not disabled.
   Enable gyro in the game's accessibility settings if desired. A lost stream
   releases the virtual controller after two seconds and retries automatically.

DSU is unauthenticated and unencrypted. Use it only on a trusted LAN; a device
able to impersonate the selected server could inject controller input. DSU does
not carry microphone, controller speaker audio, or rumble. Motion axis behavior,
touch dimensions, network operation, SDL virtual controller support and UWP
permissions must be verified on the actual console and with the chosen Android
server; the feature is experimental and is not yet hardware-validated.
