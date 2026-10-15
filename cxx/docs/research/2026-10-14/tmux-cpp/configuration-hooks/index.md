---
namespace: tmux-cpp
topic: configuration-hooks
subject: Tmux configuration and hook execution
mode: research
audience: private
date: 2026-10-14
prior: null
---

# Tmux configuration and hook execution

## Question

How should configuration, sourced files, hooks, and key command lists use the
same typed C++ command machinery while preserving tmux ordering and ownership?

## Scope

- In: pinned tmux 3.4 and 3.7 source, terminal architecture studies, current
  command preparation and execution, source origins, insertion, target context,
  hook storage and triggers, startup ordering, cancellation, and bounded work.
- Out: implementing shell jobs, a complete configuration grammar, or arbitrary
  filesystem I/O before their queue and ownership contracts are established.
  These remain requirements of the complete application.

## Open questions

See [the report](report.md#open-questions) for the active compatibility and implementation questions.

## Log

- 2026-10-14: opened
- 2026-10-14: use the authorized project-local notes boundary; upstream source
  trees and terminal study repositories remain read-only. Research artifacts
  stay with the independent implementation.

- 2026-10-14: continued the same private run with captured ownership contracts,
  stored failure groups, conditional defaults, completion lineage, and insertion
  tails across resumptions; no product build or runtime test was executed.
- 2026-10-14: reviewed 18 cited lines in report.md (38376685)
