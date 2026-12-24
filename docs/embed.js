// astro-wasm embed: <script src=".../docs/embed.js"></script> <astro-terminal></astro-terminal>
// SPDX-License-Identifier: AGPL-3.0-only
(function () {
  'use strict';
  if (!window.customElements || customElements.get('astro-terminal')) return;
  // cdn.html sits beside this script, so both come from the same pinned version.
  var pageUrl = new URL('cdn.html', document.currentScript.src).href;

  customElements.define('astro-terminal', class extends HTMLElement {
    connectedCallback() {
      if (this.shadowRoot) return;
      var root = this.attachShadow({ mode: 'open' });
      var height = this.getAttribute('height') || '600';
      if (/^\d+$/.test(height)) height += 'px';
      this.style.display = 'block';
      this.style.height = height;

      var frame = document.createElement('iframe');
      frame.title = 'astro-wasm terminal';
      frame.style.cssText = 'width:100%;height:100%;border:0;background:#070a12';
      root.appendChild(frame);

      fetch(pageUrl)
        .then(function (r) {
          if (!r.ok) throw new Error('HTTP ' + r.status);
          return r.text();
        })
        .then(function (html) { frame.srcdoc = html; })
        .catch(function (e) { root.textContent = 'astro-wasm failed to load: ' + e.message; });
    }
  });
})();
