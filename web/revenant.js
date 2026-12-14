// Revenant Risen: the browser platform.
// The game itself is C++ compiled to WebAssembly (revenant.wasm); this file
// gives it what common/src/rv_plat.h asks for: WebGL drawing, the keyboard
// and mouse, sound out, and storage. GPL-3.0-or-later; see LICENSE.
'use strict';

(function () {
  const DATA = '../common/data/';
  // The published page loads this script as revenant.js?v=<commit>; the same
  // tag goes on everything else it fetches, so a browser never mixes files
  // from two versions out of its cache.
  const VER = (document.currentScript && new URL(document.currentScript.src).search) || '';
  const canvas = document.getElementById('game');
  const status = document.getElementById('status');
  let wasm = null, memory = null, exports = null;
  let u8 = null, f32 = null, i32 = null, u16 = null, i16 = null;
  let renderScale = 1.0;

  function views() {
    if (!u8 || u8.buffer !== memory.buffer) {
      u8 = new Uint8Array(memory.buffer);
      f32 = new Float32Array(memory.buffer);
      i32 = new Int32Array(memory.buffer);
      u16 = new Uint16Array(memory.buffer);
      i16 = new Int16Array(memory.buffer);
    }
  }

  function cstr(ptr) {
    views();
    let end = ptr;
    while (u8[end]) end++;
    let s = '';
    for (let i = ptr; i < end; i += 8192)
      s += String.fromCharCode.apply(null, u8.subarray(i, Math.min(end, i + 8192)));
    return s;
  }

  function toScratch(bytes, extra) {
    const ptr = exports.rv_scratch(bytes.length + (extra || 0));
    views();
    u8.set(bytes, ptr);
    if (extra) u8[ptr + bytes.length] = 0;
    return ptr;
  }

  function fail(msg) {
    status.textContent = msg;
    status.className = 'error';
    status.style.display = 'block';
  }

  // ------------------------------------------------------------------ WebGL
  const gl = canvas.getContext('webgl', { antialias: true, alpha: false, depth: true, preserveDrawingBuffer: false }) ||
             canvas.getContext('experimental-webgl');
  if (!gl) { fail('This browser has no WebGL.'); return; }

  const VS = `
attribute vec3 aPos; attribute vec4 aCol; attribute vec3 aNrm; attribute float aExp;
uniform mat4 uView, uProj, uModel;
uniform vec3 uSky, uGround, uSunDir, uSun;
uniform vec3 uPPos[4], uPCol[4]; uniform float uPRange[4];
uniform vec3 uFog; uniform vec2 uFogRange;
uniform vec4 uTint; uniform float uLit, uFogOn;
varying vec4 vCol;
void main() {
  vec4 wp = uModel * vec4(aPos, 1.0);
  vec3 c = aCol.rgb;
  if (uLit > 0.5) {
    vec3 n = normalize(mat3(uModel[0].xyz, uModel[1].xyz, uModel[2].xyz) * aNrm);
    float e = aExp;
    vec3 L = mix(uGround, uSky, n.y * 0.5 + 0.5) * e + uSun * max(dot(n, uSunDir), 0.0) * e;
    for (int i = 0; i < 4; i++) {
      vec3 d = uPPos[i] - wp.xyz;
      float dl = length(d) + 0.0001;
      float att = max(0.0, 1.0 - dl / uPRange[i]);
      L += uPCol[i] * (max(dot(n, d / dl), 0.0) * 0.8 + 0.2) * att * att;
    }
    c *= L;
  }
  c *= uTint.rgb;
  vec4 vp = uView * wp;
  float f = clamp((-vp.z - uFogRange.x) / (uFogRange.y - uFogRange.x), 0.0, 1.0) * uFogOn;
  vCol = vec4(mix(c, uFog, f), aCol.a * uTint.a);
  gl_Position = uProj * vp;
}`;
  const FS = `
precision mediump float;
varying vec4 vCol;
void main() { gl_FragColor = vCol; }`;

  function shader(type, src) {
    const s = gl.createShader(type);
    gl.shaderSource(s, src);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
    return s;
  }
  const prog = gl.createProgram();
  gl.attachShader(prog, shader(gl.VERTEX_SHADER, VS));
  gl.attachShader(prog, shader(gl.FRAGMENT_SHADER, FS));
  gl.bindAttribLocation(prog, 0, 'aPos');
  gl.linkProgram(prog);
  if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) { fail(gl.getProgramInfoLog(prog)); return; }
  gl.useProgram(prog);
  const A = {};
  ['aPos', 'aCol', 'aNrm', 'aExp'].forEach(n => { A[n] = gl.getAttribLocation(prog, n); });
  const U = {};
  ['uView', 'uProj', 'uModel', 'uSky', 'uGround', 'uSunDir', 'uSun', 'uFog', 'uFogRange', 'uTint', 'uLit', 'uFogOn']
    .forEach(n => { U[n] = gl.getUniformLocation(prog, n); });
  U.uPPos = gl.getUniformLocation(prog, 'uPPos');
  U.uPCol = gl.getUniformLocation(prog, 'uPCol');
  U.uPRange = gl.getUniformLocation(prog, 'uPRange');
  const IDENT = new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);
  const WHITE = new Float32Array([1, 1, 1, 1]);

  const meshes = [null];
  const freeMeshes = [];
  const dynVB = gl.createBuffer(), dynIB = gl.createBuffer();
  let curFlags = -1;
  gl.enable(gl.DEPTH_TEST);
  gl.depthFunc(gl.LEQUAL);
  gl.enable(gl.CULL_FACE);
  gl.cullFace(gl.BACK);
  gl.frontFace(gl.CCW);

  function bindVerts(vb) {
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.enableVertexAttribArray(A.aPos);
    gl.vertexAttribPointer(A.aPos, 3, gl.FLOAT, false, 20, 0);
    gl.enableVertexAttribArray(A.aCol);
    gl.vertexAttribPointer(A.aCol, 4, gl.UNSIGNED_BYTE, true, 20, 12);
    gl.enableVertexAttribArray(A.aNrm);
    gl.vertexAttribPointer(A.aNrm, 3, gl.BYTE, true, 20, 16);
    gl.enableVertexAttribArray(A.aExp);
    gl.vertexAttribPointer(A.aExp, 1, gl.UNSIGNED_BYTE, true, 20, 19);
  }

  // draw flags, as in rv_plat.h
  const UNLIT = 1, BLEND = 2, NODEPTH = 4, TWOSIDED = 8, NOFOG = 16, ADDITIVE = 32, NOCOLOR = 64;
  function setFlags(fl) {
    if (fl === curFlags) return;
    curFlags = fl;
    gl.uniform1f(U.uLit, fl & UNLIT ? 0 : 1);
    gl.uniform1f(U.uFogOn, fl & NOFOG ? 0 : 1);
    if (fl & (BLEND | ADDITIVE)) {
      gl.enable(gl.BLEND);
      if (fl & ADDITIVE) gl.blendFunc(gl.SRC_ALPHA, gl.ONE);
      else gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
      gl.depthMask(false);
    } else {
      gl.disable(gl.BLEND);
      gl.depthMask(true);
    }
    if (fl & NODEPTH) gl.disable(gl.DEPTH_TEST); else gl.enable(gl.DEPTH_TEST);
    if (fl & TWOSIDED) gl.disable(gl.CULL_FACE); else gl.enable(gl.CULL_FACE);
    if (fl & NOCOLOR) gl.colorMask(false, false, false, false); else gl.colorMask(true, true, true, true);
  }
  // the scissor: the viewport's rectangle, or a smaller one while it is on
  let vpRect = [0, 0, 1, 1], scissorOn = false;

  // --------------------------------------------------------------- storage
  const PREFIX = 'revenant.';
  function b64(bytes) {
    let s = '';
    for (let i = 0; i < bytes.length; i += 8192) s += String.fromCharCode.apply(null, bytes.subarray(i, i + 8192));
    return btoa(s);
  }
  function unb64(s) {
    const bin = atob(s), out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }
  const fileInput = document.getElementById('importfile');
  fileInput.addEventListener('change', () => {
    const f = fileInput.files && fileInput.files[0];
    if (!f) return;
    const rd = new FileReader();
    rd.onload = () => {
      const bytes = new Uint8Array(rd.result);
      const p = toScratch(bytes, 1);
      exports.rv_import(p, bytes.length);
    };
    rd.readAsArrayBuffer(f);
    fileInput.value = '';
  });

  // ----------------------------------------------------------------- imports
  const env = {
    plat_log(p) { console.log('[revenant] ' + cstr(p)); },
    plat_fatal(p) { const m = cstr(p); fail('Error: ' + m); throw new Error(m); },
    plat_mesh_create(vp, nv, ip, ni) {
      views();
      const vb = gl.createBuffer(), ib = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, vb);
      gl.bufferData(gl.ARRAY_BUFFER, u8.subarray(vp, vp + nv * 20), gl.STATIC_DRAW);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ib);
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, u8.subarray(ip, ip + ni * 2), gl.STATIC_DRAW);
      const m = { vb, ib, n: ni };
      if (freeMeshes.length) { const id = freeMeshes.pop(); meshes[id] = m; return id; }
      meshes.push(m);
      return meshes.length - 1;
    },
    plat_mesh_free(id) {
      const m = meshes[id];
      if (!m) return;
      gl.deleteBuffer(m.vb);
      gl.deleteBuffer(m.ib);
      meshes[id] = null;
      freeMeshes.push(id);
    },
    plat_frame_begin() { curFlags = -1; gl.frontFace(gl.CCW); scissorOn = false; gl.disable(gl.SCISSOR_TEST); },
    plat_viewport(x, y, w, h) {
      gl.viewport(x, y, w, h);
      vpRect = [x, y, w, h];
      scissorOn = false;
      gl.disable(gl.SCISSOR_TEST);
      gl.scissor(x, y, w, h);
    },
    plat_scissor(x, y, w, h) {
      if (w > 0 && h > 0) { scissorOn = true; gl.enable(gl.SCISSOR_TEST); gl.scissor(x, y, w, h); }
      else { scissorOn = false; gl.disable(gl.SCISSOR_TEST); gl.scissor(vpRect[0], vpRect[1], vpRect[2], vpRect[3]); }
    },
    plat_winding(cw) { gl.frontFace(cw ? gl.CW : gl.CCW); },
    plat_clear(r, g, b, c, d) {
      let bits = 0;
      if (c) { gl.clearColor(r, g, b, 1); gl.colorMask(true, true, true, true); curFlags = -1; bits |= gl.COLOR_BUFFER_BIT; }
      if (d) { gl.depthMask(true); curFlags = -1; bits |= gl.DEPTH_BUFFER_BIT; }
      gl.enable(gl.SCISSOR_TEST);
      gl.clear(bits);
      if (!scissorOn) gl.disable(gl.SCISSOR_TEST);
    },
    plat_camera(vp, pp) {
      views();
      gl.uniformMatrix4fv(U.uView, false, f32.subarray(vp >> 2, (vp >> 2) + 16));
      gl.uniformMatrix4fv(U.uProj, false, f32.subarray(pp >> 2, (pp >> 2) + 16));
    },
    plat_lights(p) {
      views();
      const b = p >> 2;
      gl.uniform3fv(U.uSky, f32.subarray(b, b + 3));
      gl.uniform3fv(U.uGround, f32.subarray(b + 3, b + 6));
      gl.uniform3fv(U.uSunDir, f32.subarray(b + 6, b + 9));
      gl.uniform3fv(U.uSun, f32.subarray(b + 9, b + 12));
      const np = i32[b + 12];
      const pos = new Float32Array(12), colr = new Float32Array(12), range = new Float32Array([1, 1, 1, 1]);
      for (let i = 0; i < Math.min(np, 4); i++) {
        for (let k = 0; k < 3; k++) { pos[i * 3 + k] = f32[b + 13 + i * 3 + k]; colr[i * 3 + k] = f32[b + 25 + i * 3 + k]; }
        range[i] = Math.max(0.01, f32[b + 37 + i]);
      }
      gl.uniform3fv(U.uPPos, pos);
      gl.uniform3fv(U.uPCol, colr);
      gl.uniform1fv(U.uPRange, range);
      gl.uniform3fv(U.uFog, f32.subarray(b + 41, b + 44));
      gl.uniform2f(U.uFogRange, f32[b + 44], Math.max(f32[b + 45], f32[b + 44] + 1));
    },
    plat_draw(id, mp, flags, tp) {
      const m = meshes[id];
      if (!m) return;
      views();
      setFlags(flags);
      gl.uniformMatrix4fv(U.uModel, false, mp ? f32.subarray(mp >> 2, (mp >> 2) + 16) : IDENT);
      gl.uniform4fv(U.uTint, tp ? f32.subarray(tp >> 2, (tp >> 2) + 4) : WHITE);
      bindVerts(m.vb);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, m.ib);
      gl.drawElements(gl.TRIANGLES, m.n, gl.UNSIGNED_SHORT, 0);
    },
    plat_draw_dyn(vp, nv, ip, ni, flags) {
      if (!ni) return;
      views();
      setFlags(flags);
      gl.uniformMatrix4fv(U.uModel, false, IDENT);
      gl.uniform4fv(U.uTint, WHITE);
      gl.bindBuffer(gl.ARRAY_BUFFER, dynVB);
      gl.bufferData(gl.ARRAY_BUFFER, u8.subarray(vp, vp + nv * 20), gl.STREAM_DRAW);
      bindVerts(dynVB);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, dynIB);
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, u8.subarray(ip, ip + ni * 2), gl.STREAM_DRAW);
      gl.drawElements(gl.TRIANGLES, ni, gl.UNSIGNED_SHORT, 0);
    },
    plat_frame_end() {},
    plat_store_write(kp, dp, len) {
      views();
      try { localStorage.setItem(PREFIX + cstr(kp), b64(u8.slice(dp, dp + len))); return 1; } catch (e) { return 0; }
    },
    plat_store_read(kp, bp, cap) {
      let s = null;
      try { s = localStorage.getItem(PREFIX + cstr(kp)); } catch (e) { return -1; }
      if (s === null) return -1;
      const bytes = unb64(s);
      if (bytes.length > cap) return -1;
      views();
      u8.set(bytes, bp);
      return bytes.length;
    },
    plat_store_delete(kp) { try { localStorage.removeItem(PREFIX + cstr(kp)); } catch (e) { /* none */ } },
    plat_store_clear() {
      try {
        const ks = [];
        for (let i = 0; i < localStorage.length; ++i) {
          const k = localStorage.key(i);
          if (k && k.startsWith(PREFIX)) ks.push(k);
        }
        ks.forEach(k => localStorage.removeItem(k));
      } catch (e) { /* storage refused */ }
    },
    plat_export(np, dp, len) {
      views();
      const blob = new Blob([u8.slice(dp, dp + len)], { type: 'application/octet-stream' });
      const a = document.createElement('a');
      a.href = URL.createObjectURL(blob);
      a.download = cstr(np);
      document.body.appendChild(a);
      a.click();
      setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
    },
    plat_import() { fileInput.click(); },
    plat_entropy() { return ((Math.random() * 4294967296) ^ Date.now()) >>> 0; },
    plat_open_url(p) { window.open(cstr(p), '_blank', 'noopener'); },
    plat_quit() {},
    plat_render_scale(s) { renderScale = Math.max(0.25, Math.min(2, s)); },
  };

  // ------------------------------------------------------------------ input
  const KEYS = {
    Backspace: 8, Tab: 9, Enter: 13, NumpadEnter: 13, Escape: 27, Space: 32,
    ArrowLeft: 200, ArrowRight: 201, ArrowUp: 202, ArrowDown: 203,
    ShiftLeft: 204, ShiftRight: 204, ControlLeft: 205, ControlRight: 205, AltLeft: 206, AltRight: 206,
    Delete: 207, Home: 208, End: 209, PageUp: 210, PageDown: 211,
    Minus: 45, Equal: 61, BracketLeft: 91, BracketRight: 93, Semicolon: 59, Quote: 39,
    Comma: 44, Period: 46, Slash: 47, Backslash: 92, Backquote: 96,
  };
  for (let i = 1; i <= 12; i++) KEYS['F' + i] = 211 + i;
  function keyCode(e) {
    const c = e.code || '';
    if (c.startsWith('Key')) return c.charCodeAt(3);
    if (c.startsWith('Digit')) return c.charCodeAt(5);
    if (c.startsWith('Numpad') && c.length === 7) return c.charCodeAt(6);
    return KEYS[c] || 0;
  }
  // Browsers let a page make sound only after a click or a key press (some
  // allow it at once). Audio is started as soon as the game is running, and
  // resumed by the first click or key anywhere; until then a hint says so.
  let audioCtx = null, started = false;
  const soundHint = document.getElementById('soundhint');
  function audioState() {
    const on = audioCtx && audioCtx.state === 'running';
    if (soundHint) soundHint.style.display = started && !on ? 'block' : 'none';
  }
  function wantAudio() {
    if (!started) return;
    if (audioCtx) {
      if (audioCtx.state === 'suspended') audioCtx.resume().then(audioState, audioState);
      return;
    }
    const AC = window.AudioContext || window.webkitAudioContext;
    if (!AC) return;
    try { audioCtx = new AC({ sampleRate: 22050 }); } catch (e) { audioCtx = new AC(); }
    const node = audioCtx.createScriptProcessor(1024, 0, 2);
    let buf = 0;
    node.onaudioprocess = (ev) => {
      const L = ev.outputBuffer.getChannelData(0), R = ev.outputBuffer.getChannelData(1), n = L.length;
      if (!buf) buf = exports.rv_audio_buffer(n);
      exports.rv_audio(buf, n, audioCtx.sampleRate | 0);
      views();
      const b = buf >> 1;
      for (let i = 0; i < n; i++) { L[i] = i16[b + i * 2] / 32768; R[i] = i16[b + i * 2 + 1] / 32768; }
    };
    node.connect(audioCtx.destination);
    audioCtx.onstatechange = audioState;
    if (audioCtx.state === 'suspended') audioCtx.resume().then(audioState, audioState);
    audioState();
  }
  for (const ev of ['pointerdown', 'keydown', 'touchend'])
    window.addEventListener(ev, wantAudio, { capture: true });
  function scale() { return (window.devicePixelRatio || 1) * renderScale; }
  window.addEventListener('keydown', (e) => {
    if (!exports) return;
    const k = keyCode(e);
    if (k) exports.rv_key(k, 1);
    if (e.key && e.key.length === 1 && !e.ctrlKey && !e.metaKey) exports.rv_char(e.key.charCodeAt(0));
    if (k === 9 || k === 8 || k === 32 || (k >= 200 && k <= 203) || k === 39 || k === 47 || (k >= 212 && k <= 223)) e.preventDefault();
  });
  window.addEventListener('keyup', (e) => { if (exports) { const k = keyCode(e); if (k) exports.rv_key(k, 0); } });
  canvas.addEventListener('mousemove', (e) => {
    if (!exports) return;
    const r = canvas.getBoundingClientRect(), s = canvas.width / r.width;
    exports.rv_mouse((e.clientX - r.left) * s, (e.clientY - r.top) * s);
  });
  canvas.addEventListener('mousedown', (e) => {
    if (!exports) return;
    const b = e.button === 0 ? 0 : e.button === 2 ? 1 : 2;
    exports.rv_button(b, 1);
    e.preventDefault();
  });
  window.addEventListener('mouseup', (e) => {
    if (!exports) return;
    const b = e.button === 0 ? 0 : e.button === 2 ? 1 : 2;
    exports.rv_button(b, 0);
  });
  canvas.addEventListener('wheel', (e) => {
    if (!exports) return;
    exports.rv_wheel(e.deltaMode === 1 ? e.deltaY * 33 : e.deltaY);
    e.preventDefault();
  }, { passive: false });
  canvas.addEventListener('contextmenu', (e) => e.preventDefault());
  // touch: one finger is the left button, two fingers drag the right
  let touchCount = 0;
  function touchPos(t) {
    const r = canvas.getBoundingClientRect(), s = canvas.width / r.width;
    return [(t.clientX - r.left) * s, (t.clientY - r.top) * s];
  }
  canvas.addEventListener('touchstart', (e) => {
    if (!exports) return;
    const p = touchPos(e.touches[0]);
    exports.rv_mouse(p[0], p[1]);
    touchCount = e.touches.length;
    exports.rv_button(touchCount > 1 ? 1 : 0, 1);
    e.preventDefault();
  }, { passive: false });
  canvas.addEventListener('touchmove', (e) => {
    if (!exports) return;
    const p = touchPos(e.touches[0]);
    exports.rv_mouse(p[0], p[1]);
    e.preventDefault();
  }, { passive: false });
  canvas.addEventListener('touchend', (e) => {
    if (!exports) return;
    exports.rv_button(touchCount > 1 ? 1 : 0, 0);
    touchCount = e.touches.length;
    e.preventDefault();
  }, { passive: false });
  document.addEventListener('visibilitychange', () => { if (exports) exports.rv_focus(document.hidden ? 0 : 1); });
  window.addEventListener('blur', () => { if (exports) exports.rv_focus(0); });
  window.addEventListener('focus', () => { if (exports) exports.rv_focus(1); });
  window.addEventListener('beforeunload', () => { if (exports) exports.rv_focus(0); });

  // ------------------------------------------------------------------ start
  async function load() {
    status.textContent = 'Loading...';
    const enc = new TextEncoder();
    const resp = await fetch('revenant.wasm' + VER);
    if (!resp.ok) throw new Error('revenant.wasm: ' + resp.status);
    const bytes = await resp.arrayBuffer();
    const inst = await WebAssembly.instantiate(bytes, { env });
    wasm = inst.instance;
    exports = wasm.exports;
    memory = exports.memory;
    /* for testing from the console: revenant.visit(n) puts the player in a building */
    window.revenant = {
      visit: (n) => exports.rv_dev_visit ? exports.rv_dev_visit(n | 0) : -1,
      thing: (k) => exports.rv_dev_thing ? exports.rv_dev_thing(k | 0) : -1,
      examine: (k) => exports.rv_dev_examine ? exports.rv_dev_examine(k | 0) : -1,
      bkind: (b) => exports.rv_dev_bkind ? exports.rv_dev_bkind(b | 0) : -1,
      stairs: (k) => exports.rv_dev_stairs ? exports.rv_dev_stairs(k | 0) : -1,
      give: (n) => exports.rv_dev_give ? exports.rv_dev_give(n | 0) : 0,
      near: (k, i) => exports.rv_dev_near ? exports.rv_dev_near(k | 0, (i || 0) | 0) : 0,
      ghost: (f) => exports.rv_dev_ghost ? exports.rv_dev_ghost(f | 0) : 0,
      seed: (n) => exports.rv_dev_seed ? exports.rv_dev_seed(n | 0) : 0,
      die: () => exports.rv_dev_die ? exports.rv_dev_die() : 0,
      love: (n, lv) => exports.rv_dev_love ? exports.rv_dev_love(n | 0, lv | 0) : 0,
      arrive: (m) => exports.rv_dev_arrive ? exports.rv_dev_arrive(m | 0) : -1,
      hour: (h) => exports.rv_dev_hour ? exports.rv_dev_hour(h | 0) : 0,
      look: (w) => exports.rv_dev_look ? exports.rv_dev_look(w | 0) : 0,
    };
    if (exports.__wasm_call_ctors) exports.__wasm_call_ctors();
    exports.rv_boot();
    const man = await fetch(DATA + 'manifest.txt' + VER);
    if (!man.ok) throw new Error('manifest.txt: ' + man.status);
    const names = (await man.text()).split('\n').map(s => s.trim()).filter(s => s && s[0] !== '#');
    const files = await Promise.all(names.map(async (n) => {
      const r = await fetch(DATA + n + VER);
      return r.ok ? [n, new Uint8Array(await r.arrayBuffer())] : null;
    }));
    for (const f of files) {
      if (!f) continue;
      const nameBytes = enc.encode(f[0]);
      const np = exports.rv_scratch(nameBytes.length + f[1].length + 2);
      views();
      u8.set(nameBytes, np);
      u8[np + nameBytes.length] = 0;
      const tp = np + nameBytes.length + 1;
      u8.set(f[1], tp);
      u8[tp + f[1].length] = 0;
      exports.rv_data_file(np, tp, f[1].length);
    }
    resize();
    exports.rv_start(canvas.width, canvas.height);
    status.style.display = 'none';
    exports.rv_focus(1);
    started = true;
    wantAudio();
    let last = performance.now();
    function frame(now) {
      resize();
      let dt = (now - last) / 1000;
      last = now;
      if (dt > 0.25) dt = 0.25;
      if (dt < 0) dt = 0;
      exports.rv_frame(dt, canvas.width, canvas.height);
      requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
  }

  function resize() {
    const s = scale();
    const w = Math.max(1, Math.round(canvas.clientWidth * s)), h = Math.max(1, Math.round(canvas.clientHeight * s));
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
  }

  load().catch((e) => { console.error(e); fail('Could not start: ' + e.message); });
})();
