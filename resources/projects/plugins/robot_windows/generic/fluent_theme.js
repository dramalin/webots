// Applies the Fluent theme that Webots passes in the URL of a robot window, as in "?name=e-puck&theme=fluent_dark".
// Loaded synchronously in the <head>, so that the page is never drawn without its theme. Without a Fluent theme in the
// URL, the page keeps its own look: every rule of fluent.css is scoped under html[data-theme^="fluent"].
(function() {
  const theme = new URLSearchParams(window.location.search).get('theme');
  if (!theme || !theme.startsWith('fluent_'))
    return;
  document.documentElement.dataset.theme = theme;

  // Chromium has no pseudo-element for the filled part of a range track: fluent.css draws it from this property.
  // A page that sets the value of a slider from a script calls window.fluentUpdateRangeProgress(slider) itself.
  function updateRangeProgress(slider) {
    const min = parseFloat(slider.min || 0);
    const max = parseFloat(slider.max || 100);
    const progress = max > min ? 100 * (parseFloat(slider.value) - min) / (max - min) : 0;
    slider.style.setProperty('--fluent-range-progress', progress + '%');
  }
  window.fluentUpdateRangeProgress = updateRangeProgress;

  // Returns a colour variable of fluent.css as the browser computes it, "rgb(r, g, b)" or "rgba(r, g, b, a)", whatever its
  // notation in fluent.css (hex, 3-digit hex, rgb() or rgba()): the widgets draw their canvases with it.
  // The theme does not change once the page is loaded, so every colour is resolved once.
  const themeColors = {};
  window.fluentThemeColor = function(name) {
    if (!(name in themeColors)) {
      const probe = document.createElement('span');
      probe.style.display = 'none';
      probe.style.color = 'var(' + name + ')';
      document.documentElement.appendChild(probe);
      themeColors[name] = getComputedStyle(probe).color;
      probe.remove();
    }
    return themeColors[name];
  };
  document.addEventListener('input', function(event) {
    if (event.target instanceof HTMLInputElement && event.target.type === 'range')
      updateRangeProgress(event.target);
  });
  // Sliders that a page creates or reconfigures after loading (as the generic window does for its motors).
  new MutationObserver(function(mutations) {
    mutations.forEach(function(mutation) {
      if (mutation.type === 'attributes' && mutation.target.type === 'range')
        updateRangeProgress(mutation.target);
      mutation.addedNodes.forEach(function(node) {
        if (node.nodeType !== Node.ELEMENT_NODE)
          return;
        if (node.type === 'range')
          updateRangeProgress(node);
        node.querySelectorAll('input[type="range"]').forEach(updateRangeProgress);
      });
    });
  }).observe(document.documentElement, {
    childList: true,
    subtree: true,
    attributes: true,
    attributeFilter: ['min', 'max', 'value']
  });
})();
