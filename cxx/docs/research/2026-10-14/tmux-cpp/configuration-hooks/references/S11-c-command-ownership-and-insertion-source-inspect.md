---
id: S11
title: C++ command ownership and insertion source inspection
url: "measured:data/command-ownership-source.log"
retrieved: "2026-10-15T01:16:37Z"
sha256: fef2bc52760e04423924deb55c9eef17a0890a61e12bc7464d12ce5236b8434c
file: raw/c-command-ownership-and-insertion-source-inspect-fef2bc52.log
command: ["python3", "cxx/docs/research/2026-10-14/tmux-cpp/configuration-hooks/data/capture_command_ownership.py"]
exit: 0
outputs: {"data/command-ownership-source.json": "d42801060a7b3b46dbb19dd53709ecf2cdd49206c4da26537dfba42ba9a4171b"}
quotes: ["Source inspection only; no compiler or runtime tests were executed.", "std::list<Admission>", "completion_root", "outstanding_items", "std::optional<PendingCommand> pending;", "items_.splice(std::next(turn.head), turn.staged.items);", "previously accepted batches publish, the consumed failing group retires,", "activity-based", "using Preparation = std::move_only_function<PreparedCommand::Execution() const>;", "Registration parses\neach value-owned request once; a const-qualified C++23 factory copies that\nrequest into each move-owned `PreparedCommand`.", "The original completion owner survives its own last command when\ndescendants remain.", "Retirement destroys item\nresources before releasing the context owner.", "Native queries remain queries."]
kind: measured
---

# C++ command ownership and insertion source inspection

Read-only capture of command declarations, source, and architecture contracts.
The base commit and per-file hashes identify the recorded working-tree bytes.
This is source inspection, not compiler, integration, or compatibility evidence.

The captured private Admission, Item, and Turn roles distinguish mutable
context ownership, stable work and suspension, completion roots, and staged
publication. The reference source-file tail rule must also hold across turns;
this snapshot does not establish that runtime invariant.
