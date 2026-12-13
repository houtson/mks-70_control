export function attachManualButton(button, engine, activate, longPress) {
  const now = () => performance.now();
  const finish = action => {
    if (action === 1) activate();
    if (action === 2) longPress();
  };
  button.addEventListener("pointerdown", event => {
    if (event.button !== 0 || !event.isPrimary) return;
    button.setPointerCapture(event.pointerId);
    engine.manual_press(now());
  });
  button.addEventListener("pointerup", event => {
    if (event.button === 0 && event.isPrimary) finish(engine.manual_release(now()));
  });
  for (const event of ["pointercancel", "lostpointercapture", "blur"]) {
    button.addEventListener(event, () => engine.manual_cancel());
  }
  for (const type of ["keydown", "keyup"]) {
    button.addEventListener(type, event => {
      if (event.key !== " " && event.key !== "Enter") return;
      event.preventDefault();
      if (event.repeat) return;
      if (type === "keydown") engine.manual_press(now());
      else finish(engine.manual_release(now()));
    });
  }
  // Assistive technology can activate the button without emitting press edges.
  button.addEventListener("click", event => {
    if (event.detail === 0 && !event.pointerType) activate();
  });
  document.addEventListener("visibilitychange", () => {
    if (document.hidden) engine.manual_cancel();
  });
  return () => finish(engine.manual_tick(now()));
}
