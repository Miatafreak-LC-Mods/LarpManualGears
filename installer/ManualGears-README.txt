LarpCity Manual Gears
=====================

Lets you pick the gear of the car you drive. The car holds that gear until you shift.

In the game
-----------
  Manual on/off   End          (stays for every vehicle until you press it again)
  Shift up        Page Up
  Shift down      Page Down
  Reverse         stop, then hold the brake, as without the mod.
                  Driving forwards again starts in 1st.
While manual is on, "MANUAL 3" is shown at the top left (game in a window or borderless).
Leaving a vehicle gives it its automatic gearbox back; the next one you sit in is manual again
for as long as manual is on.

Settings: mods\ManualGears\ManualGears.ini
------------------------------------------
The mod reads the file again a few seconds after you save it; no restart needed.
  key_up, key_down, key_toggle   keys and controller buttons; several separated by commas,
                                 for example key_up=PAGEUP, PAD_RB
                                 held together, joined with +: key_up=PAD_RB+PAD_X
  key_brake                      your keyboard brake key (the left trigger always counts)
  start                          the mode when the game starts: auto or manual
  overlay                        on / off: the MANUAL text
  text_x, text_y, text_size      where the text sits and how big it is
  notify                         1 / 0: the message when manual goes on or off
  enabled                        0 switches the mod off
Key and button names are listed at the top of the ini. To set them by pressing them, run the
installer again and pick "Choose keys or controller buttons".

Controllers
-----------
A single controller button keeps what it already does in the game, so pick one you do not need
while driving. In a combination such as PAD_RB+PAD_Y, Y only shifts while RB is held (with VISE;
hide_combo=0 switches that off); RB itself still does its normal thing. Extra paddles (Xbox Elite, back buttons) are not buttons of their own: map the paddle to
a keyboard key in the controller's own app, then use that key here.

Files
-----
  bin\plugins\ManualGears.asi    the mod, when you use VISE
  mods\ManualGears.asi           the mod, when you use ViceHook (it loads plugins from beside itself)
  mods\ManualGears\               your settings (ManualGears.ini) and this file
Log lines start with "ManualGears:" in bin\vise.log (VISE) or mods\ViceHook.log (ViceHook).
