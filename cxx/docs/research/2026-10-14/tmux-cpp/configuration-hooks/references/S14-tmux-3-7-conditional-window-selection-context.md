---
id: S14
title: Tmux 3.7 conditional window selection context
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-select-window.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-15T01:16:43Z"
sha256: ab44ff4af06e2320af3882a9f7a601f0d2ec001ff8ad212ce68a70e47f388b64
file: raw/tmux-3-7-conditional-window-selection-context-ab44ff4a.c
response: {"status": 200, "content_type": "text/plain; charset=utf-8", "etag": "\"14e50e5bf8dd19c4c13af2080e2ca2db43185f93db1b3434788105e5917cd02d\"", "date": "Thu, 15 Oct 2026 01:16:42 GMT"}
quotes: ["else if (session_select(s, wl->idx) == 0)", "cmd_find_from_session(current, s, 0);"]
kind: vendor
---

# Tmux 3.7 conditional window selection context

Window selection and navigation update command current state through their
branch-specific rules. The ordinary selection branch depends on an actual
selection change. Preserve command defaults independently of session/window
selection facts and follow each adapter boundary rather than a generic policy.
