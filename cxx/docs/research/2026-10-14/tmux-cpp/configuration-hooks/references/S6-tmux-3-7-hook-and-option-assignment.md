---
id: S6
title: Tmux 3.7 hook and option assignment
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-set-option.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-14T22:35:46Z"
sha256: addb153b668c625a94baf447e5c2acd2f5643b3d0de1a31268dd7ffd55328409
file: raw/tmux-3-7-hook-and-option-assignment-addb153b.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:35:46 GMT", "etag": "\"f9c90a1c44d35b4a003a03f3d2990edb85fbc3fc0c29299d32ae2e06c2b43fa5\"", "status": 200}
quotes: [".name = \"set-hook\",", "options_array_clear(o);", "options_array_assign(o, value, &cause)", "/* If set-hook -R, fire the hook straight away. */"]
kind: vendor
---

# Tmux 3.7 hook and option assignment

Hooks are command-array option values with numeric members, inheritance, replacement, append, and explicit firing. They are mutable owner state rather than callback registration.
