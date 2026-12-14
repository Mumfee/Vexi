// Exact port of src/color_utils.c + SVG color clustering from src/object_row.c

export const COLOR_CLUSTER_THRESHOLD = 85.0;

// Cached canvas context for resolving CSS named colors & rgb()/hsl() strings
let _colorCtx = null;
function getColorCtx() {
  if (!_colorCtx) {
    const c = document.createElement('canvas');
    c.width = 1;
    c.height = 1;
    _colorCtx = c.getContext('2d', { willReadFrequently: true });
  }
  return _colorCtx;
}

export function rgbToHls(r, g, b) {
  const maxc = Math.max(r, g, b);
  const minc = Math.min(r, g, b);
  const l = (minc + maxc) / 2.0;
  if (Math.abs(minc - maxc) < 1e-6) {
    return { h: 0.0, l, s: 0.0 };
  }
  const s = l <= 0.5
    ? (maxc - minc) / (maxc + minc)
    : (maxc - minc) / (2.0 - maxc - minc);
  const rc = (maxc - r) / (maxc - minc);
  const gc = (maxc - g) / (maxc - minc);
  const bc = (maxc - b) / (maxc - minc);
  let h;
  if (r === maxc) h = bc - gc;
  else if (g === maxc) h = 2.0 + rc - bc;
  else h = 4.0 + gc - rc;
  h = ((h / 6.0) % 1.0 + 1.0) % 1.0;
  return { h: h * 360.0, l, s };
}

export function getColorCategory(rgba) {
  if (!rgba) return 'Unknown';
  const { h, l, s } = rgbToHls(rgba.r, rgba.g, rgba.b);
  if (l > 0.92 && s < 0.25) return 'White';
  if (l < 0.10) return 'Black';
  if (s < 0.20 && l >= 0.10 && l <= 0.92) return 'Grey';
  const isRed = (h <= 15.0 || h >= 345.0) && s > 0.20 && l > 0.10 && l < 0.92;
  if (isRed) return 'Red';
  if (h > 15.0 && h <= 45.0 && s > 0.30 && l > 0.20 && l < 0.92) return 'Orange';
  if (h > 45.0 && h <= 70.0 && s > 0.30 && l > 0.30 && l < 0.92) return 'Yellow';
  if (h > 70.0 && h <= 160.0 && s > 0.20 && l > 0.15 && l < 0.92) return 'Green';
  if (h > 190.0 && h <= 250.0 && s > 0.20 && l > 0.15 && l < 0.92) return 'Blue';
  if (h > 250.0 && h <= 300.0 && s > 0.20 && l > 0.15 && l < 0.92) return 'Purple';
  if (((h > 300.0 && h < 345.0) || h <= 10.0) && s > 0.20 && l >= 0.50 && l < 0.92 && !isRed) return 'Pink';
  if (h > 15.0 && h <= 40.0 && s > 0.20 && l >= 0.10 && l <= 0.50) return 'Brown';
  return 'Other';
}

export function rgbaToHex(rgba, includeAlpha = false) {
  const clamp255 = (v) => Math.max(0, Math.min(255, Math.round((v ?? 0) * 255)));
  const hex2 = (n) => n.toString(16).padStart(2, '0');
  const r = hex2(clamp255(rgba.r));
  const g = hex2(clamp255(rgba.g));
  const b = hex2(clamp255(rgba.b));
  if (includeAlpha) {
    const a = hex2(clamp255(rgba.a ?? 1));
    return `#${r}${g}${b}${a}`;
  }
  return `#${r}${g}${b}`;
}

export function rgbaToCss(rgba) {
  const r = Math.max(0, Math.min(255, Math.round((rgba.r ?? 0) * 255)));
  const g = Math.max(0, Math.min(255, Math.round((rgba.g ?? 0) * 255)));
  const b = Math.max(0, Math.min(255, Math.round((rgba.b ?? 0) * 255)));
  const a = rgba.a ?? 1.0;
  return a >= 0.999 ? `rgb(${r}, ${g}, ${b})` : `rgba(${r}, ${g}, ${b}, ${a.toFixed(3)})`;
}

