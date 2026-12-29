# MPC-3D

MPC-3D 0.2.0 beta is a 64-bit video player for Windows 10 and 11. It plays 3D Blu-rays from a PC and sends real HDMI 1.4a frame-packed 3D to your TV or projector, with a full 1920x1080 picture for each eye. This is what PowerDVD with NVIDIA 3D Vision used to do. It also outputs side-by-side and top-bottom 3D for passive and other 3D displays.

MPC-3D is based on [MPC-BE](https://github.com/Aleksoid1978/MPC-BE) 1.9.3. It plays everything MPC-BE plays.

**This is a beta.** Versions below 1.0 are test versions. Please report what works and what doesn't as a [GitHub issue](https://github.com/joeyork1977/MPC-3D/issues): the disc or file, the 3D mode, your GPU and driver, and your display.

- Repository: https://github.com/joeyork1977/MPC-3D
- License: GPL v3 (see `LICENSE.txt`)
- Platform: Windows 10/11, x64 only

## What is new compared with MPC-BE

**3D output**
- Five more 3D modes: frame packed in three ways (NVIDIA, custom 1920x2205, AMD) and side by side, full and half. See [3D output modes](#3d-output-modes).
- Side-by-side and top-bottom files are recognized and can be shown in all five. See [3D source layout](#3d-source-layout).
- 3D subtitles with depth, for discs and for files.
- **Auto** plays 3D Blu-ray with the full height for each eye.

**3D Blu-ray discs**
- Disc menus, also Java menus and also in 3D.

**Controls in 3D full screen**
- Control bars, right-click menu, tooltips and messages are drawn for both eyes. See [Controls in 3D fullscreen](#controls-in-3d-fullscreen).
- **Go To** (Ctrl+G) works in 3D full screen and is also in the right-click menu.
- Per-eye controls for TVs that split the picture themselves. See [Controls when the TV splits the picture](#controls-when-the-tv-splits-the-picture).

**Around the film**
- 3D comes back by itself when the TV or AV receiver was switched off and on, and after you unlock Windows.
- Esc pauses the film before it leaves 3D, so you miss nothing while the TV switches.
- Your other windows are put back after 3D.
- A video offset for each frame-packed mode, to match the lips to the sound.
- An update check that tells you about new versions of MPC-3D, and the player opens again as it was after an update.
- Warnings about things that can spoil the 3D, each with a link to this help. This help is installed with the player and works offline.

Changed defaults and new options are listed under [Settings specific to MPC-3D](#settings-specific-to-mpc-3d).

## What it plays

- Everything MPC-BE plays: MKV, MP4, AVI, TS, 2D Blu-ray, DVD, and so on.
- 3D Blu-ray as a decrypted `.iso`, a disc folder, or a disc. Disc menus work, both HDMV menus and Java (BD-J) menus, through libbluray.
- MVC 3D video in MKV, for example full 3D rips made with MakeMKV. You get the same 3D output, but no menus.
- Full top-bottom files (1920x2160, one eye above the other). These are treated as 3D.
- Side-by-side and top-bottom files, half or full (for example `Half-SBS`, `HSBS`, `Half-OU` files): each half becomes one eye in the 3D output modes. See [3D source layout](#3d-source-layout).

Notes:

- The `.iso` must already be decrypted. MPC-3D does not remove AACS or BD+ copy protection.
- By default, Blu-rays open with the disc menu. You can change this so the main movie plays directly. See [Settings specific to MPC-3D](#settings-specific-to-mpc-3d).

## 3D output modes

Right-click the picture and choose **Stereo 3D Mode**. The menu lists these entries, in this order:

1. Auto
2. Mono
3. Row Interleaved, full (1920x1080 per eye)
4. Row Interleaved, half (1920x540 per eye)
5. Over-under, full (1920x2160)
6. Over-under, half (1920x1080)
7. **Frame packed (NVIDIA 3D Vision)**
8. **Frame packed (custom 1920x2205 resolution)**
9. **Frame packed (AMD, Intel before 12th Gen)**
10. **Side by side, full (3840x1080)**
11. **Side by side, half (1920x1080)**
12. Swap Left/Right
13. File layout (if not detected): Auto, 2D, Side by side, Top-bottom (see [3D source layout](#3d-source-layout))
14. 3D subtitles: Auto, Split per eye, Left copy in both eyes, Whole in both eyes; Depth + / - (see [3D source layout](#3d-source-layout))
15. Per-eye controls (full screen): Auto, Side by side, Over/under, Off (see [Controls when the TV splits the picture](#controls-when-the-tv-splits-the-picture))

Auto through Over-under are MPC-BE's own modes (MPC-3D renamed them: MPC-BE calls them Row Interleaved (2x), Row Interleaved, OverUnder and Half OverUnder). The five modes added by MPC-3D are the ones in bold, numbers 7 to 11. The sizes in brackets are what is sent to the TV; for row interleaved, which always fills the screen at its own resolution, they are the detail each eye keeps. Next to Auto the menu shows what Auto is doing with the file that is playing: a row interleaved mode for a 3D Blu-ray, "unconverted" for any other file (a side-by-side or over-under file goes to the TV as it is), or "Mono" if a 3D Blu-ray can only be decoded in 2D.

| Mode | What it sends | What it needs | Who it is for |
| --- | --- | --- | --- |
| **Frame packed (NVIDIA 3D Vision)** | True HDMI 1.4a frame-packed signal with the 3D flag, 1920x1080 per eye | NVIDIA GPU, the 3D Vision stereo driver, full screen | Any HDMI 1.4a 3D TV |
| **Frame packed (custom 1920x2205 resolution)** | The frame-packing layout drawn by the player at 1920x2205, in a custom display mode | Any GPU (AMD, Intel, NVIDIA), a custom 1920x2205 mode created once, a display that switches to 3D from the timing alone | Many projectors |
| **Frame packed (AMD, Intel before 12th Gen)** | True HDMI 1.4a frame-packed signal with the 3D flag, through Windows' own stereo 3D | AMD graphics (tested); Intel only before 12th Gen Core; not NVIDIA | Any HDMI 1.4a 3D TV |
| **Side by side, full (3840x1080)** | Left eye on the left half, right eye on the right half, full resolution each. On a normal 16:9 screen it fills the screen like the half mode | A display that accepts 3840x1080 SBS, or a TV or projector set to its own SBS 3D mode | SBS-capable displays |
| **Side by side, half (1920x1080)** | Both eyes squeezed horizontally into one 1920x1080 picture | A TV or projector set to its own SBS 3D mode | Passive TVs and similar |

The existing **Over-under, full** and **Over-under, half** modes are the top-bottom equivalents of the side-by-side modes.

**Passive 3D TVs (row interleaved).** On a passive TV (one with polarized glasses, such as LG's 3D OLEDs), the row-interleaved modes give 3D without switching the TV to a 3D mode: each screen row goes to one eye. **Row Interleaved, full** keeps each eye at its full 1080 lines, so on a 4K passive TV every line of a 3D Blu-ray reaches the screen; **Row Interleaved, half** halves each eye first and needs a little less graphics work. Both send the TV a picture at the screen's own resolution (3840x2160 on a 4K TV), so the player's renderer, not the TV, scales the width from 1920 to 3840. **Auto** plays 3D Blu-ray (MVC) this way, as Row Interleaved, full with the EVR (CP) renderer (with other renderers, the half version); the menu then shows it, for example "Auto (Row Interleaved, full)". Row interleaving only lines up with the TV's rows in full screen.

What the modes have in common:

- When you choose a frame-packed or side-by-side mode, the player switches itself to the EVR (custom presenter) renderer and the MVC 3D decoder. It shows the message "3D: switched to the EVR (CP) renderer and the MVC 3D decoder". When you leave those modes, your previous choice is restored.
- Disc menus, subtitles and on-screen messages are drawn once per eye. Subtitles use the disc's per-frame 3D depth, so they appear in front of the picture. The idle logo is also drawn once per eye, with depth.
- **Swap Left/Right** swaps the eyes.
- With more than one display, the frame-packed modes look after your other windows. When the display mode changes for full screen, the desktop of that display shrinks, and Windows moves maximized windows to another display. MPC-3D puts them back afterwards. Windows does not let it move the windows of programs running as administrator, so it tells you about those before exclusive full screen, and before borderless full screen when your displays are arranged so that it would happen (see [Keep administrator windows in place](#keep-administrator-windows-in-place)). Choose **Continue anyway** or **Cancel** (asked once per window; tick **Don't show this again** to turn it off).
- The NVIDIA and custom frame-packed modes run the display at 23.976 or 24 Hz, as 3D Blu-ray does. A video file at another frame rate (25, 30, 50, 60 fps) would stutter at that rate, so for such a file these modes step aside: it is shown as it is, at your normal refresh rate, with a short message. Use your TV's own SBS or OU 3D mode for it. 3D Blu-ray discs and 23.976/24 fps files are frame packed as usual.
- If the HDMI link drops during frame-packed playback, for example when the AV receiver is switched on or off, the TV falls back to 2D (or the display leaves its 3D mode). MPC-3D pauses at once, leaves full screen while the link settles, rewinds 5 seconds, goes back to full screen and plays on. This works in all three frame-packed modes. If you press Play yourself first, it does not pause again. It tries up to 6 times in 2 minutes, then gives up, so a faulty cable or receiver cannot keep it looping.

### Frame packed (NVIDIA 3D Vision)

- Uses the NVIDIA 3D Vision stereo driver to send a true HDMI 1.4a frame-packed signal with the 3D flag. Any HDMI 1.4a 3D TV switches into 3D.
- 3D works only in full screen. In a window the picture is 2D (left eye only).
- Full screen is borderless. This needs two settings in the NVIDIA driver, for MPC-3D only. The installer adds them and the uninstaller removes them. The 3D ends when you switch to another program on the same display as the player. With more than one display, make the 3D display your main one, or the 3D is not smooth. MPC-3D asks about this: see [Frame-packed 3D: borderless or exclusive](#frame-packed-3d-borderless-or-exclusive).
- Those settings are missing when you run a copy that was not installed, or when the NVIDIA card was added after MPC-3D was installed. A new NVIDIA driver may also remove them. Before the 3D starts, MPC-3D checks for them and for 3D Vision, tells you what is missing, and can add the settings for you: see [NVIDIA 3D Vision](#nvidia-3d-vision). Without them the player uses exclusive full screen. There, a click in a window on another monitor also ends the 3D.
- Full screen switches the display to 1920x1080 at 23.976 Hz (24 Hz for 24.000 fps films, and always in exclusive full screen). Press Esc to leave full screen and restore the desktop mode.
- One 3D device is kept for the whole disc, including the menus.
- Move the mouse to the bottom of the screen to show the player's control bars over the picture: the seek bar (the bar with the title on it), play/pause, stop, previous/next, volume and the time. Click them as usual.
- Tested with: RTX 3080, GeForce driver 610.88, Windows 11, LG OLED65E6P through an Onkyo AV receiver.

### Frame packed (custom 1920x2205 resolution)

- Works with any GPU. It does not need 3D Vision.
- The player draws the HDMI frame-packing layout itself: left eye on top, a 45-line gap, right eye below, 1920x2205 in total.
- Only while in full screen, it switches the monitor to a custom 1920x2205 display mode. It prefers 23.976 Hz, then 24 Hz. The desktop mode is restored afterwards.
- The control bars, on-screen messages, menus, dialogs and the mouse pointer are drawn in both eyes. The mouse stays within the picture of one eye.
- You must create that display mode once. See [One-time setup](#one-time-setup-for-each-frame-packed-mode).
- Important: this works only with displays that switch to 3D from the 1920x2205 timing alone. Many projectors do. Displays that need the HDMI 3D flag stay in 2D and show only the top 1080 lines (the left eye). The LG OLED E6 used for testing is one of these. Use the NVIDIA mode or the side-by-side or over-under modes for such displays.
- The idea comes from users running MPC-BE with a custom 1920x2205 mode on projectors.

### Frame packed (AMD, Intel before 12th Gen)

- Uses Windows' built-in stereo 3D (the "3D display mode" in Settings, System, Display). The graphics driver sends a true HDMI 1.4a frame-packed signal with the 3D flag, so any HDMI 1.4a 3D TV switches into 3D. No 3D Vision and no custom resolution.
- Needs graphics whose driver offers Windows stereo 3D. Tested with the Radeon graphics built into a Ryzen 7 9850X3D (AMD Adrenalin driver), through the motherboard's HDMI port. Radeon graphics cards use the same driver and are expected to work, but are not tested yet. Intel graphics only up to 11th Gen Core, with a driver that still offers 3D display modes (expected to work, not tested): Intel removed stereo 3D from its drivers from 12th Gen Core on, so 12th Gen and later, Core Ultra and Arc graphics do not offer it (confirmed on a Core Ultra 7). Current NVIDIA drivers do not offer it.
- Only while in full screen, the player turns Windows' 3D display mode on and switches the display to a 3D mode: 1920x1080 at 23.976 or 24 Hz for films, 1280x720 at 50 or 60 Hz for other frame rates (so 25, 30, 50 and 60 fps files are frame packed too). Leaving full screen turns it off again and restores the desktop. If you turned 3D display mode on yourself, it is left on.
- In a window the picture is 2D (left eye only). On a display without Windows stereo 3D, for example one connected to an NVIDIA card, the player says so and shows the left eye in 2D.
- On a PC with more than one monitor, you can use the other monitors while the 3D is playing. The 3D ends when you switch to another program on the same display as the player. If the 3D is not smooth, see [Frame-packed 3D: borderless or exclusive](#frame-packed-3d-borderless-or-exclusive).
- A PC with both an NVIDIA card and Radeon graphics (or Intel graphics before 12th Gen) can use both: connect the second HDMI port to a free input of the TV or AV receiver, move the player to that display and go full screen. Enable the built-in graphics in the BIOS first if needed, and install the graphics driver from AMD or Intel.

### 3D source layout

The five MPC-3D modes need to know how the two eyes are stored in the video:

- **3D Blu-ray and MVC files:** found automatically.
- **Side-by-side and top-bottom files:** found from the file's own 3D tag (MKV files often have one), otherwise from the file name: `SBS`, `HSBS`, `Half-SBS`, `OU`, `HOU`, `Half-OU`, `TAB`, `TB` and similar words. If neither tells, a full format is found from the shape of the picture: a very wide frame (3840x1080) is side by side, a tall one (1920x2160) top-bottom. Half formats (both eyes squeezed into one 1920x1080 picture) and full formats (3840x1080 or 1920x2160) both work.
- **Anything else** plays as 2D in both eyes.

If the guess is wrong or missing (some files have only "3D" in their name), right-click and choose **Stereo 3D Mode**, **File layout (if not detected)**, then **2D**, **Side by side** or **Top-bottom**. This says what the file is, it does not convert anything. **Auto** goes back to the automatic choice and shows what was found, for example "Auto (side by side)". A layout picked by hand applies to the current file only, unless you turn on the setting below. The file layout and subtitle items are greyed out unless one of the five MPC-3D modes is in use.

With a normal 3D TV, a side-by-side or top-bottom file can also be played in 2D with the TV's own SBS or OU mode; the picture is the same. The MPC-3D modes add automatic 3D switching (frame packed), subtitles and on-screen messages drawn correctly in each eye, and conversion for displays that take only one layout (use full side by side to keep all the detail).

Picture subtitles (Blu-ray PGS, DVD VobSub) in a side-by-side or top-bottom file are made either in the layout of the video, with one copy of each line per half, or flat, one copy over the whole frame, sometimes both in the same file. With **3D subtitles**, **Auto** MPC-3D looks at each subtitle picture once: two copies that line up are split per eye; two copies that do not line up use the left copy in both eyes; a flat one is drawn whole in each eye. You can force one of the three in **Stereo 3D Mode**, **3D subtitles**: **split per eye**, **left copy in both eyes**, **whole in both eyes**. Text subtitles (`.srt`, `.ass`) are flat and are drawn whole. **Depth** (Ctrl+Alt+Up / Down, steps of 2 pixels, 0 = at screen level, positive = in front of it) moves the flat or left-copy subtitle in depth; it does not apply to split copies. 3D Blu-ray and MVC subtitles are never split and keep the disc's depth.

Compared with your TV's own SBS or TB mode, this gives you automatic 3D switching in the frame-packed modes, and subtitles drawn by the player appear correctly in each eye. The picture quality is the same: a half format has half the resolution per eye either way.

## Requirements

- Windows 10 or 11, 64-bit.
- A 3D display. For the frame-packed modes it must support HDMI 1.4a frame packing. For the other modes it must support SBS or TB. Any AV receiver in the chain must pass 3D.
- For Java (BD-J) disc menus, which most 3D Blu-rays use: a 64-bit Java runtime, version 8 or newer, installed separately. Java is not bundled.
  - The player finds Java through `JAVA_HOME`, the registry (Oracle/JavaSoft, Eclipse Adoptium/Temurin, Azul Zulu, Microsoft), or `java.exe` on `PATH`.
  - A 32-bit Java is not enough.
  - Recommended: [Eclipse Temurin JRE 21](https://adoptium.net/temurin/releases/?os=windows&arch=x64&package=jre) (or any LTS), Windows x64.
  - Alternative: Oracle Java 8, "Windows Offline (64-bit)", from https://www.java.com/en/download/manual.jsp
  - If no usable Java is found, the player tells you once. Without Java, discs with HDMV menus and plain movie playback still work.
- For **Frame packed (NVIDIA 3D Vision)**: an NVIDIA GPU with a current GeForce driver, plus the NVIDIA 3D Vision stereo driver from GeForce driver 425.31 (April 2019, the last driver that had 3D Vision), installed alongside it with [3D Fix Manager](https://helixmod.blogspot.com/2017/05/3d-fix-manager.html). Before a 3D video goes to full screen in this mode, the player checks for 3D Vision and for its own driver settings, and tells you what is missing.
- For **Frame packed (custom 1920x2205 resolution)**: any GPU, a display that enters 3D from the 1920x2205 timing, and the custom mode created once.
- For **Frame packed (AMD, Intel before 12th Gen)**: graphics whose driver offers Windows' "3D display mode" (tested: AMD Radeon graphics of a Ryzen 9000 processor with the Adrenalin driver; Intel only before 12th Gen Core).

## Install

1. Download `MPC-3D.0.2.0.beta.x64.exe`. It is attached to the GitHub Releases page when a release is published.
2. Run it. It installs into Program Files as MPC-3D. If MPC-BE is installed, it is left as it is: MPC-3D has its own folder, settings and Start menu entry, and both can be used side by side.
3. The installer includes libbluray with its BD-J jars. It does not include Java. On its components page:
   - **MVC 3D decoder** (selected): the Intel Media SDK decoder DLL (`libmfxsw64.dll`), which decodes the 3D of 3D Blu-ray discs and MVC files. Without it they play in 2D.
   - **Additional languages** (selected if you chose another language than English at the start): menus and dialogs in other languages. English is always included.

   On its tasks page, **Automatically check for updates** is selected. MPC-3D then tells you about new versions. See [Settings specific to MPC-3D](#settings-specific-to-mpc-3d).

   A description of the highlighted component or task is shown under the list.
4. The installer has a "3D requirements" page. It appears only when Java or 3D Vision is missing, and it has clickable links.
5. The installer is not code-signed, so Windows SmartScreen may say "Windows protected your PC". Choose **More info**, then **Run anyway**.

The program is `mpc-3d.exe`.

## One-time setup for each frame-packed mode

### NVIDIA 3D Vision

1. Install the current GeForce driver.
2. Install the 3D Vision stereo driver from GeForce driver 425.31 alongside it, using [3D Fix Manager](https://helixmod.blogspot.com/2017/05/3d-fix-manager.html). Choose the "Windows registry" install mode.
3. Run the **GeForce 3D Vision setup** wizard and go to the end, through every page. If you close it early, stereo stays off and the TV will not switch to 3D.
4. MPC-3D also needs two settings in the NVIDIA driver, for borderless 3D. The installer adds them. If they are missing, a message appears before the 3D starts: choose **Add driver settings** and allow it when Windows asks. MPC-3D then restarts with the same video and goes to full screen.

You can also add the settings yourself: close MPC-3D, open **Terminal (Admin)** in the folder of `mpc-3d.exe` and enter `.\mpc-3d.exe /nv3dprofile add`. To remove them, use `remove` instead of `add`. The uninstaller removes them too.

### Custom 1920x2205 mode

Create a custom display mode once, with [CRU (Custom Resolution Utility)](https://www.monitortests.com/forum/Thread-Custom-Resolution-Utility-CRU) or your GPU's control panel. Use these timings for 1080p24 frame packing:

| Setting | Value |
| --- | --- |
| Active | 1920x2205 |
| Total | 2750x2250 |
| Horizontal front porch | 638 |
| Horizontal sync | 44 |
| Vertical front porch | 4 |
| Vertical sync | 5 |
| Vertical back porch | 36 |
| Pixel clock | 148.5 MHz at 24 Hz, 148.35 MHz at 23.976 Hz |

If the mode is missing, the player shows a one-time message with these timings and the CRU link.

## Playing a 3D disc

1. Open the `.iso`, the disc folder, or the disc. The disc menu appears by default.
2. Right-click the picture and choose **Stereo 3D Mode**, then the mode you want. For example, **Frame packed (NVIDIA 3D Vision)**.
3. Go full screen. For the frame-packed modes the display switches to its 3D mode (1920x1080 at 23.976 or 24 Hz for NVIDIA and Windows stereo, 1920x2205 for the custom mode) and the TV or projector goes into 3D.
4. Press Esc to leave full screen. The desktop mode is restored.

For MVC 3D video in MKV, open the file and choose the mode in the same way. There are no menus.

If your picture has the eyes the wrong way round, choose **Swap Left/Right**.

## Controls in 3D fullscreen

Normal Windows menus and dialogs would not be visible in both eyes in frame-packed full screen. The player draws its own there.

If the player ever stops responding in a frame-packed full screen (or any exclusive full screen), it closes itself after 15 seconds and puts the desktop's normal display mode back, so that the desktop comes back. (A frozen program in exclusive full screen would otherwise keep the screen black and ignore Alt+Tab, Task Manager and Close, and a frozen custom 1920x2205 mode cuts off half of the screen.)

- Right-click opens the on-screen 3D menu at the click point. It follows the mouse.
- Mouse wheel or arrow keys move through the menu.
- Left-click or Enter chooses an item.
- Right-click or Backspace goes back.
- Esc closes the menu.
- In disc menus, use the arrow keys and Enter, or the mouse.
- Move the mouse to the bottom of the screen to show the control bars. Point at a button to see what it does, or at the seek bar to see the time there.

**Go To a time (Ctrl+G).** Press Ctrl+G, or choose **Go To** in the right-click menu. In 3D full screen the time appears in the top left corner of the picture:

1. Type the time as digits, without colons. They fill in from the right: `130` is 0:01:30, `10500` is 1:05:00.
2. Press Enter to go there. Backspace removes the last digit.
3. Esc or a mouse click cancels. After 15 seconds without a key it goes away by itself.

If the time is after the end of the film, the entry is cleared and you can type it again. In a window, Go To opens MPC-BE's normal dialog.

| Key | Action |
| --- | --- |
| W | Subtitles on/off |
| S | Next subtitle track |
| Shift+S | Previous subtitle track |
| Space | Play/pause |
| Ctrl+G | Go To a time |
| Ctrl+Alt+Up / Down | 3D subtitle depth + / - (flat subtitles) |
| + / - on the number pad | Sound 10 ms later / earlier |
| Esc | Pause and leave full screen (frame-packed modes) |
| Alt+F4 | Quit, even in full screen |

You can change the keys in Options, **Player**, **Keys**, for example if your keyboard has no number pad: look for "Audio Delay +10ms" and "Audio Delay -10ms". If the lips are always off by the same amount in 3D, set the video offset instead: it is kept for each frame-packed mode. See [Settings specific to MPC-3D](#settings-specific-to-mpc-3d).

## Controls when the TV splits the picture

When the TV splits the picture itself, in its own side-by-side or top-bottom 3D mode, it would also split the player's controls: half a control bar in each eye. In full screen MPC-3D draws them once per eye instead: the control bars, the on-screen messages, the right-click menus, the player's dialogs and the mouse pointer. Choose how under **Stereo 3D Mode**, **Per-eye controls (full screen)**:

- **Auto**: in the two side-by-side modes; in the two **Over-under** modes with a 3D Blu-ray; and in **Auto**, **Mono** or the over-under modes when the file's layout is detected as side by side or top-bottom.
- **Side by side** or **Over/under**: always, whatever the file, for files whose layout is not detected. In the two side-by-side modes the player draws each eye itself, so the controls follow the side-by-side layout there.
- **Off**: never.

The setting is greyed out where the TV does not split the screen: the frame-packed modes, the row-interleaved modes, and Auto with a 3D Blu-ray (row interleaved). It works with the EVR (CP) and MPC Video Renderer renderers, not in exclusive full screen. Menus and dialogs of other programs are still split by the TV.

## Settings specific to MPC-3D

Go to Options, then **Playback**, then the **DVD-Video** page. MPC-3D adds these settings there:

- **Blu-ray: show the disc menu (otherwise play the main movie)**. On by default.
- **Blu-ray: let MPC-3D choose the subtitles (else follow the disc)**. Off by default, so the disc menu's own subtitle choice is followed.
- **3D: use a file layout picked by hand also for the next files in which none is detected; keep the 3D subtitle choice**. Off by default, so a hand pick applies to the current file only. Turned on, pick **Side by side** once for an untagged file, and the next untagged files play the same way; files whose layout is detected (from the file's 3D tag or its name), MVC files and discs keep their own.
- **Frame packed 3D: video offset in ms**, one for each frame-packed mode: NVIDIA (0 by default), AMD, Intel (100 by default) and 1920x2205 (0 by default). If the lips do not match the sound in 3D full screen, raise the number when the picture is late and lower it when the picture is early. The TV shows a new picture only every 42 ms, so a small change may show no difference.

On the settings page of the video decoder (Options, **Internal Filters**, **Video Decoders** tab, **Video decoder configuration** button):

- **3D Blu-ray (MVC 3D): Use Intel hardware decoding (Intel graphics only)**. Off by default: MPC-3D then decodes 3D Blu-ray discs and MVC files with its software decoder. Turned on, Intel graphics do the work, which saves processor time. It did not work in our test on a Core Ultra 7: constant decoding errors, and the player could hang. Other Intel processors are not tested. The checkbox is grey on a PC without Intel graphics. A change applies to the next file you open. It has no effect on side-by-side and top-bottom files.

In the right-click menu, under **Stereo 3D Mode**: the five added 3D modes, **File layout (if not detected)**, **3D subtitles** and **Per-eye controls (full screen)**.

Other changes from MPC-BE:

- Window size and position are remembered by default.
- The player stays full screen when a file ends (Options, **Player**, **Fullscreen**, **Exit fullscreen at the end of playback** is off by default). Leaving full screen while the TV is set to split side by side or top-bottom by hand would split the desktop too.
- The update check looks for new versions of MPC-3D. You choose in the installer whether MPC-3D checks automatically (about once a week, when it starts). You can change this in Options, **Miscellaneous**, **Update check**, or check at any time with **Help**, **Check for updates**. When there is a new version, you can go to its download page, skip that version, or be reminded later. Nothing is downloaded or installed by itself. The check asks GitHub, which sees your IP address, as any website does.
- When you install a new version while MPC-3D is open, the installer can close it and open it again as it was: the same file and position, playing or paused. A disc starts with its menu again. This does not work if MPC-3D runs as administrator: then open it again yourself.
- Options, **Miscellaneous**, **Hidden messages...** lists the messages you turned off with "Don't show this again" or "Remember my choice". Check the ones you want to see again.
- **Auto** plays 3D Blu-ray as Row Interleaved, full (MPC-BE's Row Interleaved (2x)), full height per eye, instead of MPC-BE's half-height version (EVR (CP) renderer).

## Troubleshooting

**After full screen, a window is on my other display.**
It belongs to a program running as administrator: Windows does not let MPC-3D move it back. Start that program normally, or keep it un-maximized or on another display while playing. To bring a window back quickly, select it with Alt+Tab and press Win+Shift+Left or Right.

**The TV does not switch to 3D in NVIDIA mode.**
Finish every page of the 3D Vision setup wizard. Make sure the player is in full screen. If there is an AV receiver in the chain, check that it passes 3D.

**Red text in the picture says that the current mode "is not HDMI 3D compatible".**
NVIDIA's driver writes this when 3D is on but the display is not in a mode that has 3D, for example at 3840x2160 and 60 Hz. MPC-3D switches the display to 1920x1080 at 23.976 or 24 Hz by itself. If the text stays:

1. Leave full screen and go to full screen again.
2. Check that Windows offers such a mode for the TV: **Settings**, **System**, **Display**, **Advanced display**, **Display adapter properties**, **List All Modes**. Look for 1920 by 1080 at 23 or 24 Hertz. If it is missing, check that the AV receiver, adapter or cable between the PC and the TV passes 3D.
3. If the mode is there and the text still stays, please report it as a GitHub issue.

**A side-by-side or top-bottom file shows both halves in each eye, or a 2D file is split in half.**
The layout was not found or was guessed wrong. Choose the right one under **Stereo 3D Mode**, **File layout (if not detected)**. **Auto** with nothing after it means the file has no 3D tag, its name has no layout word (such as SBS or TAB), and its picture shape is that of a 2D video (half formats always look like 2D). To have a hand pick carry over to the next such files, turn on the setting under [Settings specific to MPC-3D](#settings-specific-to-mpc-3d).

**Subtitles appear twice in each eye, or cut in half.**
Under **Stereo 3D Mode**, **3D subtitles**, choose **Whole in both eyes** (cut in half), **Left copy in both eyes** (twice, copies out of line) or **Split per eye** (twice).

**The custom mode shows only the top picture, or stays 2D.**
Your display needs the HDMI 3D flag, which the custom mode cannot send. Use the NVIDIA mode, or use the side-by-side or over-under modes with the TV's own 3D setting.

**Java menus do not appear, or the disc plays the main movie or a black screen.**
Install a 64-bit Java. See [Requirements](#requirements).

**A file is shown as two pictures and the message says "Frame packed 3D needs 24 fps".**
The file is not 23.976 or 24 fps, so the frame-packed modes leave it as it is. Switch your TV to its SBS or OU 3D mode, or use the **Side by side** modes.

**The player hangs with a 3D Blu-ray disc or MVC file on a PC with Intel graphics.**
Make sure **Use Intel hardware decoding** is off. See [Settings specific to MPC-3D](#settings-specific-to-mpc-3d).

**Something else is wrong.**
Report it as a GitHub issue. Include the disc name, the 3D mode, your GPU and driver, and your display.

### AMD's HDMI sound can crash the PC

On a PC with AMD graphics, Windows can crash with a blue screen (`SYSTEM_SERVICE_EXCEPTION`) when the TV or AV receiver on the AMD HDMI output is switched off. The crash is inside AMD's sound driver (`AtihdWT6.sys`) and also happens when MPC-3D is not running, so the player cannot prevent it.

It also affects PCs where the 3D comes from another graphics card, for example an NVIDIA card, if the motherboard's HDMI output is connected too. MPC-3D warns you about this before it goes full screen in a frame packed mode.

**If your sound does not go through the AMD HDMI output**, turn that sound device off. The picture on that output keeps working.

1. Right-click the **Start** button and choose **Device Manager**.
2. Open **Sound, video and game controllers**.
3. Right-click **AMD High Definition Audio Device** and choose **Disable device**, then **Yes**.

To undo this, do the same and choose **Enable device**. An AMD driver update may turn it back on.

**If your sound does go through the AMD HDMI output**, you need this device. Save your work before you switch the TV or AV receiver off, and look for a newer driver from AMD.

### Frame-packed 3D: borderless or exclusive

This is about the **Frame packed (NVIDIA 3D Vision)** and **Frame packed (AMD, Intel before 12th Gen)** modes. When more than one screen is connected, MPC-3D may ask which kind of full screen you want before the 3D starts.

**Why it asks.** In borderless full screen, Windows puts the picture together, and it keeps time with only one of your screens: the fastest one. If a 60 Hz monitor is connected next to a 3D TV running at 24 Hz, Windows follows the monitor, and the 3D picture jumps every few seconds. If the 3D TV is not your main screen, borderless is not a choice: with NVIDIA the 3D picture jumps, and with AMD and Intel Windows does not offer borderless 3D on it at all. With one screen there is nothing to choose, and MPC-3D uses borderless.

**What to know about exclusive, also with one screen.** Anything that takes the focus from the player ends the 3D: Alt+Tab, another program that opens a window in front, or locking Windows. The TV then switches out of 3D and back in again. Exclusive also works only after MPC-3D has restarted with the compatibility setting in the table below. Without it, Windows only imitates exclusive full screen.

| | Borderless | Exclusive |
| --- | --- | --- |
| Smooth 3D | Only after the change to Windows below, and only if the 3D TV is your main screen | Without a change to Windows |
| Other screens | You can use them while the 3D plays | The 3D ends when you click there |
| Alt+Tab, or a program that comes to the front | The 3D ends only if that program is on the 3D screen | The 3D ends, and the TV has to switch modes again |
| Windows of other programs on the TV | Stay where they are if your other screen is to the left of the 3D TV. Otherwise maximized windows can be moved to it; MPC-3D puts them back, except those of programs running as administrator | Maximized windows are moved to another screen. MPC-3D puts them back, except those of programs running as administrator |
| Other programs | Movement on faster screens can look less smooth while Windows follows the 3D TV | Not affected |
| What MPC-3D does | Nothing else | Turns on **Disable fullscreen optimizations** for itself, and restarts once |

**The change to Windows for borderless.** This tells Windows to keep time with your main screen. Microsoft does not document the entry, so a Windows update may change or remove it. MPC-3D never changes it for you.

1. Make the 3D TV your main screen: **Settings**, **System**, **Display**, choose the TV, then **Multiple displays**, **Make this my main display**.
2. Right-click the **Start** button and choose **Terminal (Admin)**.
3. Enter this command:

   ```
   reg add "HKLM\SOFTWARE\Microsoft\Windows\Dwm" /v CompositorClockPolicy /t REG_DWORD /d 0
   ```

4. Restart the PC.

In Registry Editor, that is a DWORD (32-bit) value with the name `CompositorClockPolicy` and the value `0` in `HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\Dwm`.

To undo it, enter this command the same way and restart the PC:

```
reg delete "HKLM\SOFTWARE\Microsoft\Windows\Dwm" /v CompositorClockPolicy /f
```

**To change your choice later**, go to Options, **Miscellaneous**, choose **Hidden messages...**, check "Borderless or Exclusive 3D" and choose **OK**. MPC-3D asks again the next time it is needed.

#### Keep administrator windows in place

3D runs at 1920x1080, so the desktop of a 4K TV shrinks while the 3D plays. If another screen is arranged to the right of the 3D TV or below it, that screen moves up next to the smaller desktop, and Windows can hand maximized windows over to it. MPC-3D puts them back afterwards, but Windows does not let it move programs running as administrator.

To prevent it, place the other screen to the left of the 3D TV:

1. Open **Settings**, **System**, **Display**.
2. Drag the other screen to the left side of the 3D TV and choose **Apply**.

The windows then stay on the 3D TV, and MPC-3D no longer shows its message about it. This is about the borderless NVIDIA and AMD/Intel frame-packed modes. In exclusive full screen it can still happen.

## Building from source

The base build is the same as MPC-BE's. `docs/Compilation.txt` has the full MPC-BE build guide. This section summarizes it and adds what MPC-3D needs on top.

### Base build

1. Install Visual Studio 2022 (MPC-3D is tested with MSVC toolset 14.44). Select Desktop development with C++, including the C++ ATL and C++ MFC components, and the Windows SDK.
2. Download the MSYS/MinGW-w64 GCC package listed in `docs/Compilation.txt` and unpack it to `C:\MSYS`. It is used to build FFmpeg.
3. Clone with submodules:

   ```
   git clone --recursive https://github.com/joeyork1977/MPC-3D.git
   ```

4. Create `environments.bat` in the repository root as described in `docs/Compilation.txt`.
5. Open `mpc-be.sln` in Visual Studio and build **Release | x64**.

The output is `_bin\mpc-be_x64\mpc-3d.exe`.

### libbluray

libbluray is not in the repository. Build it once and copy the result next to `mpc-3d.exe`, into `_bin\mpc-be_x64`, before you run the player or build the installer.

MPC-3D uses unmodified [libbluray](https://code.videolan.org/videolan/libbluray) 1.5.2 (tag `1.5.2`), with libudfread embedded and FreeType 2.15.0 for BD-J menu text. It is built with Meson and Ninja, using the same MinGW-w64 GCC as the base build. You also need a JDK (Temurin 21 was used) and Apache Ant 1.10 on `PATH`; Ant builds the jars.

1. Save a Meson native file, for example `native64.ini`:

   ```ini
   [binaries]
   c = 'C:/MSYS/mingw/bin/x86_64-w64-mingw32-gcc.exe'
   ar = 'C:/MSYS/mingw/bin/x86_64-w64-mingw32-ar.exe'
   windres = 'C:/MSYS/mingw/bin/x86_64-w64-mingw32-windres.exe'
   strip = 'C:/MSYS/mingw/bin/strip.exe'
   [host_machine]
   system = 'windows'
   cpu_family = 'x86_64'
   cpu = 'x86_64'
   endian = 'little'
   ```

2. Build FreeType 2.15.0 with Meson and the same native file, and install it into a prefix folder (`meson setup ... --prefix=<prefix>`, then `meson install`).
3. Put the [libudfread](https://code.videolan.org/videolan/libudfread) source into libbluray's `subprojects\libudfread` folder.
4. Configure and install libbluray into the same prefix, so it finds FreeType:

```
meson setup build --native-file native64.ini --prefix=<prefix> ^
  --pkg-config-path=<prefix>/lib/pkgconfig ^
  --default-library=shared --buildtype=release ^
  -Dembed_udfread=true -Dfreetype=enabled ^
  -Dlibxml2=disabled -Dfontconfig=disabled ^
  -Dbdj_jar=enabled -Djdk_home=<path to a JDK> ^
  -Denable_tools=true -Dc_link_args=-static-libgcc
meson install -C build
```

Copy these three files from the prefix to `_bin\mpc-be_x64`, beside `mpc-3d.exe`:

- `bin\libbluray-4.dll`
- `share\java\libbluray-j2se-1.5.2.jar`
- `share\java\libbluray-awt-j2se-1.5.2.jar`

### Installer

The installer uses Inno Setup 6 (6.7.4 was used):

```
ISCC.exe distrib\mpc-be_setup.iss
```

The result is `distrib\Output\MPC-3D.0.2.0.beta.x64.exe`.

### For contributors

MPC-3D's additions use plain Win32/MFC code-behind.

## Credits and license

MPC-3D builds on the work of many people:

- [MPC-BE](https://github.com/Aleksoid1978/MPC-BE) and its authors (see `docs/Authors.txt`). Its full git history is in this repository.
- [MPC-HC](https://github.com/clsid2/mpc-hc) and its authors (see `docs/Authors mpc-hc team.txt`). MPC-BE is derived from MPC-HC, and MPC-3D also uses an idea from current MPC-HC: the way the renderer switches between plain Direct3D 9 and Direct3D 9Ex devices.
- libbluray and VideoLAN.
- FFmpeg.
- Intel Media SDK.

NVIDIA 3D Vision and its driver belong to NVIDIA. They are not included with MPC-3D.

MPC-3D is licensed under the GNU General Public License v3 (`LICENSE.txt`). Anyone who receives the program is entitled to the complete source code. It is in this repository.

## Buy me a coffee

MPC-3D is free, with nothing locked. If it is useful or fun for you, enjoy it: you do not owe me anything. But if you would like to buy me a coffee anyway, it would be rude not to accept: [buymeacoffee.com/joeyork1977](https://buymeacoffee.com/joeyork1977).

Test reports are just as welcome: tell me what works and what doesn't on your display in a [GitHub issue](https://github.com/joeyork1977/MPC-3D/issues).
