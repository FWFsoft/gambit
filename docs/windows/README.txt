ALIEN ARENA: WINDOWS TEST BUILD
===============================

You need: Windows 10 or 11 (64-bit), a graphics card with OpenGL 3.3
(any PC from the last ten years), and Tailscale. The host gives you an
invite to their Tailscale network and the address of their server.


1. JOIN THE HOST'S TAILSCALE NETWORK (once)

   Install Tailscale from tailscale.com/download and sign in.
   Open the invite link the host sent you and accept it.
   The Tailscale icon in the tray should say "Connected".


2. UNZIP

   Right-click the zip, "Extract All...", and pick a folder you can find
   again (the Desktop is fine). Do not run it from inside the zip: the
   game needs its "assets" folder next to it.


3. RUN AND CONNECT

   In the folder, double-click "Connect.bat".
   Type the server address the host gave you (for example 100.101.102.103
   or the host's machine name, like noah-desktop) and press Enter.

   If Windows says "Windows protected your PC": click "More info", then
   "Run anyway". The build is not signed.

   The title screen comes up. Press any key: you are in the lobby, and
   the host sees you join. Pick a character with a green frame. The host
   starts the run.

   From a command prompt, the same thing is:
       Client.exe --connect <address>


IF IT DOES NOT CONNECT

   - Is Tailscale "Connected", on both your PC and the host's?
   - Can you reach the host? In a command prompt: tailscale ping <address>
   - Is the host's server running? It listens on UDP port 1234.
     (A Linux host installed with tools/host/setup.sh keeps it running as
     a service; on that machine: journalctl -u gambit-server)
   - Everyone must run the same build. VERSION.txt says which one this is;
     the host's server must be the same commit.
   - The black console window behind the game shows the log. If something
     goes wrong, send the host a screenshot of it.


CONTROLS (the default, click to move)

   Right-click: walk there, or attack the enemy under the cursor.
   Q special, W second ability, Left Shift mobility, E core ability.
   Mouse: aim abilities. Y: lock or unlock the camera.
   Esc: menu. To move with WASD instead: Esc, Settings, Controls.
   The full list is in PLAYTEST.md in the game's source.
