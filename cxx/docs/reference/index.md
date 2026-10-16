# tmux-cxx reference

A C++23 terminal multiplexer. One server owns persistent sessions, shared
windows, panes, and clients. Native connections and both language bindings
operate on that same server.

## Start with the tmux model

| Concept | Responsibility |
|---|---|
| @ref server | Persistent state, configuration, and shutdown |
| @ref sessions | Names, window selection, options, and session events |
| @ref windowlinks | A session's membership and index for a shared window |
| @ref windows | Pane membership, layout, and zoom |
| @ref panes | Program input, output observations, and copy mode |
| @ref clients | Attachment, terminal restoration, and client size |
| @ref pastebuffers | Named and automatic buffers shared by the server |
| @ref terminal | Retained screen cells, cursor, and history |
| @ref connections | Requests, cancellation, and connection lifetime |
| @ref protocols | Native framing and declared stock-tmux compatibility |

A session reaches a window through a **window link**. Several sessions can
link the same window; each link has its own index. The window's layout and
panes remain shared. A client attaches to a session; closing a connection
preserves the session and its programs.

## Start and attach

From `cxx/` after the development build, create a session and attach a terminal:

```console
$ _build/dev/tmux-cxx
```

Press `C-b d` to detach. Reattach to a retained session:

```console
$ _build/dev/tmux-cxx attach
```

For C++ callers, tmux_cxx::ServerConnection controls the daemon and returns
copied snapshots with strong identities. tmux_cxx::Server owns the state
inside the process. Both report recoverable failures through
tmux_cxx::Result and tmux_cxx::TmuxError.

## Compatibility and implementation

The implementation is in development. Stock tmux 3.4 and 3.7 support covers
tested subsets; it does not establish complete tmux parity. Read @ref protocols
for direction, mode, limitations, and adaptation declarations.

Use the [internal reference](internal/index.html) for file-local helpers,
command execution, binding adapters, and tests. The documentation gate checks
those contracts as well as the reader-facing API.
