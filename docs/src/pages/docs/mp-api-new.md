---
layout: '../../layouts/DocsLayout.astro'
title: 'API for new micropython system'
draft: false
category: "mp"
---

Import `ferret` to draw and read buttons. Define `init()` for
initial setup and `update(delta)` for each frame. 

Every frame, the system calls update, passing the delta parameter in milliseconds to say how much time has elapsed from the last frame. For now, this time is always 100 milliseconds, although it will change later on so don't rely on this timing.

## APIs for programs

### Drawing

Colors are represented with RGB565 integers, like `0xF800` for red. Calling these methods modifies the in-RAM buffer, which is sent to the display every frame. Dirty rectangles are automatically handled 

- `ferret.fill_display(color)` fills the display buffer with a color.
- `ferret.draw_pixel(x, y, color)` draws one pixel.
- `ferret.draw_rect(x0, y0, x1, y1, color)` fills a rectangle between two
  corners. The right and bottom coordinates are exclusive.
- `ferret.draw_text(x, y, text, color)` draws text from the top left position.
  Characters are 8 pixels wide and 8 pixels high. A newline moves down one row.

### Buttons

Button names are `ferret.BTN_A`, `BTN_B`, `BTN_X`, `BTN_Y`, `BTN_UP`, `BTN_DOWN`,
`BTN_LEFT`, `BTN_RIGHT`, or `BTN_MENU` (each on the `ferret` module).

- `ferret.button_pressed(button)` returns whether the button is held.
- `ferret.button_just_pressed(button)` returns whether it was pressed this frame.
- `ferret.button_just_released(button)` returns whether it was released this frame.

### Example

```python
import ferret

def init():
    pass

def update(delta):
    color = 0xF800 if ferret.button_pressed(ferret.BTN_A) else 0x0000
    ferret.fill_display(color)
    ferret.draw_text(10, 10, "Hello!", 0xFFFF)
```

## Scripting APIs

There's some APIS which are used over the repl to send data and code. 

The editor and `serialsend` use `ferret.restart()` to reload `main.py` after
syncing. The upload helpers are `file_begin(filename, expected_size)`,
`file_write(upload_id, offset, data)`, `file_end(upload_id)` and
`file_cancel(upload_id)`. Write data as base64 bytes and count offsets and
return values in decoded bytes. `file_manifest()` lists root Python filenames
one per line, and `file_delete(filename)` removes a root Python file. 

These helpers are intended for sync tools, like the web editor and the serialsend system. Do not use them in your own code.

