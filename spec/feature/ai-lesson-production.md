# Reusing the AI-lesson production pipeline

## Deliverables

The legacy `action-game` course remains unchanged for existing sessions and fixtures.
`action-lab` is a 90-minute graphical classroom course derived from its nine sections. It adds
matched bad-UX comparisons and a teacher-led C++ edit/build/reload/rollback exercise, with manual
completion explicitly identified as self-report. `fair-combat` is a 30-minute follow-up about attack
telegraphs and fair counterplay. Both are embedded course assets, not separate applications.

The shared Banko classroom, slide projection, question/assignment flow and preparation-sheet
generation are reused. No new rendering, model provider, network endpoint, dependency or game
implementation was needed to author the follow-up. The game implementation belongs to Ergo
PR #3829 (merged as `f15645ca132d`); deployment/runtime evidence is separate from that merge.

## Authoring recipe

1. Select one learner outcome and a known playable comparison. Reuse an existing game switch
   only when it actually isolates the intended concept; otherwise budget implementation separately.
2. Set total minutes and section minutes. Leave narration time around activities and assignments.
3. Write narration, a prediction question, one controlled experiment and an explanation prompt.
4. Add prerequisite setup, exact keys, recovery instructions and observable acceptance criteria.
   Resetting Action Lab resets switches too: set the selected condition again after F1/R.
5. Add FAQ answers only where supported; gate answers that reveal an activity via its `after` ID.
   An open question must have neither a model answer nor a fixed explanation.
6. Register the JSON asset in the existing CMake asset list. Keep IDs unique, section times equal
   to the advertised duration, and referenced activity IDs present. Compile the course catalog tests.
7. After authorized main-folder reflection, run the real parser/timeline, generate the preparation
   sheet and inspect it, then rehearse the course and recovery flow. Record those times separately.

## Timing evidence and limits

This is a reuse rehearsal while first-course integration is still under review, **not a completed
production-time benchmark after a verified first delivery**.

- The observed follow-up body-writing interval was 2026-11-15 14:27:23–14:28:54 UTC (91 seconds).
  It measures AI-assisted drafting to file save only. Earlier topic selection/schema reading,
  review, build, human editing, lesson delivery and corrections are excluded.
- The draft contains four sections totaling 30 minutes, a choice activity, an open activity,
  a five-step assignment and two FAQ entries. It reuses the same game and classroom assets.
- Both new assets were embedded and the MSVC Release service build passed. The updated catalog
  test translation unit passed Clang analysis. These do not establish successful course loading,
  learner comprehension, preparation-sheet layout or a successful live rehearsal.
- Live parser/timeline checks, preparation-sheet render inspection and classroom rehearsal remain
  pending. End-to-end production time therefore has no measured final value yet.

Planning estimate (not measured): allow 1–3 hours for a 30-minute follow-up that needs only content
and existing switches: roughly 15–30 minutes for the outline/draft, 15–30 for setup and material
inspection, 30 for a full rehearsal, and 30–90 for corrections/review. Human availability and review
queue time are additional. A 90-minute course, new assets, new rules or a new model integration
must be estimated separately; do not extrapolate from the 91-second drafting interval.

## Remaining boundaries

The teacher model remains `provisional-rules`: prepared narration/FAQ and keyword-based feedback,
as already specified in `ai-lesson.md`. No real generative lecturer or speech model has been
connected by this change. The classroom character is a rendered still, not animated lip sync.
Odeum PR #3827 remains blocked at native preflight; no successful review/merge/deployment is claimed.
The external-header diagnostic issue is recorded as Actio `14b11162-32a3-415f-8091-232b22977ea7`.
