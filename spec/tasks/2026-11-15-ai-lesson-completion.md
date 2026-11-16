---
task: ai-lesson-completion
project: Od
kind: implementation
created: 2026-11-15
memory_links:
  - spec/feature/ai-lesson.md
  - spec/feature/ai-lesson-classroom.md
---

# AI lesson completion

Human instructions: neco requested finishing the Odeum AI lesson, setting up Banko with the
background, improving the existing action-game material, allowing source-code changes in addition
to predefined implementations, including intentionally harmful UX examples, and estimating the
cost of producing the next lesson. Explicit continuation: “続けてGOGO”, “全部終わるまで続けて ゴールアンドゴー”.

## Acceptance

- Banko and the classroom are visible in the existing student lesson page, with current lesson
  content and accessible small-screen alternatives; no dependence on workstation asset paths.
- Existing classroom participation, questions, slides, assignments and Studio pairing are retained.
- Ergo remains the game simulation owner. Playable graphical presentation, reversible experiments
  and source-change/rebuild failure recovery must be verified before claiming the whole request done.
- Harmful UX experiments are opt-in, distinguishable, independently reversible and compared under
  matched conditions. Source editing is distinct from toggling existing variables.
- A second course can reuse the presentation and production pipeline; record actual authoring and
  validation time separately from estimates and rendering time.
- Review, authorized reflection and end-to-end verification are required; implementation alone is
  not completion. Actio status remains authoritative when available.
