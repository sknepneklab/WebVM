// Draws cells and junctions with WebGL 2: one call for all cells, one for all junctions.

const FILL_VERTEX = `#version 300 es
in vec2 position; in vec4 colour;
uniform vec4 view; uniform vec2 shift;       // view: 2 scale/size, centre
out vec4 v_colour;
void main() {
  gl_Position = vec4((position + shift - view.zw) * view.xy, 0.0, 1.0);
  v_colour = colour;
}`;
const FILL_FRAGMENT = `#version 300 es
precision mediump float;
in vec4 v_colour; uniform vec4 fade; out vec4 result;   // fade: background and how far towards it
void main() { result = vec4(mix(v_colour.rgb, fade.rgb, fade.a) * v_colour.a, v_colour.a); }`;

// A junction is a rectangle around the line from a to b, cut to a round-ended bar in the fragment shader.
const LINE_VERTEX = `#version 300 es
in vec2 corner; in vec4 ends; in vec4 colour; in float width;
uniform vec4 view; uniform vec2 shift; uniform vec2 size;
out vec2 v_at; flat out vec2 v_shape; out vec4 v_colour;
void main() {
  vec2 a = (ends.xy + shift - view.zw) * view.xy * 0.5 * size, b = (ends.zw + shift - view.zw) * view.xy * 0.5 * size;
  vec2 along = b - a; float len = length(along);
  along = len > 0.0 ? along / len : vec2(1.0, 0.0);
  float reach = 0.5 * width + 1.0;
  vec2 at = vec2(corner.x * (0.5 * len + reach), corner.y * reach);
  vec2 p = 0.5 * (a + b) + at.x * along + at.y * vec2(-along.y, along.x);
  gl_Position = vec4(2.0 * p / size, 0.0, 1.0);
  v_at = at; v_shape = vec2(0.5 * len, 0.5 * width); v_colour = colour;
}`;
const LINE_FRAGMENT = `#version 300 es
precision highp float;
in vec2 v_at; flat in vec2 v_shape; in vec4 v_colour; uniform vec4 fade; out vec4 result;
void main() {
  float d = length(vec2(max(abs(v_at.x) - v_shape.x, 0.0), v_at.y)) - v_shape.y;
  float a = clamp(0.5 - d, 0.0, 1.0) * v_colour.a;
  if (a <= 0.0) discard;
  result = vec4(mix(v_colour.rgb, fade.rgb, fade.a) * a, a);
}`;

export class Painter {
  constructor(canvas) {
    this.canvas = canvas;
    const gl = canvas.getContext('webgl2', { antialias: true, alpha: false, premultipliedAlpha: true, preserveDrawingBuffer: true });
    if (!gl) throw new Error('This page needs WebGL 2, which this browser does not offer.');
    this.gl = gl;
    this.#prepare();
    canvas.addEventListener('webglcontextlost', (event) => event.preventDefault());
    canvas.addEventListener('webglcontextrestored', () => this.#prepare());
  }

  #prepare() {
    const gl = this.gl;
    this.fill = this.#program(FILL_VERTEX, FILL_FRAGMENT, ['view', 'shift', 'fade']);
    this.line = this.#program(LINE_VERTEX, LINE_FRAGMENT, ['view', 'shift', 'size', 'fade']);
    const attribute = (program, name, size, type, normalized, divisor, data) => {
      const buffer = gl.createBuffer(), at = gl.getAttribLocation(program, name);
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      if (data) gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
      gl.enableVertexAttribArray(at);
      gl.vertexAttribPointer(at, size, type, normalized, 0, 0);
      gl.vertexAttribDivisor(at, divisor);
      return buffer;
    };
    this.fill.vao = gl.createVertexArray();
    gl.bindVertexArray(this.fill.vao);
    this.fill.position = attribute(this.fill.program, 'position', 2, gl.FLOAT, false, 0);
    this.fill.colour = attribute(this.fill.program, 'colour', 4, gl.UNSIGNED_BYTE, true, 0);
    this.line.vao = gl.createVertexArray();
    gl.bindVertexArray(this.line.vao);
    attribute(this.line.program, 'corner', 2, gl.FLOAT, false, 0, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]));
    this.line.ends = attribute(this.line.program, 'ends', 4, gl.FLOAT, false, 1);
    this.line.colour = attribute(this.line.program, 'colour', 4, gl.UNSIGNED_BYTE, true, 1);
    this.line.width = attribute(this.line.program, 'width', 1, gl.FLOAT, false, 1);
    gl.bindVertexArray(null);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  }

  #program(vertex, fragment, uniforms) {
    const gl = this.gl, program = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
      const shader = gl.createShader(type);
      gl.shaderSource(shader, source);
      gl.compileShader(shader);
      if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS) && !gl.isContextLost()) throw new Error(gl.getShaderInfoLog(shader));
      gl.attachShader(program, shader);
    }
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS) && !gl.isContextLost()) throw new Error(gl.getProgramInfoLog(program));
    return { program, at: Object.fromEntries(uniforms.map((name) => [name, gl.getUniformLocation(program, name)])) };
  }

  /**
   * cellColours: one packed colour per cell. junctionColours and junctionWidths (CSS pixels): one per junction.
   * copies: [{ x, y, fade }], how often the tissue is drawn and where.
   */
  draw({ geometry, camera, ratio, background, cellColours, junctionColours, junctionWidths, copies }) {
    const gl = this.gl;
    if (gl.isContextLost()) return;
    const w = this.canvas.width, h = this.canvas.height;
    gl.viewport(0, 0, w, h);
    gl.clearColor(background[0], background[1], background[2], 1);
    gl.clear(gl.COLOR_BUFFER_BIT);
    if (!geometry.c) return;

    const nt = geometry.numTriangles, ns = geometry.numSegments;
    this.scratch = this.scratch?.length >= 3 * nt + ns ? this.scratch : new Uint32Array(2 * (3 * nt + ns));
    this.widths = this.widths?.length >= ns ? this.widths : new Float32Array(2 * ns);
    const colours = this.scratch;
    for (let t = 0; t < nt; t++) colours[3 * t] = colours[3 * t + 1] = colours[3 * t + 2] = cellColours[geometry.triangleCell[t]];
    const upload = (buffer, data) => {
      gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
      gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
    };
    upload(this.fill.position, geometry.triangles.subarray(0, 6 * nt));
    upload(this.fill.colour, colours.subarray(0, 3 * nt));
    for (let m = 0; m < ns; m++) {
      colours[m] = junctionColours[geometry.segmentJunction[m]];
      this.widths[m] = junctionWidths[geometry.segmentJunction[m]] * ratio;
    }
    upload(this.line.ends, geometry.segments.subarray(0, 4 * ns));
    upload(this.line.colour, colours.subarray(0, ns));
    upload(this.line.width, this.widths.subarray(0, ns));

    const view = [(2 * camera.scale) / camera.width, (2 * camera.scale) / camera.height, camera.x, camera.y];
    // Junctions go on top of the cells of all copies, because neighbouring copies overlap at the seam.
    for (const part of [this.fill, this.line]) {
      gl.useProgram(part.program);
      gl.bindVertexArray(part.vao);
      gl.uniform4fv(part.at.view, view);
      if (part === this.line) gl.uniform2f(part.at.size, w, h);
      for (const copy of copies) {
        gl.uniform2f(part.at.shift, copy.x, copy.y);
        gl.uniform4f(part.at.fade, ...background, copy.fade);
        if (part === this.fill) gl.drawArrays(gl.TRIANGLES, 0, 3 * nt);
        else gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, ns);
      }
    }
    gl.bindVertexArray(null);
  }
}
