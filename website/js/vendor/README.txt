three.js 0.187.0 (npm package "three"), MIT licence (LICENSE).
- three.core.min.js, three.module.min.js: build/three.core.js and build/three.module.js,
  minified with terser (licence header kept); the import of ./three.core.js points to
  ./three.core.min.js.
- RoomEnvironment.js: examples/jsm/environments/RoomEnvironment.js, with the import
  from 'three' changed to './three.module.min.js' (no import map needed).
