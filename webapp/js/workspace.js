// Interactive HTML5 Canvas Flag Workspace (1:1 with src/workspace.c + Mobile Pinch/Twist Touch)

import {
  computeFlagDimensions,
  drawFlagContentOnContext,
  getHandleCoords,
  hitTestHandle,
  hitTestObject,
} from './flag_data.js';

const CANVAS_PADDING = 18.0;
const CENTER_SNAP_THRESHOLD = 1.25;

export class WorkspaceCanvas {
  constructor(canvas, callbacks = {}) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d');
    this.callbacks = callbacks;

    this.project = {
      ratio_x: 2,
      ratio_y: 1,
      base_color: { r: 1, g: 1, b: 1, a: 1 },
      orientation: 'horizontal',
      stripes: [],
      objects: [],
    };
    this.selectedObject = null;

    this.flagW = 2000;
    this.flagH = 1000;
    this.scale = 1.0;
    this.offsetX = 0;
    this.offsetY = 0;
    this.cssW = 1;
    this.cssH = 1;

    // Single-pointer drag state
    this.activePointers = new Map();
    this.dragMode = null;
    this.activeObj = null;
    this.dragStartFlagX = 0;
    this.dragStartFlagY = 0;
    this.initialX = 50;
    this.initialY = 50;
    this.initialW = 40;
    this.initialH = 40;
    this.initialRotRad = 0;
    this.initialDist = 1;
    this.didModify = false;
    this.snapCenterX = false;
    this.snapCenterY = false;

    // Two-finger pinch/rotate state
    this.pinchActive = false;
    this.pinchStartDist = 1;
    this.pinchStartAngle = 0;
    this.pinchStartMidX = 0;
    this.pinchStartMidY = 0;

    this._rafScheduled = false;

