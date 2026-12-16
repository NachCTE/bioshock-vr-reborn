# 2026-07-30 - a measured value must carry the identity of WHAT it measured, not just its freshness

**2026-07-30 (session 28): a measured value must carry the identity of WHAT it
measured, not just its freshness.** The yaw warp was a live instrument reporting the
foreground lens as the world lens. The value was fresh, structurally valid, correctly
decoded, and labelled `src=live` at the point of use - and it was 1.84x wrong because
it came from the wrong pass. Two habits caused it and both are now rules. (a) A
cross-check must discriminate the thing that can actually be confused. The decode
verified `2tanH` against `-tanH` and `-2tanV` against `tanV` - intra-axis, so it proved
each triple self-consistent and carried zero information about which lens or axis it
belonged to. The three structural zero slots that DO disambiguate were in the offline
decoder from day one and never ported. (b) A single sample is an assumption about
homogeneity. The frame is not homogeneous: it holds two lenses that agree only at
16:9, so "the first decodable draw" silently encoded "whichever pass draws first".
Sampling is now strided across the whole pass and voted, with the runner-up published
as a named second lens - the ambiguity is a reported quantity instead of an invisible
coin flip - and a round that lacks a clear majority or that failed to span its pass is
REFUSED rather than published, on the principle that holding a stale value the age gate
will expire beats publishing a confident wrong one. Corollary for consumers: a source
tag (`src=live`) says where a number came from, never that it is right, and the
session-27 elimination of the FOV hypothesis rested on exactly that confusion.
