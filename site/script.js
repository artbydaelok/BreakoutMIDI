/* Paper tool site - feature clip handling.
   Only job: manage the feature clips. A slot reveals its video once the file
   really has frames, so a missing or failed file leaves the placeholder in
   place instead of an empty black box. Clips play only while on screen, and
   never for visitors who have asked for reduced motion. */
(function () {
  "use strict";

  var reduce = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  var vids = document.querySelectorAll(".shot-media");
  if (!vids.length) return;

  Array.prototype.forEach.call(vids, function (v) {
    v.addEventListener("loadeddata", function () {
      if (v.videoWidth) {
        var slot = v.closest(".shot");
        if (slot) slot.classList.add("has-media");
      }
    });
  });

  if (reduce || !("IntersectionObserver" in window)) return;

  var io = new IntersectionObserver(function (entries) {
    entries.forEach(function (e) {
      var v = e.target;
      if (e.isIntersecting) {
        var p = v.play();
        if (p && p.catch) p.catch(function () {});
      } else if (!v.paused) {
        v.pause();
      }
    });
  }, { threshold: 0.25 });

  Array.prototype.forEach.call(vids, function (v) { io.observe(v); });
})();
