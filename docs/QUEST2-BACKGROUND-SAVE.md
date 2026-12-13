# Quest 2 Lab 5: background world saves

The render thread takes a small value snapshot of edits, blocks, and inventory.
The single storage worker validates and serializes it, flushes the temporary
file, and atomically replaces the old save. No OpenXR or GLES calls run on the
worker. The `SCALE_QUEST_WORLD_1` format and app-private path are unchanged.

A pause of two seconds queues a snapshot. During continuous edits the main
loop queues one by the first update at or after five seconds from the first
unsaved edit, even if the player never pauses. An uncommitted generation is
eligible for another check five seconds after a save attempt. A focus-loss
or exit save ignores these delays. None of these waits for storage in the
render loop. One write can be in flight and one newer snapshot can wait; newer edits
replace the waiting snapshot. An older successful write does not clean a newer
edit. Failed writes retain the prior file and remain eligible at the next save
check. Normal teardown drains the mailbox; a forced stop or power loss can
still lose changes that have not committed. Unreadable existing saves are
left alone, as before.

`VR_SAVE` log lines report actual disk commits or failures, not just enqueue.
The host regression holds a write open while edits keep queuing, checks the
exact final save and a failure/retry with the previous save retained. This
does not measure how much headroom the change gives a physical Quest 2.
