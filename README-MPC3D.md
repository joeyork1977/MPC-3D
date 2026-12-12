# MPC-3D

## What it is

MPC-3D is a Windows 10/11 video player that outputs real HDMI 1.4a frame-packed 3D, with full 1920x1080 resolution for each eye. It plays 3D Blu-ray `.iso` files and MVC 3D video on NVIDIA GPUs with current drivers.

It replaces what PowerDVD used to do with NVIDIA 3D Vision.

Tested with:

- NVIDIA GeForce RTX 3080, driver 610.88
- Windows 11
- LG OLED65E6P TV, connected through an Onkyo AV receiver

## Requirements

- Windows 10 or Windows 11
- An NVIDIA GPU with current GeForce drivers
- An NVIDIA 3D Vision stereo driver installed alongside the GeForce driver (see One-time setup)
- A 3D TV that accepts HDMI 1.4a frame-packed 3D
- A decrypted 3D Blu-ray `.iso` file, or MVC 3D video

MPC-3D does not decrypt copy protection (AACS). The `.iso` must already be decrypted.

## One-time setup

1. Install the NVIDIA 3D Vision stereo driver alongside the current GeForce driver using **3D Fix Manager**. Use the "Windows registry" install mode. The stereo driver from 425.31 works.
2. Run the **GeForce 3D Vision setup** wizard and finish it completely, all pages. If the wizard is closed early, stereo stays off and the TV will not switch to 3D.
3. Keep `libmfxsw64.dll` (Intel Media SDK, used by the MVC 3D decoder) in the same folder as `mpc-be64.exe`.

## Playing a 3D disc

1. Open the `.iso` file.
2. Right-click the picture and choose **Stereo 3D > Frame packed (NVIDIA 3D Vision)**.
   - The player switches itself to the EVR (custom presenter) renderer and enables the H.264 MVC 3D decoder. It reopens the file if needed.
3. Go full screen. The display switches to 1920x1080 at 23.976 or 24 Hz, and the TV goes into 3D.
4. Press **Esc** to leave full screen. The desktop mode is restored.

In a window, the picture is shown in 2D (left eye only). NVIDIA can only output 3D in exclusive full screen.

Subtitles use the disc's own per-frame 3D depth data, so they appear in front of the picture.

## Controls in 3D

In 3D full screen, normal Windows menus cannot appear. Use the on-screen 3D menu instead:

- **Right-click** opens the on-screen 3D menu.
- Move through the menu with the mouse wheel or the arrow keys.
- **Left-click** or **Enter** chooses an item.
- **Right-click** or **Backspace** goes back one level.
- **Esc** closes the menu.

Keyboard shortcuts:

| Key | Action |
| --- | --- |
| W | Subtitles on/off |
| S | Next subtitle track |
| Shift+S | Previous subtitle track |
| Space | Play/pause |

## Troubleshooting

- **The TV does not switch to 3D.**
  - Run the 3D Vision setup wizard again and finish every page.
  - Make sure the player is in full screen.
  - If an AV receiver is in the chain, make sure it passes 3D.
- **The NVIDIA overlay says "1920x1080@60Hz not 3D compatible".** This means the D3D9Ex path was used. Please report it.

## Credits and license

MPC-3D is based on [MPC-BE](https://github.com/Aleksoid1978/MPC-BE) by its authors. The Direct3D device split approach used in the renderer is taken from [MPC-HC](https://github.com/clsid2/mpc-hc) by its authors. Thanks to both projects and their contributors.

MPC-3D is licensed under the **GNU General Public License v3**, the same license as MPC-BE and MPC-HC. The complete source code must be available to anyone who receives the program.
