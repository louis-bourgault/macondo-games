# software v2

the original software was getting unweildy. this is a full reimplementation in C, using micropython as the scripting lanaguee

to build: run `./build.sh`. It autoflashes with picotool. make sure everything is installed.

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

 `file_begin(filename, expected_size)`, `file_write(upload_id, offset, data)`, `file_end(upload_id)`, and `file_cancel(upload_id)`. are in the ferret module
 `data` must be a bytes buffer containing base64. you can do this with b"your_base64" in the python thingy
 
 base64 sets of 4 may span calls. `offset` and `expected_size` count decoded file bytes, and `file_write` returns the number of decoded bytes written (which can be zero if the chunk only contains an incomplete quartet).

one upload at a time. beginning an upload gets rid of what was already there (might change this in future)

# Monitoring serial
the thing shows up as a serial port that you can connect to. it gives you 3 seconds to connect on boot, and then runs the program

can use normal terminal utils for this. i use tio in a secondary split screen terminal, which auto reconnects when the device comes back. on mac:

`tio /dev/cu.usbmodem*`

you will need to install tio with either your linux PM or homebrew

# images
images are stored in binary rgb565 bytes in /img/{imageName}
theres a manifest which has line by line information on every image. in the format of "name width height checksum"