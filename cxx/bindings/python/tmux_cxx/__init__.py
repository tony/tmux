"""Native control of the persistent C++ tmux server. Importing this module has no server effects."""

from ._native import ClientSnapshot as ClientSnapshot
from ._native import CommandHookSnapshot as CommandHookSnapshot
from ._native import CommandOutputSource as CommandOutputSource
from ._native import CommandSnapshot as CommandSnapshot
from ._native import CopyCursorDestination as CopyCursorDestination
from ._native import CopyCursorDirection as CopyCursorDirection
from ._native import CopyModeSnapshot as CopyModeSnapshot
from ._native import CopyModeStateSnapshot as CopyModeStateSnapshot
from ._native import CopyPosition as CopyPosition
from ._native import CopyScrollMotion as CopyScrollMotion
from ._native import CopySelectionDisposition as CopySelectionDisposition
from ._native import CopySelectionSnapshot as CopySelectionSnapshot
from ._native import ExplicitHookSubject as ExplicitHookSubject
from ._native import GlobalSessionHooks as GlobalSessionHooks
from ._native import GlobalWindowHooks as GlobalWindowHooks
from ._native import HookCommandFlag as HookCommandFlag
from ._native import HookDiagnostic as HookDiagnostic
from ._native import HookDiagnosticsSnapshot as HookDiagnosticsSnapshot
from ._native import HookMemberSnapshot as HookMemberSnapshot
from ._native import HookScope as HookScope
from ._native import HookSnapshot as HookSnapshot
from ._native import HookTableSnapshot as HookTableSnapshot
from ._native import HookTargetSnapshot as HookTargetSnapshot
from ._native import KeyBindingSnapshot as KeyBindingSnapshot
from ._native import KeyTableSnapshot as KeyTableSnapshot
from ._native import KeyTablesSnapshot as KeyTablesSnapshot
from ._native import NativeRequestEffects as NativeRequestEffects
from ._native import NativeRequestScope as NativeRequestScope
from ._native import PaneHooks as PaneHooks
from ._native import PaneHookSubject as PaneHookSubject
from ._native import PaneResizeDirection as PaneResizeDirection
from ._native import PaneSnapshot as PaneSnapshot
from ._native import PaneSplitOrientation as PaneSplitOrientation
from ._native import PaneStatusSnapshot as PaneStatusSnapshot
from ._native import PaneTextSnapshot as PaneTextSnapshot
from ._native import PasteBufferSnapshot as PasteBufferSnapshot
from ._native import ProgramHistorySource as ProgramHistorySource
from ._native import SessionClosedEvent as SessionClosedEvent
from ._native import SessionCreatedEvent as SessionCreatedEvent
from ._native import SessionEventBatch as SessionEventBatch
from ._native import SessionEventCursor as SessionEventCursor
from ._native import SessionEventGap as SessionEventGap
from ._native import SessionEventRecord as SessionEventRecord
from ._native import SessionEventStream as SessionEventStream
from ._native import SessionHooks as SessionHooks
from ._native import SessionHookSubject as SessionHookSubject
from ._native import SessionObservation as SessionObservation
from ._native import SessionRenamedEvent as SessionRenamedEvent
from ._native import SessionSnapshot as SessionSnapshot
from ._native import SessionWindowSelectionSnapshot as SessionWindowSelectionSnapshot
from ._native import StartupConfigurationPhase as StartupConfigurationPhase
from ._native import StartupConfigurationSnapshot as StartupConfigurationSnapshot
from ._native import StockConnectionCompatibility as StockConnectionCompatibility
from ._native import TmuxError as TmuxError
from ._native import WindowHooks as WindowHooks
from ._native import WindowHookSubject as WindowHookSubject
from ._native import WindowLayoutPreset as WindowLayoutPreset
from ._native import WindowLayoutSnapshot as WindowLayoutSnapshot
from ._native import WindowLinkSnapshot as WindowLinkSnapshot
from ._native import WindowModeKeys as WindowModeKeys
from ._native import WindowOptionsSnapshot as WindowOptionsSnapshot
from ._native import WindowSnapshot as WindowSnapshot
from ._native import WindowZoomSnapshot as WindowZoomSnapshot
from .async_request_scheduler import RequestCancelledError as RequestCancelledError
from .async_server_connection import AsyncServerConnection as AsyncServerConnection
from .server_connection import ServerConnection as ServerConnection
from .session_event_stream import AsyncSessionEventStream as AsyncSessionEventStream
from .session_event_stream import SessionEventStreamItem as SessionEventStreamItem

type CopyModeSource = ProgramHistorySource | CommandOutputSource
type HookOwner = GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks
type HookSubjectSnapshot = (
    SessionHookSubject
    | WindowHookSubject
    | PaneHookSubject
    | CommandHookSnapshot
    | ExplicitHookSubject
)

__all__ = [
    "AsyncServerConnection",
    "AsyncSessionEventStream",
    "ClientSnapshot",
    "CommandHookSnapshot",
    "CommandOutputSource",
    "CommandSnapshot",
    "CopyCursorDestination",
    "CopyCursorDirection",
    "CopyModeSnapshot",
    "CopyModeSource",
    "CopyModeStateSnapshot",
    "CopyPosition",
    "CopyScrollMotion",
    "CopySelectionDisposition",
    "CopySelectionSnapshot",
    "ExplicitHookSubject",
    "GlobalSessionHooks",
    "GlobalWindowHooks",
    "HookCommandFlag",
    "HookDiagnostic",
    "HookDiagnosticsSnapshot",
    "HookMemberSnapshot",
    "HookOwner",
    "HookScope",
    "HookSnapshot",
    "HookSubjectSnapshot",
    "HookTableSnapshot",
    "HookTargetSnapshot",
    "KeyBindingSnapshot",
    "KeyTableSnapshot",
    "KeyTablesSnapshot",
    "NativeRequestEffects",
    "NativeRequestScope",
    "PaneHookSubject",
    "PaneHooks",
    "PaneResizeDirection",
    "PaneSnapshot",
    "PaneSplitOrientation",
    "PaneStatusSnapshot",
    "PaneTextSnapshot",
    "PasteBufferSnapshot",
    "ProgramHistorySource",
    "RequestCancelledError",
    "ServerConnection",
    "SessionClosedEvent",
    "SessionCreatedEvent",
    "SessionEventBatch",
    "SessionEventCursor",
    "SessionEventGap",
    "SessionEventRecord",
    "SessionEventStream",
    "SessionEventStreamItem",
    "SessionHookSubject",
    "SessionHooks",
    "SessionObservation",
    "SessionRenamedEvent",
    "SessionSnapshot",
    "SessionWindowSelectionSnapshot",
    "StartupConfigurationPhase",
    "StartupConfigurationSnapshot",
    "StockConnectionCompatibility",
    "TmuxError",
    "WindowHookSubject",
    "WindowHooks",
    "WindowLayoutPreset",
    "WindowLayoutSnapshot",
    "WindowLinkSnapshot",
    "WindowModeKeys",
    "WindowOptionsSnapshot",
    "WindowSnapshot",
    "WindowZoomSnapshot",
]
