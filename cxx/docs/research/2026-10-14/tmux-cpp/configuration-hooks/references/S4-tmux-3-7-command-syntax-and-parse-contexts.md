---
id: S4
title: Tmux 3.7 command syntax and parse contexts
url: "https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-parse.y"
ref: "81f88f8517c9fc5371b56cf117530c6b477c96ac"
retrieved: "2026-10-14T22:33:45Z"
sha256: "74b437e98c2100dd447ef51658e75eff812a8b431a8213b9f766763b2d971c6c"
file: raw/tmux-3-7-command-syntax-and-parse-contexts-74b437e9.html
response: {"content_type": "text/plain; charset=utf-8", "date": "Wed, 14 Oct 2026 22:33:45 GMT", "etag": "\"b2ca468352937af93d2337e25d6a7516ad1718b07277b0a48c2ef960fe299dd6\"", "status": 200}
quotes: ["if (((~pi->flags & CMD_PARSE_ONEGROUP) && cmd->line != line)) {", "environ_put(global_environ, $1, 0);", "cmd_list_free(result);", "Parse each command into a command list."]
kind: vendor
---

# Tmux 3.7 command syntax and parse contexts

Source lines create independent failure groups unless parsing requests one group. A command parse failure releases the entire parsed list; environment assignments occur during parsing.
