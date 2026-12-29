![banner](/img/banner.png)
# ferretboard!!!

> [!IMPORTANT]
> # PLEASE READ
> The primary documentation for this project can be found at [ferretboard.louisbourgault.com/docs](https://ferretboard.louisbourgault.com/docs). Please read from that source for organised information on software interfaces, assembly, and a more complete project overview.
> 
> This README remains the authoritative source on commands to build the firmware for the device, and also has a nice image gallery at the end.

[![View PCB on KiCanvas](https://hack.club/pcb-badge)](https://kicanvas.org/?repo=https://github.com/louis-bourgault/macondo-games/tree/main/hardware-v2)

# What is this?
Ferretboard is a simple games console, made to be easy to program and cheap to produce. Version one uses a RP2040 MCU; version two, currently in development, upgrades this to the RP2350 and changes the form factor significantly. The display is a 240x240 1.54" LCD, which is common and cost effective. It is battery powered, using a basic 3.7v LiPo.

The idea for this project, in the long term, is to be an easy introduction to programming and game development for students. The micropython sdk is editable in web, easy to get started using, and would be perfect in the long run for a classroom setting or Hack Club larger program. The upgrade to the RP2350 will make this level of software possible, with more RAM and processing power to make running complicated games within Micropython possible. 

The overall dimensions of the build are around 100x50mm for both v1 and v2, with a depth of around 20mm. The case is 3d printed.

This is made as a part of Hack Club Macondo. You can find my project at [macondo.hackclub.com/projects/1137](https://macondo.hackclub.com/projects/1137). Thank you to Hack Club for financing and helping me with this project. You can find all acknowledgements for this project at [ferretboard.louisbourgault.com/thanks](https://ferretboard.louisbourgault.com/thanks)

## Online stuff!
Docs site and main site: [ferretboard.louisbourgault.com](https://ferretboard.louisbourgault.com)
Web editor for the micropython sdk: [editor.louisbourgault.com](https://editor.louisbourgault.com)

## Project Structure
See at [ferretboard.louisbourgault.com/docs/structure](https://ferretboard.louisbourgault.com/docs/structure)

# Building Firmware
There's quite a few different firmwares at this point to build. Docs on how to do each of them:

[Original Go System](https://ferretboard.louisbourgault.com/docs/go-building)
[New micropython system (embedded into Go)](https://ferretboard.louisbourgault.com/docs/micropython-building)
[Old micropython system](https://ferretboard.louisbourgault.com/docs/oldmp-build)

To flash firmware on v2, hold down the reset button and reboot the device. On v1, manually short QSPI_SS and GND with tweezers and then reboot. The easiest access points for this are the first and last pins of the flash chip on the top side - you can just pinch the top of the flash chip, and that should do it.

Then, either use picotool over command line, or just drag the uf2 file into the RPI-RP2 volume that shows up in Finder/File Explorer/Dolphin/whatever you use.

# Assembly instructions
Assembly instructions can be found at [ferretboard.louisbourgault.com/docs/assembly](https://ferretboard.louisbourgault.com/docs/assembly).

# Gallery

The full gallery can be found at [ferretboard.louisbourgault.com/gallery](https://ferretboard.louisbourgault.com/gallery). Here is just a few sample images: 

## The micropython online editor working!
![micropython image system](/img/micropython-images.jpg)

## Finished Device (v1)
![Finished device](/img/finished-device.jpg)

## Fusion design for new version (not produced yet)
![New Version](/img/newcase.png)

# Acknowledgements

Find all acknowledgements at [ferretboard.louisbourgault.com/thanks](https://ferretboard.louisbourgault.com/thanks)

Font file used in /software/helpers/text.go - Public Domain, [github.com/dhepper/font8x8](https://github.com/dhepper/font8x8/blob/master/font8x8_basic.h)

framebuf2 - MIT Licenced, https://github.com/peter-l5/framebuf2

codemirror v6 - MIT Licenced, https://code.haverbeke.berlin/codemirror/dev/ 

# All the stuff in this repo
This repo has a lot of subdirectories, of which not a lot are ones I actually use. All of these make the project look a lot more complicated than it actually is (which to be fair is also pretty complicated) 

## Ones that are in use still
- `/hardware-v2` - the PCB designs for the new version of hardware.
- `/img` - just the images for this README
- `/case` - the 3d printed shell for the design
- `/serialsend` - a small Go utility to send code files to the new software system
- `/software-v2` - the newest software system, written in C
- `/web-editor` - the website for writing code in and flashing the device from
- `/docs` - an Astro documentation website that i *try* to keep up to date

## Defunct subdirectories
- `/mini-games` - the v1 of hardware. Still functional, but i'm not working on it any more
- `/mp-sdk` - an old software system, where I tried to implement all the libraries in pure micropython. it was *really* slow, so i switched to a faster language (tinygo, and then to C)
- `/software` - the original software. It was written in tinygo. It had a full games system for writing them purely in tinygo, which I thought was designed and worked really well. However, halfway through this I had the idea for scripting it with micropython, so I tried to embed it within, but it got all very complicated since I needed to write C intermediate bindings (there's no way to embed micropython in go otherwise). Also, this was the month that I had a ChatGPT plus trial subscription, so the whole embedding system was written by AI and got so complicated and I couldn't understand anything. This was why I switched to the new C implementation in `/software-v2`
- `/mp-embedding` - A test of embedding micropython into a Go system. Mostly AI written, just a test to check out whether the embedding system was possible.

# AI decleration for Hack Club
- Under Macondo, I made the original firmware system (this is in the /software directory in the project). The Go side of this is mostly hand coded, but anything inside the /embed directory is AI coded. However, this is not the currently used system. This setup was getting very janky, so I moved to the /software-v2 directory, a reimplementation of everything in C. 
- The software-v2 directory (done in Phantom) is mostly me, at least the bones of it are. The core architecture and stuff was used for me to learn C, so i did it myself. However, some things near the end were making me very frustrated, so I used AI to make some of the bridging system with Micropython, the transfers system from the website to the device, etc.
- Other things: things like the web editor are a hybrid. The `serialsend` system is pretty much fully AI, since its just a small utility.


# Licensing

This project is dual-licensed:
* **Hardware:** The schematic, PCB layout, and documentation files are licensed under the [CERN Open Hardware Licence v2 - Strongly Reciprocal (CERN-OHL-S-2.0)](./mini-games/LICENSE.txt). If you modify and distribute this hardware, you must share your changes to it. 
* **Firmware/Software:** All source code is licensed under the [GNU AGPLv3](./LICENSE.txt). You can't copy and distribute a changed version of this without making your modifications public, including distribution by serving a part of this code over a network. 

# Looking for something?
Looking for something, like assembly instructions or something else? Please check the link up the top of this readme. 