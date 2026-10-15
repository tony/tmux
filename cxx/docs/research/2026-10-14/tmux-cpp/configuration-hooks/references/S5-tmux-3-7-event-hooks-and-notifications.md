---
id: S5
title: Tmux 3.7 event hooks and notifications
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/notify.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-14T22:35:46Z"
sha256: "57b122e2af32414e69ed8855ebffdb57d3e816479e09116c4f7d03013dcd3db1"
file: raw/tmux-3-7-event-hooks-and-notifications-57b122e2.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:35:46 GMT", "etag": "\"bd5d7462e755f520f3e21ee7e8da8bc6f44c920ea7a324e39ef9f344e9ee6da0\"", "status": 200}
quotes: ["state = cmdq_new_state(&fs, NULL, CMDQ_STATE_NOHOOKS);", "notify_insert_hook(item, ne);", "if (item != NULL && (cmdq_get_flags(item) & CMDQ_STATE_NOHOOKS))", "o = options_get(oo, ne->name);", "item = cmdq_running(NULL);", "if (cmd_find_empty_state(&ne->fs) || !cmd_find_valid_state(&ne->fs))", "cmd_find_from_nothing(&fs, 0);", "cmdq_add_formats(state, ne->formats);", "control_notify_session_closed(ne->session);", "ne->session = s;", "hook_session_name"]
kind: vendor
---

# Tmux 3.7 event hooks and notifications

Event notifications precede inserted hook commands. Hook contexts fork target/format state, and event suppression depends on the currently running server queue item.