export function parseHexColor(hexStr) {
  if (!hexStr || hexStr[0] !== '#') return null;
  const p = hexStr.slice(1);
  if (!/^[0-9a-fA-F]+$/.test(p)) return null;
  let r = 0, g = 0, b = 0, a = 255;
  if (p.length === 3) {
    r = parseInt(p[0], 16) * 17;
    g = parseInt(p[1], 16) * 17;
    b = parseInt(p[2], 16) * 17;
  } else if (p.length === 4) {
    r = parseInt(p[0], 16) * 17;
    g = parseInt(p[1], 16) * 17;
    b = parseInt(p[2], 16) * 17;
    a = parseInt(p[3], 16) * 17;
  } else if (p.length === 6) {
    r = parseInt(p.slice(0, 2), 16);
    g = parseInt(p.slice(2, 4), 16);
    b = parseInt(p.slice(4, 6), 16);
  } else if (p.length === 8) {
    r = parseInt(p.slice(0, 2), 16);
    g = parseInt(p.slice(2, 4), 16);
    b = parseInt(p.slice(4, 6), 16);
    a = parseInt(p.slice(6, 8), 16);
  } else {
    return null;
  }
  return { r: r / 255.0, g: g / 255.0, b: b / 255.0, a: a / 255.0 };
}

export function parseColorString(str) {
  if (!str) return null;
  const lower = String(str).trim().toLowerCase();
  if (!lower || lower === 'none' || lower === 'transparent' || lower === 'currentcolor' || lower.startsWith('url(')) {
    return null;
  }
  if (lower[0] === '#') {
    return parseHexColor(lower);
  }
  // Parse rgb/rgba directly for speed
  const rgbMatch = lower.match(/^rgba?\(\s*([\d.]+%?)\s*[,\s]\s*([\d.]+%?)\s*[,\s]\s*([\d.]+%?)(?:\s*[,/]\s*([\d.]+%?))?\s*\)$/);
  if (rgbMatch) {
    const parseComp = (s) => s.endsWith('%') ? parseFloat(s) / 100.0 : parseFloat(s) / 255.0;
    const r = Math.max(0, Math.min(1, parseComp(rgbMatch[1])));
    const g = Math.max(0, Math.min(1, parseComp(rgbMatch[2])));
    const b = Math.max(0, Math.min(1, parseComp(rgbMatch[3])));
    let a = 1.0;
    if (rgbMatch[4] !== undefined) {
      a = rgbMatch[4].endsWith('%') ? parseFloat(rgbMatch[4]) / 100.0 : parseFloat(rgbMatch[4]);
    }
    return { r, g, b, a: Math.max(0, Math.min(1, a)) };
  }
  // Fallback to browser CSS color resolution (named colors like "gold", "crimson", "hsl(...)")
  try {
    const ctx = getColorCtx();
    ctx.clearRect(0, 0, 1, 1);
    ctx.fillStyle = '#010203';
    const sentinel = ctx.fillStyle;
    ctx.fillStyle = lower;
    if (ctx.fillStyle === sentinel && lower !== '#010203') {
      return null;
    }
    ctx.fillRect(0, 0, 1, 1);
    const data = ctx.getImageData(0, 0, 1, 1).data;
    return { r: data[0] / 255.0, g: data[1] / 255.0, b: data[2] / 255.0, a: data[3] / 255.0 };
  } catch {
    return null;
  }
}

export function colorDistance(c1, c2) {
  if (!c1 || !c2) return 1000.0;
  const rMean = (c1.r + c2.r) * 255.0 / 2.0;
  const dr = (c1.r - c2.r) * 255.0;
  const dg = (c1.g - c2.g) * 255.0;
  const db = (c1.b - c2.b) * 255.0;
  const weightR = 2.0 + rMean / 256.0;
  const weightG = 4.0;
  const weightB = 2.0 + (255.0 - rMean) / 256.0;
  return Math.sqrt(weightR * dr * dr + weightG * dg * dg + weightB * db * db);
}

/* =========================================================================
 * SVG Color Grouping & In-Place Swapping (1:1 with src/object_row.c)
 * ========================================================================= */

function findBestCluster(clusters, rgba) {
  let best = null;
  let minDist = 100000.0;
  for (const c of clusters) {
    const d = colorDistance(rgba, c.rgba);
    if (d < minDist) {
      minDist = d;
      best = c;
    }
  }
  return best;
}

