WILDLENS - wildlife photography in a Highland glen
===================================================

HOW TO START THE GAME
---------------------
1. Right-click the ZIP file and choose "Extract All...". Pick an ordinary folder such as
   your Desktop or Documents (not "C:\Program Files"), then click "Extract".
   Do NOT start the game from inside the ZIP window: it must be extracted first.
2. Open the extracted folder, then the folder named  WILDLENS .
3. Double-click  wildlens.exe  (the only program in the folder).
4. If Windows shows "Windows protected your PC": click "More info", then "Run anyway".
   (The game is not code-signed; this is normal for a self-built program.)
5. A dark window with an orange loading bar appears. Loading takes about 10 seconds.
   Then the menu appears: pick a weather, check "Quality", and click "Enter the glen".

No installation, no internet connection and no extra downloads are needed.
Keep all files and folders together: wildlens.exe needs the folders assets, shaders and cache next to it.

QUALITY (frame rate)
--------------------
On Intel integrated graphics the game starts on the "Extra Low" preset (about 25-40 frames per second
on an Intel UHD). Graphics cards can use Low, Medium or High: change it in the menu under "Quality".
High is very slow on integrated graphics.

CONTROLS (press H or F1 in the game for the full list)
--------------------------------------------------------
  W A S D            walk          Left Shift + W   sprint        Left Ctrl or C   crouch
  Right mouse        raise / lower the camera (look through the viewfinder)
  F                  focus once on what is under the centre mark (camera raised)
  , and .            fine focus nearer / farther
  Left mouse         take the photograph
  Mouse wheel, E/Q   zoom          L   change lens               R   photo size
  Up/Down  shutter   Left/Right  aperture   Page Up/Down  ISO    = / -  exposure compensation
  Tab   review photographs    J   journal    M   map    T   track next animal    G   nearest animals
  K     mute sound            Esc  pause menu (Quit is there)     F10  end the expedition

Your photographs are saved as PNG files in the  photos  folder next to wildlens.exe.

IF SOMETHING GOES WRONG
-----------------------
* "cannot find its data folders": the ZIP was not fully extracted. Extract it all (step 1).
* "could not open an OpenGL 4.5 window": update the graphics driver (Intel, AMD or NVIDIA).
* Very slow: choose "Extra Low" under Quality in the menu.
* Every run writes  wildlens.log  next to wildlens.exe; it explains any start-up error.

REQUIREMENTS
------------
Windows 10 or 11 (64-bit), a graphics chip with OpenGL 4.5 (Intel UHD 620 or newer, any recent AMD or
NVIDIA card), 8 GB RAM, about 350 MB of disk space.

CREDITS AND LICENCES
--------------------
Animal models, sounds and terrain data: see licenses\ANIMAL_MODELS_CREDITS.md and licenses\AUDIO_CREDITS.md
(the elephant is "African Elephant Bull 3D model by AnimalAnimator.com", CC BY 4.0; the zebra is made from
"Equus burchelli (LM392)" by Auckland Museum Collections, CC BY 2.0; terrain from Copernicus DEM and Sentinel-2 data).
Libraries: GLFW, Dear ImGui, GLM, cgltf, meshoptimizer, miniaudio, stb, glad - notices in the licenses folder.
This build is for a college demonstration: the red deer models are cleared for demonstration use only, not for
public redistribution.
