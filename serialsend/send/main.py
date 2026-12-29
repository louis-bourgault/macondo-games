import ferret

timeSince = 0

def init():
  ferret.fill_display(0xF800)
  print('Hello World')

def update(delta):
  global timeSince
  timeSince += delta
  print(delta)