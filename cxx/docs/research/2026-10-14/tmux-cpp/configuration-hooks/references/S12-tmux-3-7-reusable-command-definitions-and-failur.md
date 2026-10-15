---
id: S12
title: Tmux 3.7 reusable command definitions and failure groups
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-15T01:16:41Z"
sha256: d1b76ca0ae02ef3aed637e093774f97e3b9e1d7312f975fa390becf0ab47113b
file: raw/tmux-3-7-reusable-command-definitions-and-failur-d1b76ca0.c
response: {"status": 200, "content_type": "text/plain; charset=utf-8", "etag": "\"72109a102867ad7626cbda8326fa79d0b9b516418f462ff17d740bcf1b9b7c46\"", "date": "Thu, 15 Oct 2026 01:16:41 GMT"}
quotes: ["cmdlist->group = cmd_list_next_group++;", "cmd->group = cmdlist->group;", "if (--cmdlist->references != 0)"]
kind: vendor
---

# Tmux 3.7 reusable command definitions and failure groups

Command lists assign failure groups to their stored commands and retain list
storage by reference count. Queue instantiation reads those existing groups;
repeated invocation does not imply a fresh failure identity. Compare the
creation, append, copy, and release functions with the queue source.
