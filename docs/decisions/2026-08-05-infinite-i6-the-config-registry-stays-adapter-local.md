# 2026-08-05 - Infinite I6: the config registry stays ADAPTER-LOCAL; the ROADMAP's "extract bvr::config into core" is deferred to the healing session

**2026-08-05 (session 41) · Infinite I6: the config registry stays ADAPTER-LOCAL; the
ROADMAP's "extract bvr::config into core" is deferred to the healing session.** Infinite is
the third consumer of preset persistence, which is the extraction trigger the roadmap named -
but the decoupling directive outranks it: BS1/BS2 are headset-accepted, their hand-rolled
vrpreset writers round-trip core-owned state through adapter files in ways a shared registry
would have to reproduce exactly, and a core module whose only consumer is Infinite buys
nothing this session that a 300-line adapter file does not. `bioshockinf/config.cpp` owns the
KeyDesc table, vrpreset.ini and named presets; the ROADMAP line is annotated rather than
silently dropped. A second decision rides along: a loaded preset's RESOLUTION is latched into
the picker and never auto-applied - a surprise live resize mid-headset (backbuffer +
XR-swapchain rebuild) is a session hazard, so the one overlay-clickable Apply stays the only
resize path.
