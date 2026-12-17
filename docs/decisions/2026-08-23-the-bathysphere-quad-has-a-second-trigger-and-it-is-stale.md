# 2026-08-23 - the bathysphere quad has a SECOND trigger, and it is `stale`

Suppressing the `PausePC.swf` false pause was correct and is confirmed working -
`uiPaused=0` throughout a ride now, with the gate logging when it fires. **It did
not fix the reported black square**, because a second `wantCine` term takes over
about 30 s into the descent:

```
23:42:41.876  scripted: bathysphere ON
23:42:52.295  scripted: panel screen up during a bathysphere ride - NOT treating it as a UI pause
23:43:11.281  xr: cinematic quad ON (strict=1 stale=1 fovMismatch=1 screenOnly=0 uiPaused=0)
23:43:22.342  scripted: bathysphere off
```

`stale=1`: CalcView stops being called. The camera line drops from 112 calls/s to
48 and then to 1, and the location jumps to a completely different world position
in between - this is the **arrival and map transition**, not the ride proper.
That is the session-22 finding ("scripted cameras bypass CalcView entirely")
arriving again, and the quad fallback is what session 22 built *for* it.

So this is not a gate problem and should not get another gate. Keeping stereo
through a CalcView-silent scripted camera is a render-side question - the adapter
cannot even refresh `publish_gameplay_view` during it, because that publish is
itself driven from CalcView. It needs its own session and a render-thread path
that still runs while the game thread has gone quiet. **Recorded, not bodged.**
