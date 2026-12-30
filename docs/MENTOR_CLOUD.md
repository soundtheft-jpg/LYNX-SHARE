# The Mentor Cloud Boundary

**Mentor v1 (2026-12-29).** What the DAW does on the producer's machine, what only the SoundMentor
cloud can do, and the contract between them. The code side of this document is
`src/core/MentorCloud.h`; the local guide is `src/core/MentorGuide.h`; the guided arrival is
`src/core/MentorTemplates.h` + the lobby's arrival pages.

## The split (by design)

The DAW is free and works **fully** — projects, the guided arrival, the local guide, every room that
runs on the machine — with no account, no network and no subscription. The subscription lights up
the cloud, never the DAW (the exit clause). Everything proprietary that a copycat would want lives
on SoundMentor's servers, outside this AGPL fork.

| Local (in this repo, works offline) | Cloud (SoundMentor platform, not in this repo) |
|---|---|
| The Mentor's presence: the orb, the dock, the greeting | The live conversation: voice in/out, the Mentor talking back |
| The guided arrival: genres, templates, the built project | The Mentor seeing the screen and the audio with the producer |
| The guide that points (G5: it signals, never executes) | Track analysis summaries ("Mentor boost") |
| The Visualizer's local render | Vocal Booth / Filter / booths' heavy compute |

## The session contract

One interface in the app — `lynx::mentorcloud::Session` — and one factory,
`lynx::mentorcloud::createSession (endpointBase)`. When the platform ships the session service, it
speaks:

- `POST {base}/session` — create a session (the member's token in the header) → `{ id, wss }`
- `WSS {base}/session/{id}` — while the session lives: the producer's audio up, the Mentor's speech
  down, and small JSON context events both ways (project snapshot, transport state, the guide's
  current hint up; speech and pointing events down)
- `DELETE {base}/session/{id}` — end the session

## The honest state of this build

**No production endpoint exists yet.** `createSession` therefore always returns
`UnavailableSession`: status `notConfigured`, `start()` / `say()` / `sendContext()` refuse, and the
dock says in words — *"Live voice Mentor: SoundMentor cloud — not connected in this build"*. Nothing
in the app fakes a live Mentor, a connection, or an analysis. When the endpoint exists, the factory
is the one place that learns to build the real session; the dock and the guide do not change.

## Blocked on the platform (the exact list)

1. The session service itself (the three calls above) — hosting, auth by member token, and the
   conversation brain behind it.
2. Voice economics: minutes are the metered unit (the Mentor is brief by design; text fallback when
   a plan's minutes run out). Plan packaging is a platform decision, still open.
3. Track analysis on real audio (the local guide's Analysis mode is only the door; the summary is
   the cloud's).
