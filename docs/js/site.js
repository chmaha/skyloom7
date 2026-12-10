(function () {
  var THEMES = {
    ember:    { name: "Ember",    bg0: "#2a1410", bg1: "#121110", pn: "#242324", bx: "#1e0d0b", ac: "#fb4d44", a2: "#ff8f85", t1: "#e6dede", t2: "#cfc1c1", t3: "#8f8584", dk: "#1f0808", hv: "#402926" },
    violet:   { name: "Violet",   bg0: "#2b2a2e", bg1: "#101014", pn: "#18171c", bx: "#131117", ac: "#9f7af9", a2: "#c9b5ff", t1: "#e8e7ea", t2: "#c7c6c8", t3: "#858489", dk: "#120a24", hv: "#383645" },
    ocean:    { name: "Ocean",    bg0: "#3d3d3e", bg1: "#242428", pn: "#303034", bx: "#242428", ac: "#60b1ec", a2: "#9ed9ff", t1: "#e6e6de", t2: "#d2d2c9", t3: "#8e8e88", dk: "#081421", hv: "#33455c" },
    midnight: { name: "Midnight", bg0: "#2a2e3a", bg1: "#131725", pn: "#252733", bx: "#161f34", ac: "#3f96fb", a2: "#8cbfff", t1: "#e6eaf6", t2: "#d3d8eb", t3: "#8890a8", dk: "#050f29", hv: "#2b3652" },
    rose:     { name: "Rose",     bg0: "#3a2a32", bg1: "#18181c", pn: "#2c2c30", bx: "#202024", ac: "#f53d6e", a2: "#ff99b8", t1: "#e4d8dc", t2: "#c1acb4", t3: "#85787d", dk: "#24050f", hv: "#402b36" },
    copper:   { name: "Copper",   bg0: "#2a221e", bg1: "#0f0f0f", pn: "#181818", bx: "#131313", ac: "#f89c75", a2: "#ffc7a3", t1: "#ece8e3", t2: "#d8d3cd", t3: "#8c8680", dk: "#240f08", hv: "#3d2e26" }
  };
  var KEY = "skyloom7-theme";

  function load() {
    var m = /[?&]theme=([a-z]+)/.exec(window.location.search);
    if (m && THEMES[m[1]]) return m[1];
    try { var t = window.localStorage.getItem(KEY); if (t && THEMES[t]) return t; } catch (e) {}
    return "ember";
  }

  function save(t) {
    try { window.localStorage.setItem(KEY, t); } catch (e) {}
  }

  function apply(t) {
    var th = THEMES[t] || THEMES.ember, root = document.documentElement;
    Object.keys(th).forEach(function (k) { if (k !== "name") root.style.setProperty("--" + k, th[k]); });
    root.setAttribute("data-theme", t);
    document.querySelectorAll("img[data-shot]").forEach(function (img) {
      img.src = "img/" + t + "/" + img.getAttribute("data-shot") + ".webp";
    });
    document.querySelectorAll(".theme-swatch").forEach(function (b) {
      b.setAttribute("aria-pressed", b.getAttribute("data-theme") === t ? "true" : "false");
    });
    document.querySelectorAll("[data-theme-name]").forEach(function (el) { el.textContent = th.name; });
  }

  function buildSwitchers() {
    document.querySelectorAll(".theme-switch").forEach(function (box) {
      Object.keys(THEMES).forEach(function (t) {
        var b = document.createElement("button");
        b.type = "button";
        b.className = "theme-swatch";
        b.setAttribute("data-theme", t);
        b.setAttribute("aria-label", THEMES[t].name + " theme");
        b.title = THEMES[t].name;
        b.style.setProperty("--sw", THEMES[t].ac);
        b.style.setProperty("--swbg", THEMES[t].bg0);
        b.addEventListener("click", function () { save(t); apply(t); });
        box.appendChild(b);
      });
    });
  }

  function buildTabs() {
    document.querySelectorAll("[data-tabs]").forEach(function (group) {
      var buttons = group.querySelectorAll("[role=tab]");
      buttons.forEach(function (btn) {
        btn.addEventListener("click", function () {
          buttons.forEach(function (o) {
            var on = o === btn;
            o.setAttribute("aria-selected", on ? "true" : "false");
            o.tabIndex = on ? 0 : -1;
            document.getElementById(o.getAttribute("aria-controls")).hidden = !on;
          });
        });
        btn.addEventListener("keydown", function (e) {
          if (e.key !== "ArrowRight" && e.key !== "ArrowLeft") return;
          var list = Array.prototype.slice.call(buttons), i = list.indexOf(btn);
          var next = list[(i + (e.key === "ArrowRight" ? 1 : list.length - 1)) % list.length];
          next.focus();
          next.click();
        });
      });
    });
  }

  function buildCallouts() {
    document.querySelectorAll(".annotated").forEach(function (fig) {
      var marks = fig.querySelectorAll(".mark"), items = document.querySelectorAll("[data-for='" + fig.id + "'] li");
      function hi(n, on) {
        marks.forEach(function (m) { if (m.getAttribute("data-n") === n) m.classList.toggle("on", on); });
        items.forEach(function (li) { if (li.getAttribute("data-n") === n) li.classList.toggle("on", on); });
      }
      marks.forEach(function (m) {
        m.addEventListener("mouseenter", function () { hi(m.getAttribute("data-n"), true); });
        m.addEventListener("mouseleave", function () { hi(m.getAttribute("data-n"), false); });
      });
      items.forEach(function (li) {
        li.addEventListener("mouseenter", function () { hi(li.getAttribute("data-n"), true); });
        li.addEventListener("mouseleave", function () { hi(li.getAttribute("data-n"), false); });
      });
    });
  }

  apply(load());
  document.addEventListener("DOMContentLoaded", function () {
    buildSwitchers();
    buildTabs();
    buildCallouts();
    apply(load());
    latestRelease();
  });

  function latestRelease() {
    if (!window.fetch) return;
    fetch("https://api.github.com/repos/chmaha/skyloom7/releases/latest", { headers: { Accept: "application/vnd.github+json" } })
      .then(function (r) { return r.ok ? r.json() : null; })
      .then(function (rel) {
        if (!rel || !rel.tag_name || !rel.assets) return;
        var version = rel.tag_name.replace(/^v/, "");
        document.querySelectorAll("[data-release=version]").forEach(function (el) { el.textContent = version; });
        rel.assets.forEach(function (a) {
          document.querySelectorAll("[data-asset]").forEach(function (el) {
            if (a.name.slice(-el.dataset.asset.length) === el.dataset.asset) el.href = a.browser_download_url;
          });
          document.querySelectorAll("[data-size]").forEach(function (el) {
            if (a.name.slice(-el.dataset.size.length) === el.dataset.size) el.textContent = Math.round(a.size / 1e6) + " MB";
          });
        });
      })
      .catch(function () {});
  }
})();
