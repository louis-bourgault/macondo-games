---
layout: '../../layouts/DocsLayout.astro'
title: 'New software system overview'
draft: false
category: "mp"
---

# New Software System
This is the third (main) generation of sofware system. Somewhat confusingly, it's in `/software-v2` in the repository. It's complicated, ok?

# Why a new system
I quite liked the old system, with Micropython inside Go. But it was becoming rather unweildy. 

Firstly, you can't embed micropython directly into Go. I was embedding micropython into C, and then also embedding Go into C. This added a whole lot of complication, since you're kind of not meant to do this. Secondly, most of this code was written by AI because it was so weird and complicated, which meant I had no idea how any of it worked.

Basically, the new system simplifies all of that. The logic is written in C, with micropython embedded directly into there, so I only have to deal with bridging two languages instead of 3. It's in a flat directory structure, so it's a lot less files and complication. And all the architecture is designed and written by me, even though there has been a decent amount of AI help.

# Associated systems
### `/serialsend`
A small Go helper program to send python files from a directory to the device over the new file system api. 

### `/web-editor`
Edit python code files on the web, and flash them through web serial to the device. 