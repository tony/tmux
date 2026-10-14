---
id: S7
title: Tmux 3.4 source-file operation
url: "https://raw.githubusercontent.com/tmux/tmux/9ae69c3795ab5ef6b4d760f6398cd9281151f632/cmd-source-file.c"
ref: "9ae69c3795ab5ef6b4d760f6398cd9281151f632"
retrieved: "2026-10-14T22:35:47Z"
sha256: "084eac69c39a5470561ab05e3bca8ba1cb675ddd66dadadd1f414e64775edb96"
file: raw/tmux-3-4-source-file-operation-084eac69.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:35:47 GMT", "etag": "\"fb00cd10445851acdfc3a86567271a58c93dc3563f640668056d0c53115e3e88\"", "status": 200}
quotes: ["cmdq_continue(item);", "CMD_RETURN_WAIT", "Sources a configuration file."]
kind: vendor
---

# Tmux 3.4 source-file operation

The older source command also releases its waiting acquisition head after inserting file commands. Its behavior is compared with the modern source implementation and both real reference binaries.
