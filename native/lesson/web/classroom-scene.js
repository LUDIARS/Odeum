// Projection of lecture content onto the reusable illustration. The full accessible slide is
// still rendered by lesson.js; the board is decorative and never the only copy of information.
export function createClassroomScene(root) {
  const title = root.querySelector('[data-board-title]');
  const point = root.querySelector('[data-board-point]');
  return {
    show(slide) {
      title.textContent = slide.title;
      point.textContent = slide.points?.[0] ?? '';
    },
    clear() {
      title.textContent = '一緒に、作って確かめよう';
      point.textContent = '';
    },
  };
}
