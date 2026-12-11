// Exact port of src/flag_data.c + standalone crisp SVG & PNG exporters

import { rgbaToCss, rgbaToHex, tagSvgColors, COLOR_CLUSTER_THRESHOLD } from './color_utils.js';

let _nextObjId = 1;
export function genObjectId() {
  return `obj_${_nextObjId++}_${Math.random().toString(36).slice(2, 6)}`;
}

// UTF-8 safe base64 encode/decode matching desktop g_base64_encode / g_base64_decode
export function utf8ToBase64(str) {
  const bytes = new TextEncoder().encode(str);
  let bin = '';
  const chunk = 0x8000;
  for (let i = 0; i < bytes.length; i += chunk) {
    bin += String.fromCharCode(...bytes.subarray(i, i + chunk));
  }
  return btoa(bin);
}

export function base64ToUtf8(b64) {
  const bin = atob(b64);
  const bytes = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) {
    bytes[i] = bin.charCodeAt(i);
  }
  return new TextDecoder('utf-8').decode(bytes);
}

export function parseSvgIntrinsicSize(svgText) {
  let w = 100.0;
  let h = 100.0;
  if (!svgText) return { w, h };

  try {
    const parser = new DOMParser();
    const doc = parser.parseFromString(svgText, 'image/svg+xml');
    const svg = doc.querySelector('svg');
    if (svg) {
      const vb = svg.getAttribute('viewBox');
      let vbW = 0, vbH = 0;
      if (vb) {
        const parts = vb.trim().split(/[\s,]+/).map(Number);
        if (parts.length === 4 && parts[2] > 0 && parts[3] > 0) {
          vbW = parts[2];
          vbH = parts[3];
        }
      }
      const parseLen = (attr) => {
        if (!attr || attr.includes('%')) return 0;
        const val = parseFloat(attr);
        return Number.isFinite(val) && val > 0 ? val : 0;
      };
      const aw = parseLen(svg.getAttribute('width'));
      const ah = parseLen(svg.getAttribute('height'));
      if (aw > 0 && ah > 0) {
        w = aw;
        h = ah;
      } else if (vbW > 0 && vbH > 0) {
        w = vbW;
        h = vbH;
      }
    }
  } catch {
    // Fallback to regex
    const vbm = svgText.match(/viewBox\s*=\s*["']([^"']+)["']/i);
    if (vbm) {
      const parts = vbm[1].trim().split(/[\s,]+/).map(Number);
      if (parts.length === 4 && parts[2] > 0 && parts[3] > 0) {
        w = parts[2];
        h = parts[3];
      }
    }
  }
  return { w, h };
}

