// 3D-Bühne: zeigt Aufzeichnungen aus der Simulation, mehrere BOBs nebeneinander. Liest dasselbe Modell wie die Handy-Seite.
// Ein Bild: [x, y, z, qw, qx, qy, qz, acht Winkel, Bodenkontakt-Bits], Meter, x vorn, z oben.
const Scene = (() => {
  const canvas = document.getElementById('stage');
  const LEGS = ['LF', 'RF', 'LR', 'RR'], SIGN = { LF: -1, RR: -1, RF: 1, LR: 1 };
  const cam = { yaw: 2.45, pitch: 0.4, dist: 0.62, target: [0, 0, 0.03] };
  let gl, G, buffers, U, floor, dynamic, failed = '';

  const mul = (a, b) => { const o = new Float32Array(16); for (let i = 0; i < 4; i++) for (let j = 0; j < 4; j++) { let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + j] * b[i * 4 + k]; o[i * 4 + j] = s; } return o; };
  const trs = (t = [0, 0, 0], q = [0, 0, 0, 1]) => { const [x, y, z, w] = q; return new Float32Array([1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0, 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0, 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0, t[0], t[1], t[2], 1]); };
  const rot = (axis, deg) => { const s = Math.sin(deg * Math.PI / 360), c = Math.cos(deg * Math.PI / 360); return trs([0, 0, 0], [axis[0] * s, axis[1] * s, axis[2] * s, c]); };

  async function load() {
    gl = canvas.getContext('webgl', { antialias: true, alpha: false });
    if (!gl || !gl.getExtension('OES_standard_derivatives')) { failed = 'Dieser Browser kann kein WebGL, die 3D-Ansicht fehlt.'; return; }
    const raw = await (await fetch('/bob_hud.glb')).arrayBuffer(), jsonLength = new DataView(raw).getUint32(12, true);
    G = JSON.parse(new TextDecoder().decode(new Uint8Array(raw, 20, jsonLength)));
    const start = 28 + jsonLength, program = gl.createProgram();
    for (const [type, src] of [[gl.VERTEX_SHADER, 'attribute vec3 p;uniform mat4 m,v;varying vec3 w;void main(){vec4 q=m*vec4(p,1.);w=q.xyz;gl_Position=v*q;}'],
      [gl.FRAGMENT_SHADER, `#extension GL_OES_standard_derivatives:enable
precision highp float;varying vec3 w;uniform vec4 c;uniform float f;uniform vec3 e;
void main(){if(f>1.5){vec2 g=w.xy*20.,d=abs(fract(g-.5)-.5)/fwidth(g);float l=1.-min(min(d.x,d.y),1.);vec2 G=w.xy*4.,D=abs(fract(G-.5)-.5)/fwidth(G);float L=1.-min(min(D.x,D.y),1.);
float far=smoothstep(1.6,.3,distance(w,e)-.3);gl_FragColor=vec4(mix(vec3(.024,.039,.043),vec3(.13,.27,.26),max(l*.45,L)*far),1.);return;}
float s=1.;if(f>.5){vec3 n=normalize(cross(dFdx(w),dFdy(w)));if(dot(n,e-w)<0.)n=-n;s=.42+.5*max(0.,dot(n,normalize(vec3(.35,-.3,.9))))+.22*max(0.,dot(n,normalize(e-w)));}gl_FragColor=vec4(c.rgb*s,c.a);}`]]) {
      const o = gl.createShader(type); gl.shaderSource(o, src); gl.compileShader(o); gl.attachShader(program, o);
      if (!gl.getShaderParameter(o, gl.COMPILE_STATUS)) { failed = gl.getShaderInfoLog(o); return; }
    }
    gl.bindAttribLocation(program, 0, 'p'); gl.linkProgram(program); gl.useProgram(program); gl.enableVertexAttribArray(0);
    U = Object.fromEntries(['m', 'v', 'c', 'f', 'e'].map(n => [n, gl.getUniformLocation(program, n)]));
    buffers = G.bufferViews.map(b => { const o = gl.createBuffer(); gl.bindBuffer(b.target, o); gl.bufferData(b.target, new Uint8Array(raw, start + (b.byteOffset || 0), b.byteLength), gl.STATIC_DRAW); return o; });
    floor = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, floor);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-9, -9, 0, 9, -9, 0, -9, 9, 0, 9, 9, 0]), gl.STATIC_DRAW);
    dynamic = gl.createBuffer();
  }

  function joints(frame) {
    return name => {
      const m = /^(hip|lift|foot|link)_(..)$/.exec(name || ''); if (!m) return null;
      const i = 7 + LEGS.indexOf(m[2]) * 2;
      return m[1] === 'hip' ? rot([0, 0, 1], SIGN[m[2]] * frame[i]) : rot([0, 1, 0], m[1] === 'foot' ? -frame[i + 1] : frame[i + 1]);
    };
  }

  function pose(frame, offset) {
    const list = [], joint = joints(frame);
    (function walk(i, parent) {
      const n = G.nodes[i], j = joint(n.name); let M = i ? mul(parent, trs(n.translation, n.rotation)) : parent; if (j) M = mul(M, j);
      if (n.mesh != null) for (const p of G.meshes[n.mesh].primitives) list.push([p, M]);
      (n.children || []).forEach(k => walk(k, M));
    })(0, trs([frame[0], frame[1] + offset, frame[2]], [frame[4], frame[5], frame[6], frame[3]]));
    return list;
  }

  // Sohlenmitte in Weltkoordinaten, Maße wie in model/kinematics.json
  function toes(frame, offset) {
    const B = trs([frame[0], frame[1] + offset, frame[2]], [frame[4], frame[5], frame[6], frame[3]]), rad = Math.PI / 180;
    return LEGS.map((k, i) => {
      const front = k[1] === 'F' ? 1 : -1, left = k[0] === 'L' ? 1 : -1, h = frame[7 + 2 * i] * rad, a = frame[8 + 2 * i] * rad, r = 24 + 48 * Math.cos(a) + 6.46;
      const x = front * (31 + r * Math.sin(h) + 6.4 * Math.cos(h)) / 1000, y = left * (31 + r * Math.cos(h) - 6.4 * Math.sin(h)) / 1000, z = (8.8 - 48 * Math.sin(a) - 17) / 1000;
      return [0, 1, 2].map(n => B[n] * x + B[4 + n] * y + B[8 + n] * z + B[12 + n]);
    });
  }

  function lines(points, color, mode) {
    gl.bindBuffer(gl.ARRAY_BUFFER, dynamic); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(points), gl.DYNAMIC_DRAW);
    gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0); gl.uniformMatrix4fv(U.m, false, trs()); gl.uniform4fv(U.c, color); gl.uniform1f(U.f, 0);
    gl.drawArrays(mode, 0, points.length / 3);
  }

  // actors: [{frame, offset, tint:[r,g,b], trail:[bilder]}]. Rückgabe: Bildpunkt über jedem Roboter, für die Schilder
  function draw(actors) {
    if (!G || failed) return [];
    const r = Math.min(devicePixelRatio || 1, 2), W = Math.round(canvas.clientWidth * r), H = Math.round(canvas.clientHeight * r);
    if (!W || !H) return [];
    if (canvas.width !== W || canvas.height !== H) { canvas.width = W; canvas.height = H; }
    const { yaw, pitch, dist, target: t } = cam, cp = Math.cos(pitch), back = [Math.cos(yaw) * -cp, Math.sin(yaw) * -cp, Math.sin(pitch)];
    const zoom = dist * Math.max(1, 1.25 * H / W), eye = t.map((v, i) => v + back[i] * zoom), right = [Math.sin(yaw), -Math.cos(yaw), 0];
    const up = [back[1] * right[2] - back[2] * right[1], back[2] * right[0] - back[0] * right[2], back[0] * right[1] - back[1] * right[0]];
    const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2], n = .02, f = 12, q = 2.6;
    const view = new Float32Array([right[0], up[0], back[0], 0, right[1], up[1], back[1], 0, right[2], up[2], back[2], 0, -dot(right, eye), -dot(up, eye), -dot(back, eye), 1]);
    gl.viewport(0, 0, W, H); gl.clearColor(.024, .039, .043, 1); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.DEPTH_TEST); gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.uniformMatrix4fv(U.v, false, mul(new Float32Array([q * H / W, 0, 0, 0, 0, q, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0]), view)); gl.uniform3fv(U.e, eye);
    gl.bindBuffer(gl.ARRAY_BUFFER, floor); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0);
    gl.uniformMatrix4fv(U.m, false, trs([Math.round(t[0] * 4) / 4, Math.round(t[1] * 4) / 4, 0])); gl.uniform1f(U.f, 2); gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    for (const a of actors) {
      // Fußspuren: nur, wo der Fuß wirklich am Boden ist. Kurze Striche heißen: er rutscht kaum.
      const marks = []; let old = null;
      for (const fr of a.trail || []) {
        const now = toes(fr, a.offset);
        if (old) for (let i = 0; i < 4; i++) if (fr[15] & 1 << i && old.bits & 1 << i) for (const p of [old.at[i], now[i]]) marks.push(p[0], p[1], .0008);
        old = { at: now, bits: fr[15] };
      }
      if (marks.length) lines(marks, [...a.tint, .85], gl.LINES);
      const shadow = []; const [x, y] = [a.frame[0], a.frame[1] + a.offset];
      for (let i = 0; i < 24; i++) for (const w of [null, i, i + 1]) shadow.push(x + (w == null ? 0 : .075 * Math.cos(w * Math.PI / 12)), y + (w == null ? 0 : .075 * Math.sin(w * Math.PI / 12)), .0004);
      lines(shadow, [0, 0, 0, .35], gl.TRIANGLES);
      const parts = pose(a.frame, a.offset);
      for (const line of [false, true]) for (const [p, M] of parts) {
        if ((p.mode === 1) !== line) continue;
        const acc = G.accessors[p.attributes.POSITION], ix = G.accessors[p.indices], material = G.materials[p.material];
        gl.bindBuffer(gl.ARRAY_BUFFER, buffers[acc.bufferView]); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[ix.bufferView]); gl.uniformMatrix4fv(U.m, false, M);
        gl.uniform4fv(U.c, line ? [...a.tint, .3] : [...material.pbrMetallicRoughness.baseColorFactor.slice(0, 3), 1]); gl.uniform1f(U.f, line ? 0 : 1);
        gl.drawElements(line ? gl.LINES : gl.TRIANGLES, ix.count, gl.UNSIGNED_SHORT, 0);
      }
    }
    return actors.map(a => {
      const d = [a.frame[0] - eye[0], a.frame[1] + a.offset - eye[1], a.frame[2] + .06 - eye[2]], depth = -dot(d, back);
      return [canvas.clientWidth / 2 * (1 + q * H / W * dot(d, right) / depth), canvas.clientHeight / 2 * (1 - q * dot(d, up) / depth)];
    });
  }

  const held = new Map(); let pinch = 0;
  canvas.addEventListener('pointerdown', e => { canvas.setPointerCapture(e.pointerId); held.set(e.pointerId, [e.clientX, e.clientY]); });
  canvas.addEventListener('pointermove', e => {
    const p = held.get(e.pointerId); if (!p) return;
    if (held.size === 1) { cam.yaw -= (e.clientX - p[0]) * .007; cam.pitch = Math.max(.03, Math.min(1.5, cam.pitch + (e.clientY - p[1]) * .006)); }
    held.set(e.pointerId, [e.clientX, e.clientY]);
    if (held.size === 2) { const [a, b] = [...held.values()], d = Math.hypot(a[0] - b[0], a[1] - b[1]); if (pinch) zoom(pinch / d); pinch = d; }
  });
  for (const n of ['pointerup', 'pointercancel']) canvas.addEventListener(n, e => { held.delete(e.pointerId); pinch = 0; });
  const zoom = k => { cam.dist = Math.max(.2, Math.min(3, cam.dist * k)); };
  canvas.addEventListener('wheel', e => { e.preventDefault(); zoom(Math.exp(e.deltaY * .001)); }, { passive: false });
  return { load, draw, cam, error: () => failed };
})();