export function tagSvgColors(svgStr, clusterThreshold = COLOR_CLUSTER_THRESHOLD) {
  if (!svgStr) return '';
  if (svgStr.includes('data-cg-') || svgStr.includes('/*cg')) {
    return svgStr;
  }

  const clusters = [];
  const scanRe = /\b(?:fill|stroke|stop-color|flood-color)\b\s*=\s*["']([^"']+)["']|\b(?:fill|stroke|stop-color|flood-color)\b\s*:\s*([^;"'}\r\n]+)/gi;
  let m;
  while ((m = scanRe.exec(svgStr)) !== null) {
    const colStr = (m[1] || m[2] || '').trim();
    if (!colStr) continue;
    const rgba = parseColorString(colStr);
    if (rgba && rgba.a > 0.01) {
      let best = null;
      let minDist = 100000.0;
      for (const c of clusters) {
        const d = colorDistance(rgba, c.rgba);
        if (d < clusterThreshold && d < minDist) {
          minDist = d;
          best = c;
        }
      }
      if (!best) {
        clusters.push({
          rgba,
          category: getColorCategory(rgba),
          groupId: 0,
        });
      }
    }
  }

  if (clusters.length === 0) {
    return svgStr.replace(/<svg\b([^>]*)>/i, '<svg data-cg-root="0" style="fill:#000000;"$1>');
  }

  // Sort dark to light by luminance
  clusters.sort((a, b) => {
    const lumA = 0.299 * a.rgba.r + 0.587 * a.rgba.g + 0.114 * a.rgba.b;
    const lumB = 0.299 * b.rgba.r + 0.587 * b.rgba.g + 0.114 * b.rgba.b;
    return lumA - lumB;
  });
  clusters.forEach((c, idx) => { c.groupId = idx; });

  // Tag XML attributes (skip if preceded by identifier char so we never match data-cg-*)
  let content = svgStr.replace(
    /(^|[^a-zA-Z0-9_-])(fill|stroke|stop-color|flood-color)\s*=\s*["']([^"']+)["']/gi,
    (full, pre, attr, val) => {
      const rgba = parseColorString(val);
      if (rgba && rgba.a > 0.01) {
        const best = findBestCluster(clusters, rgba);
        if (best) {
          return `${pre}data-cg-${attr}="${best.groupId}" ${attr}="${val}"`;
        }
      }
      return full;
    }
  );

  // Tag inline CSS styles (skip if preceded by /*cg...*/)
  content = content.replace(
    /(^|[^a-zA-Z0-9_/-])(fill|stroke|stop-color|flood-color)\s*:\s*([^;"'}\r\n]+)/gi,
    (full, pre, prop, val) => {
      const rgba = parseColorString(val);
      if (rgba && rgba.a > 0.01) {
        const best = findBestCluster(clusters, rgba);
        if (best) {
          return `${pre}/*cg${best.groupId}*/${prop}:${val}`;
        }
      }
      return full;
    }
  );

  return content;
}

export function extractSvgColorGroups(svgStr) {
  if (!svgStr) return [];
  const byId = new Map();

  const reAttr = /\bdata-cg-[a-zA-Z0-9_-]+="(\d+)"\s+[a-zA-Z0-9_-]+=["']([^"']+)["']/g;
  let m;
  while ((m = reAttr.exec(svgStr)) !== null) {
    const gid = parseInt(m[1], 10);
    if (!byId.has(gid)) {
      const rgba = parseColorString(m[2]);
      if (rgba) {
        byId.set(gid, { groupId: gid, rgba, category: getColorCategory(rgba) });
      }
    }
  }

  const reStyle = /\/\*cg(\d+)\*\/[a-zA-Z0-9_-]+:\s*([^;"'}\r\n]+)/g;
  while ((m = reStyle.exec(svgStr)) !== null) {
    const gid = parseInt(m[1], 10);
    if (!byId.has(gid)) {
      const rgba = parseColorString(m[2]);
      if (rgba) {
        byId.set(gid, { groupId: gid, rgba, category: getColorCategory(rgba) });
      }
    }
  }

  if (svgStr.includes('data-cg-root="0"') && !byId.has(0)) {
    const rm = svgStr.match(/<svg[^>]*data-cg-root="0"[^>]*style="[^"]*fill:([^;"]+)/i);
    if (rm) {
      const rgba = parseColorString(rm[1]);
      if (rgba) {
        byId.set(0, { groupId: 0, rgba, category: getColorCategory(rgba) });
      }
    }
  }

  return Array.from(byId.values()).sort((a, b) => a.groupId - b.groupId);
}

export function recolorSvgGroup(svgStr, groupId, newRgba) {
  if (!svgStr) return '';
  const newHex = rgbaToHex(newRgba, false);
  let content = svgStr;

  if (groupId === 0 && content.includes('data-cg-root="0"')) {
    content = content.replace(/<svg\b([^>]*)>/i, (full, attrs) => {
      const updatedAttrs = attrs.replace(/fill:[^;"]+/i, `fill:${newHex}`);
      return `<svg${updatedAttrs}>`;
    });
  }

  const reAttr = new RegExp(`\\bdata-cg-([a-zA-Z0-9_-]+)="${groupId}"\\s+([a-zA-Z0-9_-]+)=["'][^"']*["']`, 'gi');
  content = content.replace(reAttr, `data-cg-$1="${groupId}" $2="${newHex}"`);

  const reStyle = new RegExp(`/\\*cg${groupId}\\*/([a-zA-Z0-9_-]+):\\s*[^;"'}\\r\\n]+`, 'gi');
  content = content.replace(reStyle, `/*cg${groupId}*/$1:${newHex}`);

  return content;
}
