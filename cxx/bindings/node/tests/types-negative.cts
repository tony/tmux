import { ServerConnection } from "tmux-cxx";

/** Require argument, return-assignment, and missing-export diagnostics. */
async function consumer(client: ServerConnection): Promise<void> {
  await client.renameSession(1, "bad-number-id");
  await client.selectLayout(1n, "even_horizontal");
  await client.togglePaneZoom(1);
  await client.windowZoom("bad-window");
  await client.selectPane(1n, "preserve");
  await client.selectPane(1n, null);
  await client.splitPane(1n, "left_right", undefined, "zoom");
  const wrongZoom: string = await client.togglePaneZoom(1n);
  const zoom = await client.windowZoom(1n);
  const wrongZoomPane: string = zoom.pane;
  zoom.pane = 1n;
  await client.nextLayout(1);
  await client.previousLayout("bad-window");
  await client.resizePaneTo(1, 30, 8);
  await client.resizePaneTo(1n, "wide", 8);
  await client.resizePaneTo(1n, 30, "tall");
  const wrongSize: string = await client.resizePaneTo(1n, 30, 8);
  const wrongLayout: string = await client.nextLayout(1n);
  await client.setWindowOption(1, "mode-keys", "vi");
  await client.windowOptions("bad-window");
  await client.enterCopyMode(1);
  await client.moveCopyCursor(1n, "line_start", 2);
  await client.moveCopyCursorTo(1n, "right");
  await client.scrollCopyMode(1n, "page-up");
  await client.copySelection(1n, "cancel");
  const wrongCopy: string = await client.copyMode(1n);
  const stream = await client.subscribeSessions();
  await stream.next({ timeoutMs: "bad-timeout" });
  const wrong: string = await client.sessions();
  client.absentExport();
  console.log(wrong);
  console.log(wrongCopy);
  console.log(wrongLayout);
  console.log(wrongSize);
  console.log(wrongZoom);
  console.log(wrongZoomPane);
}
void consumer;
