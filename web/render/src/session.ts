// Replay a recorded live session's clip timeline on the page's player figure.
//
// The input is a session directory (tools/record_session.sh) reduced by
// tools/session-timeline.mjs to timeline.json: the pair starts the game's own
// animation state machine made, on the session's wall clock. Serving it is the
// dev server's /session/ route (DAH_SESSION, default /var/tmp/dah-rec).
//
// This is the validation harness, not gameplay: the page plays exactly what the
// game played, at the seconds the session's screenshots show it, so a rendered
// frame and shotN.png are the same moment. Open with ?session=<name>.
//
// Phase assumption, testable here: the game advances a clip in wall-clock
// seconds (a 0.87 s clip takes 0.87 s at 32 fps). If instead it advances one
// key frame per frame, the game's animation runs fps/60 times slow and the
// side-by-side shot will show it — that is the measurement, not a guess to hide.

import type { SessionJetpackTrack } from "./sessionJetpack.ts";

/** One pair start: when, who asked, and the two clip names as 8-hex-digit strings. */
export interface SessionEvent {
  readonly t: number;
  readonly flip: number;
  readonly caller: string;
  readonly pair: readonly [string, string];
}

export interface SessionTimeline {
  readonly fps: number;
  readonly seconds: number;
  readonly events: readonly SessionEvent[];
  /** the jetpack prop's clip starts and drawn spans (tools/session-timeline.mjs); null when the session never used it */
  readonly jetpack?: SessionJetpackTrack | null;
}

export const loadSession = (name: string): Promise<SessionTimeline> =>
  fetch(`/session/${encodeURIComponent(name)}/timeline.json`)
    .then((r) => (r.ok ? (r.json() as Promise<SessionTimeline>) : Promise.reject(new Error(`session ${name}: HTTP ${r.status}`))));

/** Where the session clock says the animation is at a given session second. */
export class SessionClock {
  readonly tl: SessionTimeline;
  constructor(tl: SessionTimeline) { this.tl = tl; }

  /** The last pair started at or before t, or null before the first event. */
  at(t: number): SessionEvent | null {
    const e = this.tl.events;
    let lo = 0, hi = e.length - 1, i = -1;
    while (lo <= hi) {
      const m = (lo + hi) >> 1;
      if (e[m].t <= t) { i = m; lo = m + 1; } else hi = m - 1;
    }
    return i >= 0 ? e[i] : null;
  }
}
