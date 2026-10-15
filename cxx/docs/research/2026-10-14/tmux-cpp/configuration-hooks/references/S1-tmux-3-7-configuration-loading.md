---
id: S1
title: Tmux 3.7 configuration loading
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cfg.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-14T22:33:09Z"
sha256: "6f7bc97d3a956eb957b34f4a24a9dc2748e741bdbd7faf5afa085b820d029303"
file: raw/tmux-3-7-configuration-loading-6f7bc97d.c
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:33:09 GMT", "etag": "\"c71c0ed411a98248768d9afb164c319ab8f8ffbaf5b0f6c17c1ea232dd19110a\"", "status": 200}
quotes: ["cmdq_append(NULL, cmdq_get_callback(cfg_done, NULL));", "cfg_client = c = TAILQ_FIRST(&clients);", "if (!cfg_finished)\n\t\treturn (CMD_RETURN_WAIT);", "Configuration files are loaded without a client", "state = cmdq_copy_state(cmdq_get_state(item), current);", "cmdq_add_format(state, \"current_file\", \"%s\", pi.file);", "new_item0 = cmdq_insert_after(item, new_item0);"]
kind: vendor
---

# Tmux 3.7 configuration loading

Configuration runs in the server queue, with a completion item releasing the initial client. The source distinguishes configuration completion from listener readiness.