    this._bindEvents();
    this._setupResizeObserver();
  }

  _setupResizeObserver() {
    this._resizeObserver = new ResizeObserver(() => {
      this._syncCanvasSize();
      this.requestDraw();
    });
    this._resizeObserver.observe(this.canvas.parentElement || this.canvas);
    this._syncCanvasSize();
  }

  _syncCanvasSize() {
    const rect = (this.canvas.parentElement || this.canvas).getBoundingClientRect();
    const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
    this.cssW = Math.max(1, rect.width);
    this.cssH = Math.max(1, rect.height);
    const targetW = Math.round(this.cssW * dpr);
    const targetH = Math.round(this.cssH * dpr);
    if (this.canvas.width !== targetW || this.canvas.height !== targetH) {
      this.canvas.width = targetW;
      this.canvas.height = targetH;
    }
    this.dpr = dpr;
  }

  setProject(project) {
    this.project = project;
    const { flagW, flagH } = computeFlagDimensions(project.ratio_x, project.ratio_y);
    this.flagW = flagW;
    this.flagH = flagH;
    this.requestDraw();
  }

  setSelectedObject(obj) {
    this.selectedObject = obj;
    if (!obj) {
      this.activeObj = null;
      this.dragMode = null;
      this.pinchActive = false;
    }
    this.requestDraw();
  }

  requestDraw() {
    if (this._rafScheduled) return;
    this._rafScheduled = true;
    requestAnimationFrame(() => {
      this._rafScheduled = false;
      this.draw();
    });
  }

  _computeViewport(areaW, areaH) {
    const pad = CANVAS_PADDING;
    const availW = Math.max(1, areaW - 2 * pad);
    const availH = Math.max(1, areaH - 2 * pad);
    const flagAspect = this.flagW / this.flagH;
    const areaAspect = availW / availH;

    let scale, ox, oy;
    if (areaAspect > flagAspect) {
      scale = availH / this.flagH;
      const drawW = this.flagW * scale;
      ox = pad + (availW - drawW) / 2;
      oy = pad;
    } else {
      scale = availW / this.flagW;
      const drawH = this.flagH * scale;
      ox = pad;
      oy = pad + (availH - drawH) / 2;
    }
    return { scale, ox, oy };
  }

  _clientToFlagCoords(clientX, clientY) {
    const rect = this.canvas.getBoundingClientRect();
    const wx = clientX - rect.left;
    const wy = clientY - rect.top;
    const { scale, ox, oy } = this._computeViewport(rect.width, rect.height);
    this.scale = scale;
    this.offsetX = ox;
    this.offsetY = oy;
    return {
      fx: (wx - ox) / scale,
      fy: (wy - oy) / scale,
    };
  }

  draw() {
    this._syncCanvasSize();
    const ctx = this.ctx;
    const w = this.cssW;
    const h = this.cssH;
    if (w <= 1 || h <= 1 || this.flagW <= 0 || this.flagH <= 0) return;

    ctx.save();
    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    const { scale, ox, oy } = this._computeViewport(w, h);
    this.scale = scale;
    this.offsetX = ox;
    this.offsetY = oy;

    const drawW = this.flagW * scale;
    const drawH = this.flagH * scale;

    // Soft layered drop shadow (matching workspace.c)
    ctx.save();
    for (let s = 6; s >= 1; s--) {
      const alpha = 0.025 * (7 - s);
      ctx.fillStyle = `rgba(0, 0, 0, ${alpha})`;
      ctx.fillRect(ox - s * 0.6, oy + s * 0.9, drawW + s * 1.2, drawH + s * 1.2);
    }
    ctx.restore();

    // Flag content
    ctx.save();
    ctx.translate(ox, oy);
    ctx.scale(scale, scale);

    drawFlagContentOnContext(ctx, this.project, this.flagW, this.flagH, null, () => {
      this.requestDraw();
    });

    // Center alignment snap guides during drag
    if (this.snapCenterX || this.snapCenterY) {
      ctx.save();
      ctx.setLineDash([6.0 / scale, 4.0 / scale]);
      ctx.lineWidth = 1.5 / scale;
      ctx.strokeStyle = 'rgba(56, 133, 242, 0.85)';
      if (this.snapCenterX) {
        ctx.beginPath();
        ctx.moveTo(this.flagW / 2, 0);
        ctx.lineTo(this.flagW / 2, this.flagH);
        ctx.stroke();
      }
      if (this.snapCenterY) {
        ctx.beginPath();
        ctx.moveTo(0, this.flagH / 2);
        ctx.lineTo(this.flagW, this.flagH / 2);
        ctx.stroke();
      }
      ctx.restore();
    }

    // Transform handles on selected object
    if (this.selectedObject) {
      this._drawHandles(ctx, this.selectedObject, scale);
    }

    ctx.restore();

    // Crisp 1px boundary frame so white flags remain cleanly defined
    ctx.save();
    ctx.strokeStyle = 'rgba(0, 0, 0, 0.22)';
    ctx.lineWidth = 1.0;
    ctx.strokeRect(ox + 0.5, oy + 0.5, drawW - 1.0, drawH - 1.0);
    ctx.restore();

    ctx.restore();
  }

  _drawHandles(ctx, obj, scale) {
    const { rotX, rotY, corners } = getHandleCoords(obj, this.flagW, this.flagH, scale);
    const isCoarse = window.matchMedia && window.matchMedia('(pointer: coarse)').matches;
    const handleRadius = (isCoarse ? 7.5 : 5.0) / scale;
    const lineW = 1.5 / scale;

    ctx.save();
    // 1. Accent blue bounding box
    ctx.strokeStyle = 'rgba(56, 133, 242, 0.9)';
    ctx.lineWidth = lineW;
    ctx.beginPath();
    ctx.moveTo(corners[0][0], corners[0][1]);
    for (let i = 1; i < 4; i++) ctx.lineTo(corners[i][0], corners[i][1]);
    ctx.closePath();
    ctx.stroke();

    // 2. Rotation stalk line + circular handle
    const topMidX = (corners[0][0] + corners[1][0]) / 2;
    const topMidY = (corners[0][1] + corners[1][1]) / 2;
    ctx.beginPath();
    ctx.moveTo(topMidX, topMidY);
    ctx.lineTo(rotX, rotY);
    ctx.stroke();

    ctx.beginPath();
    ctx.arc(rotX, rotY, handleRadius * 1.2, 0, Math.PI * 2);
    ctx.fillStyle = '#ffffff';
    ctx.fill();
    ctx.strokeStyle = 'rgba(56, 133, 242, 1.0)';
    ctx.lineWidth = 2.0 / scale;
    ctx.stroke();

    // 3. Corner scale squares
    ctx.lineWidth = 1.5 / scale;
    for (let i = 0; i < 4; i++) {
      ctx.fillStyle = '#ffffff';
      ctx.fillRect(corners[i][0] - handleRadius, corners[i][1] - handleRadius, handleRadius * 2, handleRadius * 2);
      ctx.strokeStyle = 'rgba(56, 133, 242, 1.0)';
      ctx.strokeRect(corners[i][0] - handleRadius, corners[i][1] - handleRadius, handleRadius * 2, handleRadius * 2);
    }

    ctx.restore();
  }

  _bindEvents() {
    this.canvas.addEventListener('pointerdown', (e) => this._onPointerDown(e));
    this.canvas.addEventListener('pointermove', (e) => this._onPointerMove(e));
    this.canvas.addEventListener('pointerup', (e) => this._onPointerUp(e));
    this.canvas.addEventListener('pointercancel', (e) => this._onPointerUp(e));
  }

  _startPinchIfReady() {
    if (this.activePointers.size !== 2 || !this.selectedObject) return;
    const pts = Array.from(this.activePointers.values());
    const p1 = this._clientToFlagCoords(pts[0].x, pts[0].y);
    const p2 = this._clientToFlagCoords(pts[1].x, pts[1].y);

    this.pinchActive = true;
    this.dragMode = 'pinch';
    this.activeObj = this.selectedObject;
    this.pinchStartDist = Math.max(1.0, Math.hypot(p2.fx - p1.fx, p2.fy - p1.fy));
    this.pinchStartAngle = Math.atan2(p2.fy - p1.fy, p2.fx - p1.fx);
    this.pinchStartMidX = (p1.fx + p2.fx) / 2;
    this.pinchStartMidY = (p1.fy + p2.fy) / 2;

    this.initialX = this.selectedObject.x_perc;
    this.initialY = this.selectedObject.y_perc;
    this.initialW = this.selectedObject.width_perc;
    this.initialH = this.selectedObject.height_perc;
    this.initialRotRad = this.selectedObject.rot_radians;
  }

  _onPointerDown(e) {
    if (e.pointerType === 'mouse' && e.button !== 0) return;
    this.canvas.setPointerCapture(e.pointerId);
    this.activePointers.set(e.pointerId, { x: e.clientX, y: e.clientY, type: e.pointerType });

    // Upgrade to 2-finger pinch/rotate/pan on touchscreens when an object is selected
    if (this.activePointers.size === 2 && this.selectedObject) {
      this._startPinchIfReady();
      return;
    }

    if (this.activePointers.size > 1) return;

    const isTouch = e.pointerType === 'touch';
    const { fx, fy } = this._clientToFlagCoords(e.clientX, e.clientY);

    this.didModify = false;
    this.snapCenterX = false;
    this.snapCenterY = false;

    // 1. Check handles on selected object
    if (this.selectedObject) {
      const hitMode = hitTestHandle(this.selectedObject, fx, fy, this.flagW, this.flagH, this.scale, isTouch);
      if (hitMode === 'rotate' || hitMode === 'scale') {
        this.dragMode = hitMode;
        this.activeObj = this.selectedObject;
        this.dragStartFlagX = fx;
        this.dragStartFlagY = fy;
        this.initialX = this.selectedObject.x_perc;
        this.initialY = this.selectedObject.y_perc;
        this.initialW = this.selectedObject.width_perc;
        this.initialH = this.selectedObject.height_perc;
        this.initialRotRad = this.selectedObject.rot_radians;

        const cx = (this.selectedObject.x_perc / 100.0) * this.flagW;
        const cy = (this.selectedObject.y_perc / 100.0) * this.flagH;
        this.initialDist = Math.max(1.0, Math.hypot(fx - cx, fy - cy));
        return;
      }
    }

    // 2. Check object bodies (top-most first)
    const objs = this.project.objects || [];
    for (let i = objs.length - 1; i >= 0; i--) {
      const obj = objs[i];
      if (hitTestObject(obj, fx, fy, this.flagW, this.flagH)) {
        this.dragMode = 'body';
        this.activeObj = obj;
        this.dragStartFlagX = fx;
        this.dragStartFlagY = fy;
        this.initialX = obj.x_perc;
        this.initialY = obj.y_perc;
        if (this.callbacks.onFocus) {
          this.callbacks.onFocus(obj);
        }
        return;
      }
    }

    // 3. Clicked empty canvas -> deselect
    this.dragMode = null;
    this.activeObj = null;
    if (this.callbacks.onFocus) {
      this.callbacks.onFocus(null);
    }
  }

  _onPointerMove(e) {
    if (this.activePointers.has(e.pointerId)) {
      this.activePointers.set(e.pointerId, { x: e.clientX, y: e.clientY, type: e.pointerType });
    }

    // Handle 2-finger pinch/rotate/pan
    if (this.pinchActive && this.activePointers.size === 2 && this.activeObj) {
      const pts = Array.from(this.activePointers.values());
      const p1 = this._clientToFlagCoords(pts[0].x, pts[0].y);
      const p2 = this._clientToFlagCoords(pts[1].x, pts[1].y);

      const dist = Math.max(1.0, Math.hypot(p2.fx - p1.fx, p2.fy - p1.fy));
      const ratio = dist / this.pinchStartDist;
      const angle = Math.atan2(p2.fy - p1.fy, p2.fx - p1.fx);
      const midX = (p1.fx + p2.fx) / 2;
      const midY = (p1.fy + p2.fy) / 2;

      this.activeObj.width_perc = Math.max(1.0, Math.round(this.initialW * ratio * 100) / 100);
      this.activeObj.height_perc = Math.max(1.0, Math.round(this.initialH * ratio * 100) / 100);

      let newRot = this.initialRotRad + (angle - this.pinchStartAngle);
      let deg = ((newRot * 180.0 / Math.PI) % 360 + 360) % 360;
      const nearest15 = Math.round(deg / 15.0) * 15.0;
      if (Math.abs(deg - nearest15) < 2.0) {
        newRot = nearest15 * Math.PI / 180.0;
      }
      this.activeObj.rot_radians = newRot;

      const dxPerc = ((midX - this.pinchStartMidX) / this.flagW) * 100.0;
      const dyPerc = ((midY - this.pinchStartMidY) / this.flagH) * 100.0;
      this.activeObj.x_perc = Math.round((this.initialX + dxPerc) * 100) / 100;
      this.activeObj.y_perc = Math.round((this.initialY + dyPerc) * 100) / 100;

      this.didModify = true;
      if (this.callbacks.onTransform) this.callbacks.onTransform(this.activeObj);
      this.requestDraw();
      return;
    }

    const { fx, fy } = this._clientToFlagCoords(e.clientX, e.clientY);

    // Hover cursor feedback when not dragging (mouse)
    if (!this.dragMode) {
      if (e.pointerType === 'mouse') {
        let cursor = 'default';
        if (this.selectedObject) {
          const hit = hitTestHandle(this.selectedObject, fx, fy, this.flagW, this.flagH, this.scale, false);
          if (hit === 'rotate') cursor = 'grab';
          else if (hit === 'scale') cursor = 'nwse-resize';
          else if (hit === 'body') cursor = 'move';
        }
        if (cursor === 'default') {
          const objs = this.project.objects || [];
          for (let i = objs.length - 1; i >= 0; i--) {
            if (hitTestObject(objs[i], fx, fy, this.flagW, this.flagH)) {
              cursor = 'pointer';
              break;
            }
          }
        }
        this.canvas.style.cursor = cursor;
      }
      return;
    }

    if (!this.activeObj) return;

    if (this.dragMode === 'body') {
      const dxPerc = ((fx - this.dragStartFlagX) / this.flagW) * 100.0;
      const dyPerc = ((fy - this.dragStartFlagY) / this.flagH) * 100.0;
      let targetX = this.initialX + dxPerc;
      let targetY = this.initialY + dyPerc;

      this.snapCenterX = Math.abs(targetX - 50.0) <= CENTER_SNAP_THRESHOLD;
      this.snapCenterY = Math.abs(targetY - 50.0) <= CENTER_SNAP_THRESHOLD;
      if (this.snapCenterX) targetX = 50.0;
      if (this.snapCenterY) targetY = 50.0;

      this.activeObj.x_perc = Math.round(targetX * 100) / 100;
      this.activeObj.y_perc = Math.round(targetY * 100) / 100;
      this.didModify = true;

      if (this.callbacks.onTransform) this.callbacks.onTransform(this.activeObj);
      this.requestDraw();
    } else if (this.dragMode === 'scale') {
      const cx = (this.activeObj.x_perc / 100.0) * this.flagW;
      const cy = (this.activeObj.y_perc / 100.0) * this.flagH;
      const currDist = Math.hypot(fx - cx, fy - cy);
      const scaleRatio = currDist / this.initialDist;

      this.activeObj.width_perc = Math.max(1.0, Math.round(this.initialW * scaleRatio * 100) / 100);
      this.activeObj.height_perc = Math.max(1.0, Math.round(this.initialH * scaleRatio * 100) / 100);
      this.didModify = true;

      if (this.callbacks.onTransform) this.callbacks.onTransform(this.activeObj);
      this.requestDraw();
    } else if (this.dragMode === 'rotate') {
      const cx = (this.activeObj.x_perc / 100.0) * this.flagW;
      const cy = (this.activeObj.y_perc / 100.0) * this.flagH;
      let angleRad = Math.atan2(fy - cy, fx - cx) + Math.PI / 2.0;

      let deg = ((angleRad * 180.0 / Math.PI) % 360 + 360) % 360;
      const nearest15 = Math.round(deg / 15.0) * 15.0;
      if (Math.abs(deg - nearest15) < 2.0) {
        angleRad = nearest15 * Math.PI / 180.0;
      }

      this.activeObj.rot_radians = angleRad;
      this.didModify = true;

      if (this.callbacks.onTransform) this.callbacks.onTransform(this.activeObj);
      this.requestDraw();
    }
  }

  _onPointerUp(e) {
    this.activePointers.delete(e.pointerId);
    if (this.canvas.hasPointerCapture(e.pointerId)) {
      try { this.canvas.releasePointerCapture(e.pointerId); } catch {}
    }

    if (this.activePointers.size > 0) {
      if (this.pinchActive && this.activePointers.size < 2) {
        this.pinchActive = false;
        this.dragMode = null;
      }
      return;
    }

    const modified = this.didModify;
    this.dragMode = null;
    this.activeObj = null;
    this.pinchActive = false;
    this.didModify = false;
    this.snapCenterX = false;
    this.snapCenterY = false;

    this.requestDraw();
    if (modified && this.callbacks.onCommit) {
      this.callbacks.onCommit();
    }
  }
}
