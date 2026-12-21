/* ============================================================
   ComfoSense Touch - page behaviour: theme toggle, top bar,
   mobile menu, scroll reveal. The 3D viewers are js/viewer.js.
   Everything here is optional: the page reads the same without it.
   ============================================================ */

(function () {
  'use strict';

  var root = document.documentElement;
  var THEME_KEY = 'comfosense-theme';

  // --- Theme toggle (light is the default; the head script set the class) ---
  var themeToggle = document.getElementById('theme-toggle');

  if (themeToggle) {
    themeToggle.addEventListener('click', function () {
      var isLight = root.classList.toggle('light');
      try {
        localStorage.setItem(THEME_KEY, isLight ? 'light' : 'dark');
      } catch (e) {
        /* storage blocked: the choice lasts for this page only */
      }
    });
  }

  // --- Top bar shadow once the page has scrolled ---
  var nav = document.getElementById('nav');

  if (nav) {
    var updateNav = function () {
      nav.classList.toggle('scrolled', window.scrollY > 50);
    };
    window.addEventListener('scroll', updateNav, { passive: true });
    updateNav();
  }

  // --- Mobile menu ---
  // Scroll is locked on <html>, not <body>: overflow hidden on body makes it
  // a scroll container, which unsticks the top bar.
  var navToggle = document.getElementById('nav-toggle');
  var navLinks = document.getElementById('nav-links');

  if (navToggle && navLinks) {
    var setOpen = function (open) {
      navLinks.classList.toggle('open', open);
      navToggle.classList.toggle('open', open);
      navToggle.setAttribute('aria-expanded', open ? 'true' : 'false');
      root.style.overflow = open ? 'hidden' : '';
      // The menu hangs under the sticky bar: focusing one of its items must
      // not scroll the page behind it (scroll-padding-top would ask for 80px).
      root.style.scrollPaddingTop = open ? '0' : '';
    };

    navToggle.addEventListener('click', function () {
      setOpen(!navLinks.classList.contains('open'));
    });

    navLinks.querySelectorAll('a').forEach(function (link) {
      link.addEventListener('click', function () {
        setOpen(false);
      });
    });

    document.addEventListener('keydown', function (e) {
      if (e.key === 'Escape' && navLinks.classList.contains('open')) {
        setOpen(false);
        navToggle.focus();
      }
    });

    // Leaving the narrow layout with the menu open must not keep the lock.
    var wide = window.matchMedia('(min-width: 1200px)');
    var onWide = function () {
      if (wide.matches) setOpen(false);
    };
    if (wide.addEventListener) wide.addEventListener('change', onWide);
  }

  // --- Language links (top bar menu and footer row) ---
  // They work as plain links; here a click keeps the section the reader is
  // at (#...), and the top bar menu closes on Escape or a click elsewhere.
  document.querySelectorAll('a.lang-link').forEach(function (link) {
    link.addEventListener('click', function () {
      if (location.hash) link.hash = location.hash;
    });
  });

  var langMenu = document.querySelector('details.lang-menu');

  if (langMenu) {
    document.addEventListener('click', function (e) {
      if (langMenu.open && !langMenu.contains(e.target)) langMenu.open = false;
    });
    langMenu.addEventListener('keydown', function (e) {
      if (e.key === 'Escape' && langMenu.open) {
        langMenu.open = false;
        langMenu.querySelector('summary').focus();
        e.stopPropagation();
      }
    });
  }

  // --- Feature lists: show the one of the page the viewer starts on ---
  // js/viewer.js keeps them in step with the page buttons afterwards; this
  // only spares the reader the four lists stacked before it has run.
  document.querySelectorAll('.feature-list[data-features-for][data-page]').forEach(function (list) {
    var viewer = document.getElementById(list.getAttribute('data-features-for'));
    if (viewer && viewer.hasAttribute('data-page')) {
      list.hidden = list.getAttribute('data-page') !== viewer.getAttribute('data-page');
    }
  });

  // --- Scroll reveal (stagger in CSS via [data-stagger]) ---
  var fades = document.querySelectorAll('.fade-in');

  if (!('IntersectionObserver' in window)) {
    fades.forEach(function (el) {
      el.classList.add('visible');
    });
    return;
  }

  var fadeObserver = new IntersectionObserver(
    function (entries) {
      entries.forEach(function (entry) {
        if (entry.isIntersecting) {
          entry.target.classList.add('visible');
          fadeObserver.unobserve(entry.target);
        }
      });
    },
    { threshold: 0.1, rootMargin: '0px 0px -40px 0px' }
  );

  fades.forEach(function (el) {
    fadeObserver.observe(el);
  });
})();
