---
id: S13
title: Tmux 3.7 conditional pane selection context
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-select-pane.c"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-15T01:16:42Z"
sha256: abbce8e909fdcc69584d06b1821c9c0eb70b892b9669b7cb35cafa22dae4157b
file: raw/tmux-3-7-conditional-pane-selection-context-abbce8e9.c
response: {"status": 200, "content_type": "text/plain; charset=utf-8", "etag": "\"c7f4be0618078b9b50c317cdd103d42faff88e2fd97a99989bd0784c3dee3330\"", "date": "Thu, 15 Oct 2026 01:16:42 GMT"}
quotes: ["else if (window_set_active_pane(w, wp, 1))", "cmd_find_from_winlink_pane(current, wl, wp, 0);"]
kind: vendor
---

# Tmux 3.7 conditional pane selection context

The ordinary selection branch updates command current state when changing the
active pane. A successful no-op does not justify an unconditional context
rewrite. Other flags and client-specific active-pane behavior have distinct
branches; this capture does not claim all selection modes are supported.
