// Künstlicher Horizont mit 3D-Modell, übernommen aus model/ui/horizont_vorlage.html.
// Der Horizont bleibt waagerecht, das Modell neigt sich. Ohne WebGL bleibt der 2D-Horizont.
const Horizon = (() => {
  const glCanvas = document.getElementById('gl'), hudCanvas = document.getElementById('hud'), ctx = hudCanvas.getContext('2d');
  const css = getComputedStyle(document.documentElement), color = n => css.getPropertyValue('--color-' + n).trim();
  const C = { line: color('line'), hud: color('hud'), dim: color('text-muted'), active: color('active') };
  const LEGS = ['LF', 'RF', 'LR', 'RR'], SIGN = { LF: -1, RR: -1, RF: 1, LR: 1 };
  let model = null, modelBytes = null;

  const mul = (a, b) => { const o = new Float32Array(16); for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + j] * b[i * 4 + k]; o[i * 4 + j] = s; } return o; };
  const trs = (t = [0, 0, 0], q = [0, 0, 0, 1]) => { const [x, y, z, w] = q; return new Float32Array([1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0, 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0, 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, t[0], t[1], t[2], 1]); };
  const rot = (axis, deg) => { const s = Math.sin(deg * Math.PI / 360), c = Math.cos(deg * Math.PI / 360); return trs([0, 0, 0], [axis[0] * s, axis[1] * s, axis[2] * s, c]); };

  function build(raw) {
    const gl = glCanvas.getContext('webgl', { alpha: true, antialias: true, premultipliedAlpha: false });
    if (!gl || !gl.getExtension('OES_standard_derivatives')) return null;
    const jsonLength = new DataView(raw).getUint32(12, true);
    const G = JSON.parse(new TextDecoder().decode(new Uint8Array(raw, 20, jsonLength))), start = 28 + jsonLength;
    const shader = (type, src) => { const o = gl.createShader(type); gl.shaderSource(o, src); gl.compileShader(o); return o; };
    const program = gl.createProgram();
    gl.attachShader(program, shader(gl.VERTEX_SHADER, 'attribute vec3 p;uniform mat4 m,v;varying vec3 w;void main(){vec4 q=m*vec4(p,1.);w=q.xyz;gl_Position=v*q;}'));
    gl.attachShader(program, shader(gl.FRAGMENT_SHADER, '#extension GL_OES_standard_derivatives:enable\nprecision mediump float;varying vec3 w;uniform vec4 c;uniform float f;void main(){float l=1.;if(f>.5){vec3 n=normalize(cross(dFdx(w),dFdy(w)));l=.45+.75*abs(n.z)+.25*abs(n.x);}gl_FragColor=vec4(c.rgb*l,c.a);}'));
    gl.bindAttribLocation(program, 0, 'p'); gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) return null;
    gl.useProgram(program); gl.enableVertexAttribArray(0);
    const u = n => gl.getUniformLocation(program, n);
    const buffers = G.bufferViews.map(b => { const o = gl.createBuffer(); gl.bindBuffer(b.target, o); gl.bufferData(b.target, new Uint8Array(raw, start + (b.byteOffset || 0), b.byteLength), gl.STATIC_DRAW); return o; });
    return { gl, G, buffers, um: u('m'), uv: u('v'), uc: u('c'), uf: u('f') };
  }

  function fit(canvas) {
    const r = Math.min(devicePixelRatio || 1, 2), w = Math.round(canvas.clientWidth * r), h = Math.round(canvas.clientHeight * r);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    return [w, h, r];
  }

  function drawModel(angles, roll, pitch) {
    const { gl, G, buffers, um, uv, uc, uf } = model, [W, H] = fit(glCanvas);
    gl.viewport(0, 0, W, H); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT);
    gl.enable(gl.BLEND); gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    const e = 20 * Math.PI / 180, size = Math.min(W, H * 1.3), kx = 7.6 * size / W, ky = 7.6 * size / H, c = Math.cos(e), s = Math.sin(e);
    gl.uniformMatrix4fv(uv, false, new Float32Array([0, s * ky, c * .5, 0, -kx, 0, 0, 0, 0, c * ky, -s * .5, 0, 0, -.05, 0, 1]));
    const joint = name => {
      const m = /^(hip|lift|foot|link)_(..)$/.exec(name || ''); if (!m) return null;
      const i = LEGS.indexOf(m[2]) * 2;
      return m[1] === 'hip' ? rot([0, 0, 1], SIGN[m[2]] * angles[i]) : rot([0, 1, 0], m[1] === 'foot' ? -angles[i + 1] : angles[i + 1]);
    };
    const list = [];
    (function walk(i, parent) {
      const n = G.nodes[i], j = joint(n.name); let M = mul(parent, trs(n.translation, i ? n.rotation : undefined)); if (j) M = mul(M, j);
      if (n.mesh != null) for (const p of G.meshes[n.mesh].primitives) list.push([p, M]);
      (n.children || []).forEach(k => walk(k, M));
    })(0, mul(rot([1, 0, 0], roll), rot([0, 1, 0], -pitch)));
    for (const line of [false, true]) for (const [p, M] of list) {
      if ((p.mode === 1) !== line) continue;
      const a = G.accessors[p.attributes.POSITION], x = G.accessors[p.indices];
      gl.bindBuffer(gl.ARRAY_BUFFER, buffers[a.bufferView]); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0);
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[x.bufferView]);
      gl.uniformMatrix4fv(um, false, M);
      const q = [...G.materials[p.material].pbrMetallicRoughness.baseColorFactor]; if (line) q[3] = .33;
      gl.uniform4fv(uc, q); gl.uniform1f(uf, line ? 0 : 1);
      gl.drawElements(line ? gl.LINES : gl.TRIANGLES, x.count, gl.UNSIGNED_SHORT, 0);
    }
  }

  // Der Boden zieht unter BOB vorbei, so schnell wie sein Fahrbefehl. Ein Kästchen ist im Bild rund 27 mm groß,
  // das Tempo kommt aus der Simulation (rund 89 mm/s und 49 Grad/s bei vollem Ausschlag).
  const BOB_Z = 3, FORWARD_CELLS_S = 3.3, TURN_RAD_S = .85, floor = { angle: 0, u: 0, v: 0 };
  const still = matchMedia('(prefers-reduced-motion: reduce)');
  function moveFloor(forward, turnLeft, seconds) {
    if (still.matches) return;
    floor.angle = (floor.angle - turnLeft * TURN_RAD_S * seconds) % (2 * Math.PI);
    const d = forward * FORWARD_CELLS_S * seconds;
    floor.u = (floor.u + d * Math.sin(floor.angle)) % 1; floor.v = (floor.v + d * Math.cos(floor.angle)) % 1;
  }

  // Offener Horizont hinter dem Modell: Boden mit Fluchtlinien, zu den Rändern hin ausgeblendet.
  function drawGround(X, W, H, r, horizonY) {
    const fade = X.createLinearGradient(0, horizonY, 0, horizonY + H * .6);
    fade.addColorStop(0, 'rgba(115,255,217,.08)'); fade.addColorStop(1, 'rgba(115,255,217,.5)');
    X.fillStyle = 'rgba(115,255,217,.05)'; X.fillRect(-W / 2, horizonY, W, 2 * H);
    X.strokeStyle = fade; X.lineWidth = r; X.beginPath();
    const s = Math.sin(floor.angle), c = Math.cos(floor.angle), near = .5;
    const line = (u0, v0, u1, v1) => {   // Kästchen -> Bild, vor der Kamera abgeschnitten
      let x0 = u0 * c - v0 * s, z0 = BOB_Z + u0 * s + v0 * c, x1 = u1 * c - v1 * s, z1 = BOB_Z + u1 * s + v1 * c;
      if (z0 < near && z1 < near) return;
      if (z0 < near) { x0 += (x1 - x0) * (near - z0) / (z1 - z0); z0 = near; } else if (z1 < near) { x1 += (x0 - x1) * (near - z1) / (z0 - z1); z1 = near; }
      X.moveTo(W * .38 * x0 / z0, horizonY + H * .67 / z0); X.lineTo(W * .38 * x1 / z1, horizonY + H * .67 / z1);
    };
    for (let i = -14; i <= 14; i++) { line(i - floor.u, -14, i - floor.u, 14); line(-14, i - floor.v, 14, i - floor.v); }
    X.stroke();
    X.strokeStyle = C.hud; X.lineWidth = 1.5 * r; X.beginPath(); X.moveTo(-W / 2, horizonY); X.lineTo(W / 2, horizonY); X.stroke();
    X.save(); X.scale(W / 2, H / 2); X.globalCompositeOperation = 'destination-in';
    const edge = X.createRadialGradient(0, 0, .45, 0, 0, 1); edge.addColorStop(0, '#000'); edge.addColorStop(1, 'transparent');
    X.fillStyle = edge; X.fillRect(-1, -1, 2, 2); X.restore();
  }

  function drawHud(roll, pitch, valid) {
    const [W, H, r] = fit(hudCanvas), size = Math.min(W, H), X = ctx;
    X.setTransform(1, 0, 0, 1, 0, 0); X.clearRect(0, 0, W, H); X.translate(W / 2, H / 2);
    X.font = `${14 * r}px "BOB Mono",monospace`;
    const perDeg = size * .0177, horizonY = Math.max(-40, Math.min(40, pitch)) * perDeg;
    drawGround(X, W, H, r, horizonY);

    // Nickskala am Rand in 10-Grad-Schritten, der genaue Wert steht unten. Oben und unten bleibt Platz für Bogen und Zahlen.
    X.strokeStyle = C.dim; X.lineWidth = 1.5 * r;
    for (const p of [-20, -10, 10, 20]) {
      const y = horizonY - p * perDeg, x = W / 2 - 4 * r, l = (p % 20 ? 7 : 12) * r; if (Math.abs(y) > H / 2 - 30 * r) continue;
      X.setLineDash(p < 0 ? [3 * r, 2 * r] : []);
      X.beginPath(); X.moveTo(-x, y); X.lineTo(-x + l, y); X.moveTo(x, y); X.lineTo(x - l, y); X.stroke();
    }
    X.setLineDash([]);

    // Rollskala: nur ein flacher Bogen am oberen Rand.
    const R = size * .62, top = R - H / 2 + 8 * r, rad = d => (d - 90) * Math.PI / 180;
    X.save(); X.translate(0, top); X.beginPath(); X.strokeStyle = C.dim;
    for (let a = -30; a <= 30; a += 5) { const t = rad(a), l = (a % 10 ? 5 : 10) * r; X.moveTo(Math.cos(t) * R, Math.sin(t) * R); X.lineTo(Math.cos(t) * (R - l), Math.sin(t) * (R - l)); }
    X.stroke(); X.rotate(rad(Math.max(-33, Math.min(33, -roll)))); X.fillStyle = C.hud;
    X.beginPath(); X.moveTo(R - 13 * r, 0); X.lineTo(R - 24 * r, -6 * r); X.lineTo(R - 24 * r, 6 * r); X.fill(); X.restore();

    const f = v => valid ? (v <= -.05 ? '-' : '+') + Math.abs(v).toFixed(1).padStart(4, '0') : '--.-';
    X.fillStyle = C.hud; X.textBaseline = 'bottom'; X.textAlign = 'left';
    X.fillText('ROLL ' + f(roll), -W / 2 + 4 * r, H / 2 - 2 * r); X.textAlign = 'right'; X.fillText('NICK ' + f(pitch), W / 2 - 4 * r, H / 2 - 2 * r);
  }

  const tryBuild = () => { try { model = build(modelBytes); } catch (e) { model = null; } glCanvas.hidden = !model; };
  glCanvas.addEventListener('webglcontextlost', e => { e.preventDefault(); model = null; glCanvas.hidden = true; });
  glCanvas.addEventListener('webglcontextrestored', tryBuild);
  (async function load(attempt) {
    try { const r = await fetch('/bob_hud.glb'); if (!r.ok) throw 0; modelBytes = await r.arrayBuffer(); tryBuild(); }
    catch (e) { if (attempt < 8) setTimeout(load, 1500, attempt + 1); }
  })(0);

  return {
    draw(angles, roll, pitch, valid) { if (model) drawModel(angles, roll, pitch); drawHud(roll, pitch, valid); },
    moveFloor, floor,
    hasModel: () => !!model,
  };
})();
