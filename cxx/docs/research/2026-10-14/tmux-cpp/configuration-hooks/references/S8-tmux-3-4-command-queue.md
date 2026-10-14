---
id: S8
title: Tmux 3.4 command queue
url: "https://raw.githubusercontent.com/tmux/tmux/9ae69c3795ab5ef6b4d760f6398cd9281151f632/cmd-queue.c"
ref: "9ae69c3795ab5ef6b4d760f6398cd9281151f632"
retrieved: "2026-10-14T22:35:48Z"
sha256: "272ec97bdf5f5e663470b5d462b608ec544bb158cad3b5c38a9c71d36d9750ca"
file: raw/tmux-3-4-command-queue-272ec97b.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:35:48 GMT", "etag": "\"7281011eb50e780736ec20305185c31bdc54ef03784a16216cd066bfa1e889b6\"", "status": 200}
quotes: ["/* Remove all subsequent items that match this item's group. */", "cmdq_insert_hook(fsp->s, item, fsp, \"after-%s\", entry->name);"]
kind: vendor
---

# Tmux 3.4 command queue

The older queue already preserves insertion and group-wide failure removal and emits declared after-command hooks. Its error path lacks the modern command-error insertion.
