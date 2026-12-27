BLUE ZONE (ALIEN ARENA): WINDOWS TEST BUILD
===========================================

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


3. SAVE THE HOST'S ADDRESS (once)

   Double-click "Client.exe". If Windows says "Windows protected your PC":
   click "More info", then "Run anyway". The build is not signed.

   Press any key at the title screen. The first time, the opening plays and
   you start the tutorial as Wade. Play it, or press Esc and click "Leave to
   Main Menu". (Every launch opens this way until you win that run.)
   On the home screen open "Settings".
   Under "Direct", click the "Host address" box and type the address the
   host gave you (for example 100.101.102.103, or the host's machine name,
   like my-host), then press Enter. It is saved: you do not type it again,
   even after you close the game. Click "Done".

   To join a port other than 1234, add it: 100.101.102.103:1235.


4. JOIN

   Home screen, "Play". In the lobby pick "Direct". The game says
   "Reaching <address>..." and the window stays live; Esc or "Cancel"
   stops it. When the host answers, the game window reopens on the
   character select screen, in the host's lobby. Up to four players share
   one lobby. Pick a character with a green frame and lock in. The run
   starts by itself when four players have locked in; until then the screen
   says how many are still needed.

   If the host has a password, a box asks for it. Type it and press Enter.
   If it is wrong the box comes back; you do not have to restart the game.
   A password needs a keyboard: a controller cannot type it.

   If the host does not answer, a line under the modes says so: check the
   address in Settings, start the host, then pick Direct again. You do not
   have to restart the game.

   From a command prompt you can skip all this:
       Client.exe --connect <address>


IF IT DOES NOT CONNECT

   - "No host address. Set one in Settings.": you have not saved one yet
     (step 3).
   - "Could not find ...": the name is not known. Use the host's Tailscale
     IP address instead, or check the spelling.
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
   The full guide, with feedback steps, is docs/TESTER_GUIDE.md on the
   game's GitHub page. Ask the host for the link.
