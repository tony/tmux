---
id: S9
title: Current C++ command ownership and queue interfaces
url: "measured:data/current-command-model.log"
retrieved: "2026-10-14T22:46:54Z"
sha256: f74639aee94734aba57e7a2a595dbc6968ee206fae617fa6588a0d2580fe1a5a
file: raw/current-c-command-ownership-and-queue-interfaces-f74639ae.json
quotes: ["Command(const Command &) = delete;", "Result<void> enqueue(CommandList list, CommandSource source);", "CommandInvocation", "std::deque<Group> groups_;"]
kind: measured
---

# current-command-model

Captured current C++ source uses move-owned consumed commands, append-only whole-group storage, and a server/client invocation pair. This observation establishes the interfaces that need separation before stored definitions can execute repeatedly.
