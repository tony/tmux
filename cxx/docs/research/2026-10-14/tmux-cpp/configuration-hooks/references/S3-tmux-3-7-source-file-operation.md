---
id: S3
title: Tmux 3.7 source-file operation
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-source-file.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-14T22:33:44Z"
sha256: "8d526db21271da5ccc9a00f5e10ed910b0fa3437caf4100a7fe0648e16fd9f70"
file: raw/tmux-3-7-source-file-operation-8d526db2.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:33:44 GMT", "etag": "\"fabcce0314db6d691b903766e57bd37c4963236c3671fbb2fbea19d2a3c13015\"", "status": 200}
quotes: ["load_cfg_from_buffer(bdata, bsize, path, c, cdata->after,", "cdata->after = new_item;", "cmdq_continue(item);", "CMD_RETURN_WAIT", "Sources a configuration file.", "file_read(c, cdata->files[n], cmd_source_file_done, cdata);", "cmd_source_file_complete(c, cdata);"]
kind: vendor
---

# Tmux 3.7 source-file operation

File acquisition suspends the source command. Loaded commands are inserted after it; releasing the acquisition head allows those commands and the caller continuation to run.