// Prepare an SVG string so it renders cleanly inside an <img> / Canvas without missing xmlns or viewBox
export function normalizeSvgForImage(svgText) {
  if (!svgText) return '';
  let out = svgText.trim();
  if (!/xmlns\s*=\s*["']http:\/\/www\.w3\.org\/2000\/svg["']/i.test(out)) {
    out = out.replace(/<svg\b/i, '<svg xmlns="http://www.w3.org/2000/svg"');
  }
  // Ensure viewBox exists if width & height exist so drawImage stretches cleanly
  const svgTagMatch = out.match(/<svg\b([^>]*)>/i);
  if (svgTagMatch) {
    const attrs = svgTagMatch[1];
    if (!/\bviewBox\s*=/i.test(attrs)) {
      const { w, h } = parseSvgIntrinsicSize(out);
      out = out.replace(/<svg\b/i, `<svg viewBox="0 0 ${w} ${h}"`);
    }
  }
  return out;
}

export function createRectObject(color = { r: 0.85, g: 0.15, b: 0.15, a: 1.0 }) {
  return {
    id: genObjectId(),
    type: 'rect',
    width_perc: 40.0,
    height_perc: 40.0,
    x_perc: 50.0,
    y_perc: 50.0,
    rot_radians: 0.0,
    color: { ...color },
    hflip: false,
    vflip: false,
    svg_text: '',
    intrinsic_w: 100.0,
    intrinsic_h: 100.0,
    locked_aspect: false,
    locked_ratio: 1.0,
    _img: null,
    _imgSrcKey: '',
  };
}

export function createCircleObject(color = { r: 0.15, g: 0.45, b: 0.85, a: 1.0 }) {
  return {
    id: genObjectId(),
    type: 'circle',
    width_perc: 40.0,
    height_perc: 40.0,
    x_perc: 50.0,
    y_perc: 50.0,
    rot_radians: 0.0,
    color: { ...color },
    hflip: false,
    vflip: false,
    svg_text: '',
    intrinsic_w: 100.0,
    intrinsic_h: 100.0,
    locked_aspect: false,
    locked_ratio: 1.0,
    _img: null,
    _imgSrcKey: '',
  };
}

export function createSvgObject(svgText, aspectRatio = 1.5, autoTag = true) {
  const tagged = autoTag ? tagSvgColors(svgText, COLOR_CLUSTER_THRESHOLD) : svgText;
  const { w, h } = parseSvgIntrinsicSize(tagged);

  // Match render_object_new_svg aspect preservation math from src/flag_data.c
  const baseW = w > 0 ? w : 50.0;
  const baseH = (h > 0 ? h : 50.0) * aspectRatio;
  const switchW = baseH >= baseW;
  const aspect = switchW ? (baseW / baseH) : (baseH / baseW);
  const defVal = aspect * 40.0;

  const widthPerc = switchW ? defVal : 40.0;
  const heightPerc = switchW ? 40.0 : defVal;

  return {
    id: genObjectId(),
    type: 'svg',
    width_perc: Number(widthPerc.toFixed(2)),
    height_perc: Number(heightPerc.toFixed(2)),
    x_perc: 50.0,
    y_perc: 50.0,
    rot_radians: 0.0,
    color: { r: 0, g: 0, b: 0, a: 1.0 },
    hflip: false,
    vflip: false,
    svg_text: tagged,
    intrinsic_w: w,
    intrinsic_h: h,
    locked_aspect: true,
    locked_ratio: widthPerc / Math.max(0.01, heightPerc),
    _img: null,
    _imgSrcKey: '',
  };
}

export function setObjectSvgText(obj, svgText) {
  obj.svg_text = svgText || '';
  const { w, h } = parseSvgIntrinsicSize(obj.svg_text);
  obj.intrinsic_w = w;
  obj.intrinsic_h = h;
  obj._img = null;
  obj._imgSrcKey = '';
}

export function ensureSvgImageLoaded(obj, onReady) {
  if (!obj || obj.type !== 'svg' || !obj.svg_text) return null;
  if (obj._img && obj._imgSrcKey === obj.svg_text) {
    return obj._img.complete ? obj._img : null;
  }
  const normalized = normalizeSvgForImage(obj.svg_text);
  const dataUrl = `data:image/svg+xml;charset=utf-8,${encodeURIComponent(normalized)}`;
  const img = new Image();
  obj._img = img;
  obj._imgSrcKey = obj.svg_text;
  img.onload = () => {
    if (onReady) onReady();
  };
  img.src = dataUrl;
  return img.complete ? img : null;
}

export function loadSvgImageAsync(svgText) {
  return new Promise((resolve) => {
    if (!svgText) {
      resolve(null);
      return;
    }
    const normalized = normalizeSvgForImage(svgText);
    const img = new Image();
    img.onload = () => resolve(img);
    img.onerror = () => resolve(null);
    img.src = `data:image/svg+xml;charset=utf-8,${encodeURIComponent(normalized)}`;
  });
}

/* =========================================================================
 * Geometry, Handles & Hit-Testing (1:1 with src/flag_data.c)
 * ========================================================================= */

export function getObjectGeometry(obj, flagW, flagH) {
  return {
    pw: (obj.width_perc / 100.0) * flagW,
    ph: (obj.height_perc / 100.0) * flagH,
    cx: (obj.x_perc / 100.0) * flagW,
    cy: (obj.y_perc / 100.0) * flagH,
  };
}

export function getHandleCoords(obj, flagW, flagH, scale) {
  const { pw, ph, cx, cy } = getObjectGeometry(obj, flagW, flagH);
  const cosR = Math.cos(obj.rot_radians);
  const sinR = Math.sin(obj.rot_radians);

  const stalkDist = (ph / 2.0) + (24.0 / scale);
  const rotX = cx + stalkDist * sinR;
  const rotY = cy - stalkDist * cosR;

  const rawCorners = [
    [-pw / 2.0, -ph / 2.0],
    [ pw / 2.0, -ph / 2.0],
    [ pw / 2.0,  ph / 2.0],
    [-pw / 2.0,  ph / 2.0],
  ];

  const corners = rawCorners.map(([rx, ry]) => [
    cx + (rx * cosR - ry * sinR),
    cy + (rx * sinR + ry * cosR),
  ]);

  return { rotX, rotY, corners };
}

export function hitTestObject(obj, px, py, flagW, flagH) {
  const { pw, ph, cx, cy } = getObjectGeometry(obj, flagW, flagH);
  const localX = px - cx;
  const localY = py - cy;
  const cosR = Math.cos(-obj.rot_radians);
  const sinR = Math.sin(-obj.rot_radians);

  let xRot = localX * cosR - localY * sinR;
  let yRot = localX * sinR + localY * cosR;

  if (obj.type === 'svg') {
    if (obj.hflip) xRot *= -1.0;
    if (obj.vflip) yRot *= -1.0;
  }

  return Math.abs(xRot) <= pw / 2.0 && Math.abs(yRot) <= ph / 2.0;
}

export function hitTestHandle(obj, px, py, flagW, flagH, scale, isTouch = false) {
  const { rotX, rotY, corners } = getHandleCoords(obj, flagW, flagH, scale);
  const hitThreshold = (isTouch ? 24.0 : 12.0) / scale;

  if (Math.hypot(px - rotX, py - rotY) <= hitThreshold) {
    return 'rotate';
  }
  for (let i = 0; i < 4; i++) {
    if (Math.hypot(px - corners[i][0], py - corners[i][1]) <= hitThreshold) {
      return 'scale';
    }
  }
  if (hitTestObject(obj, px, py, flagW, flagH)) {
    return 'body';
  }
  return null;
}

/* =========================================================================
 * .flag Project JSON Serialization / Deserialization (100% Desktop Compatible)
 * ========================================================================= */

function fmt4g(n) {
  return Number.isFinite(n) ? String(Number(n.toPrecision(4))) : '0';
}

export function flagProjectToJson(project) {
  const data = {
    settings: {
      width_ratio: fmt4g(project.ratio_x),
      height_ratio: fmt4g(project.ratio_y),
      base_color: {
        r: project.base_color.r,
        g: project.base_color.g,
        b: project.base_color.b,
        a: project.base_color.a ?? 1.0,
      },
      orientation: project.orientation || 'horizontal',
    },
    stripes: (project.stripes || []).map((c) => ({
      r: c.r, g: c.g, b: c.b, a: c.a ?? 1.0,
    })),
    objects: (project.objects || []).map((obj) => {
      const jobj = {
        width: fmt4g(obj.width_perc),
        height: fmt4g(obj.height_perc),
        x: fmt4g(obj.x_perc),
        y: fmt4g(obj.y_perc),
        rot: fmt4g(obj.rot_radians * 180.0 / Math.PI),
        color: {
          r: obj.color.r,
          g: obj.color.g,
          b: obj.color.b,
          a: obj.color.a ?? 1.0,
        },
        type: obj.type,
      };
      if (obj.type === 'svg') {
        jobj.hflip = Boolean(obj.hflip);
        jobj.vflip = Boolean(obj.vflip);
        if (obj.svg_text) {
          jobj.svg_content = utf8ToBase64(obj.svg_text);
        }
      }
      return jobj;
    }),
  };
  return JSON.stringify(data, null, 2);
}

export function flagProjectFromJson(jsonStr) {
  const root = typeof jsonStr === 'string' ? JSON.parse(jsonStr) : jsonStr;
  if (!root || typeof root !== 'object') {
    throw new Error('Invalid project JSON');
  }

  const numOr = (val, def) => {
    if (typeof val === 'number' && Number.isFinite(val)) return val;
    if (typeof val === 'string' && val.trim() !== '') {
      const p = parseFloat(val);
      if (Number.isFinite(p)) return p;
    }
    return def;
  };

  const settings = root.settings || {};
  const ratio_x = Math.max(0.01, numOr(settings.width_ratio, 2.0));
  const ratio_y = Math.max(0.01, numOr(settings.height_ratio, 1.0));
  const bc = settings.base_color || {};
  const base_color = {
    r: numOr(bc.r, 1.0),
    g: numOr(bc.g, 1.0),
    b: numOr(bc.b, 1.0),
    a: numOr(bc.a, 1.0),
  };

  const rawOri = settings.orientation;
  const validOris = ['horizontal', 'vertical', 'diagonalt', 'diagonalb'];
  const orientation = validOris.includes(rawOri) ? rawOri : 'horizontal';

  const stripes = Array.isArray(root.stripes)
    ? root.stripes.map((c) => ({
        r: numOr(c?.r, 0.8),
        g: numOr(c?.g, 0.8),
        b: numOr(c?.b, 0.8),
        a: numOr(c?.a, 1.0),
      }))
    : [];

  const objects = Array.isArray(root.objects)
    ? root.objects.map((item) => {
        const stype = item?.type || 'rect';
        const c = item?.color || {};
        const col = {
          r: numOr(c.r, 1.0),
          g: numOr(c.g, 0.0),
          b: numOr(c.b, 0.0),
          a: numOr(c.a, 1.0),
        };
        let obj;
        if (stype === 'circle') {
          obj = createCircleObject(col);
        } else if (stype === 'svg') {
          let svgText = '';
          if (typeof item.svg_content === 'string' && item.svg_content.length > 0) {
            try {
              svgText = base64ToUtf8(item.svg_content);
            } catch {
              svgText = '';
            }
          }
          obj = createSvgObject(svgText, ratio_x / ratio_y, true);
          obj.hflip = Boolean(item.hflip);
          obj.vflip = Boolean(item.vflip);
        } else {
          obj = createRectObject(col);
        }

        obj.width_perc = Math.max(0.1, numOr(item?.width, 40.0));
        obj.height_perc = Math.max(0.1, numOr(item?.height, 40.0));
        obj.x_perc = numOr(item?.x, 50.0);
        obj.y_perc = numOr(item?.y, 50.0);
        obj.rot_radians = numOr(item?.rot, 0.0) * Math.PI / 180.0;
        obj.locked_ratio = obj.width_perc / Math.max(0.01, obj.height_perc);
        return obj;
      })
    : [];

  return { ratio_x, ratio_y, base_color, orientation, stripes, objects };
}

export function computeFlagDimensions(ratioX, ratioY) {
  const rx = Math.max(0.01, ratioX || 2.0);
  const ry = Math.max(0.01, ratioY || 1.0);
  const flagW = ry > rx ? 1000.0 : 1000.0 * (rx / ry);
  const flagH = rx > ry ? 1000.0 : 1000.0 * (ry / rx);
  return { flagW, flagH };
}

/* =========================================================================
 * Canvas Rendering Helper (Shared by Workspace, Thumbnails & PNG Export)
 * ========================================================================= */

export function drawFlagContentOnContext(ctx, project, flagW, flagH, imageMap = null, onImageNeeded = null) {
  ctx.save();
  ctx.beginPath();
  ctx.rect(0, 0, flagW, flagH);
  ctx.clip();

  // Base color
  ctx.fillStyle = rgbaToCss(project.base_color);
  ctx.fillRect(0, 0, flagW, flagH);

  // Stripes (1:1 geometry with src/workspace.c)
  const stripes = project.stripes || [];
  const n = stripes.length;
  if (n > 0) {
    if (project.orientation === 'horizontal') {
      const stripSize = flagH / n;
      stripes.forEach((col, idx) => {
        ctx.fillStyle = rgbaToCss(col);
        ctx.fillRect(0, idx * stripSize, flagW, stripSize + 1.0);
      });
    } else if (project.orientation === 'vertical') {
      const stripSize = flagW / n;
      stripes.forEach((col, idx) => {
        ctx.fillStyle = rgbaToCss(col);
        ctx.fillRect(idx * stripSize, 0, stripSize + 1.0, flagH);
      });
    } else if (project.orientation === 'diagonalt' || project.orientation === 'diagonalb') {
      const diagLen = Math.hypot(flagW, flagH);
      const angleRad = Math.atan2(flagH, flagW);
      const effH = flagH * Math.cos(angleRad) + flagW * Math.sin(angleRad);
      const stripeH = effH / n;

      if (project.orientation === 'diagonalt') {
        ctx.save();
        ctx.translate(flagW, 0);
        ctx.rotate(angleRad);
        for (let i = 0; i < n; i++) {
          const col = stripes[n - 1 - i];
          ctx.fillStyle = rgbaToCss(col);
          ctx.fillRect(-diagLen, i * stripeH, diagLen * 2.0, stripeH + 1.0);
        }
        ctx.restore();
      } else {
        ctx.save();
        ctx.rotate(-angleRad);
        for (let i = 0; i < n; i++) {
          const col = stripes[i];
          ctx.fillStyle = rgbaToCss(col);
          ctx.fillRect(-diagLen, i * stripeH, diagLen * 2.0, stripeH + 1.0);
        }
        ctx.restore();
      }
    }
  }

  // Objects
  for (const obj of project.objects || []) {
    const { pw, ph, cx, cy } = getObjectGeometry(obj, flagW, flagH);
    if (pw <= 0 || ph <= 0) continue;

    ctx.save();
    if (obj.type === 'rect') {
      ctx.translate(cx, cy);
      ctx.rotate(obj.rot_radians);
      ctx.fillStyle = rgbaToCss(obj.color);
      ctx.fillRect(-pw / 2.0, -ph / 2.0, pw, ph);
    } else if (obj.type === 'circle') {
      ctx.translate(cx, cy);
      ctx.rotate(obj.rot_radians);
      ctx.scale(Math.max(1e-6, pw / 2.0), Math.max(1e-6, ph / 2.0));
      ctx.beginPath();
      ctx.arc(0, 0, 1.0, 0, Math.PI * 2.0);
      ctx.fillStyle = rgbaToCss(obj.color);
      ctx.fill();
    } else if (obj.type === 'svg' && obj.svg_text) {
      const img = imageMap ? imageMap.get(obj.id) : ensureSvgImageLoaded(obj, onImageNeeded);
      if (img && img.complete && img.naturalWidth > 0) {
        ctx.translate(cx, cy);
        ctx.rotate(obj.rot_radians);
        const sx = obj.hflip ? -1.0 : 1.0;
        const sy = obj.vflip ? -1.0 : 1.0;
        const flipRot = sx === sy ? 1.0 : -1.0;
        ctx.scale(sx, sy);
        if (flipRot < 0) {
          ctx.rotate(-2.0 * obj.rot_radians);
        }
        ctx.drawImage(img, -pw / 2.0, -ph / 2.0, pw, ph);
      }
    }
    ctx.restore();
  }

  ctx.restore();
}

export async function renderFlagToPngDataUrl(project, targetW = 320, targetH = null) {
  const { flagW, flagH } = computeFlagDimensions(project.ratio_x, project.ratio_y);
  const w = Math.max(1, Math.round(targetW));
  const h = targetH ? Math.max(1, Math.round(targetH)) : Math.max(1, Math.round(w * (flagH / flagW)));

  const imageMap = new Map();
  await Promise.all(
    (project.objects || []).map(async (obj) => {
      if (obj.type === 'svg' && obj.svg_text) {
        const img = await loadSvgImageAsync(obj.svg_text);
        if (img) imageMap.set(obj.id, img);
      }
    })
  );

  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  const ctx = canvas.getContext('2d');
  ctx.scale(w / flagW, h / flagH);
  drawFlagContentOnContext(ctx, project, flagW, flagH, imageMap, null);
  return canvas.toDataURL('image/png');
}

export async function exportFlagToPngBlob(project, targetW) {
  const { flagW, flagH } = computeFlagDimensions(project.ratio_x, project.ratio_y);
  const w = Math.max(16, Math.round(targetW));
  const h = Math.max(16, Math.round(w * (flagH / flagW)));

  const imageMap = new Map();
  await Promise.all(
    (project.objects || []).map(async (obj) => {
      if (obj.type === 'svg' && obj.svg_text) {
        const img = await loadSvgImageAsync(obj.svg_text);
        if (img) imageMap.set(obj.id, img);
      }
    })
  );

  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  const ctx = canvas.getContext('2d');
  ctx.scale(w / flagW, h / flagH);
  drawFlagContentOnContext(ctx, project, flagW, flagH, imageMap, null);

  return new Promise((resolve) => canvas.toBlob(resolve, 'image/png'));
}

/* =========================================================================
 * Pure Vector SVG Exporter (True scalable vector output matching Cairo SVG)
 * ========================================================================= */

export function exportFlagToSvgString(project) {
  const { flagW, flagH } = computeFlagDimensions(project.ratio_x, project.ratio_y);
  const parts = [];
  parts.push(`<?xml version="1.0" encoding="UTF-8"?>`);
  parts.push(`<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="${flagW.toFixed(2)}" height="${flagH.toFixed(2)}" viewBox="0 0 ${flagW.toFixed(2)} ${flagH.toFixed(2)}">`);
  parts.push(`  <defs><clipPath id="vexi-flag-clip"><rect x="0" y="0" width="${flagW.toFixed(2)}" height="${flagH.toFixed(2)}"/></clipPath></defs>`);
  parts.push(`  <g clip-path="url(#vexi-flag-clip)">`);
  parts.push(`    <rect x="0" y="0" width="${flagW.toFixed(2)}" height="${flagH.toFixed(2)}" fill="${rgbaToHex(project.base_color, false)}" fill-opacity="${(project.base_color.a ?? 1).toFixed(3)}"/>`);

  const stripes = project.stripes || [];
  const n = stripes.length;
  if (n > 0) {
    if (project.orientation === 'horizontal') {
      const stripSize = flagH / n;
      stripes.forEach((col, idx) => {
        parts.push(`    <rect x="0" y="${(idx * stripSize).toFixed(2)}" width="${flagW.toFixed(2)}" height="${(stripSize + 1).toFixed(2)}" fill="${rgbaToHex(col, false)}" fill-opacity="${(col.a ?? 1).toFixed(3)}"/>`);
      });
    } else if (project.orientation === 'vertical') {
      const stripSize = flagW / n;
      stripes.forEach((col, idx) => {
        parts.push(`    <rect x="${(idx * stripSize).toFixed(2)}" y="0" width="${(stripSize + 1).toFixed(2)}" height="${flagH.toFixed(2)}" fill="${rgbaToHex(col, false)}" fill-opacity="${(col.a ?? 1).toFixed(3)}"/>`);
      });
    } else if (project.orientation === 'diagonalt' || project.orientation === 'diagonalb') {
      const diagLen = Math.hypot(flagW, flagH);
      const angleRad = Math.atan2(flagH, flagW);
      const angleDeg = angleRad * 180.0 / Math.PI;
      const effH = flagH * Math.cos(angleRad) + flagW * Math.sin(angleRad);
      const stripeH = effH / n;
      if (project.orientation === 'diagonalt') {
        parts.push(`    <g transform="translate(${flagW.toFixed(2)}, 0) rotate(${angleDeg.toFixed(4)})">`);
        for (let i = 0; i < n; i++) {
          const col = stripes[n - 1 - i];
          parts.push(`      <rect x="${(-diagLen).toFixed(2)}" y="${(i * stripeH).toFixed(2)}" width="${(diagLen * 2).toFixed(2)}" height="${(stripeH + 1).toFixed(2)}" fill="${rgbaToHex(col, false)}" fill-opacity="${(col.a ?? 1).toFixed(3)}"/>`);
        }
        parts.push(`    </g>`);
      } else {
        parts.push(`    <g transform="rotate(${(-angleDeg).toFixed(4)})">`);
        for (let i = 0; i < n; i++) {
          const col = stripes[i];
          parts.push(`      <rect x="${(-diagLen).toFixed(2)}" y="${(i * stripeH).toFixed(2)}" width="${(diagLen * 2).toFixed(2)}" height="${(stripeH + 1).toFixed(2)}" fill="${rgbaToHex(col, false)}" fill-opacity="${(col.a ?? 1).toFixed(3)}"/>`);
        }
        parts.push(`    </g>`);
      }
    }
  }

  for (const obj of project.objects || []) {
    const { pw, ph, cx, cy } = getObjectGeometry(obj, flagW, flagH);
    if (pw <= 0 || ph <= 0) continue;
    const deg = obj.rot_radians * 180.0 / Math.PI;

    if (obj.type === 'rect') {
      parts.push(`    <rect x="${(-pw / 2).toFixed(2)}" y="${(-ph / 2).toFixed(2)}" width="${pw.toFixed(2)}" height="${ph.toFixed(2)}" fill="${rgbaToHex(obj.color, false)}" fill-opacity="${(obj.color.a ?? 1).toFixed(3)}" transform="translate(${cx.toFixed(2)}, ${cy.toFixed(2)}) rotate(${deg.toFixed(4)})"/>`);
    } else if (obj.type === 'circle') {
      parts.push(`    <ellipse cx="0" cy="0" rx="${(pw / 2).toFixed(2)}" ry="${(ph / 2).toFixed(2)}" fill="${rgbaToHex(obj.color, false)}" fill-opacity="${(obj.color.a ?? 1).toFixed(3)}" transform="translate(${cx.toFixed(2)}, ${cy.toFixed(2)}) rotate(${deg.toFixed(4)})"/>`);
    } else if (obj.type === 'svg' && obj.svg_text) {
      // Embed nested SVG cleanly preserving exact aspect & transforms
      const sx = obj.hflip ? -1 : 1;
      const sy = obj.vflip ? -1 : 1;
      const flipRot = sx === sy ? 1 : -1;
      const extraRot = flipRot < 0 ? ` rotate(${(-2 * deg).toFixed(4)})` : '';
      let innerSvg = normalizeSvgForImage(obj.svg_text)
        .replace(/<\?xml[\s\S]*?\?>/gi, '')
        .replace(/<!DOCTYPE[\s\S]*?>/gi, '')
        .trim();
      // Rewrite root <svg> dimensions to fit exact nested box
      innerSvg = innerSvg.replace(/<svg\b([^>]*)>/i, (full, attrs) => {
        let cleaned = attrs
          .replace(/\bwidth\s*=\s*["'][^"']*["']/gi, '')
          .replace(/\bheight\s*=\s*["'][^"']*["']/gi, '')
          .replace(/\bx\s*=\s*["'][^"']*["']/gi, '')
          .replace(/\by\s*=\s*["'][^"']*["']/gi, '')
          .replace(/\bpreserveAspectRatio\s*=\s*["'][^"']*["']/gi, '');
        return `<svg x="${(-pw / 2).toFixed(2)}" y="${(-ph / 2).toFixed(2)}" width="${pw.toFixed(2)}" height="${ph.toFixed(2)}" preserveAspectRatio="none"${cleaned}>`;
      });
      parts.push(`    <g transform="translate(${cx.toFixed(2)}, ${cy.toFixed(2)}) rotate(${deg.toFixed(4)}) scale(${sx}, ${sy})${extraRot}">`);
      parts.push(`      ${innerSvg}`);
      parts.push(`    </g>`);
    }
  }

  parts.push(`  </g>`);
  parts.push(`</svg>`);
  return parts.join('\n');
}
