---
id: 01a2bee4-9bb7-7bf7-bcf6-4d9cec950ddf
title: "Debugger: another pause can drop the temporary breakpoints of a pending
  implicit trigger"
type: bug
status: open
resolution: null
component: vm
assignee: null
created: 2026-12-28T23:03:02.839Z
creator: Tzvetan Mikov <tmikov@fb.com>
---

Recorded from the summary of D114503822 ("Still broken, not fixed here").

The async break request is cleared by `testAndClearDebuggerAsyncBreakRequest`
when it is first seen. If `runUntilValidPauseLocation` cannot pause there, it
installs temporary breakpoints, `runDebugger` sets `asyncTriggerPauseReason_`,
and the pause happens when one of the breakpoints is hit. If another pause comes
first and clears the temporary breakpoints (a pause on an exception, or the
on-load breakpoint of a script), the implicit trigger is never delivered. If
that pause resumes at once, as CDP does for `ScriptLoaded`, the interrupt
callbacks queued for the trigger can stay queued until a later implicit pause, a
pause that waits for a command, or the destruction of the `AsyncDebuggerAPI`.

## Log

- 2026-12-28T23:03:02.839Z  Tzvetan Mikov <tmikov@fb.com>  created
