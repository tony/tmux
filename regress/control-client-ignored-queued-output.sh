#!/bin/sh

. ./regress-common.inc

# A control client that is ignoring output (here suspended, but also exiting)
# must not keep %output blocks queued for a pane that prints again.
# control_write_output moves the client's offsets to the end of the pane buffer
# when it ignores a pane, but used to leave its queued blocks alone; when the
# client's output next drained, control_append_data was asked for more bytes
# than remained and the server aborted with "not enough data".
#
# A client that is exiting reaches the same code, but only inside the single
# event loop pass before server_client_check_exit discards its blocks (a
# control client closing while a pane is printing). A suspended client is never
# discarded, which makes the failure deterministic.
#
# Client A cannot drain its output, so the pane's output queues in the server
# for it, while client B reads everything and so keeps the pane being read.

PATH=/bin:/usr/bin
TERM=screen
export PATH TERM

[ -z "$TEST_TMUX" ] && TEST_TMUX=$(readlink -f ../tmux)
DIR=$(test_tmpdir) || exit 1
TMUX="$TEST_TMUX -S$DIR/socket -f/dev/null"
CLIENTA=
CLIENTB=

cleanup()
{
	exec 3>&- 4<&- 5>&-
	[ -z "$CLIENTA" ] || kill -CONT "$CLIENTA" 2>/dev/null
	[ -z "$CLIENTA" ] || kill "$CLIENTA" 2>/dev/null
	[ -z "$CLIENTB" ] || kill "$CLIENTB" 2>/dev/null
	stop_server $TMUX || exit 1
	rm -rf "$DIR"
}
trap cleanup 0
trap 'exit 1' 1 2 15

fail()
{
	echo "$*" >&2
	exit 1
}

# The pane prints when told to. The first burst is larger than A's pipe and
# output buffer can hold.
cat >"$DIR/pane.sh" <<EOF
while [ ! -f "$DIR/go1" ]; do sleep 0.05; done
yes xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx |
    head -n 4000
echo END1
while [ ! -f "$DIR/go2" ]; do sleep 0.05; done
echo END2
sleep 300
EOF

mkfifo "$DIR/ain" "$DIR/aout" "$DIR/bin" || exit 1
$TMUX new-session -d -s main -x 80 -y 24 "sh '$DIR/pane.sh'" || exit 1

# Client B reads everything. Client A's output goes to a pipe that nobody
# reads (fd 4) until told to, and its input is held open (fd 3).
$TMUX -C attach -t main <"$DIR/bin" >"$DIR/bout" 2>&1 &
CLIENTB=$!
exec 5>"$DIR/bin"
$TMUX -C attach -t main <"$DIR/ain" >"$DIR/aout" 2>&1 &
CLIENTA=$!
exec 3>"$DIR/ain" 4<"$DIR/aout"
wait_for_clients 2 $TMUX || fail "control clients did not attach"

# Queue output for A that cannot be written.
touch "$DIR/go1"
wait_until grep -q END1 "$DIR/bout" || fail "first burst did not arrive"

# Suspend A, then let the pane print again. A ignores the pane.
NAME=$($TMUX list-clients -F '#{client_pid} #{client_name}' |
    sed -n "s/^$CLIENTA //p")
[ -n "$NAME" ] || fail "control client A not listed"
$TMUX suspend-client -t "$NAME" || fail "suspend-client failed"
touch "$DIR/go2"
wait_until grep -q END2 "$DIR/bout" || fail "second burst did not arrive"

# Let A's output drain, which writes its queued blocks, then make sure the
# server got past that and still answers.
dd bs=65536 count=1 <&4 >/dev/null 2>&1
$TMUX display-message -p ok >/dev/null || fail "server aborted"

exit 0
