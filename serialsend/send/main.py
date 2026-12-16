import ferret

def init():
    ferret.fill_display(0x0000)

def update(delta):
    ferret.fill_display(0xFF00)
