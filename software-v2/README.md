# software v2

the original software was getting unweildy. this is a full reimplementation in C, using micropython as the scripting lanaguee

to build: run `./build.sh`. make sure everything is installed.
you can set `FLASH=1 ./build.sh` to autoflash

this new version is made for v2. there are a few minor references to v1 in the code so parts of it may work, but these are for my own testing only and the system is designed with v2 in mind

# todo
[X] integration with micropython and game loop system with update and init functions
[] file system
[] sprite drawing
[] gpio
[] dirty drawing


# dirty rectangles
first pass - does it already fit in one of the existing rectangles?
secnd pass - what is the most optimal dirty rect to add it to at this point
    if this fits above a certain threshold of how many pixels it would save, we take that and extend that
    if not, we create a new dirty rectangle
    if we're already above the quota of dirty rectangles, we go back to the one which would be the most optimal (even if above threshold) and add it to that
    
if we make a rectangle larger - chain reaction, see if some other 

## Filesystem uploads

 `file_begin(filename, expected_size)`, `file_write(upload_id, offset, data)`, `file_end(upload_id)`, `file_cancel(upload_id)`, `file_manifest()`, and `file_delete(filename)` are in the ferret module.
 File names are bare root-level Python identifiers ending in `.py` (for example, `main.py`). `file_manifest()` returns the stored editor manifest, or an empty string if none exists. Uploads are transactional: a new file replaces the old one only after a successful `file_end`; cancellation and malformed/incomplete uploads discard their temporary data.
 `data` must be a bytes buffer containing base64. you can do this with b"your_base64" in the python thingy
 
 base64 sets of 4 may span calls. `offset` and `expected_size` count decoded file bytes, and `file_write` returns the number of decoded bytes written (which can be zero if the chunk only contains an incomplete quartet).

One upload at a time. Source files are limited to 16 KiB.

Raw RGB565 image assets use the same upload calls with a filename of
`/img/<image-name>`. Image names cannot contain path separators, and the editor
limits images to 240×240 pixels (115200 bytes). They are not included in the
Python file manifest or accepted by `file_delete`.

# Monitoring serial
the thing shows up as a serial port that you can connect to. it gives you 3 seconds to connect on boot, and then runs the program

can use normal terminal utils for this. i use tio in a secondary split screen terminal, which auto reconnects when the device comes back. on mac:

`tio /dev/cu.usbmodem*`

you will need to install tio with either your linux PM or homebrew

# Editor manifest

Images are stored as raw RGB565 bytes in `/img/<name>`. The clients store
the shared manifest at `/.editor-manifest.txt` using the upload API.

```text
v1
F main.py 1248 8a31f2c0
I player 16 16 91c4e8a2
```

`F` entries contain the filename, UTF-8 byte length and CRC32. `I` entries
contain the image name, width, height and CRC32 of the raw RGB565 bytes.
Checksums use IEEE CRC32 as eight lowercase hexadecimal digits. Image names
contain ASCII letters, digits, underscores, hyphens or dots, and cannot start
with a dot. The combined limit is 32 assets, excluding the manifest.

Clients calculate checksums. The firmware invalidates the manifest before
committing an asset change or deletion. Clients publish a new manifest after
successful sync. If the manifest is missing, sync uploads the requested assets
again. After upgrading or an interrupted sync, sync images again to restore
their manifest entries.
