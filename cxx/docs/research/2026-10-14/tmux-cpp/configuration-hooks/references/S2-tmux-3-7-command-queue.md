---
id: S2
title: Tmux 3.7 command queue
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-queue.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-14T22:33:43Z"
sha256: "2ea8548598efaa2162051b82643dc5f48970112d086781abe8785ca8e86d7ee2"
file: raw/tmux-3-7-command-queue-2ea85485.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:33:43 GMT", "etag": "\"c4bc782b0389e1ff5da1e06384408b76bd4f908e871fdee592253bba8d96c568\"", "status": 200}
quotes: ["/* Remove all subsequent items that match this item's group. */", "TAILQ_INSERT_AFTER(&queue->list, after, item, entry);", "cmdq_insert_hook(fsp->s, item, fsp, \"after-%s\", entry->name);", "\"command-error\"", "item->group = cmd_get_group(cmd);", "return (cmdq_new_state(current, &state->event, state->flags));", "new_state = cmdq_new_state(current, &state->event, CMDQ_STATE_NOHOOKS);", "cmdq_add_format(new_state, \"hook_arguments\", \"%s\", arguments);", "if (item->state->flags & CMDQ_STATE_NOHOOKS)", "if (entry->flags & CMD_AFTERHOOK)", "if (TAILQ_FIRST(&queue->list)->flags & CMDQ_WAITING)"]
kind: vendor
---

# Tmux 3.7 command queue

Insertion preserves the running anchor and places commands before its suffix. Error removal scans later matching definition groups, including reused stored groups; after-command and command-error hooks use separate rules.
